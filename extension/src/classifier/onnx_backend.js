/**
 * Optional local ONNX Runtime Web WASM adapter seam.
 *
 * By default, SentinelDNS ships with zero external runtime dependencies using
 * System1Model (`assets/models/system1-topic-v1.json`). If a user drops an
 * offline `ort.min.js` + quantized `.onnx` text classifier into `assets/models/`,
 * this adapter provides the single boundary to initialize and score with it
 * without touching the rest of the pipeline.
 */
export class OnnxWasmBackend {
  constructor() {
    this.session = null;
    this.available = false;
  }

  async init(modelUrl) {
    if (!globalThis.ort?.InferenceSession || !modelUrl) {
      this.available = false;
      return false;
    }
    this.session = await globalThis.ort.InferenceSession.create(modelUrl, {
      executionProviders: ["wasm"]
    });
    this.available = true;
    return true;
  }

  isReady() {
    return this.available && this.session !== null;
  }

  async scoreFeatures(featureVector) {
    if (!this.isReady() || !globalThis.ort?.Tensor) {
      throw new Error("ONNX WASM backend not initialized");
    }
    const inputName = this.session.inputNames[0];
    const tensor = new globalThis.ort.Tensor("float32", featureVector, [1, featureVector.length]);
    const results = await this.session.run({ [inputName]: tensor });
    const outputName = this.session.outputNames[0];
    const raw = results[outputName].data[0];
    const studyProb = 1 / (1 + Math.exp(-Math.max(-30, Math.min(30, Number(raw)))));
    return { studyProb, distractionProb: 1 - studyProb };
  }
}
