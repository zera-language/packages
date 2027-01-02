(function () {
    // Isolate nested iframes by default: never expose the Zera bridge inside subframes.
    if (window.self !== window.top) return;
    if (window.zera) return;

    var listeners = Object.create(null);

    function on(event, handler) {
        if (typeof handler !== "function") {
            throw new TypeError("zera.on(event, handler) expects a function.");
        }
        var key = String(event);
        if (!listeners[key]) {
            listeners[key] = [];
        }
        listeners[key].push(handler);
        return function () { off(key, handler); };
    }

    function off(event, handler) {
        var key = String(event);
        var list = listeners[key];
        if (!list) return;
        if (!handler) {
            delete listeners[key];
            return;
        }
        listeners[key] = list.filter(function (fn) { return fn !== handler; });
    }

    function emit(event, data) {
        if (typeof window.__zeraEmit === "function") {
            return window.__zeraEmit(String(event), data === undefined ? null : data);
        }
        return Promise.resolve();
    }

    function call(name) {
        var fn = window[name];
        if (typeof fn !== "function") {
            return Promise.reject(new Error("Zera binding '" + name + "' is not registered."));
        }
        var args = Array.prototype.slice.call(arguments, 1);
        return fn.apply(window, args);
    }

    function startDrag() {
        if (typeof window.__zeraStartDrag === "function") {
            return window.__zeraStartDrag();
        }
        return Promise.resolve();
    }

    function __invoke(path, args) {
        var parts = String(path).split(".");
        var ctx = window;
        var target = window;
        for (var i = 0; i < parts.length; i++) {
            var seg = parts[i];
            if (seg === "__proto__" || seg === "constructor" || seg === "prototype") {
                throw new Error("Blocked unsafe property segment: " + seg);
            }
            ctx = target;
            target = target ? target[seg] : undefined;
        }
        if (typeof target !== "function") {
            throw new Error("JS function '" + path + "' is not defined.");
        }
        return target.apply(ctx, Array.isArray(args) ? args : []);
    }

    function __dispatch(event, data) {
        var list = listeners[String(event)];
        if (!list || list.length === 0) return;
        var snapshot = list.slice();
        for (var i = 0; i < snapshot.length; i++) {
            snapshot[i](data);
        }
    }

    window.addEventListener("mousedown", function (ev) {
        if (ev.button !== 0) return;
        var el = ev.target;
        while (el && el !== document.documentElement) {
            if (el.hasAttribute && el.hasAttribute("data-zera-no-drag")) return;
            if (el.closest && el.closest("button, a, input, select, textarea, [role='button'], [contenteditable='true']")) return;
            if (el.hasAttribute && el.hasAttribute("data-zera-drag")) {
                ev.preventDefault();
                startDrag();
                return;
            }
            el = el.parentElement;
        }
    });

    window.addEventListener("drop", function (ev) {
        if (ev.dataTransfer && ev.dataTransfer.files && ev.dataTransfer.files.length > 0 &&
            window.chrome && window.chrome.webview &&
            typeof window.chrome.webview.postMessageWithAdditionalObjects === "function") {
            window.chrome.webview.postMessageWithAdditionalObjects("__zeraDrop", ev.dataTransfer.files);
        }
    });

    window.zera = Object.freeze({
        on: on,
        off: off,
        emit: emit,
        call: call,
        startDrag: startDrag,
        __dispatch: __dispatch,
        __invoke: __invoke
    });
})();
