export const TOPIC_PACKS = {
  systems_cs: {
    label: "Systems, CS & Software",
    keywords: [
      "linux", "kernel", "ebpf", "c++", "rust", "python", "typescript", "compiler",
      "database", "postgres", "redis", "kubernetes", "docker", "distributed", "git",
      "algorithm", "data structure", "operating system", "assembly", "wasm"
    ]
  },
  networking_security: {
    label: "Networking & Security",
    keywords: [
      "dns", "tcp", "udp", "quic", "http", "bgp", "wireguard", "tls", "cryptography",
      "wireshark", "packet", "ctf", "reverse engineering", "appsec", "oauth", "firewall"
    ]
  },
  math_science: {
    label: "Math, Physics & Engineering",
    keywords: [
      "linear algebra", "calculus", "probability", "bayes", "fourier", "theorem",
      "proof", "differential equation", "physics", "chemistry", "electronics", "fpga",
      "verilog", "machine learning", "neural network", "lecture", "opencourseware"
    ]
  },
  distraction_cues: {
    label: "Clickbait, Drama & Brainrot",
    keywords: [
      "prank", "gone wrong", "mukbang", "grwm", "outfit check", "tea spill",
      "apology video", "try not to laugh", "skibidi", "horoscope", "zodiac",
      "get rich quick", "100x gem", "celebrity drama", "gossip", "blind date"
    ]
  }
};

export const DEFAULT_POLICY = {
  schemaVersion: 1,
  enabled: true,
  mode: "study", // "study" | "balanced" | "custom"
  hideShorts: true,
  hideReels: true,
  hideExplore: true,
  hideHomeFeed: true,
  hideSponsored: true,
  useSystem1Model: true,
  studyThreshold: 0.43,
  filterDisplay: "placeholder", // "hide" | "placeholder"
  enabledAllowPacks: ["systems_cs", "networking_security", "math_science"],
  enabledBlockPacks: ["distraction_cues"],
  allowKeywords: [],
  blockKeywords: [],
  allowAuthors: [],
  blockAuthors: [],
  jevEnabled: false,
  jevProvider: "typesafe", // "typesafe" | "openrouter"
  jevMode: "always", // "always" | "cascade"
  jevApiKey: "",
  jevLowBand: 0.30,
  jevHighBand: 0.70,
  jevTimeoutMs: 3000
};

export function normalizeTerms(input) {
  if (!Array.isArray(input)) return [];
  const seen = new Set();
  const out = [];
  for (const raw of input) {
    const clean = String(raw ?? "").trim().toLowerCase();
    if (clean && !seen.has(clean)) {
      seen.add(clean);
      out.push(clean);
    }
  }
  return out;
}

function clamp(val, min, max, fallback) {
  const n = Number(val);
  return Number.isFinite(n) ? Math.min(max, Math.max(min, n)) : fallback;
}

