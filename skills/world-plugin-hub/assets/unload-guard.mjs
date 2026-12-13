// Optional page-level helper for WPH 0.3.1+. Use one instance per mount.
// The plugin echoes the request ID with its authoritative state or error.
// Serialize writes. Do not reset the counter on component re-renders.
export function createUnloadGuard(bridge = globalThis.wph) {
  let next = 0;
  let pending = null;
  let changed = false;

  function permit(flag) {
    return bridge?.setCanUnload?.(flag) === true;
  }

  // Call before every edit, composition, transient view or background change.
  function hold() {
    changed = true;
    return permit(false);
  }

  // Returns null if the caller must queue/coalesce and try again later.
  function begin() {
    if (pending !== null) return null;
    hold();
    changed = false;
    pending = ++next;
    return pending;
  }

  function current(id) {
    return pending !== null && pending === id && !changed;
  }

  // Pass true only after restoring or confirming ALL state for this request.
  // Stale replies cannot clear a different request or overwrite newer edits.
  function finish(id, restorable) {
    if (pending === null || pending !== id) return false;
    const safe = current(id) && restorable === true;
    pending = null;
    if (!safe) {
      hold();
      return false;
    }
    return permit(true);
  }

  hold();
  return Object.freeze({ hold, begin, current, finish });
}
