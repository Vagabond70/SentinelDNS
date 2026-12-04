(() => {
  const api = globalThis.browser ?? globalThis.chrome;
  const DEFAULT_FLAGS = {
    enabled: true,
    hideShorts: true,
    hideReels: true,
    hideExplore: true,
    hideHomeFeed: true,
    filterDisplay: "placeholder"
  };

  let activePolicy = { ...DEFAULT_FLAGS };
  let activeAdapter = null;
  let lastUrl = location.href;
  let scanScheduled = false;
  let seq = 0;

  const pendingElements = new Map();
  const revealedKeys = new Set();

  async function sendMessage(msg) {
    try {
      if (globalThis.browser?.runtime?.sendMessage) {
        return (await globalThis.browser.runtime.sendMessage(msg)) || null;
      }
      if (globalThis.chrome?.runtime?.sendMessage) {
        return await new Promise((resolve) => {
          globalThis.chrome.runtime.sendMessage(msg, (response) => {
            if (globalThis.chrome.runtime?.lastError) {
              resolve(null);
              return;
            }
            resolve(response || null);
          });
        });
      }
    } catch (_err) {
      return null;
    }
    return null;
  }

  function applyRootFlags(policy) {
    const root = document.documentElement;
    if (!root) return;
    root.dataset.sdnsEnabled = String(Boolean(policy.enabled));
    root.dataset.sdnsHideShorts = String(Boolean(policy.hideShorts));
    root.dataset.sdnsHideReels = String(Boolean(policy.hideReels));
    root.dataset.sdnsHideExplore = String(Boolean(policy.hideExplore));
    root.dataset.sdnsHideHomeFeed = String(Boolean(policy.hideHomeFeed));
    if (activeAdapter?.getPageTag) {
      root.dataset.sdnsPage = activeAdapter.getPageTag(location);
    }
  }

  function checkBlockedRoute() {
    if (!activePolicy.enabled || !activeAdapter?.getBlockedRouteReason) return false;
    const reason = activeAdapter.getBlockedRouteReason(location, activePolicy);
    if (!reason) return false;
    const target = api.runtime.getURL(`src/ui/blocked.html#${reason}`);
    if (location.href !== target) {
      location.replace(target);
    }
    return true;
  }

  function clearFilteredState(el) {
    delete el.dataset.sdnsState;
    const bar = el.querySelector(":scope > .sdns-placeholder-bar");
    if (bar) bar.remove();
  }

  function applyDecision(el, key, decision) {
    if (!el || !el.isConnected) return;
    if (revealedKeys.has(key) || decision.action !== "block") {
      clearFilteredState(el);
      return;
    }

    if (activePolicy.filterDisplay === "hide") {
      const existingBar = el.querySelector(":scope > .sdns-placeholder-bar");
      if (existingBar) existingBar.remove();
      el.dataset.sdnsState = "hide";
      return;
    }

    el.dataset.sdnsState = "placeholder";
    let bar = el.querySelector(":scope > .sdns-placeholder-bar");
    if (!bar) {
      bar = document.createElement("div");
      bar.className = "sdns-placeholder-bar";

      const titleEl = document.createElement("div");
      titleEl.className = "sdns-placeholder-title";
      titleEl.textContent = "Filtered by SentinelDNS";

      const reasonEl = document.createElement("div");
      reasonEl.className = "sdns-placeholder-reason";

      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "sdns-placeholder-btn";
      btn.textContent = "Show once";
      btn.addEventListener("click", (ev) => {
        ev.preventDefault();
        ev.stopPropagation();
        revealedKeys.add(key);
        clearFilteredState(el);
      });

      bar.append(titleEl, reasonEl, btn);
      el.appendChild(bar);
    }
    const reasonNode = bar.querySelector(".sdns-placeholder-reason");
    if (reasonNode) {
      reasonNode.textContent = decision.reason || "Off-topic / filtered content";
    }
  }

  async function runScan() {
    scanScheduled = false;
    if (!activeAdapter) return;

    applyRootFlags(activePolicy);
    if (checkBlockedRoute()) return;

    if (activeAdapter.syncDecorations) {
      activeAdapter.syncDecorations(activePolicy);
    }

    if (!activePolicy.enabled) {
      for (const el of document.querySelectorAll("[data-sdns-state]")) {
        clearFilteredState(el);
      }
      return;
    }

    const candidates = activeAdapter.collectCards(document);
    const batch = [];

    for (const card of candidates) {
      const { element, signature, sample } = card;
      if (!element || !signature) continue;
      if (element.dataset.sdnsKey === signature) continue;

      element.dataset.sdnsKey = signature;
      clearFilteredState(element);

      if (revealedKeys.has(signature)) continue;

      const id = `c${++seq}`;
      pendingElements.set(id, { element, signature });
      batch.push({ id, ...sample });
    }

    if (batch.length === 0) return;

    const resp = await sendMessage({
      type: "SDNS_CLASSIFY_BATCH",
      items: batch
    });
    if (!resp?.ok || !Array.isArray(resp.decisions)) {
      // Allow retry on transient service worker wakeup failure
      for (const item of batch) {
        const ref = pendingElements.get(item.id);
        if (ref?.element) delete ref.element.dataset.sdnsKey;
        pendingElements.delete(item.id);
      }
      return;
    }

    for (const decision of resp.decisions) {
      const ref = pendingElements.get(decision.id);
      pendingElements.delete(decision.id);
      if (ref && ref.element.dataset.sdnsKey === ref.signature) {
        applyDecision(ref.element, ref.signature, decision);
      }
    }
  }

  function scheduleScan() {
    if (scanScheduled) return;
    scanScheduled = true;
    const raf = globalThis.requestAnimationFrame || ((fn) => setTimeout(fn, 16));
    raf(() => {
      runScan().catch((err) => console.debug("[SentinelDNS] scan error", err));
    });
  }

  function onPossibleRouteChange() {
    if (location.href !== lastUrl) {
      lastUrl = location.href;
      applyRootFlags(activePolicy);
      if (!checkBlockedRoute()) {
        scheduleScan();
      }
    }
  }

  function resetAllCards() {
    for (const el of document.querySelectorAll("[data-sdns-key]")) {
      delete el.dataset.sdnsKey;
      clearFilteredState(el);
    }
    scheduleScan();
  }

  async function init(adapter) {
    activeAdapter = adapter;
    applyRootFlags(activePolicy);
    checkBlockedRoute();

    const stored = await api.storage?.local?.get?.(["sdns_policy"]);
    if (stored?.sdns_policy) {
      activePolicy = { ...DEFAULT_FLAGS, ...stored.sdns_policy };
      applyRootFlags(activePolicy);
      checkBlockedRoute();
    }

    if (api.storage?.onChanged) {
      api.storage.onChanged.addListener((changes, area) => {
        if (area === "local" && changes.sdns_policy?.newValue) {
          activePolicy = { ...DEFAULT_FLAGS, ...changes.sdns_policy.newValue };
          applyRootFlags(activePolicy);
          checkBlockedRoute();
          resetAllCards();
        }
      });
    }

    const startObserving = () => {
      const target = document.documentElement || document;
      const observer = new MutationObserver(() => {
        onPossibleRouteChange();
        scheduleScan();
      });
      observer.observe(target, {
        childList: true,
        subtree: true,
        characterData: true,
        attributes: true,
        attributeFilter: ["href", "title", "page-subtype"]
      });
      scheduleScan();
    };

    window.addEventListener("popstate", onPossibleRouteChange);
    window.addEventListener("hashchange", onPossibleRouteChange);
    window.addEventListener("yt-navigate-finish", onPossibleRouteChange);
    window.addEventListener("yt-page-data-updated", onPossibleRouteChange);
    window.addEventListener("scroll", scheduleScan, { passive: true });
    setInterval(onPossibleRouteChange, 350);

    if (document.documentElement) {
      startObserving();
    } else {
      window.addEventListener("DOMContentLoaded", startObserving, { once: true });
    }
  }

  globalThis.__SDNS_CONTENT = { init };
})();
