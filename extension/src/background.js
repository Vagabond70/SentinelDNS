import {
  getBrowserApi,
  getResourceUrl,
  storageGet,
  storageSet,
  updateDynamicRules
} from "./shared/browser_api.js";
import { DEFAULT_POLICY, sanitizePolicy } from "./shared/policy_schema.js";
import { MSG } from "./shared/protocol.js";
import { System1Model } from "./classifier/system1_model.js";
import { OnnxWasmBackend } from "./classifier/onnx_backend.js";
import {
  classifyBatchWithJev,
  getJevConfig,
  shouldEscalateToJev,
  testJevConnection
} from "./classifier/jev_client.js";
import { evaluateSample } from "./classifier/pipeline.js";

const STORAGE_KEYS = {
  POLICY: "sdns_policy",
  STATS: "sdns_stats"
};

const ALL_RULE_IDS = [1, 2, 3, 4];
const MAX_CACHE_SIZE = 500;
const MAX_RECENT_EVENTS = 40;

function emptyStats() {
  return {
    allowed: 0,
    blocked: 0,
    jevCalls: 0,
    jevErrors: 0,
    byTier: {},
    avgLatencyMs: 0,
    latencySamples: 0,
    recentEvents: []
  };
}

let readyPromise = null;
let currentPolicy = sanitizePolicy(DEFAULT_POLICY);
let currentStats = emptyStats();
let system1Model = null;
let lastJevError = null;
const onnxBackend = new OnnxWasmBackend();
const decisionCache = new Map();
let statsFlushTimer = null;

async function loadModel() {
  const modelUrl = getResourceUrl("assets/models/system1-topic-v1.json");
  const resp = await fetch(modelUrl);
  if (!resp.ok) {
    throw new Error(`Failed to load System 1 model (${resp.status})`);
  }
  const artifact = await resp.json();
  system1Model = new System1Model(artifact);
}

async function syncDynamicRules(policy) {
  const addRules = [];
  if (policy.enabled) {
    if (policy.hideShorts) {
      addRules.push({
        id: 1,
        priority: 1,
        action: {
          type: "redirect",
          redirect: { extensionPath: "/src/ui/blocked.html#shorts" }
        },
        condition: {
          urlFilter: "||youtube.com/shorts",
          resourceTypes: ["main_frame"]
        }
      });
    }
    if (policy.hideReels) {
      addRules.push(
        {
          id: 2,
          priority: 1,
          action: {
            type: "redirect",
            redirect: { extensionPath: "/src/ui/blocked.html#reels" }
          },
          condition: {
            urlFilter: "||instagram.com/reels",
            resourceTypes: ["main_frame"]
          }
        },
        {
          id: 3,
          priority: 1,
          action: {
            type: "redirect",
            redirect: { extensionPath: "/src/ui/blocked.html#reels" }
          },
          condition: {
            urlFilter: "||instagram.com/reel/",
            resourceTypes: ["main_frame"]
          }
        }
      );
    }
    if (policy.hideExplore) {
      addRules.push({
        id: 4,
        priority: 1,
        action: {
          type: "redirect",
          redirect: { extensionPath: "/src/ui/blocked.html#explore" }
        },
        condition: {
          urlFilter: "||instagram.com/explore",
          resourceTypes: ["main_frame"]
        }
      });
    }
  }
  await updateDynamicRules({ removeRuleIds: ALL_RULE_IDS, addRules });
}

function scheduleStatsFlush() {
  if (statsFlushTimer !== null) return;
  statsFlushTimer = setTimeout(async () => {
    statsFlushTimer = null;
    await storageSet({ [STORAGE_KEYS.STATS]: currentStats });
  }, 500);
}

