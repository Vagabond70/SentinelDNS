import { getBrowserApi, sendRuntimeMessage } from "../shared/browser_api.js";
import { applyModePreset } from "../shared/policy_schema.js";
import { MSG } from "../shared/protocol.js";

const api = getBrowserApi();
let currentPolicy = null;

function send(msg) {
  return sendRuntimeMessage(msg);
}

function render(state) {
  if (!state?.ok) return;
  currentPolicy = state.policy;
  const stats = state.stats || {};

  document.getElementById("toggle-enabled").checked = Boolean(currentPolicy.enabled);
  document.getElementById("chk-shorts").checked = Boolean(currentPolicy.hideShorts);
  document.getElementById("chk-reels").checked = Boolean(currentPolicy.hideReels);
  document.getElementById("chk-explore").checked = Boolean(currentPolicy.hideExplore);
  document.getElementById("chk-home").checked = Boolean(currentPolicy.hideHomeFeed);
  document.getElementById("chk-system1").checked = Boolean(currentPolicy.useSystem1Model);

  for (const btn of document.querySelectorAll(".mode-btn")) {
    btn.classList.toggle("active", btn.dataset.mode === currentPolicy.mode);
  }

  document.getElementById("stat-blocked").textContent = String(stats.blocked || 0);
  document.getElementById("stat-allowed").textContent = String(stats.allowed || 0);
  document.getElementById("stat-latency").textContent = `${(stats.avgLatencyMs || 0).toFixed(2)} ms`;

  if (state.model?.modelId) {
    const modeLabel = state.model.jevActive
      ? `${state.model.modelId} + ${state.model.jevModel}`
      : `${state.model.modelId} (${state.model.onnxReady ? "ONNX" : "local"})`;
    document.getElementById("model-badge").textContent = modeLabel;
  }

  const jevBanner = document.getElementById("jev-status");
  jevBanner.className = "card jev-banner";
  if (state.model?.lastJevError) {
    jevBanner.classList.add("err");
    jevBanner.textContent = `Jev error (using local fallback): ${state.model.lastJevError}`;
  } else if (state.model?.jevActive) {
    jevBanner.classList.add("ok");
    jevBanner.textContent =
      `${state.model.jevModel} (${state.model.jevProvider}) active · ${stats.jevCalls || 0} Jev calls`;
  } else if (currentPolicy.jevEnabled) {
    jevBanner.classList.add("err");
    jevBanner.textContent = "Jev enabled, but API key is missing in Options.";
  } else {
    jevBanner.textContent = "Local classifier only (enable jev-1.14.0 in Options)";
  }

  const list = document.getElementById("events-list");
  list.replaceChildren();
  const recent = (stats.recentEvents || []).slice(0, 6);
  if (recent.length === 0) {
    const empty = document.createElement("li");
    const span = document.createElement("span");
    span.className = "ev-title";
    span.textContent = "No classified cards yet.";
    empty.appendChild(span);
    list.appendChild(empty);
    return;
  }

  for (const ev of recent) {
    const li = document.createElement("li");
    const title = document.createElement("span");
    title.className = "ev-title";
    title.title = `${ev.title} (${ev.reason})`;
    title.textContent = ev.title || "(untitled)";

    const tier = document.createElement("span");
    tier.className = "ev-tier";
    tier.textContent = (ev.tier || "").replace("tier2:", "").replace("tier1:", "t1:").replace("tier0:", "t0:");

    const tag = document.createElement("span");
    tag.className = `ev-tag ${ev.action}`;
    tag.textContent = ev.action === "block" ? "blocked" : "allowed";

    li.append(title, tier, tag);
    list.appendChild(li);
  }
}

async function savePolicy(patch, switchToCustom = true) {
  if (!currentPolicy) return;
  const next = {
    ...currentPolicy,
    ...patch,
    ...(switchToCustom ? { mode: "custom" } : {})
  };
  const res = await send({ type: MSG.UPDATE_POLICY, policy: next });
  if (res?.ok) {
    const state = await send({ type: MSG.GET_STATE });
    render(state);
  }
}

document.getElementById("toggle-enabled").addEventListener("change", (ev) => {
  savePolicy({ enabled: ev.target.checked }, false);
});

document.getElementById("chk-shorts").addEventListener("change", (ev) => {
  savePolicy({ hideShorts: ev.target.checked });
});
document.getElementById("chk-reels").addEventListener("change", (ev) => {
  savePolicy({ hideReels: ev.target.checked });
});
document.getElementById("chk-explore").addEventListener("change", (ev) => {
  savePolicy({ hideExplore: ev.target.checked });
});
document.getElementById("chk-home").addEventListener("change", (ev) => {
  savePolicy({ hideHomeFeed: ev.target.checked });
});
document.getElementById("chk-system1").addEventListener("change", (ev) => {
  savePolicy({ useSystem1Model: ev.target.checked });
});

for (const btn of document.querySelectorAll(".mode-btn")) {
  btn.addEventListener("click", async () => {
    if (!currentPolicy) return;
    const preset = applyModePreset(currentPolicy, btn.dataset.mode);
    const res = await send({ type: MSG.UPDATE_POLICY, policy: preset });
    if (res?.ok) {
      const state = await send({ type: MSG.GET_STATE });
      render(state);
    }
  });
}

document.getElementById("btn-reset").addEventListener("click", async () => {
  await send({ type: MSG.RESET_STATS });
  const state = await send({ type: MSG.GET_STATE });
  render(state);
});

document.getElementById("btn-options").addEventListener("click", () => {
  if (api.runtime?.openOptionsPage) {
    api.runtime.openOptionsPage();
  }
});

send({ type: MSG.GET_STATE }).then(render);
