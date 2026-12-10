// Lazy search. Nothing is fetched until the search box first receives focus;
// then elasticlunr and Zola's search index load on demand.
(function () {
  "use strict";
  var input = document.getElementById("search-input");
  var box = document.getElementById("search-results");
  if (!input || !box) return;

  var base = document.currentScript ? document.currentScript.src : "/js/search.js";
  var MAX = 8;
  var index = null, loading = false, active = -1, hits = [];

  function load(src, cb) {
    var s = document.createElement("script");
    s.src = src;
    s.onload = cb;
    s.onerror = function () { loading = false; show([], "Search is unavailable."); };
    document.head.appendChild(s);
  }

  function ensureIndex() {
    if (index || loading) return;
    loading = true;
    load(new URL("elasticlunr.min.js", base).href, function () {
      load(new URL("../search_index.en.js", base).href, function () {
        index = window.elasticlunr.Index.load(window.searchIndex);
        loading = false;
        if (input.value.trim()) run();
      });
    });
  }

  function snippet(body, terms) {
    var lower = body.toLowerCase(), at = -1;
    for (var i = 0; i < terms.length && at < 0; i++) at = lower.indexOf(terms[i]);
    var start = Math.max(0, at - 40);
    var s = body.slice(start, start + 110).replace(/\s+/g, " ").trim();
    return (start > 0 ? "…" : "") + s + (start + 110 < body.length ? "…" : "");
  }

  function show(items, message) {
    box.textContent = "";
    hits = items;
    active = -1;
    input.removeAttribute("aria-activedescendant");
    if (!items.length && !message) { close(); return; }
    var list = document.createElement("ul");
    list.setAttribute("role", "listbox");
    list.setAttribute("aria-label", "Search results");
    if (!items.length) {
      var li = document.createElement("li");
      li.className = "search-empty";
      li.textContent = message;
      list.appendChild(li);
    }
    items.forEach(function (it, i) {
      var li = document.createElement("li");
      li.setAttribute("role", "option");
      li.id = "search-hit-" + i;
      var a = document.createElement("a");
      a.href = it.url;
      var t = document.createElement("span");
      t.className = "search-title";
      t.textContent = it.title;
      var d = document.createElement("span");
      d.className = "search-snippet";
      d.textContent = it.text;
      a.appendChild(t);
      a.appendChild(d);
      li.appendChild(a);
      list.appendChild(li);
    });
    box.appendChild(list);
    box.hidden = false;
    input.setAttribute("aria-expanded", "true");
  }

  function close() {
    box.hidden = true;
    input.setAttribute("aria-expanded", "false");
    input.removeAttribute("aria-activedescendant");
    active = -1;
  }

  function run() {
    var q = input.value.trim();
    if (!q) { close(); return; }
    if (!index) { show([], loading ? "Loading search…" : ""); return; }
    var terms = q.toLowerCase().split(/\s+/);
    var res = index.search(q, { bool: "AND", expand: true }).slice(0, MAX).map(function (r) {
      var doc = index.documentStore.getDoc(r.ref);
      return {
        url: new URL(r.ref, location.href).pathname,
        title: doc.title || r.ref,
        text: snippet(doc.body || "", terms)
      };
    });
    show(res, res.length ? "" : "No results for “" + q + "”.");
  }

  function mark(i) {
    var opts = box.querySelectorAll("[role=option]");
    Array.prototype.forEach.call(opts, function (o, j) {
      o.classList.toggle("is-active", j === i);
      o.setAttribute("aria-selected", j === i ? "true" : "false");
    });
    active = i;
    if (i >= 0) input.setAttribute("aria-activedescendant", "search-hit-" + i);
    else input.removeAttribute("aria-activedescendant");
  }

  input.setAttribute("role", "combobox");
  input.setAttribute("aria-expanded", "false");
  input.setAttribute("aria-controls", "search-results");
  input.setAttribute("aria-autocomplete", "list");

  input.addEventListener("focus", function () { ensureIndex(); if (input.value.trim()) run(); });
  input.addEventListener("input", function () { ensureIndex(); run(); });
  input.addEventListener("keydown", function (e) {
    if (e.key === "Escape") { close(); input.value = ""; return; }
    if (box.hidden || !hits.length) return;
    if (e.key === "ArrowDown") { e.preventDefault(); mark((active + 1) % hits.length); }
    else if (e.key === "ArrowUp") { e.preventDefault(); mark((active + hits.length - 1) % hits.length); }
    else if (e.key === "Enter" && active >= 0) { e.preventDefault(); location.href = hits[active].url; }
  });
  document.addEventListener("click", function (e) {
    if (!box.contains(e.target) && e.target !== input) close();
  });
})();
