// Start: Navigation, Hinweise, Updater
(function (g) {
  'use strict';
  const { $, $$, bytes, esc } = g.UI, boot = g.Bridge.boot, win = (boot.machine || {}).platform === 'win'; document.body.classList.toggle('win', win);
  g.App = { show(v) { $$('.view').forEach(e => e.classList.toggle('on', e.id === 'v-' + v)); $$('#side [data-view]').forEach(b => b.classList.toggle('on', b.dataset.view === v)); $('main').scrollTop = 0; g.Bridge.emit('view', v); return g.Views[v](); } };
  $('#side').addEventListener('click', e => { const b = e.target.closest('[data-view]'); if (b) g.App.show(b.dataset.view); });

  if (g.Bridge.solo) { document.body.classList.add('solo'); document.title = 'Alle Ergebnisse'; g.App.show('results'); return; }

  const notes = []; if (!g.Bridge.native) { notes.push('Demo-Modus im Browser: Alle Werte sind simuliert.'); g.Demo.start(); }
  if (boot.translocated) notes.push('macOS hat Benchly in einem geschützten Zwischenspeicher gestartet. Verschiebe Benchly einmal im Finder in einen anderen Ordner und öffne es erneut, damit Ergebnisse am richtigen Ort landen.');
  if (boot.gpuError) notes.push(boot.gpuError + ' Grafiktests sind nicht möglich.');
  if (notes.length) { $('#notice').hidden = false; $('#notice').textContent = notes.join(' '); }
  if (boot.prototype) { const p = document.createElement('span'); p.className = 'proto'; p.textContent = 'Prototyp'; $('#ufbar').append(p); }

  g.Bridge.on('metrics', m => {
    if (!m.stick || !boot.homeDrive || !boot.homeDrive.external) return; const s = $('#stick'); s.hidden = false;
    s.innerHTML = `<b title="${esc(boot.homeDrive.name)}">${esc(boot.homeDrive.name)}</b><div><span>gelesen</span><span class="num">${bytes(m.stick.read)}</span></div><div><span>geschrieben</span><span class="num">${bytes(m.stick.written)}</span></div>`;
  });

  const lang = () => 'de', repo = 'cookiegeschmack/Benchly';
  g.WhatsNew.init({ changelog: g.APP_CHANGELOG, appName: 'Benchly', icon: 'img/icon-256.png', lang });
  g.UpdateFeature.init({ repo, appName: 'Benchly', ...(win ? { assetName: 'Benchly.exe', statusNone: 'Für Windows wurde noch keine Version veröffentlicht.' } : {}), dataNoun: { de: 'Deine Ergebnisse', en: 'Your results' }, pillContainer: '#ufbar', statusTarget: '#upd', storagePrefix: 'benchly_uf', lang, autoCheck: g.Bridge.native, isModalOpen: () => g.Live.running || g.WhatsNew.isOpen() || !$('#dialog').hidden });
  g.App.show('bench');
})(window);
