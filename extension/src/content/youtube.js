(() => {
  const CARD_SELECTORS = [
    "ytd-rich-item-renderer",
    "ytd-video-renderer",
    "ytd-compact-video-renderer",
    "ytd-grid-video-renderer",
    "yt-lockup-view-model"
  ].join(",");

  const OUTER_CARD_SELECTOR =
    "ytd-rich-item-renderer, ytd-video-renderer, ytd-compact-video-renderer, ytd-grid-video-renderer";

  function cleanText(node) {
    return (node?.textContent || "").replace(/\s+/g, " ").trim();
  }

  function extractYouTubeCard(el) {
    const link = el.querySelector(
      "a.yt-lockup-metadata-view-model__title, a.yt-lockup-metadata-view-model-wiz__title, " +
        'a#video-title-link, a#video-title, h3 a[href*="/watch"], a[href^="/shorts/"], a[href*="/watch"]'
    );
    const href = link?.getAttribute("href") || "";
    const titleEl =
      el.querySelector("#video-title") ||
      el.querySelector("a.yt-lockup-metadata-view-model__title") ||
      el.querySelector("a.yt-lockup-metadata-view-model-wiz__title") ||
      el.querySelector("h3 a") ||
      el.querySelector("h3 span") ||
      el.querySelector("h3");

    const title =
      cleanText(titleEl) ||
      link?.getAttribute("title")?.trim() ||
      link?.getAttribute("aria-label")?.trim() ||
      "";

    const isShort =
      href.startsWith("/shorts/") ||
      Boolean(el.querySelector('a[href^="/shorts/"], [overlay-style="SHORTS"]'));
    const isSponsored = Boolean(
      el.closest("ytd-ad-slot-renderer") ||
      el.querySelector("ytd-ad-slot-renderer, ad-badge-view-model, #ad-badge")
    );

    if (!title && !isShort && !isSponsored) return null;

    const authorEl = el.querySelector(
      "ytd-channel-name a, ytd-channel-name #text, #channel-name #text, " +
        ".yt-content-metadata-view-model__metadata-row a, " +
        ".yt-content-metadata-view-model-wiz__metadata-row a, " +
        ".yt-content-metadata-view-model__metadata-row span"
    );
    const author = cleanText(authorEl);

    const snippetEl = el.querySelector("#description-text, .metadata-snippet-text");
    const snippet = cleanText(snippetEl);

    const signature = `yt|${href}|${title}|${author}`;
    return {
      element: el,
      signature,
      sample: {
        platform: "youtube",
        url: href,
        title: title || (isShort ? "YouTube Short" : "Sponsored"),
        author,
        snippet,
        isShort,
        isReel: false,
        isExplore: false,
        isSponsored
      }
    };
  }

  function syncHomeBanner(policy) {
    const onHome = location.pathname === "/" || location.pathname === "";
    const browse = document.querySelector('ytd-browse[page-subtype="home"]');
    const existing = document.getElementById("sdns-yt-home-banner");

    if (!onHome || !policy.enabled || !policy.hideHomeFeed || !browse) {
      if (existing) existing.remove();
      return;
    }

    if (!existing) {
      const banner = document.createElement("div");
      banner.id = "sdns-yt-home-banner";
      banner.className = "sdns-home-focus-banner";

      const h2 = document.createElement("h2");
      h2.textContent = "SentinelDNS Study Mode — Home feed hidden";
      const p = document.createElement("p");
      p.textContent =
        "Algorithmic Home recommendations are hidden to prevent passive scrolling. Use the Search bar or Subscriptions for intentional lookups.";

      banner.append(h2, p);
      browse.prepend(banner);
    }
  }

  const youtubeAdapter = {
    getPageTag(loc) {
      if (loc.pathname === "/" || loc.pathname === "") return "yt-home";
      if (loc.pathname.startsWith("/shorts")) return "yt-shorts";
      if (loc.pathname.startsWith("/watch")) return "yt-watch";
      if (loc.pathname.startsWith("/results")) return "yt-search";
      return "yt-other";
    },

    getBlockedRouteReason(loc, policy) {
      if (policy.hideShorts && loc.pathname.startsWith("/shorts")) {
        return "shorts";
      }
      return null;
    },

    syncDecorations(policy) {
      syncHomeBanner(policy);
    },

    collectCards(root) {
      const out = [];
      for (const el of root.querySelectorAll(CARD_SELECTORS)) {
        if (el.tagName === "YT-LOCKUP-VIEW-MODEL" && el.closest(OUTER_CARD_SELECTOR)) {
          continue;
        }
        const card = extractYouTubeCard(el);
        if (card) out.push(card);
      }
      return out;
    }
  };

  globalThis.__SDNS_CONTENT.init(youtubeAdapter);
})();
