/* PB-X: the upload form with a progress bar.  Without this file the form works too. */
(function () {
  var f = document.getElementById('upload'), bar = document.getElementById('sent');
  if (!f || !bar || !window.FormData) return;
  function say(t) {
    var old = document.querySelector('main .error'), p = document.createElement('p');
    if (old) old.remove();
    p.className = 'error'; p.textContent = t;
    f.parentNode.insertBefore(p, f); bar.hidden = true; f.querySelector('button').disabled = false;
  }
  f.addEventListener('submit', function (e) {
    e.preventDefault();
    if (f.elements.file.files[0].size > Number(f.dataset.most)) { say(f.dataset.big); return; }
    /* the text fields go before the file: the server reads them in that order */
    var d = new FormData(), file = f.elements.file.files[0], x = new XMLHttpRequest(), b = f.querySelector('button');
    ['csrf', 'description', 'tags'].forEach(function (n) { d.append(n, f.elements[n].value); });
    d.append('file', file, file.name);
    bar.hidden = false; b.disabled = true;
    x.upload.onprogress = function (p) { if (p.lengthComputable) bar.value = 100 * p.loaded / p.total; };
    x.upload.onload = function () { bar.removeAttribute('value'); };          /* being checked */
    x.onload = function () {
      if (x.responseURL && x.responseURL.indexOf('done=') > 0) { location.href = x.responseURL; return; }
      var n = new DOMParser().parseFromString(x.responseText, 'text/html').querySelector('main');
      var err = n && n.querySelector('.error');
      say(err ? err.textContent : (n ? n.textContent.trim() : x.status));
    };
    x.onerror = function () { say(f.dataset.broken); };
    x.open('POST', f.action); x.send(d);
  });
})();
