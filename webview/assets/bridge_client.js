/**
 * Client-side JavaScript IPC API for Zera WebView (`window.zera`).
 */
(function () {
  if (window.zera) return;

  function unwrapEnvelope(result) {
    if (result !== null && typeof result === "object") {
      if (result.__zera_ok === false) {
        return Promise.reject(new Error(result.__zera_error || "Zera handler error"));
      }
      if ("__zera_data" in result) {
        return result.__zera_data;
      }
    }
    return result;
  }

  window.zera = {
    _listeners: {},

    /**
     * Invokes a registered Zera handler and returns a Promise for its return value.
     */
    invoke: function (channel, payload, timeoutMs) {
      var data = payload !== undefined ? payload : null;
      var noTimeout =
        timeoutMs === 0 ||
        timeoutMs === false ||
        (typeof timeoutMs === "number" && timeoutMs >= 86400000);
      var ms = typeof timeoutMs === "number" && timeoutMs > 0 ? timeoutMs : 10000;

      if (noTimeout) {
        return __zera_invoke(channel, data).then(unwrapEnvelope);
      }

      var timerId;
      var callPromise = __zera_invoke(channel, data).then(
        function (result) {
          clearTimeout(timerId);
          return unwrapEnvelope(result);
        },
        function (err) {
          clearTimeout(timerId);
          return Promise.reject(err);
        }
      );

      var timeoutPromise = new Promise(function (_, reject) {
        timerId = setTimeout(function () {
          reject(new Error('TimeoutError: zera.invoke("' + channel + '") timed out after ' + ms + "ms"));
        }, ms);
      });

      return Promise.race([callPromise, timeoutPromise]);
    },

    /**
     * Calls an exposed Zera function: `await zera.call("greet", "Riyadh")`.
     */
    call: function (channel) {
      var args = Array.prototype.slice.call(arguments, 1);
      var payload = args.length === 0 ? null : args.length === 1 ? args[0] : args;
      return this.invoke(channel, payload);
    },

    /**
     * Emits a fire-and-forget event message to Zera listeners (`bridge.on`).
     */
    emit: function (channel, payload) {
      return this.invoke(channel, payload);
    },

    /**
     * Subscribes to push events sent from Zera via `bridge.emit(...)`.
     */
    on: function (channel, callback) {
      if (!this._listeners[channel]) this._listeners[channel] = [];
      this._listeners[channel].push(callback);
    },

    /**
     * Removes a listener (or all listeners when `callback` is omitted).
     */
    off: function (channel, callback) {
      if (!this._listeners[channel]) return;
      if (!callback) {
        delete this._listeners[channel];
        return;
      }
      this._listeners[channel] = this._listeners[channel].filter(function (cb) {
        return cb !== callback;
      });
    },

    /**
     * Internal dispatcher invoked by Zera via `eval(...)`.
     */
    _dispatch: function (channel, data) {
      var list = this._listeners[channel];
      if (!list || list.length === 0) return;
      list.forEach(function (cb) {
        try {
          cb(data);
        } catch (err) {
          console.error('[zera] Listener error on "' + channel + '":', err);
        }
      });
    },

    /**
     * Starts native window dragging when called on mousedown inside a custom titlebar.
     */
    startDragging: function () {
      return this.invoke("__zera_start_drag");
    }
  };

  window.addEventListener("unhandledrejection", function (event) {
    var reason = event.reason;
    var msg = reason instanceof Error ? reason.stack || reason.message : String(reason);
    console.error("[zera] Unhandled Promise rejection: " + msg);
    event.preventDefault();
  });

  window.addEventListener("error", function (event) {
    var loc = (event.filename || "<unknown>") + ":" + event.lineno + ":" + event.colno;
    console.error("[zera] Uncaught JS error at " + loc + " — " + event.message);
  });
})();
