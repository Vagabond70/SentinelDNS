/**
 * Minimal cross-browser MV3 WebExtension API shim (Chromium chrome.* / Firefox browser.*).
 */
export function getBrowserApi() {
  return globalThis.browser ?? globalThis.chrome;
}

export async function storageGet(keys) {
  const api = getBrowserApi();
  if (!api?.storage?.local) return {};
  return await api.storage.local.get(keys);
}

export async function storageSet(values) {
  const api = getBrowserApi();
  if (!api?.storage?.local) return;
  await api.storage.local.set(values);
}

export async function updateDynamicRules({ removeRuleIds = [], addRules = [] }) {
  const api = getBrowserApi();
  if (!api?.declarativeNetRequest?.updateDynamicRules) return;
  await api.declarativeNetRequest.updateDynamicRules({ removeRuleIds, addRules });
}

export function getResourceUrl(path) {
  const api = getBrowserApi();
  return api?.runtime?.getURL ? api.runtime.getURL(path) : path;
}

export async function sendRuntimeMessage(msg) {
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