function recordDecision(sample, decision) {
  if (decision.tier === "bypass" || decision.tier === "tier2:deferred") return;
  if (decision.action === "block") {
    currentStats.blocked += 1;
  } else {
    currentStats.allowed += 1;
  }
  currentStats.byTier[decision.tier] = (currentStats.byTier[decision.tier] || 0) + 1;
  if (decision.latencyMs > 0) {
    const n = currentStats.latencySamples;
    currentStats.avgLatencyMs = (currentStats.avgLatencyMs * n + decision.latencyMs) / (n + 1);
    currentStats.latencySamples = n + 1;
  }
  currentStats.recentEvents.unshift({
    ts: Date.now(),
    platform: sample.platform || "unknown",
    title: String(sample.title || sample.url || "").slice(0, 90),
    author: String(sample.author || "").slice(0, 40),
    action: decision.action,
    tier: decision.tier,
    reason: decision.reason,
    studyProb: Number(decision.studyProb.toFixed(3))
  });
  if (currentStats.recentEvents.length > MAX_RECENT_EVENTS) {
    currentStats.recentEvents.length = MAX_RECENT_EVENTS;
  }
  scheduleStatsFlush();
}

function cacheKey(sample) {
  return [
    sample.platform || "",
    sample.isShort ? "1" : "0",
    sample.isReel ? "1" : "0",
    sample.isExplore ? "1" : "0",
    sample.isSponsored ? "1" : "0",
    sample.author || "",
    sample.title || "",
    (sample.snippet || "").slice(0, 120)
  ].join("\u0001");
}

function setCache(key, decision) {
  if (decisionCache.size >= MAX_CACHE_SIZE) {
    const oldestKey = decisionCache.keys().next().value;
    decisionCache.delete(oldestKey);
  }
  decisionCache.set(key, decision);
}

async function classifyBatch(items) {
  const results = new Array(items.length);
  const escalateQueue = [];

  for (let i = 0; i < items.length; i += 1) {
    const item = items[i];
    const key = cacheKey(item);
    const cached = decisionCache.get(key);
    if (cached) {
      results[i] = { id: item.id, ...cached };
      continue;
    }

    const localDecision = evaluateSample(item, currentPolicy, system1Model, { explain: false });
    results[i] = { id: item.id, ...localDecision };
    if (shouldEscalateToJev(localDecision, currentPolicy)) {
      escalateQueue.push({ index: i, key, item });
    } else {
      setCache(key, localDecision);
    }
  }

  if (escalateQueue.length > 0) {
    try {
      const jevDecisions = await classifyBatchWithJev(
        escalateQueue.map((entry) => entry.item),
        currentPolicy
      );
      lastJevError = null;
      currentStats.jevCalls = (currentStats.jevCalls || 0) + escalateQueue.length;
      jevDecisions.forEach((jevDecision, j) => {
        const entry = escalateQueue[j];
        const cleanDecision = {
          action: jevDecision.action,
          tier: jevDecision.tier,
          reason: jevDecision.reason,
          studyProb: jevDecision.studyProb,
          latencyMs: jevDecision.latencyMs
        };
        results[entry.index] = { id: entry.item.id, ...cleanDecision };
        setCache(entry.key, cleanDecision);
      });
    } catch (err) {
      lastJevError = err?.message || String(err);
      currentStats.jevErrors = (currentStats.jevErrors || 0) + 1;
      console.debug("[SentinelDNS] Jev escalation fallback to local model:", lastJevError);
      for (const entry of escalateQueue) {
        setCache(entry.key, results[entry.index]);
      }
    }
  }

  for (let i = 0; i < items.length; i += 1) {
    recordDecision(items[i], results[i]);
  }
  return results;
}

async function ensureReady() {
  if (!readyPromise) {
    readyPromise = (async () => {
      const stored = await storageGet([STORAGE_KEYS.POLICY, STORAGE_KEYS.STATS]);
      currentPolicy = sanitizePolicy(stored[STORAGE_KEYS.POLICY] || DEFAULT_POLICY);
      if (!stored[STORAGE_KEYS.POLICY]) {
        await storageSet({ [STORAGE_KEYS.POLICY]: currentPolicy });
      }
      if (stored[STORAGE_KEYS.STATS]) {
        currentStats = { ...emptyStats(), ...stored[STORAGE_KEYS.STATS] };
      }
      await loadModel();
      await syncDynamicRules(currentPolicy);
    })();
  }
  return readyPromise;
}

