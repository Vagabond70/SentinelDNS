import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { TOTAL_DIM, extractFeatures, fnv1a32, tokenize } from "../src/classifier/features.js";
import { System1Model } from "../src/classifier/system1_model.js";
import { evaluateSample } from "../src/classifier/pipeline.js";
import {
  buildJevBatchPayload,
  classifyBatchWithJev,
  shouldEscalateToJev,
  testJevConnection
} from "../src/classifier/jev_client.js";
import { DEFAULT_POLICY, applyModePreset, sanitizePolicy } from "../src/shared/policy_schema.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const MODEL_PATH = path.resolve(__dirname, "../assets/models/system1-topic-v1.json");
const modelArtifact = JSON.parse(fs.readFileSync(MODEL_PATH, "utf8"));
const model = new System1Model(modelArtifact);

test("feature extraction produces normalized TOTAL_DIM vector", () => {
  assert.equal(typeof fnv1a32("dns"), "number");
  assert.deepEqual(tokenize("C++20 Coroutines & TCP/IP"), ["c++20", "coroutines", "tcp", "ip"]);

  const { vec } = extractFeatures({
    platform: "youtube",
    title: "C++20 Memory Allocators Tutorial",
    author: "CppCon",
    snippet: "Arena allocators and cache locality"
  });
  assert.equal(vec.length, TOTAL_DIM);
});

test("System 1 model separates unseen study vs distraction titles quickly", () => {
  const studyCases = [
    { platform: "youtube", title: "Linux Kernel RCU Synchronization Deep Dive", author: "KernelConf" },
    { platform: "youtube", title: "Docker Compose Networking Explained in 12 Minutes", author: "TechWorld with Nana" },
    { platform: "youtube", title: "How Jet Engines Work (Thermodynamics & Airflow)", author: "Real Engineering" },
    { platform: "instagram", title: "Dijkstra shortest path step by step proof diagram", author: "algo.notes" }
  ];
  const distractionCases = [
    { platform: "youtube", title: "24 Hours Eating Only Fast Food Prank!!", author: "ViralVlogs" },
    { platform: "youtube", title: "Celebrity Drama Exposed Apology Video Storytime", author: "TeaChannel" },
    { platform: "youtube", title: "I Survived 7 Days in a Haunted Hotel!", author: "AdventureBros" },
    { platform: "instagram", title: "GRWM rooftop party outfit check #viralreels", author: "glam.daily" }
  ];

  for (const s of studyCases) {
    const res = model.predict(s, { explain: true });
    assert.ok(res.studyProb >= 0.55, `Expected study for "${s.title}", got ${res.studyProb}`);
    assert.ok(res.latencyMs < 20, `Expected <20ms System 1 latency, got ${res.latencyMs}`);
    assert.ok(res.topCues.length > 0);
  }

  for (const d of distractionCases) {
    const res = model.predict(d, { explain: true });
    assert.ok(res.studyProb <= 0.40, `Expected distraction for "${d.title}", got ${res.studyProb}`);
    assert.ok(res.latencyMs < 20, `Expected <20ms System 1 latency, got ${res.latencyMs}`);
  }
});

test("pipeline respects Tier 0 -> Tier 1 -> Tier 2 precedence", () => {
  const policy = sanitizePolicy(DEFAULT_POLICY);

  // Tier 0 blocks Shorts even with a technical title
  const shortRes = evaluateSample(
    { platform: "youtube", title: "Rust Async Explained", author: "Tech", isShort: true },
    policy,
    model
  );
  assert.equal(shortRes.action, "block");
  assert.equal(shortRes.tier, "tier0:structural");

  // Tier 1 allowlisted author beats distraction cues
  const customAllow = sanitizePolicy({ ...policy, allowAuthors: ["goodcreator"] });
  const allowAuthorRes = evaluateSample(
    { platform: "youtube", title: "Funny vlog update", author: "GoodCreator" },
    customAllow,
    model
  );
  assert.equal(allowAuthorRes.action, "allow");
  assert.equal(allowAuthorRes.tier, "tier1:profile");

  // Tier 1 keyword matching uses token boundaries ("git" must not match "digital")
  const digitalRes = evaluateSample(
    { platform: "youtube", title: "Digital lifestyle vlog morning routine", author: "LifeDaily" },
    policy,
    model
  );
  assert.equal(digitalRes.action, "block");
  assert.notEqual(digitalRes.tier, "tier1:profile");

  // Topic packs must not unconditionally allow in Tier 1 on ambiguous words ("course" / "rust")
  const streetMagic = evaluateSample(
    { platform: "youtube", title: "Of course everyone loved this crazy magic show", author: "MagicWorld" },
    policy,
    model
  );
  assert.notEqual(streetMagic.tier, "tier1:profile");

  const rustGame = evaluateSample(
    { platform: "youtube", title: "Rust Clan PvP Wipe Highlights & Funny Clips", author: "SurvivalClips" },
    policy,
    model
  );
  assert.notEqual(rustGame.tier, "tier1:profile");

  // Clear off-topic distraction without Tier 1 keywords is blocked by Tier 2 local System 1
  const hauntedHotel = evaluateSample(
    { platform: "youtube", title: "I Survived 7 Days in a Haunted Hotel!", author: "AdventureBros" },
    policy,
    model
  );
  assert.equal(hauntedHotel.action, "block");
  assert.equal(hauntedHotel.tier, "tier2:system1");

  // Tier 0 blocks Instagram algorithmic suggested posts when hideHomeFeed is on
  const suggestedIg = evaluateSample(
    { platform: "instagram", title: "Cool reel", author: "random", isSuggested: true },
    policy,
    model
  );
  assert.equal(suggestedIg.action, "block");
  assert.equal(suggestedIg.tier, "tier0:structural");

  // Balanced mode keeps Tier 0 structural blocking and disables Tier 2 ML classifier
  const balanced = applyModePreset(policy, "balanced");
  assert.equal(balanced.useSystem1Model, false);
  const balancedFeed = evaluateSample(
    { platform: "youtube", title: "Random casual podcast clip", author: "ChatShow" },
    balanced,
    model
  );
  assert.equal(balancedFeed.action, "allow");
});

