// Theme toggle: cycles system -> light -> dark, stored in localStorage["axon-theme"].
// The boot script inline in <head> applies a stored choice before first paint.
(function () {
  var KEY = "axon-theme";
  var NEXT = { system: "light", light: "dark", dark: "system" };
  var root = document.documentElement;
  var btn = document.getElementById("theme-toggle");
  if (!btn) return;

  function stored() {
    try { var t = localStorage.getItem(KEY); return t === "light" || t === "dark" ? t : "system"; }
    catch (e) { return "system"; }
  }

  function apply(mode) {
    if (mode === "system") root.removeAttribute("data-theme");
    else root.setAttribute("data-theme", mode);
    btn.setAttribute("data-mode", mode);
    btn.setAttribute("aria-label", "Theme: " + mode + " (click for " + NEXT[mode] + ")");
    btn.title = "Theme: " + mode;
  }

  apply(stored());
  btn.addEventListener("click", function () {
    var mode = NEXT[btn.getAttribute("data-mode")] || "system";
    try {
      if (mode === "system") localStorage.removeItem(KEY);
      else localStorage.setItem(KEY, mode);
    } catch (e) { /* storage unavailable: still switch for this page */ }
    apply(mode);
  });
})();
