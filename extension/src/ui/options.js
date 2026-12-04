import { sendRuntimeMessage } from "../shared/browser_api.js";
import { normalizeTerms } from "../shared/policy_schema.js";
import { MSG } from "../shared/protocol.js";

let loadedPolicy = null;

function send(msg) {
  return sendRuntimeMessage(msg);
}

function splitTerms(text) {
  return normalizeTerms(String(text || "").split(/[\n,]+/));
}

function populate(policy) {
  loadedPolicy = policy;

  for (const el of document.querySelectorAll(".allow-pack")) {
    el.checked = policy.enabledAllowPacks.includes(el.value);
  }
  for (const el of document.querySelectorAll(".block-pack")) {
    el.checked = policy.enabledBlockPacks.includes(el.value);
  }

  document.getElementById("allow-keywords").value = policy.allowKeywords.join(", ");
  document.getElementById("block-keywords").value = policy.blockKeywords.join(", ");
  document.getElementById("allow-authors").value = policy.allowAuthors.join(", ");
  document.getElementById("block-authors").value = policy.blockAuthors.join(", ");

  const slider = document.getElementById("study-threshold");
  slider.value = String(policy.studyThreshold);
  document.getElementById("threshold-val").textContent = Number(policy.studyThreshold).toFixed(2);
  document.getElementById("filter-display").value = policy.filterDisplay;

  document.getElementById("jev-enabled").checked = Boolean(policy.jevEnabled);
  document.getElementById("jev-provider").value = policy.jevProvider || "typesafe";
  document.getElementById("jev-mode").value = policy.jevMode || "always";
  document.getElementById("jev-api-key").value = policy.jevApiKey || "";
  document.getElementById("jev-low-band").value = String(policy.jevLowBand ?? 0.30);
  document.getElementById("jev-high-band").value = String(policy.jevHighBand ?? 0.70);
}

function collectPolicyDraft() {
  const allowPacks = [...document.querySelectorAll(".allow-pack:checked")].map((el) => el.value);
  const blockPacks = [...document.querySelectorAll(".block-pack:checked")].map((el) => el.value);

  return {
    ...loadedPolicy,
    mode: "custom",
    enabledAllowPacks: allowPacks,
    enabledBlockPacks: blockPacks,
    allowKeywords: splitTerms(document.getElementById("allow-keywords").value),
    blockKeywords: splitTerms(document.getElementById("block-keywords").value),
    allowAuthors: splitTerms(document.getElementById("allow-authors").value),
    blockAuthors: splitTerms(document.getElementById("block-authors").value),
    studyThreshold: Number(document.getElementById("study-threshold").value),
    filterDisplay: document.getElementById("filter-display").value,
    jevEnabled: document.getElementById("jev-enabled").checked,
    jevProvider: document.getElementById("jev-provider").value,
    jevMode: document.getElementById("jev-mode").value,
    jevApiKey: document.getElementById("jev-api-key").value.trim(),
    jevLowBand: Number(document.getElementById("jev-low-band").value),
    jevHighBand: Number(document.getElementById("jev-high-band").value)
  };
}

document.getElementById("study-threshold").addEventListener("input", (ev) => {
  document.getElementById("threshold-val").textContent = Number(ev.target.value).toFixed(2);
});

document.getElementById("btn-save").addEventListener("click", async () => {
  if (!loadedPolicy) return;
  const next = collectPolicyDraft();

  const res = await send({ type: MSG.UPDATE_POLICY, policy: next });
  const statusEl = document.getElementById("save-status");
  if (res?.ok) {
    loadedPolicy = res.policy;
    statusEl.textContent = "Saved and pushed to active tabs.";
    setTimeout(() => {
      statusEl.textContent = "";
    }, 2500);
  } else {
    statusEl.textContent = res?.error || "Failed to save.";
  }
});

document.getElementById("btn-test-jev").addEventListener("click", async () => {
  if (!loadedPolicy) return;
  const out = document.getElementById("jev-test-output");
  out.hidden = false;
  out.textContent = "Testing Jev System One API...";
  const res = await send({ type: MSG.TEST_JEV, policy: collectPolicyDraft() });
  if (!res?.ok) {
    out.textContent = [
      `Status:   FAILED`,
      `Provider: ${res?.provider || "unknown"}`,
      `Endpoint: ${res?.url || "unknown"}`,
      `Model:    ${res?.model || "unknown"}`,
      `Error:    ${res?.error || "no response from background worker"}`
    ].join("\n");
    return;
  }
  const d = res.decision;
  out.textContent = [
    `Status:   OK`,
    `Provider: ${res.provider} (${res.model})`,
    `Endpoint: ${res.url}`,
    `Latency:  ${(d.latencyMs || 0).toFixed(1)} ms`,
    `Probe:    ${d.action.toUpperCase()} (${(d.studyProb * 100).toFixed(1)}% study, ${d.category?.choice || "-"})`
  ].join("\n");
});

document.getElementById("btn-test").addEventListener("click", async () => {
  const sample = {
    platform: document.getElementById("test-platform").value,
    author: document.getElementById("test-author").value,
    title: document.getElementById("test-title").value,
    snippet: ""
  };
  const res = await send({ type: MSG.TEST_SAMPLE, sample });
  const out = document.getElementById("test-output");
  if (!res?.ok) {
    out.textContent = `Error: ${res?.error || "no response"}`;
    return;
  }
  const d = res.decision;
  const cues = (d.topCues || []).map((c) => `${c.token} (${c.score >= 0 ? "+" : ""}${c.score})`).join(", ");
  const lines = [
    `Decision: ${d.action.toUpperCase()} (${d.tier})`,
    `Reason:   ${d.reason}`,
    `Study P:  ${(d.studyProb * 100).toFixed(1)}%`,
    `Latency:  ${(d.latencyMs || 0).toFixed(2)} ms`
  ];
  if (d.localBaseline) {
    lines.push(
      `Local:    ${d.localBaseline.action.toUpperCase()} (${(d.localBaseline.studyProb * 100).toFixed(1)}%)`
    );
  }
  if (d.category?.probabilities) {
    const probs = Object.entries(d.category.probabilities)
      .map(([k, v]) => `${k}=${(Number(v) * 100).toFixed(0)}%`)
      .join(", ");
    lines.push(`Category: ${d.category.choice} (${probs})`);
  }
  if (cues) {
    lines.push(`Top cues: ${cues}`);
  }
  if (d.jevFallbackError) {
    lines.push(`Jev err:  ${d.jevFallbackError} (fell back to local System 1)`);
  }
  out.textContent = lines.join("\n");
});

send({ type: MSG.GET_STATE }).then((state) => {
  if (state?.ok) populate(state.policy);
});
