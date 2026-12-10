// Adds a "Copy" button to every code block. Progressive enhancement: without
// JavaScript the blocks are plain <pre> elements.
(function () {
  "use strict";
  var pres = document.querySelectorAll("pre");
  Array.prototype.forEach.call(pres, function (pre) {
    var wrap = document.createElement("div");
    wrap.className = "code-block";
    pre.parentNode.insertBefore(wrap, pre);
    wrap.appendChild(pre);

    var btn = document.createElement("button");
    btn.type = "button";
    btn.className = "copy-button";
    btn.setAttribute("aria-label", "Copy code");
    btn.textContent = "Copy";
    wrap.appendChild(btn);

    var timer;
    function done(label) {
      btn.textContent = label;
      clearTimeout(timer);
      timer = setTimeout(function () { btn.textContent = "Copy"; }, 1600);
    }
    function fallback(text) {
      var ta = document.createElement("textarea");
      ta.value = text;
      ta.setAttribute("readonly", "");
      ta.style.position = "fixed";
      ta.style.opacity = "0";
      document.body.appendChild(ta);
      ta.select();
      var ok = false;
      try { ok = document.execCommand("copy"); } catch (e) {}
      document.body.removeChild(ta);
      return ok;
    }
    btn.addEventListener("click", function () {
      var text = pre.innerText.replace(/\n$/, "");
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(
          function () { done("Copied"); },
          function () { done(fallback(text) ? "Copied" : "Failed"); }
        );
      } else {
        done(fallback(text) ? "Copied" : "Failed");
      }
    });
  });
})();
