// Die Bühne: zeichnet die GPU-Szenen (und die Bilder der CPU-Tests) hinter der durchsichtigen Web-Oberfläche.
// Gerendert wird immer in fester interner Auflösung und so schnell wie möglich; angezeigt werden höchstens 60 Bilder/s davon.
import AppKit
import Metal
import QuartzCore
import simd

struct Uniforms {
    var vp = matrix_identity_float4x4
    var eye = SIMD4<Float>(), right = SIMD4<Float>(), up = SIMD4<Float>(), fwd = SIMD4<Float>()
    var time: Float = 0, dt: Float = 0, aspect: Float = 16 / 9
    var count: UInt32 = 0
}

enum GPUScene: String, CaseIterable { case shards = "gpu_shards", hall = "gpu_hall", particles = "gpu_particles" }

struct GPULive { var fps = 0.0, average = 0.0, frameMs = 0.0, progress = 0.0, elapsed = 0.0, frames = 0 }
struct GPUResult { var fps = 0.0, low1 = 0.0, minFps = 0.0, maxFps = 0.0, frames = 0, elapsed = 0.0, cancelled = false, error: String? }

final class Stage {
    static let width = 2560, height = 1440
    static let sceneLength = 10.0
    static let displayPixels: CGFloat = 2440 * 1600      // so groß war die Anzeige bei den Referenzmessungen
    static let shardCount = 200_000, particleCount = 2_000_000

    let device: MTLDevice?
    let layer = CAMetalLayer()
    private let queue: MTLCommandQueue?
    private var library: MTLLibrary?
    private(set) var setupError: String?
    private var pipes: [String: MTLRenderPipelineState] = [:]
    private var kernels: [String: MTLComputePipelineState] = [:]
    private var depthState: MTLDepthStencilState?
    private var present: MTLRenderPipelineState?
    private var hdr: MTLTexture?, msaa: MTLTexture?, depth: MTLTexture?, particles: MTLBuffer?

    private let lock = NSLock()
    private var _live = GPULive()
    private var _cancel = false, _visible = true, _busy = false
    private var frameEnds: [Double] = []
    private var frameProvider: ((UnsafeMutablePointer<UInt8>, Int, Int) -> Bool)?
    private var showingFrames = false

    var visible: Bool { get { lock.withLock { _visible } } set { lock.withLock { _visible = newValue } } }
    var live: GPULive { lock.withLock { _live } }

    init(shaderSource: String?) {
        device = MTLCreateSystemDefaultDevice()
        queue = device?.makeCommandQueue()
        layer.device = device
        layer.pixelFormat = .bgra8Unorm
        layer.framebufferOnly = true
        layer.isOpaque = true
        layer.backgroundColor = NSColor(red: 0.043, green: 0.051, blue: 0.075, alpha: 1).cgColor
        guard let device, let shaderSource else { setupError = "Keine Metal-fähige Grafikeinheit gefunden."; return }
        do { library = try device.makeLibrary(source: shaderSource, options: nil); try build() } catch { setupError = "Grafik-Programme konnten nicht übersetzt werden: \(error.localizedDescription)" }
    }

    private func build() throws {
        guard let device, let library else { return }
        func render(_ name: String, _ v: String, _ f: String, samples: Int, format: MTLPixelFormat = .rgba16Float, depth: Bool = false, additive: Bool = false) throws {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = library.makeFunction(name: v); d.fragmentFunction = library.makeFunction(name: f)
            d.rasterSampleCount = samples; d.colorAttachments[0].pixelFormat = format
            if depth { d.depthAttachmentPixelFormat = .depth32Float }
            if additive { let c = d.colorAttachments[0]!; c.isBlendingEnabled = true; c.sourceRGBBlendFactor = .one; c.destinationRGBBlendFactor = .one; c.sourceAlphaBlendFactor = .one; c.destinationAlphaBlendFactor = .one }
            pipes[name] = try device.makeRenderPipelineState(descriptor: d)
        }
        try render("shard", "shard_vertex", "shard_fragment", samples: 4, depth: true)
        try render("sky", "full_vertex", "sky_fragment", samples: 4, depth: true)
        try render("hall", "full_vertex", "hall_fragment", samples: 1)
        try render("particle", "particle_vertex", "particle_fragment", samples: 1, additive: true)
        try render("present", "full_vertex", "present_fragment", samples: 1, format: .bgra8Unorm)
        present = pipes["present"]
        for k in ["particle_init", "particle_step"] { kernels[k] = try device.makeComputePipelineState(function: library.makeFunction(name: k)!) }
        let ds = MTLDepthStencilDescriptor(); ds.depthCompareFunction = .lessEqual; ds.isDepthWriteEnabled = true
        depthState = device.makeDepthStencilState(descriptor: ds)
    }

