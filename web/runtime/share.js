// "Share" button for the Play page header: native share sheet on phones, otherwise copies the link to this app and shows a toast.
(function () {
  var T = {en: ['Share', 'Link copied'], ru: ['Поделиться', 'Ссылка скопирована'], es: ['Compartir', 'Enlace copiado']};
  var l = 'en'; try { l = localStorage.getItem('cplang') || 'en'; } catch (e) {} if (!T[l]) l = 'en';
  var st = document.createElement('style');
  st.textContent = '.share{margin-left:auto;background:transparent;color:var(--acc,#ff8c00);border:1px solid var(--acc,#ff8c00);border-radius:10px;padding:0 10px;font:inherit;font-size:12px;cursor:pointer}.share:hover{background:var(--acc,#ff8c00);color:#111}.cp-toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%);background:#ff8c00;color:#111;font-size:13px;font-weight:600;padding:10px 16px;border-radius:8px;z-index:9}';
  document.head.appendChild(st);
  var h = document.querySelector('header'); if (!h) return;
  var b = document.createElement('button'); b.type = 'button'; b.className = 'share'; b.textContent = T[l][0];
  var toastT;
  b.onclick = function () {
    var url = location.origin + location.pathname, title = (document.querySelector('h1') || {}).textContent || document.title;
    if (navigator.share && matchMedia('(pointer:coarse)').matches) {
      navigator.share({title: title, url: url}).catch(function (e) { if (e && e.name !== 'AbortError') copy(url); });
    } else copy(url);
  };
  function copy(url) {
    var done = function () {
      var t = document.querySelector('.cp-toast') || document.body.appendChild(Object.assign(document.createElement('div'), {className: 'cp-toast'}));
      t.textContent = T[l][1]; t.hidden = false; clearTimeout(toastT); toastT = setTimeout(function () { t.hidden = true; }, 2200);
    };
    if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(url).then(done, function () { fb(url); done(); });
    else { fb(url); done(); }
  }
  function fb(url) { var i = document.createElement('input'); i.value = url; document.body.appendChild(i); i.select(); try { document.execCommand('copy'); } catch (e) {} i.remove(); }
  h.appendChild(b);
})();
