import { resolveActiveKeywords } from "../shared/policy_schema.js";

const REGEX_CACHE = new Map();

function termToRegex(term) {
  let re = REGEX_CACHE.get(term);
  if (!re) {
    const escaped = term.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
    re = new RegExp(`(?<![a-z0-9])${escaped}(?![a-z0-9])`, "i");
    REGEX_CACHE.set(term, re);
  }
  return re;
}

function findFirstMatch(haystack, terms) {
  for (const term of terms) {
    if (term && termToRegex(term).test(haystack)) {
      return term;
    }
  }
  return null;
}

/**
 * Tiered System 1 content decision pipeline:
 *   Tier 0: structural (Shorts, Reels, Explore, Sponsored, Suggested feed cards)
 *   Tier 1: user profile (explicit allow/block authors, block keywords/packs, explicit allow keywords)
 *   Tier 2: System 1 ML model
 */
export function evaluateSample(sample, policy, model, { explain = false } = {}) {
  if (!policy.enabled) {
    return {
      action: "allow",
      tier: "bypass",
      reason: "filtering paused",
      studyProb: 1,
      latencyMs: 0
    };
  }

  // Tier 0: deterministic structural gates
  if (sample.isSponsored && policy.hideSponsored) {
    return {
      action: "block",
      tier: "tier0:structural",
      reason: "sponsored / promoted card",
      studyProb: 0,
      latencyMs: 0
    };
  }
  if (sample.isShort && policy.hideShorts) {
    return {
      action: "block",
      tier: "tier0:structural",
      reason: "YouTube Shorts blocked",
      studyProb: 0,
      latencyMs: 0
    };
  }
  if (sample.isReel && policy.hideReels) {
    return {
      action: "block",
      tier: "tier0:structural",
      reason: "Instagram Reels blocked",
      studyProb: 0,
      latencyMs: 0
    };
  }
  if (sample.isExplore && policy.hideExplore) {
    return {
      action: "block",
      tier: "tier0:structural",
      reason: "Instagram Explore blocked",
      studyProb: 0,
      latencyMs: 0
    };
  }
  if (sample.isSuggested && policy.hideHomeFeed) {
    return {
      action: "block",
      tier: "tier0:structural",
      reason: "algorithmic suggested post blocked",
      studyProb: 0,
      latencyMs: 0
    };
  }

  const title = String(sample.title || "").trim();
  const author = String(sample.author || "").trim();
  const snippet = String(sample.snippet || "").trim();
  const authorNorm = author.toLowerCase();
  const textNorm = `${title} ${author} ${snippet}`.toLowerCase();

  // Tier 1: user-configured channel/author & explicit keyword profiles
  if (authorNorm && policy.blockAuthors.some((a) => authorNorm.includes(a))) {
    return {
      action: "block",
      tier: "tier1:profile",
      reason: `blocked creator (${author})`,
      studyProb: 0,
      latencyMs: 0
    };
  }

  if (authorNorm && policy.allowAuthors.some((a) => authorNorm.includes(a))) {
    return {
      action: "allow",
      tier: "tier1:profile",
      reason: `allowlisted creator (${author})`,
      studyProb: 1,
      latencyMs: 0
    };
  }

  const { explicitAllowKeywords, packAllowKeywords, blockKeywords } = resolveActiveKeywords(policy);
  const blockedTerm = findFirstMatch(textNorm, blockKeywords);
  if (blockedTerm) {
    return {
      action: "block",
      tier: "tier1:profile",
      reason: `matched blocked topic "${blockedTerm}"`,
      studyProb: 0,
      latencyMs: 0
    };
  }

  const explicitAllowed = findFirstMatch(textNorm, explicitAllowKeywords);
  if (explicitAllowed) {
    return {
      action: "allow",
      tier: "tier1:profile",
      reason: `matched custom allow topic "${explicitAllowed}"`,
      studyProb: 1,
      latencyMs: 0
    };
  }

  // Tier 2: System 1 ML model
  if (!policy.useSystem1Model || !model) {
    const packAllowed = findFirstMatch(textNorm, packAllowKeywords);
    if (packAllowed) {
      return {
        action: "allow",
        tier: "tier1:profile",
        reason: `matched topic pack "${packAllowed}"`,
        studyProb: 1,
        latencyMs: 0
      };
    }
    return {
      action: "allow",
      tier: "tier1:default",
      reason: "no profile block matched",
      studyProb: 0.5,
      latencyMs: 0
    };
  }

  // Avoid filtering cards that have almost no text yet (e.g., skeleton loading states)
  if (title.length < 4 && snippet.length < 8) {
    return {
      action: "allow",
      tier: "tier2:deferred",
      reason: "insufficient text metadata",
      studyProb: 0.5,
      latencyMs: 0
    };
  }

  const prediction = model.predict(sample, { explain });
  const studyProb = prediction.studyProb;
  const keep = studyProb >= policy.studyThreshold;
  const pct = Math.round((keep ? studyProb : 1 - studyProb) * 100);

  return {
    action: keep ? "allow" : "block",
    tier: "tier2:system1",
    reason: keep
      ? `System 1: study (${pct}%)`
      : `System 1: off-topic distraction (${pct}%)`,
    studyProb,
    latencyMs: prediction.latencyMs,
    topCues: prediction.topCues || []
  };
}
