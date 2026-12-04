(() => {
  function cleanText(node) {
    return (node?.textContent || "").replace(/\s+/g, " ").trim();
  }

  function extractInstagramArticle(article) {
    const link = article.querySelector('a[href*="/p/"], a[href*="/reel/"], a[href*="/reels/"]');
    const href = link?.getAttribute("href") || "";

    const headerAuthor = article.querySelector(
      'header a[href^="/"], a[role="link"] span, header span a'
    );
    const author = cleanText(headerAuthor);

    const captionCandidates = [];
    for (const span of article.querySelectorAll("h1, ul li span, div > span[dir='auto'], span[dir='auto']")) {
      const txt = cleanText(span);
      if (txt.length >= 10 && txt !== author && !captionCandidates.includes(txt)) {
        captionCandidates.push(txt);
      }
      if (captionCandidates.length >= 2) break;
    }
    if (captionCandidates.length === 0) {
      const imgAlt = article.querySelector("img[alt]")?.getAttribute("alt")?.trim() || "";
      if (imgAlt.length >= 10) {
        captionCandidates.push(imgAlt);
      }
    }

    const text = captionCandidates.join(" ");
    const title = text.slice(0, 140);
    const snippet = text.slice(140, 320);

    const isReel =
      href.includes("/reel/") ||
      href.includes("/reels/") ||
      Boolean(article.querySelector('a[href*="/reel/"], a[href*="/reels/"], [aria-label*="Reel" i]'));

    const articleLower = (article.textContent || "").slice(0, 400).toLowerCase();
    const isSponsored = articleLower.includes("sponsored");
    const isSuggested =
      articleLower.includes("suggested for you") ||
      articleLower.includes("because you watched") ||
      articleLower.includes("suggested post");

    if (!title && !author && !isReel && !isSponsored && !isSuggested) return null;

    const signature = `ig|${href}|${author}|${title}|${isReel ? "r" : ""}|${isSuggested ? "s" : ""}`;
    return {
      element: article,
      signature,
      sample: {
        platform: "instagram",
        url: href,
        title: title || (isReel ? "Instagram Reel" : author),
        author,
        snippet,
        isShort: false,
        isReel,
        isExplore: false,
        isSponsored,
        isSuggested
      }
    };
  }

  const instagramAdapter = {
    getPageTag(loc) {
      if (loc.pathname.startsWith("/reels") || loc.pathname.startsWith("/reel/")) return "ig-reels";
      if (loc.pathname.startsWith("/explore")) return "ig-explore";
      if (loc.pathname.startsWith("/direct")) return "ig-direct";
      if (loc.pathname === "/" || loc.pathname === "") return "ig-home";
      return "ig-other";
    },

    getBlockedRouteReason(loc, policy) {
      if (policy.hideReels && (loc.pathname.startsWith("/reels") || loc.pathname.startsWith("/reel/"))) {
        return "reels";
      }
      if (policy.hideExplore && loc.pathname.startsWith("/explore")) {
        return "explore";
      }
      return null;
    },

    collectCards(root) {
      const out = [];
      for (const article of root.querySelectorAll("article")) {
        const card = extractInstagramArticle(article);
        if (card) out.push(card);
      }
      return out;
    }
  };

  globalThis.__SDNS_CONTENT.init(instagramAdapter);
})();
