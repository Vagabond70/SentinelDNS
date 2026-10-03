---
name: sentineldns-policy
description: Maintain the SentinelDNS policy file config/policies.yaml. Set study-only (default block) or security (default allow) mode, research and add allow/block rules with mandatory reasons, and verify with the bundled validator. Use when the user asks for study-only or focus-mode DNS, says block everything except X, wants X added to the blocklist, or asks to review policies.yaml. Do NOT use for the C++ core, the DNS server, running the agent, or config/example.yaml.
license: CC-BY-4.0
metadata:
  author: Lakshya Agarwal
  version: 1.1.0
---

# SentinelDNS Policy

Keep `config/policies.yaml` correct, minimal, and reviewable. Every change is a git diff reviewed by a human; the `reason` field is the audit trail.

## The file

Canonical format, nothing else is valid:

```yaml
# SentinelDNS policy
default: block            # allow | block — decision for domains no rule matches
rules:
  - action: allow
    pattern: khanacademy.org
    reason: Study site for math
  - action: allow
    pattern: assets.kastatic.org
    reason: Asset/API CDN required by khanacademy.org
```

`default` decides what happens to a query no rule matches:

- `default: block` — **study-only / focus mode**. Only explicitly allowed domains and their subdomains pass; everything else is blocked. `allow` rules are the work; a `block` rule is redundant here.
- `default: allow` — **security mode**. Known-bad domains are blocked; everything else passes. `block` rules are the work.

DNS filtering is domain-level, not URL-level: a site either passes whole or not at all. Strict allowlists also break pages unless the allowlist includes each study site's supporting infrastructure (CDNs, asset and API hosts, fonts). Research and add those as their own `allow` rules.

This is also the hard limit on any platform request. If the user asks for "developer things on YouTube", the only two available answers are the whole domain or none of it: SentinelDNS cannot allow a tutorial channel while blocking entertainment on the same domain. Say this plainly, offer whole-domain-or-block, and suggest the platform's own controls if they want within-site filtering.

## Essential-services baseline

Government and essential-service domains are allowlisted **first**, in every mode, and must
survive any mode change. Before writing a study, developer, or focus policy, confirm the
baseline is present and say which country it covers — these are country-specific
(`gov.in`, `gov.uk`, `gov.br`, `usa.gov`). A filter that blocks Aadhaar, tax filing, or UPI
is broken even if it blocks every distracting site correctly.

Two techniques matter here:

- **Suffix the whole zone when every host in it qualifies.** `gov.in` matches the apex and
  every subdomain, so one rule covers UIDAI, DigiLocker, Income Tax, GST, Passport, EPFO,
  and cybercrime. Prefer this over enumerating departments.
- **Never suffix a single label.** `sbi` or `com` would match that string anywhere in the
  tree; the validator rejects it for this reason.

Matching facts that shape what you write (implemented and tested in `core/src/policy_engine.cpp`):

- Matching is suffix-based: a pattern matches itself and every subdomain (`pattern == domain`, or `domain` ends in `.pattern`). An `allow` on `khanacademy.org` already covers `www.khanacademy.org`. There are no `*` wildcards — never write one.
- Longest pattern wins; ties resolve by listing order; `allow` overrides `block` at equal specificity.
- Matching is case-insensitive, so always store patterns lowercase.
- The file is the contract for the future host parser: `action` maps to the C++ `Decision`, `pattern` to `Policy::pattern`, and `reason` is carried as the rule's audit label so the pushed policy remains explainable.

## Instructions

### Step 1: Classify the request

- **Study-only from intent** — the user says something like "I only want content related to study". This is a setup task: research, propose an allowlist, set `default: block`.
- **Category/focus mode from intent** — the user says "I only want developer related things", "focus mode for writing", and so on. Same shape as study-only, with that category's canonical sites: set `default: block`, allowlist the category plus the essential-services baseline, and state which platforms stay blocked.
- **Switch mode** — replace the active allowlist for a different category. Say plainly that the previous category's rules are replaced, and that the previous version stays recoverable in git history.
- **Extend an existing allowlist** — a specific site or category is missing under `default: block`.
- **Security add** — a specific domain should be blocked under `default: allow`.
- **Audit** — inspect the current policy for over-blocking, gaps, duplicates, or stale reasons.
- **Ask** — is X blocked, or what would match X. Answer from the current file; do not edit.

### Step 2: Research (study-only and allowlist work)

For a study-only setup, the allowlist is the whole product. Research until you can defend each rule:

1. Confirm what the study domain actually is (owner, purpose) and whether it or a canonical site covers the stated subject. Prefer the canonical domain over look-alikes.
2. Map its supporting infrastructure: asset/CDN/API hosts it loads from (e.g. video streams, fonts, analytics that are required to function). A page whose assets are all blocked looks broken, not filtered.
3. Verify a domain serves study content before allowing it. If you cannot verify, do not add it — say so.
4. Keep the list narrow: allow the specific site and its required subdomains and support hosts, never a whole registry or every domain of a platform.
5. Resolve every candidate before adding it, and drop what does not resolve:

   ```sh
   python3 -c "import socket,sys; [socket.getaddrinfo(d,443) or print(d,'ok') for d in sys.argv[1:]]" DOMAIN...
   ```

   A dead rule is not harmless — it reads as protection that is not there. Note that a
   pattern may legitimately not resolve while its subdomains do (`githubusercontent.com`,
   `mdn.mozilla.net`): that is a valid suffix rule, so check the hosts you actually care
   about, not only the apex.

