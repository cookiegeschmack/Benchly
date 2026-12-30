# Baut Benchly für Windows, prüft alle Bausteine und startet den Prototyp. Nichts wird veröffentlicht.
#   powershell -ExecutionPolicy Bypass -File scripts\build_windows.ps1
#   -NoOpen  nicht starten     -NoTest  Prüfungen überspringen     -Clean  alles neu bauen
# Ergebnis:  Benchly Prototyp.exe  im Projektordner zum Ausprobieren,  dist\Benchly.exe  zum Weitergeben
# Nötig:  Visual Studio Build Tools mit „Desktopentwicklung mit C++“ und „C++ Clang-Compiler für Windows“, für die Prüfungen Node.js
param([switch]$NoOpen, [switch]$NoTest, [switch]$Clean)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent; $build = Join-Path $root '.build\windows'
function Stop-Build($text) { Write-Host "❌ $text" -ForegroundColor Red; exit 1 }
try { [Console]::OutputEncoding = New-Object Text.UTF8Encoding $false } catch { }      # ohne Konsole nicht möglich und nicht nötig

# ───────── Compiler finden und seine Umgebung übernehmen ─────────
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$need = 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', 'Microsoft.VisualStudio.Component.VC.Llvm.Clang'
$vs = if (Test-Path $vswhere) { & $vswhere -latest -products * -requires $need -property installationPath | Select-Object -First 1 }
if (-not $vs) { Stop-Build "Visual Studio Build Tools mit C++ und Clang fehlen. Einmalig installieren:`n   winget install Microsoft.VisualStudio.BuildTools --override `"--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --add $($need[1])`"" }
$env:Path = (Split-Path $vswhere) + ';' + $env:Path      # vcvars64.bat sucht vswhere im Pfad
# vcvars64.bat setzt Variablen nur in cmd. Der Umweg über eine Datei verträgt auch Leerzeichen in Pfaden.
$bat = Join-Path ([IO.Path]::GetTempPath()) "benchly-umgebung-$PID.cmd"
[IO.File]::WriteAllText($bat, "@call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul`r`n@set`r`n", (New-Object Text.UTF8Encoding $false))
try { & $env:ComSpec /d /c "`"$bat`"" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { Set-Item -LiteralPath "env:$($Matches[1])" -Value $Matches[2] } } } finally { Remove-Item -LiteralPath $bat -Force }
$clang = Join-Path $vs 'VC\Tools\Llvm\x64\bin\clang-cl.exe'; if (-not (Test-Path $clang)) { Stop-Build "clang-cl.exe fehlt: $clang" }
foreach ($t in 'cmake', 'ninja', 'dxc') { if (-not (Get-Command $t -ErrorAction SilentlyContinue)) { Stop-Build ($t + ' fehlt. Im Visual Studio Installer „C++-CMake-Tools für Windows“ und ein Windows SDK auswählen.') } }

# ───────── Bauen ─────────
if ($Clean -and (Test-Path $build)) { Remove-Item -LiteralPath $build -Recurse -Force }
$commit = if (Get-Command git -ErrorAction SilentlyContinue) { & git -C $root rev-parse --short HEAD }
$stamp = (Get-Date -Format 'yyyy-MM-dd HH:mm') + $(if ($commit) { " · $commit" })
& cmake -S (Join-Path $root 'windows') -B $build -G Ninja '-DCMAKE_BUILD_TYPE=Release' "-DCMAKE_CXX_COMPILER=$($clang -replace '\\', '/')" "-DBENCHLY_BUILD=$stamp" --log-level=NOTICE
if ($LASTEXITCODE) { Stop-Build 'Die Vorbereitung des Builds ist fehlgeschlagen.' }
& cmake --build $build; if ($LASTEXITCODE) { Stop-Build 'Der Build ist fehlgeschlagen.' }

# ───────── Prüfen: wie scripts/test.sh, der Rechenkern läuft einzeln, damit sich die Tests nicht stören ─────────
if (-not $NoTest) {
  if (-not (Get-Command node -ErrorAction SilentlyContinue)) { Stop-Build 'Für die Prüfungen fehlt Node.js. Ohne Prüfungen: -NoTest' }
  Push-Location $root
  try {
    & node scripts/test_web.mjs; if ($LASTEXITCODE) { Stop-Build 'Die Oberflächenlogik hat einen Fehler.' }
    foreach ($f in Get-ChildItem app\js\*.js, app\uf\*.js) { & node --check $f.FullName; if ($LASTEXITCODE) { Stop-Build "Syntaxfehler in $($f.Name)" } }; Write-Host '✓ JavaScript-Syntax'
  } finally { Pop-Location }
  $cli = Join-Path $build 'core\benchly-cli.exe'; $tmp = Join-Path ([IO.Path]::GetTempPath()) "benchly-pruefung-$PID"; New-Item -ItemType Directory -Force $tmp | Out-Null; $file = Join-Path $tmp 'disk.tmp'
  try {
    foreach ($a in @('cpu', '--seconds', '0.4'), @('cpu', '--seconds', '0.3', '--threads', '1'), @('ram', '--seconds', '0.4'), @('disk', '--seconds', '0.5', '--mb', '64', '--file', $file), @('disk', '--seconds', '0.5', '--mb', '64', '--external', '--file', $file)) { & $cli @a; if ($LASTEXITCODE) { Stop-Build "Rechenkern: $($a -join ' ')" } }
    if ((Test-Path $file) -or (Test-Path "$file.kopie")) { Stop-Build 'Testdatei wurde nicht gelöscht.' }
    & $cli disk_seq_read --file (Join-Path $tmp 'fehlt.tmp') | Out-Null; if (-not $LASTEXITCODE) { Stop-Build 'Fehlende Testdatei wurde nicht gemeldet.' }
    Write-Host '✓ Rechenkern'
    foreach ($i in 'machine', 'sensors', 'facts', 'metrics') {      # müssen auch ohne lesbare Sensoren durchlaufen
      $out = Join-Path $tmp "$i.json"; $p = Start-Process (Join-Path $build 'out\Benchly.exe') "--info $i" -Wait -PassThru -RedirectStandardOutput $out; if ($p.ExitCode) { Stop-Build "Abfrage ${i}: Fehlercode $($p.ExitCode)" }
      try { $r = Get-Content $out -Raw -Encoding UTF8 | ConvertFrom-Json } catch { Stop-Build "Abfrage ${i}: keine gültige Antwort" }; if ($i -eq 'machine') { Write-Host "  Grafik: $($r.gpu), $($r.gpuMemory) Byte, Treiber $($r.gpuDriver)" }; if ($i -eq 'sensors') { Write-Host "  Sensoren: $($r | ConvertTo-Json -Compress -Depth 5)" }; if ($i -eq 'facts') { Write-Host "  Laufwerk: $($r.disk | ConvertTo-Json -Compress)  Speicher: $($r.memory | ConvertTo-Json -Compress -Depth 5)  Hardwarefehler: $($r.hardwareErrors)" }
    }
    Write-Host '✓ Systemwerte und Sensoren'
    foreach ($s in 'gpu_shards', 'gpu_hall', 'gpu_particles') {
      # Eine Fenster-Anwendung wartet nur mit Start-Process und liefert so auch ihren Rückgabewert
      $out = Join-Path $tmp "$s.json"; $p = Start-Process (Join-Path $build 'out\Benchly.exe') "--scene $s --seconds 1" -Wait -PassThru -RedirectStandardOutput $out; $r = Get-Content $out -Raw -Encoding UTF8 | ConvertFrom-Json
      if ($p.ExitCode) { Stop-Build "Grafiktest ${s}: $($r.error)" }; Write-Host ('  {0,-22}{1,8:N1} FPS' -f $s, $r.fps)
    }
    Write-Host '✓ Grafiktests'
  } finally { Remove-Item -LiteralPath $tmp -Recurse -Force }
}

# ───────── Ablegen ─────────
$proto = Join-Path $root 'Benchly Prototyp.exe'; $dist = Join-Path $root 'dist'; New-Item -ItemType Directory -Force $dist, (Join-Path $root 'Benchly-Daten') | Out-Null      # Prototyp speichert seine Daten im Projektordner
try { Copy-Item (Join-Path $build 'out\Benchly Prototyp.exe') $proto -Force; Copy-Item (Join-Path $build 'out\Benchly.exe') $dist -Force } catch { Stop-Build "Die fertige Datei lässt sich nicht ablegen. Läuft Benchly noch? $($_.Exception.Message)" }
$v = (Get-Item $proto).VersionInfo.ProductVersion
Write-Host "🧪 Prototyp v$v liegt bereit: $proto"; Write-Host "   Zum Weitergeben:            $(Join-Path $dist 'Benchly.exe')"
if (-not $NoOpen) { Start-Process $proto }
exit 0      # sonst bliebe der Fehlercode der absichtlich fehlenden Testdatei stehen und GitHub meldete einen Fehler
