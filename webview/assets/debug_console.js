/**
 * Forwards browser console output (`log`, `warn`, `error`, `info`) to Zera diagnostics.
 */
(function () {
  if (!window.zera || window.__zeraConsoleForwarded) return;
  window.__zeraConsoleForwarded = true;

  var original = {
    log: console.log,
    warn: console.warn,
    error: console.error,
    info: console.info
  };

  function formatArgs(args) {
    return Array.prototype.slice.call(args).map(function (item) {
      try {
        return typeof item === "string" ? item : JSON.stringify(item);
      } catch (_) {
        return String(item);
      }
    }).join(" ");
  }

  ["log", "warn", "error", "info"].forEach(function (level) {
    console[level] = function () {
      var text = formatArgs(arguments);
      try {
        window.zera.invoke("__console", [level, text]);
      } catch (_) {}
      original[level].apply(console, arguments);
    };
  });
})();