export function sanitizePolicy(raw) {
  const src = raw && typeof raw === "object" ? raw : {};
  const mode = ["study", "balanced", "custom"].includes(src.mode) ? src.mode : DEFAULT_POLICY.mode;
  const filterDisplay = ["hide", "placeholder"].includes(src.filterDisplay)
    ? src.filterDisplay
    : DEFAULT_POLICY.filterDisplay;
  const studyThreshold = clamp(src.studyThreshold, 0.1, 0.95, DEFAULT_POLICY.studyThreshold);

  const jevProvider = ["typesafe", "openrouter"].includes(src.jevProvider)
    ? src.jevProvider
    : DEFAULT_POLICY.jevProvider;
  const jevMode = ["cascade", "always"].includes(src.jevMode)
    ? src.jevMode
    : DEFAULT_POLICY.jevMode;
  const jevLowBand = clamp(src.jevLowBand, 0.05, 0.49, DEFAULT_POLICY.jevLowBand);
  const jevHighBand = clamp(src.jevHighBand, Math.max(jevLowBand + 0.02, 0.51), 0.95, DEFAULT_POLICY.jevHighBand);
  const jevTimeoutMs = Math.round(clamp(src.jevTimeoutMs, 500, 15000, DEFAULT_POLICY.jevTimeoutMs));

  const validAllowPacks = new Set(["systems_cs", "networking_security", "math_science"]);
  const validBlockPacks = new Set(["distraction_cues"]);

  return {
    schemaVersion: 1,
    enabled: typeof src.enabled === "boolean" ? src.enabled : DEFAULT_POLICY.enabled,
    mode,
    hideShorts: typeof src.hideShorts === "boolean" ? src.hideShorts : DEFAULT_POLICY.hideShorts,
    hideReels: typeof src.hideReels === "boolean" ? src.hideReels : DEFAULT_POLICY.hideReels,
    hideExplore: typeof src.hideExplore === "boolean" ? src.hideExplore : DEFAULT_POLICY.hideExplore,
    hideHomeFeed: typeof src.hideHomeFeed === "boolean" ? src.hideHomeFeed : DEFAULT_POLICY.hideHomeFeed,
    hideSponsored: typeof src.hideSponsored === "boolean" ? src.hideSponsored : DEFAULT_POLICY.hideSponsored,
    useSystem1Model:
      typeof src.useSystem1Model === "boolean" ? src.useSystem1Model : DEFAULT_POLICY.useSystem1Model,
    studyThreshold,
    filterDisplay,
    enabledAllowPacks: Array.isArray(src.enabledAllowPacks)
      ? src.enabledAllowPacks.filter((id) => validAllowPacks.has(id))
      : [...DEFAULT_POLICY.enabledAllowPacks],
    enabledBlockPacks: Array.isArray(src.enabledBlockPacks)
      ? src.enabledBlockPacks.filter((id) => validBlockPacks.has(id))
      : [...DEFAULT_POLICY.enabledBlockPacks],
    allowKeywords: normalizeTerms(src.allowKeywords),
    blockKeywords: normalizeTerms(src.blockKeywords),
    allowAuthors: normalizeTerms(src.allowAuthors),
    blockAuthors: normalizeTerms(src.blockAuthors),
    jevEnabled: typeof src.jevEnabled === "boolean" ? src.jevEnabled : DEFAULT_POLICY.jevEnabled,
    jevProvider,
    jevMode,
    jevApiKey: typeof src.jevApiKey === "string" ? src.jevApiKey.trim() : "",
    jevLowBand,
    jevHighBand,
    jevTimeoutMs
  };
}

export function applyModePreset(policy, mode) {
  const next = sanitizePolicy({ ...policy, mode });
  if (mode === "study") {
    return {
      ...next,
      enabled: true,
      hideShorts: true,
      hideReels: true,
      hideExplore: true,
      hideHomeFeed: true,
      useSystem1Model: true
    };
  }
  if (mode === "balanced") {
    return {
      ...next,
      enabled: true,
      hideShorts: true,
      hideReels: true,
      hideExplore: true,
      hideHomeFeed: false,
      useSystem1Model: false
    };
  }
  return next;
}

export function resolveActiveKeywords(policy) {
  const packAllow = new Set();
  for (const packId of policy.enabledAllowPacks) {
    const pack = TOPIC_PACKS[packId];
    if (pack) {
      for (const kw of pack.keywords) packAllow.add(kw);
    }
  }
  const block = new Set(policy.blockKeywords);
  for (const packId of policy.enabledBlockPacks) {
    const pack = TOPIC_PACKS[packId];
    if (pack) {
      for (const kw of pack.keywords) block.add(kw);
    }
  }
  return {
    explicitAllowKeywords: [...new Set(policy.allowKeywords)],
    packAllowKeywords: [...packAllow],
    allowKeywords: [...new Set([...policy.allowKeywords, ...packAllow])],
    blockKeywords: [...block]
  };
}