test("policy sanitization clamps threshold and normalizes terms", () => {
  const clean = sanitizePolicy({
    studyThreshold: 99,
    allowKeywords: ["  C++20 ", "DNS", "dns"],
    mode: "invalid_mode"
  });
  assert.equal(clean.studyThreshold, 0.95);
  assert.deepEqual(clean.allowKeywords, ["c++20", "dns"]);
  assert.equal(clean.mode, "study");
});

test("Jev escalation gating respects cascade band and tier", () => {
  const cascade = sanitizePolicy({
    jevEnabled: true,
    jevApiKey: "ts_live_test",
    jevMode: "cascade",
    jevLowBand: 0.30,
    jevHighBand: 0.70
  });

  assert.equal(shouldEscalateToJev({ tier: "tier2:system1", studyProb: 0.50 }, cascade), true);
  assert.equal(shouldEscalateToJev({ tier: "tier2:system1", studyProb: 0.92 }, cascade), false);
  assert.equal(shouldEscalateToJev({ tier: "tier0:structural", studyProb: 0.50 }, cascade), false);

  const always = sanitizePolicy({ ...cascade, jevMode: "always" });
  assert.equal(shouldEscalateToJev({ tier: "tier2:system1", studyProb: 0.92 }, always), true);

  const noKey = sanitizePolicy({ ...cascade, jevApiKey: "" });
  assert.equal(shouldEscalateToJev({ tier: "tier2:system1", studyProb: 0.50 }, noKey), false);
});

test("Jev batch client formats TypeSafe and OpenRouter payloads and parses answers", async () => {
  const policyTs = sanitizePolicy({
    jevEnabled: true,
    jevProvider: "typesafe",
    jevApiKey: "ts_live_dummy",
    studyThreshold: 0.55
  });

  const payloadOr = buildJevBatchPayload(
    [{ id: "c1", platform: "youtube", author: "DevTalks", title: "Writing a kernel module" }],
    { ...policyTs, jevProvider: "openrouter" },
    { includeCategory: true }
  );
  assert.equal(payloadOr.model, "typesafe/jev-1.14");
  assert.equal(payloadOr.questions.item_0.type, "noul");
  assert.equal(payloadOr.questions.category.type, "choice");

  let seenUrl = null;
  let seenAuth = null;
  const mockFetch = async (url, init) => {
    seenUrl = url;
    seenAuth = init.headers.Authorization;
    return {
      ok: true,
      async json() {
        return {
          model: "jev-1.14.0",
          answers: {
            item_0: { type: "noul", noul: 0.88 },
            item_1: { type: "noul", noul: 0.14 }
          }
        };
      }
    };
  };

  const decisions = await classifyBatchWithJev(
    [
      { id: "a", platform: "youtube", author: "A", title: "Kernel memory barrier talk" },
      { id: "b", platform: "youtube", author: "B", title: "My desk setup tour + vlog" }
    ],
    policyTs,
    { fetchImpl: mockFetch }
  );

  assert.equal(seenUrl, "https://api.typesafe.ai/v1/systemone");
  assert.equal(seenAuth, "Bearer ts_live_dummy");
  assert.equal(decisions.length, 2);
  assert.equal(decisions[0].action, "allow");
  assert.equal(decisions[0].tier, "tier2:jev-1.14");
  assert.equal(decisions[1].action, "block");
  assert.equal(decisions[1].studyProb, 0.14);

  const probe = await testJevConnection(policyTs, {
    fetchImpl: async () => ({
      ok: true,
      async json() {
        return {
          model: "jev-1.14.0",
          answers: {
            item_0: { type: "noul", noul: 0.94 },
            category: { type: "choice", choice: "study_technical", probabilities: { study_technical: 0.95 } }
          }
        };
      }
    })
  });
  assert.equal(probe.ok, true);
  assert.equal(probe.model, "jev-1.14.0");
  assert.equal(probe.decision.action, "allow");
});
