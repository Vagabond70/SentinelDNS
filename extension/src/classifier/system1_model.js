import { extractFeatures, TOTAL_DIM } from "./features.js";

function sigmoid(z) {
  const clamped = Math.max(-30, Math.min(30, z));
  return 1 / (1 + Math.exp(-clamped));
}

export class System1Model {
  constructor(artifact) {
    if (!artifact || artifact.schema_version !== 1 || !Array.isArray(artifact.weights)) {
      throw new Error("Invalid System 1 model artifact");
    }
    if (artifact.weights.length !== TOTAL_DIM) {
      throw new Error(`Expected ${TOTAL_DIM} weights, got ${artifact.weights.length}`);
    }
    this.modelId = artifact.model_id || "system1-topic-v1";
    this.bias = Number(artifact.bias) || 0;
    this.weights = Float32Array.from(artifact.weights);
    this.metrics = artifact.metrics || {};
  }

  predict(sample, { explain = false } = {}) {
    const t0 = performance.now();
    const { vec, contribTokens } = extractFeatures(sample, { trackTokens: explain });
    let logit = this.bias;
    const w = this.weights;
    for (let i = 0; i < w.length; i += 1) {
      logit += vec[i] * w[i];
    }
    const studyProb = sigmoid(logit);
    const distractionProb = 1 - studyProb;
    const latencyMs = performance.now() - t0;

    let topCues = [];
    if (explain && contribTokens) {
      const aggregated = new Map();
      for (const item of contribTokens) {
        const contribution = item.delta * w[item.idx];
        aggregated.set(item.token, (aggregated.get(item.token) || 0) + contribution);
      }
      topCues = [...aggregated.entries()]
        .sort((a, b) => Math.abs(b[1]) - Math.abs(a[1]))
        .slice(0, 4)
        .map(([token, score]) => ({ token, score: Number(score.toFixed(3)) }));
    }

    return {
      modelId: this.modelId,
      studyProb,
      distractionProb,
      label: studyProb >= 0.5 ? "study" : "distraction",
      latencyMs,
      topCues
    };
  }
}
