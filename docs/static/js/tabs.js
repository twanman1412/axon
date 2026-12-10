// Turns each .tabs group into an accessible tab widget (role=tablist, arrow
// keys, Home/End). Without JavaScript every panel stays visible under its label.
(function () {
  "use strict";
  var groups = document.querySelectorAll(".tabs");
  Array.prototype.forEach.call(groups, function (group, g) {
    var panels = Array.prototype.slice.call(group.querySelectorAll(":scope > .tab-panel"));
    if (panels.length < 2) return;
    group.classList.add("tabs-js");

    var list = document.createElement("div");
    list.className = "tab-list";
    list.setAttribute("role", "tablist");
    var tabs = panels.map(function (panel, i) {
      var tab = document.createElement("button");
      tab.type = "button";
      tab.className = "tab";
      tab.id = "tab-" + g + "-" + i;
      tab.setAttribute("role", "tab");
      tab.setAttribute("aria-controls", "tabpanel-" + g + "-" + i);
      tab.textContent = panel.getAttribute("data-label");
      panel.id = "tabpanel-" + g + "-" + i;
      panel.setAttribute("role", "tabpanel");
      panel.setAttribute("aria-labelledby", tab.id);
      list.appendChild(tab);
      return tab;
    });
    group.insertBefore(list, group.firstChild);

    function select(i, focus) {
      tabs.forEach(function (tab, j) {
        var on = i === j;
        tab.setAttribute("aria-selected", on ? "true" : "false");
        tab.tabIndex = on ? 0 : -1;
        panels[j].hidden = !on;
      });
      if (focus) tabs[i].focus();
    }
    tabs.forEach(function (tab, i) {
      tab.addEventListener("click", function () { select(i, false); });
      tab.addEventListener("keydown", function (e) {
        var n = tabs.length, to = -1;
        if (e.key === "ArrowRight") to = (i + 1) % n;
        else if (e.key === "ArrowLeft") to = (i + n - 1) % n;
        else if (e.key === "Home") to = 0;
        else if (e.key === "End") to = n - 1;
        if (to >= 0) { e.preventDefault(); select(to, true); }
      });
    });
    select(0, false);
  });
})();
