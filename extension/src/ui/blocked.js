import { getBrowserApi } from "../shared/browser_api.js";

const api = getBrowserApi();
const REASONS = {
  shorts: {
    headline: "YouTube Shorts Blocked",
    detail: "Shorts are blocked by Tier 0 structural filtering. Use YouTube Search or Subscriptions for intentional study."
  },
  reels: {
    headline: "Instagram Reels Blocked",
    detail: "Reels are blocked by Tier 0 structural filtering to prevent short-form algorithmic loops."
  },
  explore: {
    headline: "Instagram Explore Blocked",
    detail: "Instagram Explore is blocked by Tier 0 structural filtering."
  }
};

const key = location.hash.replace(/^#/, "");
const info = REASONS[key];
if (info) {
  document.getElementById("headline").textContent = info.headline;
  document.getElementById("detail").textContent = info.detail;
}

document.getElementById("btn-back").addEventListener("click", () => {
  if (history.length > 1) {
    history.back();
  } else {
    location.href = "https://www.youtube.com/feed/subscriptions";
  }
});

document.getElementById("btn-options").addEventListener("click", () => {
  if (api?.runtime?.openOptionsPage) {
    api.runtime.openOptionsPage();
  }
});
