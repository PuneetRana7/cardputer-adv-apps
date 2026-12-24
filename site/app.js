let lang = localStorage.getItem('cplang'), items = [], tax = {categories: [], tags: {}}, cat = '', tag = '';
if (!['en', 'ru', 'es'].includes(lang)) lang = 'en';
const $ = s => document.querySelector(s);
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const T = {en:{play:'Play',playtip:'Try it in your browser, no device needed',flash:'Flash',unsup:'Open in Chrome on a computer to flash.',size:'KB',all:'All',share:'Share',copied:'Link copied',none:'Nothing here yet.',clear:'Clear tag'},ru:{play:'Играть',playtip:'Запустить в браузере, плата не нужна',flash:'Прошить',unsup:'Откройте в Chrome на компьютере.',size:'КБ',all:'Все',share:'Поделиться',copied:'Ссылка скопирована',none:'Здесь пока пусто.',clear:'Сбросить тег'},es:{play:'Jugar',playtip:'Pruébalo en el navegador, sin necesidad de la placa',flash:'Grabar',unsup:'Abre en Chrome en una computadora para grabar.',size:'KB',all:'Todas',share:'Compartir',copied:'Enlace copiado',none:'Aquí aún no hay nada.',clear:'Quitar etiqueta'}};
const TITLE = {en:'CARDPUTER FIRMWARE - flash apps over USB', ru:'CARDPUTER FIRMWARE - прошивка приложений по USB', es:'CARDPUTER FIRMWARE - graba aplicaciones por USB'};
const pick = (a, f, l) => l === 'ru' ? a[f] : (a[f + '_' + l] || a[f + '_en'] || a[f]);
async function load() {
  for (const f of ['catalog.json', 'catalog.sample.json']) {
    try { const r = await fetch(f, {cache: 'no-cache'}); if (r.ok) return await r.json(); } catch (e) {}
  }
  return [];
}
const label = (o, l) => o ? (o[l] || o.en) : '';
const tagName = t => label(tax.tags[t], lang) || t;
function readUrl() {
  const q = new URLSearchParams(location.search);
  cat = tax.categories.some(c => c.id === q.get('cat')) ? q.get('cat') : '';
  tag = q.get('tag') && items.some(a => (a.tags || []).includes(q.get('tag'))) ? q.get('tag') : '';
}
function writeUrl(push) {
  const q = new URLSearchParams(); if (cat) q.set('cat', cat); if (tag) q.set('tag', tag);
  const u = location.pathname + (q.toString() ? '?' + q : '') + location.hash;
  if (u !== location.pathname + location.search + location.hash) history[push ? 'pushState' : 'replaceState'](null, '', u);
}
// utm of the visit (M5Burner, Reddit...) go on to Play, plus utm_content=<app id>: the worker counts the game page with its source
const UTM = (() => {
  const q = new URLSearchParams(), k = 'cputm';
  for (const [n, v] of new URLSearchParams(location.search)) if (/^utm_(source|medium|campaign|term)$/.test(n)) q.set(n, v);
  try { if ([...q].length) sessionStorage.setItem(k, q); else return new URLSearchParams(sessionStorage.getItem(k) || ''); } catch (e) {}
  return q;
})();
function playUrl(a) {
  if (![...UTM].length) return a.play;
  const q = new URLSearchParams(UTM); q.set('utm_content', a.id);
  return a.play + (a.play.includes('?') ? '&' : '?') + q;
}
function appUrl(a) { return location.origin + location.pathname + '#' + a.id; }
let toastT;
function toast(msg) {
  let t = $('.toast'); if (!t) { t = document.createElement('div'); t.className = 'toast'; t.setAttribute('role', 'status'); document.body.append(t); }
  t.textContent = msg; t.hidden = false; clearTimeout(toastT); toastT = setTimeout(() => t.hidden = true, 2200);
}
async function share(a) {
  const url = appUrl(a), title = pick(a, 'name', lang);
  if (navigator.share && matchMedia('(pointer:coarse)').matches) {
    try { await navigator.share({title, text: pick(a, 'description', lang), url}); return; } catch (e) { if (e.name === 'AbortError') return; }
  }
  try { await navigator.clipboard.writeText(url); }
  catch (e) { const i = document.createElement('input'); i.value = url; document.body.append(i); i.select(); document.execCommand('copy'); i.remove(); }
  toast(T[lang].copied);
}
function render() {
  document.documentElement.lang = lang; document.title = TITLE[lang];
  document.querySelectorAll('[data-en]').forEach(e => e.textContent = e.dataset[lang] ?? e.dataset.en);
  document.querySelectorAll('.lang button').forEach(b => b.classList.toggle('on', b.dataset.l === lang));
  $('#mosaic').innerHTML = items.filter(a => a.screen && a.id !== 'launcher').map(a => `<img src="${esc(a.screen)}" alt="" loading="lazy">`).join('');
  const inTag = a => !tag || (a.tags || []).includes(tag);
  const count = id => items.filter(a => (!id || a.category === id) && inTag(a)).length;
  $('#cats').innerHTML = [{id: '', all: 1}, ...tax.categories.filter(c => items.some(a => a.category === c.id))]
    .map(c => `<button class="cat${c.id === cat ? ' on' : ''}" role="tab" aria-selected="${c.id === cat}" data-cat="${esc(c.id)}">${esc(c.all ? T[lang].all : label(c, lang))}<i>${count(c.id)}</i></button>`).join('');
  $('#tagbar').hidden = !tag;
  $('#tagbar').innerHTML = tag ? `<button class="tg" data-tag="${esc(tag)}" title="${esc(T[lang].clear)}">${esc(tagName(tag))}</button>` : '';
  const shown = items.filter(a => (!cat || a.category === cat) && inTag(a));
  $('#grid').innerHTML = shown.map(a => `<article class="card" id="${esc(a.id)}">
${a.id === 'deadhand' ? `${a.screen ? `<img src="${esc(a.screen)}" alt="${esc(pick(a, 'name', lang))}" loading="lazy">` : ''}
<h3>${esc(pick(a, 'name', lang))}</h3>` : `<a class="card-link" href="${esc(a.id)}/">${a.screen ? `<img src="${esc(a.screen)}" alt="${esc(pick(a, 'name', lang))}" loading="lazy">` : ''}</a>
<h3><a class="card-link" href="${esc(a.id)}/">${esc(pick(a, 'name', lang))}</a></h3>`}<p>${esc(pick(a, 'description', lang))}</p>
${(a.tags || []).length ? `<div class="tags">${a.tags.map(t => `<button class="tg${t === tag ? ' on' : ''}" data-tag="${esc(t)}">${esc(tagName(t))}</button>`).join('')}</div>` : ''}
<div class="meta"><span>${esc(a.version)}</span><span>${esc(a.date)}</span><span>${Math.round((a.size || 0) / 1024)} ${T[lang].size}</span></div>
<esp-web-install-button manifest="${esc(a.manifest)}"><button slot="activate" class="btn">${T[lang].flash}</button>
<div slot="unsupported" class="warn">${T[lang].unsup}</div><div slot="not-allowed" class="warn">${T[lang].unsup}</div></esp-web-install-button>
${a.play ? `<a class="btn btn-play" href="${esc(playUrl(a))}" title="${esc(T[lang].playtip)}">${T[lang].play}</a>` : ''}
<button class="btn-share" data-share="${esc(a.id)}">${T[lang].share}</button></article>`).join('') || `<p class="empty">${T[lang].none}</p>`;
}
function focusHash() {
  const id = decodeURIComponent(location.hash.slice(1)), a = items.find(x => x.id === id);
  if (!a) return;
  if ((cat && a.category !== cat) || (tag && !(a.tags || []).includes(tag))) { cat = ''; tag = ''; writeUrl(); render(); }
  const el = document.getElementById(id); if (!el) return;
  document.querySelectorAll('.card.hit').forEach(c => c.classList.remove('hit')); el.classList.add('hit');
  el.scrollIntoView({block: 'center'});
}
document.addEventListener('click', e => {
  const c = e.target.closest('[data-cat]'), t = e.target.closest('[data-tag]'), s = e.target.closest('[data-share]');
  if (c) { cat = c.dataset.cat; writeUrl(true); render(); }
  else if (t) { tag = tag === t.dataset.tag ? '' : t.dataset.tag; writeUrl(true); render(); }
  else if (s) share(items.find(a => a.id === s.dataset.share));
});
addEventListener('popstate', () => { readUrl(); render(); });
addEventListener('hashchange', focusHash);
document.querySelectorAll('.lang button').forEach(b => b.onclick = () => { lang = b.dataset.l; localStorage.setItem('cplang', lang); render(); });
if (!('serial' in navigator)) $('#noserial').style.display = 'block';
async function loadTax() { try { const r = await fetch('taxonomy.json', {cache: 'no-cache'}); if (r.ok) return await r.json(); } catch (e) {} return tax; }
Promise.all([load(), loadTax()]).then(([d, x]) => { items = d; tax = x; readUrl(); render(); focusHash(); });
