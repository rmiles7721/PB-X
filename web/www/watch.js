/* PB-X: the watch page.  Asks for the changing part again every few seconds, not while nobody looks at it.
   Without this file the page works too: it only stands still. */
(function () {
  var now = document.getElementById('now');
  if (!now || !window.fetch) return;
  var every = Math.max(5, Number(now.dataset.seconds) || 10) * 1000, last = Date.now(), busy = false;
  function look() {
    if (busy || document.hidden || Date.now() - last < every) return;
    busy = true;
    fetch('/watch/now', { cache: 'no-store' })
      .then(function (r) { if (!r.ok) throw r.status; return r.text(); })
      .then(function (t) { now.innerHTML = t; })                       /* the board's own page, names already escaped */
      .catch(function () { var c = document.getElementById('clock'); if (c) c.textContent = now.dataset.lost; })
      .then(function () { last = Date.now(); busy = false; });
  }
  setInterval(look, 1000);
  document.addEventListener('visibilitychange', look);
})();