6. Include the essential-services baseline. Under a category mode it is what keeps the
   filter from breaking the user's real life, so it is not optional.

Use web research for verification and be skeptical of your own sources. In study-only mode the cost of a wrong `allow` is unfiltered content; the cost of a wrong `block` is a broken study site. Neither is acceptable without a reason.

### Step 3: Edit policies.yaml

One rule is three lines, in this exact order:

```yaml
  - action: allow
    pattern: khanacademy.org
    reason: Study site for math
```

Change an existing rule by editing it in place; do not add a look-alike rule beside it.

Guardrails (non-negotiable):

- `default` is always present and is exactly `allow` or `block`.
- Never emit a single-label pattern (no dot). A rule on `com` would match the entire DNS tree.
- Prefer the narrowest sufficient pattern. Widen to a base domain only when the whole domain shares one purpose.
- `action` is one of `allow`, `block`, `observe`.
- `pattern` is a lowercase ASCII DNS name; use punycode (`xn--`) for IDN; no trailing dot, no spaces, no wildcard, no scheme (no `https://`), no uppercase.
- `reason` is required and specific: name the source or purpose so a reviewer can re-derive the decision. Never write "added".

### Step 4: Verify

Run `python3 .opencode/skills/sentineldns-policy/scripts/validate_policies.py config/policies.yaml`. It must print the mode and rule summary and exit 0. Read the summary — it lists every rule, so you catch accidental edits yourself. Warnings (like a redundant `block` rule under `default: block`) must be resolved or consciously accepted.

### Step 5: Hand back a reviewable diff

Summarize one line per rule changed and state the mode, then paste the validator summary. The human reviews and merges. Do not claim anything was deployed: `policies.yaml` is read by the control-plane host and pushed to the core over IPC; nothing here touches a running server.

## Examples

### Example 1: Study-only setup from intent

User: "I only want content related to study"

1. Research: identify canonical study sites for the implied subjects and their supporting infrastructure.
2. Propose `default: block` plus an allowlist (study domains and required CDN/asset hosts, each with a reason).
3. Run the validator; expect the mode and every rule listed, exit 0.
4. Present the full allowlist as the diff. Note explicitly that this blocks everything not listed, including social media, and that `youtube.com` would be blocked entire (DNS is domain-level).

### Example 2: Add to an existing study allowlist

User: "also let me use khanacademy.org"

1. Check the current file for `khanacademy.org` or a broader allow rule; if present, report and stop.
2. Add the three-line rule and any required support hosts.
3. Validate, expect exit 0, report the added rule.

### Example 3: Security-mode block

User: "add ads.example.com to the blocklist" (when `default: allow`)

1. Verify the domain is not already covered; add a `block` rule with a concrete reason.
2. Validate, expect exit 0, report.

### Example 4: Refuse an unsafe rule

User: "block all of .com" or "allow youtube.com for study"

1. For `.com`, do not add it; a single-label suffix rule blocks or allows the entire DNS tree.
2. For a mixed-content site like `youtube.com`, explain that DNS cannot split study videos from entertainment on one domain — either the whole domain passes or it is blocked. Ask which is intended, or suggest a subject-specific alternative.

### Example 5: Category intent ("I only want developer related things")

1. Ask which country's government and essential services must never be blocked, and how to
   treat the platforms named. Do not guess: the baseline is country-specific and the
   platform answer changes the allowlist.
2. Research the category's canonical sites and their support hosts. For development this
   means more than the docs sites: package registries and their download hosts
   (`pypi.org` + `pythonhosted.org`, `crates.io` + `static.crates.io`,
   `registry.npmjs.org`), distribution mirrors (`deb.debian.org`, `archive.ubuntu.com`),
   and asset hosts that break pages when blocked (`sstatic.net`, `mdn.mozilla.net`).
   Without these the "developer mode" blocks `pip install` and `apt update`.
3. Resolve each candidate; drop what does not resolve and say so.
4. Write `default: block` with the essential-services baseline first, then the category.
5. Validate; expect exit 0 and every rule listed.
6. Present the mode, the baseline, the category, and **an explicit list of what stays
   blocked** — the blocked set is what the user actually needs to know about.

## Troubleshooting

- `missing top-level default` — the file must declare `default: allow` or `default: block`. Add it.
- `default: block requires at least one allow rule` — an empty allowlist with `default: block` blocks everything, including your DNS resolver's own needs. Add at least one allow rule deliberately.
- `rule for X is redundant under default: block` — a `block` rule adds nothing in study-only mode; remove it or keep it only as documentation and accept the warning.
- `pattern must contain a dot` — a single-label pattern was written and would over-match. Use the exact FQDN.
- `duplicate of earlier rule` — the same pattern and action already exist. Edit the earlier rule instead of re-adding.
- `conflict` — the same pattern has a different action. Decide which wins, then edit the existing rule.
- `unsupported line` or `unsupported YAML feature` — the validator implements this narrow schema, not full YAML. Fix the line to the flat three-field form; no anchors, no flow lists, no quoting.

## Validation script

`scripts/validate_policies.py` is the authoritative checker; it enforces every rule above. Run it after every edit. Read `scripts/validate_policies.py` only when a message does not explain itself.