    private func texture(_ f: MTLPixelFormat, samples: Int = 1, mips: Bool = false, w: Int = Stage.width, h: Int = Stage.height, cpu: Bool = false) -> MTLTexture? {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: f, width: w, height: h, mipmapped: mips)
        d.sampleCount = samples; d.textureType = samples > 1 ? .type2DMultisample : .type2D
        d.usage = cpu ? .shaderRead : [.renderTarget, .shaderRead]
        d.storageMode = cpu ? (device!.hasUnifiedMemory ? .shared : .managed) : .private
        return device?.makeTexture(descriptor: d)
    }

    // MARK: GPU-Tests

    func cancel() { lock.withLock { _cancel = true } }

    /// Blockiert den aufrufenden Hintergrund-Thread, bis die Szene fertig ist.
    func run(_ scene: GPUScene, seconds: Double, snapshot: URL? = nil) -> GPUResult {
        var result = GPUResult()
        guard let device, let queue, setupError == nil else { result.error = setupError ?? "Keine Grafikeinheit."; return result }
        lock.withLock { _cancel = false; _live = GPULive(); frameEnds = []; _busy = true }
        defer { lock.withLock { _busy = false }; hdr = nil; msaa = nil; depth = nil; particles = nil }
        hdr = texture(.rgba16Float, mips: true)
        if scene == .shards { msaa = texture(.rgba16Float, samples: 4); depth = texture(.depth32Float, samples: 4) }
        if scene == .particles {
            particles = device.makeBuffer(length: Stage.particleCount * 32, options: .storageModePrivate)
            if let particles, let cb = queue.makeCommandBuffer(), let e = cb.makeComputeCommandEncoder() {
                dispatch(e, "particle_init", particles, nil); e.endEncoding(); cb.commit(); cb.waitUntilCompleted()
            }
        }
        guard hdr != nil, scene != .shards || (msaa != nil && depth != nil), scene != .particles || particles != nil else { result.error = "Zu wenig Grafikspeicher für diese Szene."; return result }

        // Jede Testdauer zeigt denselben 10-Sekunden-Ablauf (gestreckt oder gerafft), sonst wären „Kurz“ und „Gründlich“ nicht vergleichbar.
        // Der Dauertest wiederholt ihn in identischen Schleifen.
        let inflight = DispatchSemaphore(value: 3), warmup = 0.6, looping = seconds > 60, speed = looping ? 1 : Stage.sceneLength / seconds
        let start = CACurrentMediaTime(); var lastScene = 0.0, lastPresent = 0.0, gpuError: String?
        while true {
            let now = CACurrentMediaTime(), t = now - start
            if t >= warmup + seconds || lock.withLock({ _cancel }) { break }
            var done = false
            autoreleasepool {
                inflight.wait()
                guard let cb = queue.makeCommandBuffer() else { inflight.signal(); done = true; return }
                let run = max(0, t - warmup) * speed, sceneTime = looping ? run.truncatingRemainder(dividingBy: Stage.sceneLength) : run
                var u = uniforms(scene, time: Float(sceneTime), dt: Float(max(0, run - lastScene))); lastScene = run
                encode(scene, cb, &u)
                if now - lastPresent >= 1.0 / 61, visible, let drawable = layer.nextDrawable() { lastPresent = now; encodePresent(cb, hdr!, drawable.texture, hdr: 1); cb.present(drawable) }
                cb.addCompletedHandler { [weak self] b in
                    if let e = b.error { self?.lock.withLock { gpuError = e.localizedDescription } }
                    self?.frameDone(b.gpuEndTime, measureFrom: start + warmup, seconds: seconds); inflight.signal()
                }
                cb.commit()
            }
            if done { break }
        }
        for _ in 0..<3 { inflight.wait() }; for _ in 0..<3 { inflight.signal() }
        if let snapshot { save(hdr!, to: snapshot) }

        let (ends, cancelled) = lock.withLock { (frameEnds, _cancel) }
        result.cancelled = cancelled; result.error = gpuError.map { "Die Grafikeinheit meldet einen Fehler: \($0)" }
        guard ends.count > 2 else { if !cancelled && result.error == nil { result.error = "Es konnten keine Bilder gemessen werden." }; return result }
        let ms = zip(ends.dropFirst(), ends).map { max(1e-5, $0 - $1) }, total = ends.last! - ends.first!
        result.frames = ms.count; result.elapsed = total; result.fps = Double(ms.count) / total
        let worst = ms.sorted(by: >).prefix(max(1, ms.count / 100)); result.low1 = Double(worst.count) / worst.reduce(0, +)
        var lo = Double.infinity, hi = 0.0, i = 0      // niedrigster/höchster Wert über halbe Sekunden
        while i < ends.count - 1 { var j = i; while j < ends.count - 1, ends[j] - ends[i] < 0.5 { j += 1 }; let d = ends[j] - ends[i]; if d >= 0.4 { let f = Double(j - i) / d; lo = min(lo, f); hi = max(hi, f) }; i = j }
        result.minFps = lo.isFinite ? lo : result.fps; result.maxFps = max(hi, result.fps)
        return result
    }

    private func frameDone(_ end: Double, measureFrom: Double, seconds: Double) {
        lock.lock(); defer { lock.unlock() }
        guard end >= measureFrom else { return }
        frameEnds.append(end)
        guard frameEnds.count > 1 else { return }
        var i = frameEnds.count - 1; while i > 0, end - frameEnds[i - 1] < 0.25 { i -= 1 }
        if i == frameEnds.count - 1 { i -= 1 }
        let n = Double(frameEnds.count - 1 - i), dt = end - frameEnds[i], total = end - frameEnds[0]
        _live = GPULive(fps: dt > 0 ? n / dt : 0, average: total > 0 ? Double(frameEnds.count - 1) / total : 0, frameMs: n > 0 ? dt / n * 1000 : 0,
                        progress: min(1, total / seconds), elapsed: total, frames: frameEnds.count)
    }

    private func uniforms(_ s: GPUScene, time: Float, dt: Float) -> Uniforms {
        var u = Uniforms(); u.time = time; u.dt = dt; u.aspect = Float(Stage.width) / Float(Stage.height)
        let a = time * 0.22 + 0.4, r: Float = s == .shards ? 7.6 : 6.2, swing = sin(a) * (s == .shards ? 1.1 : 0.7)
        let eye = SIMD3<Float>(sin(swing) * r, (s == .shards ? 1.6 : 1.1) + 0.7 * sin(time * 0.31), cos(swing) * r), f = simd_normalize(SIMD3<Float>(0, s == .shards ? 0.55 : 0.05, 0) - eye)
        let right = simd_normalize(simd_cross(f, SIMD3(0, 1, 0))), up = simd_cross(right, f)
        u.eye = SIMD4(eye, 1); u.right = SIMD4(right, 0); u.up = SIMD4(up, 0); u.fwd = SIMD4(f, 0)
        let view = float4x4(columns: (SIMD4(right.x, up.x, -f.x, 0), SIMD4(right.y, up.y, -f.y, 0), SIMD4(right.z, up.z, -f.z, 0), SIMD4(-simd_dot(right, eye), -simd_dot(up, eye), simd_dot(f, eye), 1)))
        let k: Float = 1 / 0.52, near: Float = 0.1, far: Float = 80
        let proj = float4x4(columns: (SIMD4(k / u.aspect, 0, 0, 0), SIMD4(0, k, 0, 0), SIMD4(0, 0, far / (near - far), -1), SIMD4(0, 0, near * far / (near - far), 0)))
        u.vp = proj * view; u.count = UInt32(s == .shards ? Stage.shardCount : Stage.particleCount)
        return u
    }

    private func dispatch(_ e: MTLComputeCommandEncoder, _ name: String, _ b: MTLBuffer, _ u: Uniforms?) {
        guard let k = kernels[name] else { return }
        e.setComputePipelineState(k); e.setBuffer(b, offset: 0, index: 0)
        if var u { e.setBytes(&u, length: MemoryLayout<Uniforms>.stride, index: 1) }
        let w = k.threadExecutionWidth * 8
        e.dispatchThreadgroups(MTLSize(width: (Stage.particleCount + w - 1) / w, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: w, height: 1, depth: 1))
    }

    private func encode(_ s: GPUScene, _ cb: MTLCommandBuffer, _ u: inout Uniforms) {
        if s == .particles, let particles, let c = cb.makeComputeCommandEncoder() { dispatch(c, "particle_step", particles, u); c.endEncoding() }
        let p = MTLRenderPassDescriptor(), a = p.colorAttachments[0]!
        a.clearColor = MTLClearColor(red: 0.004, green: 0.005, blue: 0.011, alpha: 1); a.loadAction = s == .particles ? .clear : .dontCare
        if s == .shards {
            a.texture = msaa; a.resolveTexture = hdr; a.storeAction = .multisampleResolve
            p.depthAttachment.texture = depth; p.depthAttachment.loadAction = .clear; p.depthAttachment.clearDepth = 1; p.depthAttachment.storeAction = .dontCare
        } else { a.texture = hdr; a.storeAction = .store }
        guard let e = cb.makeRenderCommandEncoder(descriptor: p) else { return }
        e.setVertexBytes(&u, length: MemoryLayout<Uniforms>.stride, index: 0); e.setFragmentBytes(&u, length: MemoryLayout<Uniforms>.stride, index: 0)
        switch s {
        case .shards:
            e.setDepthStencilState(depthState); e.setRenderPipelineState(pipes["shard"]!)
            e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 24, instanceCount: Stage.shardCount)
            e.setRenderPipelineState(pipes["sky"]!); e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        case .hall:
            e.setRenderPipelineState(pipes["hall"]!); e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        case .particles:
            e.setRenderPipelineState(pipes["particle"]!); e.setVertexBuffer(particles, offset: 0, index: 1)
            e.drawPrimitives(type: .point, vertexStart: 0, vertexCount: Stage.particleCount)
        }
        e.endEncoding()
        if let b = cb.makeBlitCommandEncoder() { b.generateMipmaps(for: hdr!); b.endEncoding() }
    }

    private func encodePresent(_ cb: MTLCommandBuffer, _ src: MTLTexture, _ dst: MTLTexture, hdr flag: Float) {
        let p = MTLRenderPassDescriptor(); p.colorAttachments[0].texture = dst; p.colorAttachments[0].loadAction = .dontCare; p.colorAttachments[0].storeAction = .store
        guard let present, let e = cb.makeRenderCommandEncoder(descriptor: p) else { return }
        // Bild formatfüllend, ohne Verzerrung (überstehende Ränder werden abgeschnitten)
        let W = Double(dst.width), H = Double(dst.height), k = max(W / Double(src.width), H / Double(src.height)), w = Double(src.width) * k, h = Double(src.height) * k
        e.setViewport(MTLViewport(originX: (W - w) / 2, originY: (H - h) / 2, width: w, height: h, znear: 0, zfar: 1))
        var f = flag; e.setRenderPipelineState(present); e.setFragmentTexture(src, index: 0); e.setFragmentBytes(&f, length: 4, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3); e.endEncoding()
    }

    private func save(_ src: MTLTexture, to url: URL) {
        guard let device, let queue, let cb = queue.makeCommandBuffer() else { return }
        let w = 1280, h = 720, d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
        d.usage = .renderTarget; d.storageMode = .private
        guard let t = device.makeTexture(descriptor: d), let buf = device.makeBuffer(length: w * h * 4, options: .storageModeShared) else { return }
        encodePresent(cb, src, t, hdr: 1)
        let b = cb.makeBlitCommandEncoder()!
        b.copy(from: t, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(), sourceSize: MTLSize(width: w, height: h, depth: 1), to: buf, destinationOffset: 0, destinationBytesPerRow: w * 4, destinationBytesPerImage: w * h * 4)
        b.endEncoding(); cb.commit(); cb.waitUntilCompleted()
        let info = CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.noneSkipFirst.rawValue
        if let c = CGContext(data: buf.contents(), width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: info), let img = c.makeImage() {
            try? NSBitmapImageRep(cgImage: img).representation(using: .png, properties: [:])?.write(to: url)
        }
    }

    // MARK: Bilder der CPU-Tests anzeigen

    /// Holt 30×/s ein fertiges Bild vom Rechenkern. `provider` gibt false zurück, wenn (noch) kein Bild da ist.
    func showFrames(_ provider: @escaping (UnsafeMutablePointer<UInt8>, Int, Int) -> Bool) {
        lock.lock(); frameProvider = provider; let start = !showingFrames; showingFrames = true; lock.unlock()
        guard start else { return }
        let t = Thread { [weak self] in self?.frameLoop() }; t.name = "benchly.frames"; t.qualityOfService = .userInitiated; t.start()
    }
    func stopFrames() { lock.withLock { frameProvider = nil } }

    private func frameLoop() {
        let w = 960, h = 540, px = UnsafeMutablePointer<UInt8>.allocate(capacity: w * h * 4); defer { px.deallocate() }
        guard let queue, let tex = texture(.rgba8Unorm, w: w, h: h, cpu: true) else { lock.withLock { showingFrames = false }; return }
        while true {
            let p: ((UnsafeMutablePointer<UInt8>, Int, Int) -> Bool)? = lock.withLock { if frameProvider == nil { showingFrames = false }; return frameProvider }
            guard let p else { return }
            autoreleasepool {
                if visible, p(px, w, h), let d = layer.nextDrawable(), let cb = queue.makeCommandBuffer() {
                    tex.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: px, bytesPerRow: w * 4)
                    encodePresent(cb, tex, d.texture, hdr: 0); cb.present(d); cb.commit()
                }
            }
            Thread.sleep(forTimeInterval: 1.0 / 30)
        }
    }
}
