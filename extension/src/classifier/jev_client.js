import { resolveActiveKeywords } from "../shared/policy_schema.js";

export const JEV_ENDPOINTS = Object.freeze({
  typesafe: {
    url: "https://api.typesafe.ai/v1/systemone",
    model: "jev-1.14.0"
  },
  openrouter: {
    url: "https://openrouter.ai/api/alpha/decisions",
    model: "typesafe/jev-1.14"
  }
});

const MAX_BATCH_ITEMS = 12;

export function getJevConfig(policy) {
  const provider = policy?.jevProvider === "openrouter" ? "openrouter" : "typesafe";
  const spec = JEV_ENDPOINTS[provider];
  return {
    provider,
    url: spec.url,
    model: spec.model,
    apiKey: String(policy?.jevApiKey || "").trim(),
    timeoutMs: Number(policy?.jevTimeoutMs) || 3000
  };
}

export function shouldEscalateToJev(decision, policy) {
  if (!policy?.enabled || !policy?.jevEnabled || !policy?.jevApiKey) return false;
  if (!decision || decision.tier !== "tier2:system1") return false;
  if (policy.jevMode === "always") return true;
  return decision.studyProb >= policy.jevLowBand && decision.studyProb <= policy.jevHighBand;
}

export function buildJevBatchPayload(items, policy, { includeCategory = false } = {}) {
  const cfg = getJevConfig(policy);
  const { allowKeywords, blockKeywords } = resolveActiveKeywords(policy);

  const profileLines = [
    `Mode: ${policy.mode}`,
    allowKeywords.length ? `Preferred study topics: ${allowKeywords.slice(0, 30).join(", ")}` : "",
    blockKeywords.length ? `Disallowed distraction topics: ${blockKeywords.slice(0, 25).join(", ")}` : ""
  ].filter(Boolean);

  const itemLines = [];
  const questions = {};

  items.forEach((item, idx) => {
    const key = `item_${idx}`;
    const title = String(item.title || "").replace(/\s+/g, " ").trim().slice(0, 180);
    const author = String(item.author || "").replace(/\s+/g, " ").trim().slice(0, 60);
    const snippet = String(item.snippet || "").replace(/\s+/g, " ").trim().slice(0, 160);
    const platform = String(item.platform || "web");
    itemLines.push(
      `[${key}] platform=${platform}${author ? ` | author=${author}` : ""} | title=${title}${snippet ? ` | snippet=${snippet}` : ""}`
    );
    questions[key] = {
      type: "noul",
      instructions: `For [${key}] only: is this educational, technical, engineering, science, or intentional study/reference content (and NOT clickbait, drama, brainrot, or passive entertainment)?`
    };
  });

  if (includeCategory && items.length === 1) {
    questions.category = {
      type: "choice",
      instructions: "Classify [item_0] into the best matching content category.",
      criteria: {
        study_technical: "Lectures, coding, engineering, science, math, or tutorials",
        reference_docs: "Documentation, deep dives, talks, or educational explainers",
        casual_lifestyle: "Vlogs, reactions, lifestyle, gaming clips, or casual podcasts",
        clickbait_brainrot: "Pranks, drama, gossip, short-form brainrot, or sensationalist bait"
      }
    };
  }

  return {
    model: cfg.model,
    state: `${profileLines.join("\n")}\n\nItems:\n${itemLines.join("\n")}`,
    questions
  };
}

export async function classifyBatchWithJev(
  items,
  policy,
  { fetchImpl = globalThis.fetch, includeCategory = false } = {}
) {
  if (!Array.isArray(items) || items.length === 0) return [];
  const cfg = getJevConfig(policy);
  if (!cfg.apiKey) {
    throw new Error("Jev API key is not configured");
  }
  if (typeof fetchImpl !== "function") {
    throw new Error("fetch is unavailable");
  }

  const out = [];
  for (let offset = 0; offset < items.length; offset += MAX_BATCH_ITEMS) {
    const chunk = items.slice(offset, offset + MAX_BATCH_ITEMS);
    const payload = buildJevBatchPayload(chunk, policy, { includeCategory });
    const t0 = performance.now();
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), cfg.timeoutMs);

    try {
      const resp = await fetchImpl(cfg.url, {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
          "Authorization": `Bearer ${cfg.apiKey}`
        },
        body: JSON.stringify(payload),
        signal: controller.signal
      });
      if (!resp.ok) {
        const text = await resp.text().catch(() => "");
        throw new Error(`Jev HTTP ${resp.status}: ${text.slice(0, 140)}`);
      }
      const data = await resp.json();
      const latencyMs = performance.now() - t0;
      const answers = data?.answers || {};
      const cat = answers.category;

      chunk.forEach((item, idx) => {
        const ans = answers[`item_${idx}`];
        const rawProb = Number(ans?.noul);
        if (!Number.isFinite(rawProb)) {
          throw new Error(`Missing noul probability for item_${idx}`);
        }
        const studyProb = Math.max(0, Math.min(1, rawProb));
        const threshold = Math.max(0.5, Number(policy?.studyThreshold) || 0.5);
        const keep = studyProb >= threshold;
        const pct = Math.round((keep ? studyProb : 1 - studyProb) * 100);
        const categorySuffix = cat?.choice ? ` · ${cat.choice}` : "";

        out.push({
          id: item.id,
          action: keep ? "allow" : "block",
          tier: "tier2:jev-1.14",
          reason: keep
            ? `jev-1.14: study (${pct}%${categorySuffix})`
            : `jev-1.14: distraction (${pct}%${categorySuffix})`,
          studyProb,
          latencyMs,
          category: cat || null
        });
      });
    } finally {
      clearTimeout(timer);
    }
  }
  return out;
}

export async function testJevConnection(policy, { fetchImpl = globalThis.fetch } = {}) {
  const cfg = getJevConfig(policy);
  const sample = {
    id: "jev_probe",
    platform: "youtube",
    author: "Computerphile",
    title: "How DNS Works Under the Hood (UDP, Caching, TTL)",
    snippet: "Recursive resolvers and DNS packet headers."
  };
  const [decision] = await classifyBatchWithJev([sample], policy, {
    fetchImpl,
    includeCategory: true
  });
  return {
    ok: true,
    provider: cfg.provider,
    url: cfg.url,
    model: cfg.model,
    decision
  };
}