async function handleMessage(msg) {
  await ensureReady();
  switch (msg?.type) {
    case MSG.CLASSIFY_BATCH: {
      const items = Array.isArray(msg.items) ? msg.items : [];
      const decisions = await classifyBatch(items);
      return { ok: true, policy: currentPolicy, decisions };
    }
    case MSG.TEST_SAMPLE: {
      const sample = { id: "sandbox", ...(msg.sample || {}) };
      const localDecision = evaluateSample(sample, currentPolicy, system1Model, { explain: true });
      if (shouldEscalateToJev(localDecision, currentPolicy)) {
        try {
          const [jevDecision] = await classifyBatchWithJev([sample], currentPolicy, {
            includeCategory: true
          });
          lastJevError = null;
          return {
            ok: true,
            decision: {
              ...jevDecision,
              topCues: localDecision.topCues,
              localBaseline: {
                action: localDecision.action,
                studyProb: localDecision.studyProb
              }
            }
          };
        } catch (err) {
          lastJevError = err?.message || String(err);
          return {
            ok: true,
            decision: {
              ...localDecision,
              jevFallbackError: lastJevError
            }
          };
        }
      }
      return { ok: true, decision: localDecision };
    }
    case MSG.TEST_JEV: {
      const probePolicy = sanitizePolicy(msg.policy || currentPolicy);
      try {
        const result = await testJevConnection(probePolicy);
        lastJevError = null;
        return result;
      } catch (err) {
        lastJevError = err?.message || String(err);
        const cfg = getJevConfig(probePolicy);
        return {
          ok: false,
          provider: cfg.provider,
          url: cfg.url,
          model: cfg.model,
          error: lastJevError
        };
      }
    }
    case MSG.GET_STATE: {
      const jevCfg = getJevConfig(currentPolicy);
      return {
        ok: true,
        policy: currentPolicy,
        stats: currentStats,
        model: system1Model
          ? {
              modelId: system1Model.modelId,
              metrics: system1Model.metrics,
              onnxReady: onnxBackend.isReady(),
              jevActive: Boolean(currentPolicy.jevEnabled && jevCfg.apiKey),
              jevModel: jevCfg.model,
              jevProvider: jevCfg.provider,
              lastJevError
            }
          : null
      };
    }
    case MSG.UPDATE_POLICY: {
      currentPolicy = sanitizePolicy(msg.policy);
      decisionCache.clear();
      lastJevError = null;
      await storageSet({ [STORAGE_KEYS.POLICY]: currentPolicy });
      await syncDynamicRules(currentPolicy);
      return { ok: true, policy: currentPolicy };
    }
    case MSG.RESET_STATS: {
      currentStats = emptyStats();
      await storageSet({ [STORAGE_KEYS.STATS]: currentStats });
      return { ok: true, stats: currentStats };
    }
    default:
      return { ok: false, error: `Unknown message type: ${msg?.type}` };
  }
}

const api = getBrowserApi();
if (api?.runtime?.onInstalled) {
  api.runtime.onInstalled.addListener(() => {
    ensureReady().catch((err) => console.error("[SentinelDNS]", err));
  });
}
if (globalThis.browser?.runtime?.onMessage) {
  globalThis.browser.runtime.onMessage.addListener((msg) =>
    handleMessage(msg).catch((err) => ({ ok: false, error: err?.message || String(err) }))
  );
} else if (globalThis.chrome?.runtime?.onMessage) {
  globalThis.chrome.runtime.onMessage.addListener((msg, _sender, sendResponse) => {
    handleMessage(msg).then(
      (res) => sendResponse(res),
      (err) => sendResponse({ ok: false, error: err?.message || String(err) })
    );
    return true;
  });
}

ensureReady().catch((err) => console.error("[SentinelDNS]", err));
