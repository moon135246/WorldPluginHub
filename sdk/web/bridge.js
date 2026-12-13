// Minimal string transport. Data is never evaluated as script or HTML.
(() => {
  const view = window.chrome?.webview;
  const valid = name => typeof name === "string" && /^[a-zA-Z0-9_.-]{1,48}$/.test(name);
  window.wph = Object.freeze({
    send(name, value = "") {
      if (!view || !valid(name) || typeof value !== "string" || value.includes("\0") ||
          new TextEncoder().encode(value).length > 16384) return false;
      try {
        view.postMessage("wph1:" + name + ":" + encodeURIComponent(value));
        return true;
      } catch { return false; }
    },
    // Optional. Revoke before editing and until all pending changes are saved.
    setCanUnload(canUnload) {
      if (!view || typeof canUnload !== "boolean") return false;
      try {
        view.postMessage(canUnload ? "wph-life:reload" : "wph-life:keep");
        return true;
      } catch { return false; }
    },
    onMessage(fn) {
      if (!view) return () => {};
      function handle({data}) {
        if (typeof data !== "string" || !data.startsWith("wph1:")) return;
        const split = data.indexOf(":", 5);
        if (split < 0 || !valid(data.slice(5, split))) return;
        let value;
        try { value = decodeURIComponent(data.slice(split + 1)); } catch { return; }
        fn(data.slice(5, split), value);
      }
      view.addEventListener("message", handle);
      return () => view.removeEventListener("message", handle);
    }
  });
})();
