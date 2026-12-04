/**
 * Deterministic System 1 feature extraction matching extension/ml/train_system1.py.
 * Zero allocations beyond a fixed Float32Array(2056) and short token array.
 */
export const HASH_DIM = 2048;
export const STRUCT_DIM = 8;
export const TOTAL_DIM = HASH_DIM + STRUCT_DIM;

const FNV1A_OFFSET = 0x811c9dc5;
const FNV1A_PRIME = 0x01000193;
const UTF8 = new TextEncoder();

const CLICKBAIT_RE =
  /\b(you won'?t believe|wait for (it|the end)|watch till|gone wrong|prank|try not to laugh|mukbang|asmr|grwm|outfit check|tea spill|exposed|apology video|get rich|side hustle|100x|plot twist|zodiac|horoscope|gossip|celebrity|meme dump|memes?|compilation|storytime|drama|beef|roast|challenge|haul)\b/gi;

const STUDY_CUE_RE =
  /\b(lecture|tutorial|course|algorithm|architecture|internals|protocol|kernel|compiler|database|networking|security|cryptography|distributed|calculus|linear algebra|physics|chemistry|documentation|reference|cheat sheet|diagram|theorem|proof|benchmark|debugging|c\+\+|rust|python|typescript|linux|sql|tcp|dns|http|ebpf|wasm|kubernetes|docker|postgres|redis|git|fpga|verilog|mit|stanford)\b/gi;

export function fnv1a32(text) {
  let h = FNV1A_OFFSET;
  const bytes = UTF8.encode(text);
  for (let i = 0; i < bytes.length; i += 1) {
    h = Math.imul(h ^ bytes[i], FNV1A_PRIME) >>> 0;
  }
  return h;
}

export function tokenize(text) {
  return String(text || "")
    .toLowerCase()
    .match(/[a-z0-9][a-z0-9+#._-]*/g) || [];
}

function addHash(vec, key, value, contribMap) {
  const h = fnv1a32(key);
  const idx = h & (HASH_DIM - 1);
  const sign = (h >>> 11) & 1 ? -1.0 : 1.0;
  const delta = sign * value;
  vec[idx] += delta;
  if (contribMap && key.startsWith("w:")) {
    contribMap.push({ token: key.slice(2), idx, delta });
  }
}

function countChar(str, ch) {
  let count = 0;
  for (let i = 0; i < str.length; i += 1) {
    if (str[i] === ch) count += 1;
  }
  return count;
}

export function extractFeatures(sample, { trackTokens = false } = {}) {
  const vec = new Float32Array(TOTAL_DIM);
  const title = String(sample?.title || "");
  const author = String(sample?.author || "");
  const snippet = String(sample?.snippet || "");
  const platform = String(sample?.platform || "").toLowerCase();
  const contribTokens = trackTokens ? [] : null;

  const fieldSpecs = [
    [title, 1.5, true],
    [author, 1.0, false],
    [snippet, 0.9, true]
  ];

  for (const [text, weight, addCharGrams] of fieldSpecs) {
    const toks = tokenize(text);
    for (let i = 0; i < toks.length; i += 1) {
      const tok = toks[i];
      addHash(vec, `w:${tok}`, weight, contribTokens);
      if (i + 1 < toks.length) {
        addHash(vec, `b:${tok}_${toks[i + 1]}`, weight * 0.85, null);
      }
      if (addCharGrams && tok.length >= 4) {
        const padded = `<${tok}>`;
        for (let j = 0; j <= padded.length - 4; j += 1) {
          addHash(vec, `c:${padded.slice(j, j + 4)}`, weight * 0.25, null);
        }
      }
    }
  }

  if (platform) {
    addHash(vec, `p:${platform}`, 0.5, null);
  }

  const words = title.match(/[A-Za-z]{2,}/g) || [];
  let allCaps = 0;
  for (const w of words) {
    if (w === w.toUpperCase()) allCaps += 1;
  }
  const allCapsRatio = words.length ? allCaps / words.length : 0.0;
  const exclBurst = Math.min(countChar(title, "!") + countChar(snippet, "!"), 6) / 6.0;
  const questBurst = Math.min(countChar(title, "?") + countChar(snippet, "?"), 4) / 4.0;
  const combinedHashText = `${title} ${snippet}`;
  const hashtagCount = Math.min(countChar(combinedHashText, "#"), 6) / 6.0;
  const combined = `${title} ${author} ${snippet}`;
  const clickbaitHits = Math.min((combined.match(CLICKBAIT_RE) || []).length, 4) / 4.0;
  const studyHits = Math.min((combined.match(STUDY_CUE_RE) || []).length, 5) / 5.0;
  const isShortOrReel = sample?.isShort || sample?.isReel ? 1.0 : 0.0;
  const titleLenNorm = Math.min(title.length, 120) / 120.0;

  vec[HASH_DIM + 0] = allCapsRatio;
  vec[HASH_DIM + 1] = exclBurst;
  vec[HASH_DIM + 2] = questBurst;
  vec[HASH_DIM + 3] = hashtagCount;
  vec[HASH_DIM + 4] = clickbaitHits;
  vec[HASH_DIM + 5] = studyHits;
  vec[HASH_DIM + 6] = isShortOrReel;
  vec[HASH_DIM + 7] = titleLenNorm;

  let normSq = 0;
  for (let i = 0; i < HASH_DIM; i += 1) {
    normSq += vec[i] * vec[i];
  }
  const norm = Math.sqrt(normSq);
  if (norm > 1e-8) {
    const inv = 1.0 / norm;
    for (let i = 0; i < HASH_DIM; i += 1) {
      vec[i] *= inv;
    }
    if (contribTokens) {
      for (const item of contribTokens) item.delta *= inv;
    }
  }

  return { vec, contribTokens };
}
