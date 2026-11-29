/* sphinxcontrib-mermaid detects dark mode from a `dark`/`light` class or a
 * data-theme of "dark"/"light". The NUVUS theme sets data-theme="dark" and
 * removes it for light mode, so the extension falls back to the OS colour
 * scheme. Mirror the theme's choice onto a `light` class on <html>. */
(function () {
  var root = document.documentElement;
  function sync() {
    root.classList.toggle("light", root.dataset.theme !== "dark");
  }
  sync();
  new MutationObserver(sync).observe(root, { attributes: true, attributeFilter: ["data-theme"] });
})();
