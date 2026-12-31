#!/usr/bin/env python3
"""Builds the Noise Division website into docs/.

    python scripts/site/build.py

Writes docs/index.html, docs/plugins/<name>/index.html, docs/contact/, docs/donate/, docs/404.html
and docs/sitemap.xml from the text in content.py. The look lives in docs/assets/site.css and the
settings (GitHub repository, donation links, download file names) in docs/assets/site.js.
Run manuals.py afterwards to rebuild the PDF manuals, and og.py for the social preview images.
"""
import datetime
import hashlib
import html
import json
import os
import re
import pathlib

from content import (SITE, PLUGINS, INSTALL_WIN, INSTALL_MAC, REQUIREMENTS, DAW_RESCAN, TROUBLE_COMMON, FAQ, for_plugin, JOBS, LEGACY, LEGACY_NOTE, LEGACY_TAG, SEO)

# before/after audio, written by tools/render/demos.py (pages build without it, just with no player)
_demos_file = pathlib.Path(__file__).resolve().parent / "demos.json"
DEMOS = json.loads(_demos_file.read_text()) if _demos_file.exists() else {"clips": [], "plugins": {}}
# the video demos (tools/render/video/videos.py): the plugin's window and its sound, with a slider through five passes
_videos_file = pathlib.Path(__file__).resolve().parent / "videos.json"
VIDEOS = json.loads(_videos_file.read_text()) if _videos_file.exists() else {}
# the code signing policy's first box. Once SignPath Foundation has accepted the project, and the files are signed, use:
#   Free code signing provided by <a href="https://about.signpath.io/">SignPath.io</a>, certificate by <a href="https://signpath.org/">SignPath Foundation</a>.
SIGNING_STATUS = ('The files are not signed with a certificate yet, so Windows can warn about the downloaded VITALS and DECANT apps, and macOS about the installers. '
                  'The VITALS and DECANT apps in the Microsoft Store are signed by Microsoft. What to do about a warning is in the <a href="../contact/#faq">FAQ</a>.')
# a sample and what was made from it, one player each (BACKDRAFT)
SAMPLES = json.loads((pathlib.Path(__file__).resolve().parent / "samples.json").read_text())

ROOT = pathlib.Path(__file__).resolve().parents[2]
DOCS = ROOT / "docs"
URL = SITE["url"].rstrip("/")
TODAY = datetime.date.today().isoformat()


def preset_count(p):
    """How many presets the plugin has: the number the note starts with ("16 presets ..."), when the list shows groups."""
    import re as _re
    m = _re.match(r"\s*(\d+) presets", p.get("presets_note", ""))
    return int(m.group(1)) if m else len(p["presets"])

def esc(s):
    return html.escape(s, quote=True)


def strip_tags(s):
    import re
    return html.unescape(re.sub(r"<[^>]+>", "", s))


def asset_version(name):
    return hashlib.sha1((DOCS / "assets" / name).read_bytes()).hexdigest()[:8]


CSS_V, JS_V = asset_version("site.css"), asset_version("site.js")


def manual_file(p):
    return f"{p['name']}-User-Manual.pdf"


# ------------------------------------------------------------------ icons
ICON_WIN = '<svg width="15" height="15" viewBox="0 0 16 16" aria-hidden="true"><path d="M1 2.6 6.6 1.8v5.5H1zM7.4 1.7 15 .6v6.7H7.4zM1 8.1h5.6v5.5L1 12.8zM7.4 8.1H15v6.8l-7.6-1.1z" fill="currentColor"/></svg>'
ICON_MAC = '<svg width="14" height="16" viewBox="0 0 14 16" aria-hidden="true"><path d="M11.6 8.5c0-2 1.6-2.9 1.7-3-1-1.4-2.4-1.6-2.9-1.6-1.2-.1-2.4.7-3 .7s-1.6-.7-2.6-.7C3.4 4 2.1 4.8 1.4 6c-1.5 2.6-.4 6.4 1.1 8.5.7 1 1.5 2.2 2.6 2.1 1-.1 1.4-.7 2.7-.7s1.6.7 2.7.6c1.1 0 1.8-1 2.5-2.1.8-1.2 1.1-2.3 1.1-2.4 0 0-2.5-.9-2.5-3.5zM9.6 2.5c.6-.7 1-1.6.9-2.5-.8 0-1.8.5-2.4 1.2-.5.6-1 1.6-.9 2.5.9.1 1.8-.5 2.4-1.2z" fill="currentColor"/></svg>'
ICON_PDF = '<svg width="16" height="18" viewBox="0 0 16 18" aria-hidden="true"><path d="M2 1h8l4 4v12H2z" fill="none" stroke="currentColor" stroke-width="1.5"/><path d="M10 1v4h4" fill="none" stroke="currentColor" stroke-width="1.5"/><path d="M8 7.5v6m-2.5-2.5L8 13.5l2.5-2.5" fill="none" stroke="currentColor" stroke-width="1.5"/></svg>'
ICON_DOWN = '<svg width="10" height="7" viewBox="0 0 10 7" aria-hidden="true"><path d="M1 1.5 5 5.5l4-4" fill="none" stroke="currentColor" stroke-width="1.6"/></svg>'
LOGO = '<svg width="34" height="14" viewBox="0 0 34 14" aria-hidden="true"><line x1="0" y1="7" x2="9" y2="7" stroke="#777a82" stroke-width="1.6"/><rect x="9" y="1.5" width="16" height="11" fill="none" stroke="#c6c8cc" stroke-width="1.6"/><line x1="9" y1="7" x2="25" y2="7" stroke="#ff3038" stroke-width="1.8"/><line x1="25" y1="7" x2="34" y2="7" stroke="#777a82" stroke-width="1.6"/></svg>'
FAVICON = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Crect width='32' height='32' rx='6' fill='%23111214'/%3E%3Crect x='8' y='11' width='16' height='10' fill='none' stroke='%23c6c8cc' stroke-width='2'/%3E%3Cline x1='2' y1='16' x2='30' y2='16' stroke='%23ff3038' stroke-width='2.4'/%3E%3C/svg%3E"


# ------------------------------------------------------------------ page frame
def head(R, *, title, desc, path, image, image_w=1200, image_h=630, ld=None, og_type="website", accent=None):
    url = f"{URL}/{path}"
    ld_html = ""
    if ld:
        ld_html = '<script type="application/ld+json">\n' + json.dumps(ld, indent=1, ensure_ascii=False) + "\n</script>\n"
    style = ""
    if accent:
        r, g, b = (int(accent[i:i + 2], 16) / 255 for i in (1, 3, 5))
        on = "#0c0d0f" if 0.2126 * r + 0.7152 * g + 0.0722 * b > 0.45 else "#ffffff"   # text on an accent background
        style = f'<style>:root {{ --accent: {accent}; --on-accent: {on}; }}</style>\n'
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>{esc(title)}</title>
<meta name="description" content="{esc(desc)}">
<link rel="canonical" href="{url}">
<meta name="robots" content="max-image-preview:large">
<meta name="theme-color" content="#0c0d0f">
<meta property="og:type" content="{og_type}">
<meta property="og:site_name" content="Noise Division">
<meta property="og:title" content="{esc(title)}">
<meta property="og:description" content="{esc(desc)}">
<meta property="og:url" content="{url}">
<meta property="og:image" content="{URL}/{image}">
<meta property="og:image:width" content="{image_w}">
<meta property="og:image:height" content="{image_h}">
<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:title" content="{esc(title)}">
<meta name="twitter:description" content="{esc(desc)}">
<meta name="twitter:image" content="{URL}/{image}">
<link rel="icon" href="/favicon.ico" sizes="48x48">
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<link rel="icon" href="/icon-192.png" type="image/png" sizes="192x192">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="manifest" href="/site.webmanifest">
<link rel="preload" href="{R}assets/fonts/chakra-petch-bold.woff2" as="font" type="font/woff2" crossorigin>
<link rel="preload" href="{R}assets/fonts/montserrat-var.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="{R}assets/site.css?v={CSS_V}">
{style}{ld_html}</head>
"""


# where each section of the plugins goes, column by column (any section not named here goes to the last column)
DRAWER_COLS = [["Loudness", "One knob", "Drums"], ["Heat", "Balance", "Tone"], ["Low end", "Space", "Metering"]]
FOOTER_COLS = [["Loudness", "One knob"], ["Drums", "Heat"], ["Balance", "Tone"], ["Low end", "Space", "Metering"]]


def in_columns(secs, cols, cls):
    """secs: [(job, html)] in JOBS order -> one <div class=cls> per column, with its sections in the order given."""
    placed = {j for col in cols for j in col}
    out = [[h for name in col for j, h in secs if j == name] for col in cols]
    out[-1] += [h for j, h in secs if j not in placed]
    return "".join(f'<div class="{cls}">{"".join(c)}</div>' for c in out if c)


def header(R, current=None):
    # the drawer: the plugins in the home page's sections (JOBS), each plugin once, in its first section
    by_slug = {p["slug"]: p for p in PLUGINS}; seen = set(); items = []
    for job, _heading, _lead, colour, entries in JOBS:
        links = []
        for e in entries:
            q = by_slug.get(e[0])
            if q is None or q["slug"] in seen:
                continue
            seen.add(q["slug"]); cur = ' aria-current="page"' if current == q["slug"] else ""
            links.append(f'<a href="{R}plugins/{q["slug"]}/" style="--c:{q["accent"]}"{cur}><span class="n">{q["name"]}</span><span class="k">{esc(q["kind"])}</span></a>')
        if links:
            items.append((job, f'<div class="dd-sec" style="--jc:{colour}"><p class="dd-h">{esc(job)}</p>{"".join(links)}</div>'))
    items = [f'<div class="dd-cols">{in_columns(items, DRAWER_COLS, "dd-col")}</div>', f'<a class="all" href="{R}#plugins">All plugins <span aria-hidden="true">→</span></a>',
             f'<a class="all wf-dd" href="{R}workflows/">Mastering workflows <span aria-hidden="true">→</span></a>']   # (in the drawer only where the bar has no room for it)
    is_plugin = current in [p["slug"] for p in PLUGINS]
    cur = lambda k: ' aria-current="page"' if current == k else ""
    return f"""<body data-page="{current or 'page'}">
<a class="skip" href="#main">Skip to content</a>
<header class="top">
  <div class="wrap">
    <a class="brand" href="{R or './'}" aria-label="Noise Division home">{LOGO} NOISE <b>DIVISION</b></a>
    <nav class="links" aria-label="Main">
      <div class="dd">
        <button class="dd-btn" type="button" aria-expanded="false" aria-controls="dd-plugins"{' data-current' if is_plugin else ''}>Plugins {ICON_DOWN}</button>
        <div class="dd-panel" id="dd-plugins">
          {chr(10).join('          ' + i for i in items).strip()}
        </div>
      </div>
      <a class="wf" href="{R}workflows/"{cur('workflows')}>Workflows</a>
      <a href="{R}contact/"{cur('contact')}>Contact</a>
      <a class="hot" href="{R}donate/"{cur('donate')}>Donate</a>
    </nav>
  </div>
</header>
"""


def footer(R):
    # the plugins in the home page's sections (JOBS), as in the header's drawer
    by_slug = {p["slug"]: p for p in PLUGINS}; seen = set(); secs = []
    for job, _heading, _lead, colour, entries in JOBS:
        li = []
        for e in entries:
            q = by_slug.get(e[0])
            if q is None or q["slug"] in seen:
                continue
            seen.add(q["slug"]); li.append(f'<li><a href="{R}plugins/{q["slug"]}/" style="--c:{q["accent"]}">{q["name"]}</a></li>')
        if li:
            secs.append((job, f'<div class="f-sec" style="--jc:{colour}"><h3>{esc(job)}</h3><ul>{"".join(li)}</ul></div>'))
    links = "        " + in_columns(secs, FOOTER_COLS, "f-col")
    return f"""<footer>
  <div class="wrap">
    <div class="about">
      <a class="brand" href="{R or './'}">NOISE <b>DIVISION</b></a>
      <p>Free VST3 and AU plugins for Windows and macOS. Free to use in commercial and personal music. Open source under the GNU AGPL v3.</p>
      <p>© {SITE['year']} Noise Division</p>
    </div>
    <div class="f-plugins">
      <h2>Plugins</h2>
      <div class="f-secs">
{links}
      </div>
    </div>
    <div>
      <h2>Noise Division</h2>
      <ul>
        <li><a href="{R}workflows/">Mastering workflows</a></li>
        <li><a href="{R}contact/">Contact</a></li>
        <li><a href="{R}donate/">Donate</a></li>
        <li><a href="{R}legacy/">Legacy plugins</a></li>
        <li><a href="https://github.com/noisedivision/noisedivision">Source code</a></li>
        <li><a href="{R}code-signing-policy/">Code signing policy</a></li>
        <li><a href="mailto:{SITE['email']}">{SITE['email']}</a></li>
      </ul>
    </div>
  </div>
</footer>
<script src="{R}assets/site.js?v={JS_V}" defer></script>
</body>
</html>
"""


def download_buttons(p):
    t = p["title"]
    return f"""<div class="ctas">
          <a class="btn primary" href="#" data-download="{p['slug']}" data-os="win">{ICON_WIN} {t} for Windows</a>
          <a class="btn mac" href="#" data-download="{p['slug']}" data-os="mac">{ICON_MAC} {t} for <span class="kc">macOS</span></a>
        </div>"""


def store_link(p):
    """The app in the Microsoft Store (VITALS and DECANT): under the plugin's downloads."""
    if not p.get("store"): return ""
    return f'<div class="store"><a class="store-btn" href="{p["store"]}" target="_blank" rel="noopener" data-store="{p["name"]}">Get the app from Microsoft Store <span aria-hidden="true">→</span></a><p>Just the Windows app, free and signed by Microsoft. For your DAW, use the download above.</p></div>'


DL_NOTE = "Free · Windows: .zip with the VST3 and the app · macOS: installer with AU, VST3 and the app, for Apple Silicon and Intel"


def suite_block(R, words):
    """The full suite: every plugin in one download (home page, #suite)."""
    names = "".join(f'<li><a href="{R}plugins/{p["slug"]}/">{p["name"]}</a></li>' for p in PLUGINS)
    return f"""<section class="suite" id="suite" aria-labelledby="su-title" style="scroll-margin-top:62px">
    <div class="wrap">
      <div class="txt">
        <p class="label" style="color:var(--orange)">The full suite</p>
        <h2 id="su-title">All {words.lower()} in one download</h2>
        <p>Every Noise Division plugin at once. On Windows, one .zip with a folder per plugin. On <span class="kc">macOS</span>, one installer; click Customize in it to leave any plugin out.</p>
        <ul class="suite-list" aria-label="Included">{names}</ul>
      </div>
      <div class="suite-dl">
        <div class="ctas">
          <a class="btn primary" href="#" data-download="suite" data-os="win">{ICON_WIN} Suite for Windows</a>
          <a class="btn mac" href="#" data-download="suite" data-os="mac">{ICON_MAC} Suite for <span class="kc">macOS</span></a>
        </div>
        <p class="dl-note" data-note="suite">Free · Windows: VST3 and the apps · macOS: AU, VST3 and the apps, Apple Silicon and Intel</p>
      </div>
    </div>
  </section>"""


def donate_block(R, slim=False, heading="h2"):
    return f"""<section class="donate{' slim' if slim else ''}" aria-labelledby="do-title">
    <div class="wrap">
      <div class="txt">
        <p class="label" style="color:var(--orange)">Support</p>
        <{heading} id="do-title">Keep the plugins free</{heading}>
        <p>Everything here is free and stays free. If a plugin made it into your tracks and you want to say thanks, a donation pays for the time that goes into new plugins and updates.</p>
      </div>
      <div>
        <div class="donate-options">
          <a class="donate-option beer" href="#" data-donate="bmc"><span><strong>Buy me a beer <span class="emoji" aria-hidden="true">🍺</span></strong><span>On Buy Me a Coffee: one beer, a round, or monthly</span></span><span class="go">Cheers →</span></a>
          <a class="donate-option paypal" href="#" data-donate="paypal"><span><strong>PayPal</strong><span>Send any amount directly</span></span><span class="go">Donate →</span></a>
          <a class="donate-option paypal" href="#" data-donate="stripe" hidden><span><strong>Card or SEPA</strong><span>A tip for the plugins, by card or from your bank account. No account needed</span></span><span class="go">Tip →</span></a>
        </div>
        <p class="donate-msg" id="donate-msg" role="status" aria-live="polite"></p>
      </div>
    </div>
  </section>"""


def card(R, p, small=False):
    tags = "" if small else '<div class="chips">' + "".join(f'<span class="chip">{esc(t)}</span>' for t in p["tags"]) + "</div>"
    desc = "" if small else f'<p class="desc">{esc(p["card"])}</p>'
    if not small and p.get("badge"):
        tags = f'<p class="badge-new">{esc(p["badge"])}</p>' + tags
    tags += "" if small else '<span class="more" aria-hidden="true">Details →</span>'
    h = "h3"
    return f"""<article class="card" style="--c:{p['accent']}">
          <div class="stage"><img src="{R}img/{p['img']}" alt="" width="{p['w']}" height="{p['h']}" loading="lazy" decoding="async"></div>
          <div class="body">
            <p class="label kind">{esc(p.get('tagline', p['kind']))}</p>
            <{h}><a href="{R}plugins/{p['slug']}/">{p['name']}</a></{h}>
            {desc}
            {tags}
          </div>
        </article>"""


def software_ld(p, standalone=True):
    d = {
        "@type": "SoftwareApplication",
        "name": p["name"],
        "url": f"{URL}/plugins/{p['slug']}/",
        "description": strip_tags(p["card"]),
        "applicationCategory": "MultimediaApplication",
        "applicationSubCategory": f"Audio plugin ({p['kind']})",
        "operatingSystem": "Windows, macOS",
        "softwareVersion": p.get("version", SITE["version"]),
        "image": f"{URL}/img/{p['img']}",
        "author": {"@id": f"{URL}/#org"},
        "offers": {"@type": "Offer", "price": "0", "priceCurrency": "EUR"},
    }
    if standalone:
        d["@context"] = "https://schema.org"
    return d


ORG = {
    "@type": "Organization",
    "@id": f"{URL}/#org",
    "name": "Noise Division",
    "url": f"{URL}/",
    "email": SITE["email"],
    "logo": {"@type": "ImageObject", "url": f"{URL}/icon-512.png", "width": 512, "height": 512},   # (square: what search engines show as the logo)
    "sameAs": ["https://github.com/NoiseDivision/noisedivision"],
}


def write(path, text):
    f = DOCS / path
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_text(text, encoding="utf-8")
    print("wrote", f.relative_to(ROOT))


# ------------------------------------------------------------------ home
def jobs_sec(R):
    # the plugins by job: one screen stays pinned while the page scrolls through the jobs, and inside each job through its
    # plugins one by one (site.js sets the section's height and picks what's on). Without JS / with reduced motion: see site.css
    by = {p["slug"]: p for p in PLUGINS}
    listed = [it[0] for *_, items in JOBS for it in items if len(it) == 2]   # extra screens (longer rows) don't count
    missing = [p["slug"] for p in PLUGINS if p["slug"] not in listed]
    assert not missing and len(listed) == len(set(listed)), f"content.JOBS: every plugin once; missing {missing}"
    def row(it):   # (name, kind, line, link, picture, w, h, accent) of one row
        s, line = it[0], it[1]; p = by[s]
        if len(it) == 2:
            return p["name"], p["kind"], line, f"{R}plugins/{s}/", f"{R}img/{p['img']}", p["w"], p["h"], p["accent"], f"Open {p['name']} →"
        name, img, w, h, anchor = it[2:]
        return name, f"{p['name']} view", line, f"{R}plugins/{s}/#{anchor}", f"{R}img/{img}", w, h, p["accent"], f"See it on {p['name']}'s page →"
    n, arts = len(JOBS), []
    for i, (job, title, lead, col, items) in enumerate(JOBS):
        rs = [row(it) for it in items]
        rows = "".join(
            f'<li style="--c:{acc}"><button type="button" class="ch-pick"><b>{name}</b><span class="kind">{esc(kind)}</span></button><p class="txt">{esc(line)} <a href="{link}">{more}</a></p></li>'
            for name, kind, line, link, _, _, _, acc, more in rs)
        imgs = "".join(
            f'<img src="{img}" alt="{name}" width="{w}" height="{h}" loading="lazy" decoding="async" style="--c:{acc}">'
            for name, _, _, _, img, w, h, acc, _ in rs)
        arts.append(f"""        <article class="ch" style="--cc:{col}" data-n="{len(items)}">
          <div class="ch-txt"><p class="ch-k"><span>{i + 1:02d}</span> / {n:02d} · {job}</p><h2>{title}</h2><p class="ch-lead">{lead}</p><ol class="ch-list">{rows}</ol></div>
          <div class="ch-stage">{imgs}</div>
        </article>""")
    nav = "".join(f'<button type="button" style="--cc:{col}"><i></i><span><b>{i + 1:02d}</b>{job}</span></button>' for i, (job, _, _, col, _) in enumerate(JOBS))
    body = "\n".join(arts)
    return f"""<section class="chapters" aria-label="The plugins by job" style="--jobs:{n}">
    <div class="ch-pin">
      <div class="ch-glow"></div>
      <a class="ch-skip" href="#plugins">Skip to all plugins <span aria-hidden="true">↓</span></a>
      <nav class="ch-nav" aria-label="Jobs">{nav}</nav>
      <div class="ch-wrap">
{body}
      </div>
    </div>
  </section>"""


def build_home():
    R = ""
    n = len(PLUGINS)
    words = {6: "Six", 7: "Seven", 8: "Eight", 9: "Nine", 10: "Ten"}.get(n, str(n))
    ld = {"@context": "https://schema.org", "@graph": [
        ORG,
        {"@type": "WebSite", "@id": f"{URL}/#site", "name": "Noise Division", "url": f"{URL}/", "publisher": {"@id": f"{URL}/#org"},
         "description": f"{words} free VST3 and AU plugins for mixing and mastering, for Windows and macOS."},
        {"@type": "ItemList", "name": "Noise Division plugins", "itemListElement": [
            {"@type": "ListItem", "position": i + 1, "url": f"{URL}/plugins/{p['slug']}/", "name": p["name"]} for i, p in enumerate(PLUGINS)]},
    ]}
    by = {p["slug"]: p for p in PLUGINS}
    cards = "\n        ".join(card(R, p) for p in PLUGINS)
    page = head(R, title="Noise Division: Free VST3 & AU Plugins for Windows & Mac",
                # short, in plain words: search engines show about 155 characters, and skip a description that reads like a list
                desc=f"{words} free VST3 and AU plugins for mixing and mastering: compressors, EQ, distortion, delay, reverb, modulation and more. Windows and macOS, no account.",
                path="", image="img/share.jpg", ld=ld)
    # the home page's scroll motion: mark <html> before anything draws (site.js takes it off again if it can't run)
    page = page.replace("</head>", '<script>document.documentElement.classList.add("m")</script>\n</head>', 1)
    page += header(R, "home")
    page += f"""
<main id="main">
  <section class="hero">
    <div class="wrap">
      <div>
        <p class="label">Audio plugins · Free to download</p>
        <h1><span class="line">Loud tools.</span><br><span class="line heat">Zero price.</span></h1>
        <p class="lede">{words} free VST3 and AU plugins for producers who push their mixes hard. For Windows and Mac, no account, no catch.</p>
        <div class="chips">
          <span class="chip">VST3 · AU</span>
          <span class="chip">Windows &amp; <span class="kc">macOS</span></span>
          <span class="chip free">Free</span>
        </div>
        <div class="ctas">
          <a class="btn primary" href="#plugins">Browse the plugins</a>
          <a class="btn ghost" href="#suite">Download all {n}</a>
        </div>
      </div>
      <div class="stack" aria-hidden="true">
        <img class="s-1" src="img/{by['snapline']['img']}" alt="" width="{by['snapline']['w']}" height="{by['snapline']['h']}">
        <img class="s-2" src="img/{by['peakslayer']['img']}" alt="" width="{by['peakslayer']['w']}" height="{by['peakslayer']['h']}">
        <img class="s-3" src="img/{by['chainr']['img']}" alt="" width="{by['chainr']['w']}" height="{by['chainr']['h']}">
      </div>
    </div>
  </section>

  {jobs_sec(R)}

  <section class="grid-sec" id="plugins" aria-labelledby="pl-title" style="scroll-margin-top:62px">
    <div class="wrap">
      <div class="section-head">
        <div>
          <p class="label">The plugins</p>
          <h2 id="pl-title">Pick your weapon</h2>
        </div>
        <p>Each plugin has its own page with the full details, the downloads and a PDF user manual.</p>
      </div>
      <div class="cards">
        {cards}
      </div>
    </div>
  </section>

  {suite_block(R, words)}

  <section class="facts" aria-label="What you get">
    <div class="wrap">
      <div class="f"><h3>Free, for real</h3><p>No account, no licence key, no trial. Use them in commercial and personal music.</p></div>
      <div class="f"><h3>Windows &amp; <span class="kc">macOS</span></h3><p>VST3 on Windows; AU and VST3 on Mac, Apple Silicon and Intel. VITALS and DECANT are standalone apps too.</p></div>
      <div class="f"><h3>Full manuals</h3><p>Every plugin comes with a PDF manual covering every control, mode and preset.</p></div>
    </div>
  </section>

  {donate_block(R, slim=True)}
</main>

"""
    page += footer(R)
    write("index.html", page)


# ------------------------------------------------------------------ plugin pages
def ctl_rows(rows):
    out = []
    for name, rng, desc in rows:
        out.append(f'<div class="ctl"><span class="n">{name}</span><span class="r">{esc(rng) if rng else ""}</span><p class="d">{desc}</p></div>')
    return "\n            ".join(out)


ICON_PLAY = '<svg class="i-play" width="18" height="20" viewBox="0 0 18 20" aria-hidden="true"><path d="M2 1.5v17L17 10z" fill="currentColor"/></svg><svg class="i-pause" width="16" height="18" viewBox="0 0 16 18" aria-hidden="true"><path d="M2 1h4v16H2zM10 1h4v16h-4z" fill="currentColor"/></svg>'


def listen_section(R, p, demo):
    if not demo:
        return ""
    clips = [c for c in DEMOS["clips"] if c["id"] in demo["clips"]]
    tabs = "".join(
        f'<button type="button" role="tab" aria-selected="{"true" if i == 0 else "false"}" data-clip="{c["id"]}">{esc(c["label"])}</button>'
        for i, c in enumerate(clips))
    data = {"plugin": p["slug"], "base": f"{R}audio/", "keepLevel": demo["keepLevel"],
            "clips": [dict(id=c["id"], label=c["label"], **demo["clips"][c["id"]]) for c in clips]}
    first = demo["clips"][clips[0]["id"]]
    match = ""
    if demo["keepLevel"]:
        match = '<label class="ab-match"><input type="checkbox"> Match loudness</label>'
    lead = ("Bounced from a real session. 808: a kick and an 808, with Kick -> 808 and the Punch-Through Long shape, and with the 808 Tail preset (BAND on FULL). "
            "Mix: a whole song, with CHAINR on the bass bus. AUDIO is the Default preset with the kick on its sidechain; "
            "MAP is the Drum Bus Map preset with the drum bus and the bass bus bounced and loaded, so every kick and snare gets its own duck. "
            "Tick Match loudness to compare at equal volume."
            if p["slug"] == "chainr" else
            "Bounced from a real session. Lead: a synth lead with a little IGNITE and HEAT and BURN at +3 dB, for level. "
            "Mix: a whole track through FLASHOVER, gently: a touch of HEAT with TILT toward bright, and no BURN. "
            "The level change is real here; tick Match loudness to compare at equal volume."
            if p["slug"] == "flashover" else
            "One mix, through TARE's own engine. The first tab is the preset WIDER, BASS IN THE MIDDLE; the others are what the MONITOR buttons and BASS MONO's HEAR let you hear while you check a mix. Their level change is real (DIM is meant to be 12 dB quieter); tick Match loudness to compare the preset at equal volume."
            if p["slug"] == "tare" else
            "Same clips on every plugin page. The level change is real here, since loudness is what it's for; tick Match loudness to compare at equal volume."
            if demo["keepLevel"] else
            "Same clips on every plugin page. Before and after play at the same loudness, so you hear the character, not a volume jump.")
    return f"""
  <section class="sec listen" id="listen" aria-labelledby="ls-title">
    <div class="wrap">
      <p class="label">Hear it</p>
      <h2 id="ls-title">Before and after</h2>
      <p class="lead">{lead}</p>
      <div class="ab" data-side="before">
        <div class="ab-tabs" role="tablist" aria-label="Sample">{tabs}</div>
        <div class="ab-main">
          <button class="ab-play" type="button" aria-label="Play">{ICON_PLAY}</button>
          <div class="ab-wave" role="slider" tabindex="0" aria-label="Position" aria-valuemin="0" aria-valuemax="100" aria-valuenow="0"><canvas></canvas></div>
          <div class="ab-switch" role="group" aria-label="Before or after">
            <button type="button" data-side="before" aria-pressed="true">Before</button>
            <button type="button" data-side="after" aria-pressed="false">After</button>
          </div>
        </div>
        <div class="ab-foot">
          <span class="ab-setting">{esc(first["setting"])}</span>
          <span class="ab-level"></span>
          {match}
          <span class="ab-hint">Press <kbd>B</kbd> to flip</span>
        </div>
        <script type="application/json" class="ab-data">{json.dumps(data, separators=(",", ":"))}</script>
      </div>
    </div>
  </section>
"""


def samples_section(R, p, groups):
    """A sample and what the plugin made from it, each with its own play button (BACKDRAFT). Data: samples.json"""
    out = ""
    for g in groups:
        rows = ""
        for i, x in enumerate(g["rows"]):
            n = len(x["peaks"])
            d = "".join(f"M{k * 4 + 1.5:g} {30 - max(1, v * 28):.1f}V{30 + max(1, v * 28):.1f}" for k, v in enumerate(x["peaks"]))
            wave = f'<svg viewBox="0 0 {n * 4} 60" preserveAspectRatio="none" aria-hidden="true"><path d="{d}"/></svg>'
            drop = f'<i class="mk-drop" style="left:{100 * x["drop"]:.2f}%"><span>Drop</span></i>' if x.get("drop") else ""
            rows += f"""
          <li class="mk-row{' src' if i == 0 else ''}" data-dur="{x["dur"]}">
            <button class="mk-play" type="button" aria-label="Play {esc(g["name"].lower())}: {esc(x["label"].lower())}">{ICON_PLAY}</button>
            <div class="mk-txt"><b>{esc(x["label"])}</b><span>{x["dur"]:.1f} s</span></div>
            <div class="mk-wave" data-src="{R}audio/{p["slug"]}/{x["file"]}">{wave}<div class="mk-on">{wave}</div>{drop}</div>
          </li>"""
        out += f"""
        <div class="mk-group">
          <h3>{esc(g["name"])}</h3>
          <p>{esc(g["what"])}</p>
          <ol class="mk-list">{rows}
          </ol>
        </div>"""
    return f"""
  <section class="sec listen" id="listen" aria-labelledby="ls-title">
    <div class="wrap">
      <p class="label">Hear it</p>
      <h2 id="ls-title">One sample in, a whole build out</h2>
      <p class="lead">{esc(p["listen_lead"])}</p>
      <div class="mk">{out}
      </div>
    </div>
  </section>
"""


def video_section(R, p, v):
    """BEFORE / AFTER with the plugin's own window playing along, and a slider through the passes it was bounced at."""
    tabs = "".join(
        f'<button type="button" role="tab" aria-selected="{"true" if i == 0 else "false"}" data-clip="{i}">{esc(c["label"])}</button>'
        for i, c in enumerate(v["clips"]))
    first = v["clips"][0]
    base = f'{R}video/demos/{p["slug"]}/'
    data = {"base": base, "keepLevel": v["keepLevel"], "name": p["name"], "clips": v["clips"], "matchOn": v.get("matchOn", False)}
    match = (f'<label class="ab-match"><input type="checkbox"{" checked" if v.get("matchOn") else ""}> Match loudness</label>' if v["keepLevel"] else "")
    return f"""
  <section class="sec listen" id="listen" aria-labelledby="ls-title">
    <div class="wrap">
      <p class="label">Hear it, see it</p>
      <h2 id="ls-title">Before and after</h2>
      <p class="lead">{esc(v["lead"])}</p>
      <div class="vd" data-side="before">
        {f'<div class="ab-tabs" role="tablist" aria-label="Sample">{tabs}</div>' if len(v["clips"]) > 1 else ""}
        <div class="vd-screen" style="aspect-ratio:{first["w"]}/{first["h"]}">
          <img class="vd-poster" src="{base}{first["id"]}/poster.jpg" alt="{esc(p["name"])} playing the {esc(first["label"].lower())} clip" width="{first["w"]}" height="{first["h"]}" loading="lazy">
          <span class="vd-badge">Before · plugin off</span>
          <button class="vd-big" type="button" aria-label="Play">{ICON_PLAY}</button>
          <span class="vd-loading" hidden>Loading…</span>
        </div>
        <div class="vd-bar">
          <button class="ab-play" type="button" aria-label="Play">{ICON_PLAY}</button>
          <div class="vd-amount">
            <div class="vd-top"><span class="vd-name"></span><b class="vd-val"></b></div>
            <input class="vd-range" type="range" min="0" max="1000" step="1" value="1000">
            <div class="vd-ticks" aria-hidden="true"></div>
          </div>
          <div class="ab-switch" role="group" aria-label="Before or after">
            <button type="button" data-side="before" aria-pressed="true">Before</button>
            <button type="button" data-side="after" aria-pressed="false">After</button>
            <button type="button" data-side="after2" aria-pressed="false" hidden>After</button>
          </div>
        </div>
        <div class="ab-foot">
          <span class="ab-setting">{esc(first["setting"])}</span>
          <span class="ab-level"></span>
          {match}
          <span class="ab-hint">Press <kbd>B</kbd> to flip</span>
        </div>
        <script type="application/json" class="vd-data">{json.dumps(data, separators=(",", ":"), ensure_ascii=False)}</script>
      </div>
    </div>
  </section>
"""


def workflow_sec(p):
    # a worked method, step by step (SNAPLINE: set the sound, calibrate, LEARN)
    if not p.get("workflow"):
        return ""
    steps = "\n          ".join(f"<li><span>{t}</span></li>" for t in (p.get("site_workflow") or p["workflow"]))   # site_*: a shorter version for the page (the manual keeps the long one)
    return f"""
  <section class="sec" id="workflow" aria-labelledby="wf-title">
    <div class="wrap">
      <p class="label">Workflow</p>
      <h2 id="wf-title">{esc(p.get("workflow_title", "Workflow"))}</h2>
      <p class="lead">{p.get("workflow_lead", "")}</p>
      <ol class="steps">
          {steps}
      </ol>
    </div>
  </section>
"""


def showcase_sec(R, p):
    # the modes, big: one row each with its screen, what it does, what it's for and its presets (PEAKSLAYER)
    sc = p.get("showcase")
    if not sc:
        return ""
    rows = ""
    for k, (name, tag, col, img, w, h, what, use, presets) in enumerate(sc["modes"]):
        rows += f"""
      <article class="sc-mode{' flip-side' if k % 2 else ''}" id="sc-{name.lower()}" style="--mc:{col}">
        <figure class="sc-shot"><a href="{R}img/gallery/{img}" class="sc-zoom" data-cap="{esc(name)}: {esc(tag)}" aria-label="{esc(name)}: full size"><img src="{R}img/gallery/{img}" alt="{esc(p['name'])} in {esc(name)} mode" width="{w}" height="{h}" loading="lazy" decoding="async"></a></figure>
        <div class="sc-txt">
          <p class="sc-num">0{k + 1} / 0{len(sc['modes'])}</p>
          <h3>{esc(name)}</h3>
          <p class="sc-tag">{esc(tag)}</p>
          <p>{esc(what)}</p>
          <dl><div><dt>Use it on</dt><dd>{esc(use)}</dd></div><div><dt>Presets</dt><dd>{esc(presets)}</dd></div></dl>
        </div>
      </article>"""
    return f"""
  <section class="sec showcase" id="modes" aria-labelledby="sc-title">
    <div class="wrap">
      <p class="label">Modes</p>
      <h2 id="sc-title">{esc(sc['title'])}</h2>
      <p class="lead">{esc(sc['lead'])}</p>
      <nav class="sc-tabs" aria-label="The modes">{"".join(f'<a href="#sc-{esc(m[0]).lower()}" style="--mc:{m[2]}">{esc(m[0])}</a>' for m in sc["modes"])}</nav>{rows}
    </div>
  </section>
"""



# ---- the "at a glance" drawings of a spotlight's site version: small and plain, one idea each
def glance_svg(key):
    import math
    G, A, OK, RED = "#9aa0aa", "#f0a030", "#3fd48a", "#e0484f"
    def wave(amp, cyc=2.0, clip=None, y0=28, x0=8, x1=152):
        pts = []
        for i in range(97):
            x = x0 + (x1 - x0) * i / 96; v = amp * math.sin(2 * math.pi * cyc * i / 96)
            if clip is not None: v = max(-clip, min(clip, v))
            pts.append(f"{x:.1f},{y0 - v:.1f}")
        return " ".join(pts)
    def line(y, c=RED): return f'<line x1="6" x2="154" y1="{y}" y2="{y}" stroke="{c}" stroke-width="1.4" stroke-dasharray="4 4"/>'
    def poly(pts, c, w=2.6): return f'<polyline points="{pts}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linejoin="round" stroke-linecap="round"/>'
    body = ""
    if key == "dips":     # a bass wave, and a gain that dips on every swing
        gain = " ".join(f"{8 + 144 * i / 96:.1f},{50 + 7 * abs(math.sin(2 * math.pi * 2 * i / 96)):.1f}" for i in range(97))
        body = poly(wave(15, y0=24), G) + poly(gain, A)
    elif key == "held":   # the same wave, the gain held level
        body = poly(wave(15, y0=24), OK) + poly("8,53 152,53", OK)
    elif key == "tops":   # hi-hat ticks, their tips cut off at the line
        pts = "8,40"; x = 8
        for k in range(5):
            x += 14; pts += f" {x},40 {x + 3},14 {x + 6},14 {x + 9},40"; x += 14
        body = line(14) + poly(pts + " 152,40", G, 2.2)
    elif key == "squared":   # a bass wave clipped flat
        body = line(18) + line(38) + poly(wave(22, clip=10), A)
    elif key == "lowered":   # the bass turned down, still round, under the line
        body = line(18) + line(38) + poly(wave(9), OK)
    elif key == "meters":    # the short-term bar with the target marked
        body = (f'<text x="8" y="26" fill="{A}" font-size="22" font-weight="700">−8.1</text><text x="66" y="26" fill="{G}" font-size="11">LUFS</text>'
                f'<rect x="8" y="40" width="144" height="6" rx="3" fill="#222630"/><rect x="8" y="40" width="112" height="6" rx="3" fill="{A}"/>'
                f'<rect x="102" y="34" width="3" height="18" fill="{OK}"/>')
    elif key == "bars":      # three bands: the share of the limiting (red) in the share of the loudness (dashed)
        for i, (lim, loud) in enumerate(((20, 64), (34, 56), (96, 70))):
            y = 8 + i * 18
            body += f'<rect x="8.5" y="{y + .5}" width="{loud}" height="12" rx="3" fill="none" stroke="{G}" stroke-dasharray="3 3"/><rect x="9" y="{y + 3}" width="{lim}" height="7" rx="2" fill="{RED}" opacity="{1 if lim > loud else .4}"/>'
    elif key == "glow":      # a costly band: its red bar past its outline, and the badge
        body = (f'<rect x="8.5" y="22.5" width="60" height="16" rx="3" fill="none" stroke="{G}" stroke-dasharray="3 3"/><rect x="9" y="26" width="104" height="9" rx="2" fill="{RED}"/>'
                f'<rect x="120" y="20" width="34" height="20" rx="5" fill="#2e2210" stroke="{A}"/><text x="137" y="34" text-anchor="middle" fill="{A}" font-size="11" font-weight="700">×2.0</text>')
    elif key == "ramp":      # a bass wave, the gain ramped evenly across a swing
        body = poly(wave(15, y0=24), G) + poly("8,44 48,44 104,58 152,58", A)
    elif key == "zerostep":  # the same change made at the zero crossing
        body = poly(wave(15, y0=24), G) + f'<line x1="80" x2="80" y1="6" y2="60" stroke="{OK}" stroke-width="1" stroke-dasharray="2 3"/>' + poly("8,44 79,44 81,58 152,58", OK)
    elif key == "smart":     # a long ramp under a bass, a short one under a hit
        body = (poly(wave(12, cyc=1.0, y0=22, x0=8, x1=84), G) + poly("96,34 99,6 102,34 105,30 152,30", G, 2.2)
                + poly("8,44 30,44 70,56 84,56", OK) + poly("90,44 96,44 99,56 152,56", OK))
    elif key == "crackle":   # the music's spectrum, the clipping's distortion sticking out above it
        hump = " ".join(f"{8 + i * 1.5:.1f},{20 + 30 * (i / 96) ** 1.3 + 6 * math.sin(i / 5):.1f}" for i in range(97))
        spikes = "".join(f'<line x1="{x}" x2="{x}" y1="{y}" y2="60" stroke="{A}" stroke-width="2"/>' for x, y in ((70, 26), (92, 30), (110, 28), (128, 32), (146, 36)))
        body = poly(hump, G) + spikes
    elif key == "masked":    # the same, the distortion kept under the music
        hump = " ".join(f"{8 + i * 1.5:.1f},{20 + 30 * (i / 96) ** 1.3 + 6 * math.sin(i / 5):.1f}" for i in range(97))
        spikes = "".join(f'<line x1="{x}" x2="{x}" y1="{y}" y2="60" stroke="{OK}" stroke-width="2"/>' for x, y in ((70, 50), (92, 52), (110, 54), (128, 55), (146, 57)))
        body = poly(hump, G) + spikes
    elif key == "push":      # DRIVE turned up: a dense wave pressed to the lines
        body = line(14) + line(42) + poly(wave(13, cyc=6.0), OK, 2.0) + f'<path d="M150 50 L150 20 M144 26 L150 20 L156 26" stroke="{G}" stroke-width="2" fill="none"/>'
    elif key == "events":    # peak events: one line each
        for i, (w, c) in enumerate(((110, RED), (86, A), (130, RED), (60, G))):
            body += f'<rect x="8" y="{6 + i * 14}" width="{w}" height="8" rx="2" fill="{c}" opacity="{0.9 if c != G else 0.6}"/>'
    elif key == "terrain":   # a landscape with its peaks lit
        ridge = " ".join(f"{8 + i * 1.5:.1f},{46 - 14 * abs(math.sin(i / 9)) - 8 * abs(math.sin(i / 23)):.1f}" for i in range(97))
        body = poly(ridge, G) + f'<circle cx="31" cy="25" r="4" fill="{RED}"/><circle cx="104" cy="23" r="4" fill="{A}"/><circle cx="140" cy="27" r="3" fill="{A}"/>'
    elif key == "energy":    # one event split into bands: the low end holds most of it
        x = 8
        for w, c in ((70, RED), (34, A), (22, G), (14, G), (4, G)):
            body += f'<rect x="{x}" y="22" width="{w - 2}" height="18" rx="2" fill="{c}" opacity="{1 if c != G else 0.5}"/>'; x += w
    elif key == "strip":     # a screen with a thin strip along its top
        body = f'<rect x="20" y="6" width="120" height="52" rx="4" fill="none" stroke="{G}" stroke-width="1.5"/><rect x="20" y="6" width="120" height="9" rx="2" fill="{OK}"/>'
    elif key == "visuals":   # a row of small visuals side by side
        body = (f'<rect x="8" y="16" width="44" height="30" rx="3" fill="none" stroke="{G}"/>' + poly(wave(9, cyc=2.0, y0=31, x0=12, x1=48), OK, 1.8)
                + f'<rect x="58" y="16" width="44" height="30" rx="3" fill="none" stroke="{G}"/>' + "".join(f'<rect x="{62 + k * 6}" y="{44 - h}" width="4" height="{h}" fill="{A}"/>' for k, h in enumerate((18, 24, 14, 20, 10, 6)))
                + f'<rect x="108" y="16" width="44" height="30" rx="3" fill="none" stroke="{G}"/><circle cx="130" cy="31" r="10" fill="none" stroke="{OK}" stroke-width="1.8"/>')
    elif key == "palettes":  # colour swatches
        for k, c in enumerate(("#3fd48a", "#f0a030", "#e0484f", "#4aa8ff", "#c070ff", "#e8e04a")):
            body += f'<rect x="{8 + k * 24}" y="20" width="20" height="22" rx="3" fill="{c}"/>'
    return f'<svg viewBox="0 0 160 64" aria-hidden="true" focusable="false">{body}</svg>'

def spotlight_sec(p, sp=None):
    # a feature in depth (SNAPLINE: MASK clipping): what it is, a figure, how to use it, the small print.
    # "spotlight" is the main one (the hero links to it); "spotlights" adds more, each its own section
    if sp is None:
        return "".join(spotlight_sec(p, x) for x in p.get("spotlights", []) + ([p["spotlight"]] if p.get("spotlight") else []))   # (the extra ones are the newer: first)
    site = sp.get("site")   # a short version for the page (the manual keeps the long one)
    if site:
        cards = "".join(f'<div>{glance_svg(k)}<h4>{esc(t)}</h4><p>{d}</p></div>' for k, t, d in site["glance"])
        paras = f'<div class="spot-glance">{cards}</div>'
    else:
        paras = "\n          ".join(f"<p>{t}</p>" for t in sp["paras"])
    fig = ""
    if sp.get("videos") and len(sp["videos"]) == 1:
        # one clip, on a loop: full width, scaled to fit (phones too)
        img, w, h, alt, cap = sp["figure"]; vw, vh = sp.get("video_size", (w, h))
        poster = f'../../{sp["poster"]}' if sp.get("poster") else f"../../img/{img}"
        mob = sp.get("video_mobile")   # (file, poster, w, h): a narrow-screen cut, picked by site.js before anything loads
        mattr = f' data-src-mobile="../../{mob[0]}" data-poster-mobile="../../{mob[1]}" data-ar-mobile="{mob[2]}/{mob[3]}"' if mob else ""
        fig = f'''<figure class="spot-fig vid" style="--ar:{vw}/{vh}">
        <video data-src="../../{sp["videos"][0]}"{mattr} poster="{poster}" width="{vw}" height="{vh}" muted playsinline autoplay loop preload="auto" aria-label="{esc(alt)}"></video>
        <figcaption>{cap}</figcaption></figure>'''
    elif sp.get("videos"):
        # clips that play one after another, on a loop (site.js swaps between two <video>s so there's no gap); full width
        img, w, h, alt, cap = sp["figure"]
        files = [f"../../{v}" for v in sp["videos"]]
        poster = f'../../{sp["poster"]}' if sp.get("poster") else f"../../img/{img}"
        dots = "".join(f'<button type="button" aria-label="Clip {i + 1}"{" aria-current=\"true\"" if i == 0 else ""}></button>' for i in range(len(files)))
        fig = f'''<figure class="spot-fig playlist" data-playlist='{json.dumps(files)}' style="--ar:{w}/{h}">
        <div class="pl-stage"><video class="on" src="{files[0]}" poster="{poster}" muted playsinline autoplay loop preload="auto" aria-label="{esc(alt)}"></video><video muted playsinline preload="auto" aria-hidden="true"></video></div>
        <figcaption><span class="pl-dots">{dots}</span>{cap}</figcaption></figure>'''
    elif sp.get("figure"):
        img, w, h, alt, cap = sp["figure"]
        if site and site.get("caption"): cap = site["caption"]
        fig = f'<figure class="spot-fig"><img src="../../img/{img}" alt="{esc(alt)}" width="{w}" height="{h}" loading="lazy" decoding="async"><figcaption>{cap}</figcaption></figure>'
    steps = "\n          ".join(f"<li><span>{t}</span></li>" for t in (site["steps"] if site else sp["steps"]))
    facts = "\n          ".join(f"<div><dt>{esc(a)}</dt><dd>{b}</dd></div>" for a, b in ((site.get("facts") if site else None) or sp.get("facts", [])))
    more = f'<p class="spot-more">The full explanation is in the <a href="../../manuals/{manual_file(p)}">user manual</a>.</p>' if site else ""
    return f"""
  <section class="sec spotlight" id="{sp['id']}" aria-labelledby="sp-{sp['id']}">
    <div class="wrap">
      <p class="label">{esc(sp['label'])}</p>
      <h2 id="sp-{sp['id']}">{esc(sp['title'])}</h2>
      <p class="lead">{site.get("lead", sp["lead"]) if site else sp["lead"]}</p>
      <div class="prose spot-prose">
          {paras}
      </div>
      {fig}
      <h3 class="spot-h">{esc(sp.get('steps_title', 'How to use it'))}</h3>
      <ol class="steps">
          {steps}
      </ol>
      <dl class="spot-facts">
          {facts}
      </dl>
      {more}
    </div>
  </section>
"""


def gallery_sec(R, p):
    # the plugin's modes and views as cards: one at a time, the arrows flip to the next (site.js); click a picture
    # for the full size (site.js lightbox). Without JS the cards are listed one under another
    g = p.get("gallery")
    if not g: return ""
    items = "\n          ".join(
        f'''<figure class="gal-item{' on' if k == 0 else ''}"><a href="{R}img/gallery/{f}" aria-label="{esc(t)}: full size"><img src="{R}img/gallery/{f}" alt="{esc(p['name'])}: {esc(t)}. {esc(strip_tags(c))}" width="{w}" height="{h}" loading="{'eager' if k == 0 else 'lazy'}" decoding="async"></a>
            <figcaption><h3>{esc(t)}</h3><p>{c}</p></figcaption></figure>''' for k, (f, w, h, t, c) in enumerate(g))
    arrow = lambda d: f'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="{d}"/></svg>'
    return f"""
  <section class="sec" id="screens" aria-labelledby="gl-title">
    <div class="wrap">
      <p class="label">Screens</p>
      <h2 id="gl-title">{esc(p.get("gallery_title", "Every mode, every view"))}</h2>
      <p class="lead">{p.get("gallery_lead", "What " + p["name"] + " looks like as you switch it around. Use the arrows to flip through, click a picture to see it full size.")}</p>
      <div class="flip" aria-roledescription="carousel" aria-label="{esc(p['name'])} screens">
        <div class="flip-stage">
          {items}
        </div>
        <div class="flip-ui">
          <button type="button" class="flip-prev" aria-label="Previous screen">{arrow("M15 18l-6-6 6-6")}</button>
          <span class="flip-count" aria-live="polite"><b>1</b> / {len(g)}</span>
          <button type="button" class="flip-next" aria-label="Next screen">{arrow("M9 18l6-6-6-6")}</button>
          <span class="flip-dots"></span>
        </div>
      </div>
    </div>
  </section>
"""

def build_plugin(p):
    R = "../../"
    s = p["slug"]
    demo = DEMOS["plugins"].get(p["slug"])
    video = VIDEOS.get(p["slug"])
    made = SAMPLES.get(p["slug"])
    sections = ([("listen", "Listen")] if demo or video or made else []) + [("overview", "Overview")]
    if p.get("showcase"): sections.append(("modes", "Modes"))
    for x in p.get("spotlights", []): sections.append((x["id"], x["nav"]))
    if p.get("spotlight"): sections.append((p["spotlight"]["id"], p["spotlight"]["nav"]))
    if p.get("gallery"): sections.append(("screens", "Screens"))
    if p.get("chain"): sections.append(("how", "How it works"))
    sections.append(("start", "Quick start"))
    if p.get("workflow"): sections.append(("workflow", "Workflow"))
    sections.append(("controls", "Controls"))
    if p.get("guide"): sections.append(("slices", "Slices"))
    if p.get("mode_groups"): sections.append(("modes", "Types"))
    if p.get("modes"): sections.append(("modes", p.get("modes_nav", "Styles" if p.get("modes_title") else "Modes")))
    if p.get("sidechain"): sections.append(("sidechain", "Sidechain"))
    if p.get("presets"): sections.append(("presets", "Presets"))
    sections += [("tips", "Tips"), ("install", "Install"), ("help", "Help")]
    toc = "\n      ".join(f'<a href="#{i}">{t}</a>' for i, t in sections)

    ld = {"@context": "https://schema.org", "@graph": [
        ORG,
        dict(software_ld(p, standalone=False), **{"@id": f"{URL}/plugins/{s}/#app", "description": strip_tags(p["meta"]),
                                                  "downloadUrl": f"{URL}/plugins/{s}/", "softwareHelp": {"@type": "CreativeWork", "url": f"{URL}/manuals/{manual_file(p)}"}}),
        {"@type": "BreadcrumbList", "itemListElement": [
            {"@type": "ListItem", "position": 1, "name": "Noise Division", "item": f"{URL}/"},
            {"@type": "ListItem", "position": 2, "name": "Plugins", "item": f"{URL}/#plugins"},
            {"@type": "ListItem", "position": 3, "name": p["name"], "item": f"{URL}/plugins/{s}/"}]},
    ]}
    page = head(R, title=f"{p['name']}: Free {SEO[p['slug']][0]} Plugin | Noise Division", desc=SEO[p["slug"]][1],
                path=f"plugins/{s}/", image=f"img/og/{s}.jpg", ld=ld, accent=p["accent"])
    page += header(R, s)

    features = "\n            ".join(f"<li><span>{f}</span></li>" for f in (p.get("site_features") or p["features"]))
    intro = "\n            ".join(f"<p>{t}</p>" for t in (p.get("site_intro") or p["intro"]))
    uses = "".join(f'<span class="chip">{esc(u)}</span>' for u in p["uses"])
    quick = "\n          ".join(f"<li><span>{t}</span></li>" for t in p["quick"])
    controls = "\n          ".join(
        f'<div class="ctl-group"><h3>{esc(g)}</h3>\n            {ctl_rows(rows)}\n          </div>' for g, rows in p["controls"])

    body = f"""
<main id="main">
  <section class="p-hero {p['shape']}{' top' if p.get('hero_top') else ''}" aria-labelledby="p-title">
    <div class="wrap">
      <nav class="crumbs" aria-label="Breadcrumb"><ol><li><a href="{R}">Home</a></li><li><a href="{R}#plugins">Plugins</a></li><li aria-current="page">{p['name']}</li></ol></nav>
      <div class="info">
        <p class="label kind">{esc(p.get('tagline', p['kind']))}</p>
        <h1 id="p-title">{p['name']}</h1>
        {(lambda hs: f'<a class="new-link" href="#{hs["id"]}">{esc(hs["label"])}: {esc(hs["nav_long"])} <span aria-hidden="true">→</span></a>')((p.get("spotlights") or [p["spotlight"]])[0]) if (p.get("spotlights") or p.get("spotlight")) else (f'<a class="new-link" href="#modes">{len(p["showcase"]["modes"])} clipping modes: {" · ".join(m[0] for m in p["showcase"]["modes"])} <span aria-hidden="true">→</span></a>' if p.get("showcase") else "")}
        <p class="pitch">{p['pitch']}</p>
        {download_buttons(p)}
        <p class="dl-note" data-note="{s}">{DL_NOTE if p.get("standalone", False) else DL_NOTE.replace(" and the app", "").replace("AU, VST3", "AU and VST3")}</p>
        {store_link(p)}
        <a class="manual-link" href="{R}manuals/{manual_file(p)}">{ICON_PDF} User manual (PDF)</a>
        <a class="suite-link" href="{R}#suite">Want them all? Get the full suite of {len(PLUGINS)} <span aria-hidden="true">→</span></a>
      </div>
      <figure class="shot"><img src="{R}img/{p['img']}" alt="{esc(p['alt'])}" width="{p['w']}" height="{p['h']}" fetchpriority="high"></figure>
    </div>
  </section>

  <nav class="toc" aria-label="On this page">
    <div class="wrap">
      {toc}
    </div>
  </nav>

{samples_section(R, p, made) if made else video_section(R, p, video) if video else listen_section(R, p, demo)}
  <section class="sec" id="overview" aria-labelledby="ov-title">
    <div class="wrap">
      <p class="label">Overview</p>
      <h2 id="ov-title">What it does</h2>
      <div class="two">
        <div class="prose">
            {intro}
        </div>
        <div style="display:grid;gap:28px;align-content:start">
          <ul class="features">
            {features}
          </ul>
          <div class="uses"><p class="label">Good for</p><div class="chips">{uses}</div></div>
        </div>
      </div>
      <dl class="specs">
        <div><dt>Format</dt><dd>{"VST3, AU, Standalone" if p.get("standalone", False) else "VST3, AU"}</dd></div>
        <div><dt>System</dt><dd>Windows, <span class="kc">macOS</span></dd></div>
        <div><dt>Latency</dt><dd>{esc(p['latency'])}</dd></div>
        <div><dt>Version · Price</dt><dd>{p.get('version', SITE['version'])} · Free</dd></div>
      </dl>
    </div>
  </section>
"""
    body += showcase_sec(R, p)
    body += spotlight_sec(p)
    body += gallery_sec(R, p)
    if p.get("chain"):
        chain = "\n        ".join(f"<li><h3>{esc(a)}</h3><p>{esc(b)}</p></li>" for a, b in p["chain"])
        body += f"""
  <section class="sec" id="how" aria-labelledby="how-title">
    <div class="wrap">
      <p class="label">Under the hood</p>
      <h2 id="how-title">How it works</h2>
      <p class="lead">{p.get("chain_lead", "Everything below moves together when you turn the knob, in this order.")}</p>
      <ol class="chain">
        {chain}
      </ol>
    </div>
  </section>
"""
    body += f"""
  <section class="sec" id="start" aria-labelledby="qs-title">
    <div class="wrap">
      <p class="label">Quick start</p>
      <h2 id="qs-title">Up and running</h2>
      <ol class="steps">
          {quick}
      </ol>
    </div>
  </section>
{workflow_sec(p)}
  <section class="sec" id="controls" aria-labelledby="ct-title">
    <div class="wrap">
      <p class="label">Reference</p>
      <h2 id="ct-title">Every control</h2>
      <div class="ctls">
          {controls}
      </div>
"""
    if p.get("quality"):
        rows = "\n          ".join(f"<tr><td>{a}</td><td>{b}</td><td>{esc(c)}</td></tr>" for a, b, c in p["quality"])
        body += f"""      <div class="ctl-group"><h3>Quality settings</h3>
        <table class="qtable"><thead><tr><th>Setting</th><th>Latency</th><th>Best for</th></tr></thead><tbody>
          {rows}
        </tbody></table>
        <p class="note" style="margin-top:14px">The latency is reported to your DAW, which delays everything else to match, so tracks stay in time on playback.</p>
      </div>
"""
    body += f"""      <p class="note">{p.get("controls_note", "Every plugin window scales from 60% to 200%: drag the bottom-right corner. Double-click a knob to return it to its default.")}</p>
    </div>
  </section>
"""
    if p.get("guide"):
        g = ""
        for axis, lead, rows in p["guide"]:
            r = "\n            ".join(f"<tr><td>{esc(a)}</td><td>{esc(b)}</td><td>{esc(c)}</td></tr>" for a, b, c in rows)
            g += f"""      <div class="ctl-group guide"><h3>{esc(axis)}</h3><p class="note">{esc(lead)}</p>
        <table class="qtable"><thead><tr><th>Slice</th><th>Put on it</th><th>How it sounds</th></tr></thead><tbody>
            {r}
        </tbody></table>
      </div>
"""
        body += f"""
  <section class="sec" id="slices" aria-labelledby="sl-title">
    <div class="wrap">
      <p class="label">Slices</p>
      <h2 id="sl-title">{esc(p.get("guide_title", "What to put on the slices"))}</h2>
      <p class="lead">{esc(p.get("guide_lead", ""))}</p>
      <div class="ctls guides">
{g}      </div>
    </div>
  </section>
"""
    if p.get("mode_groups"):
        n = sum(len(m) for _, _, m in p["mode_groups"])
        groups = ""
        for title, lead, ms in p["mode_groups"]:
            arts = "\n          ".join(f'<article class="mode"><h3>{esc(a)}</h3>{f"<p class=s>Character: {esc(c)}</p>" if c else ""}<p>{esc(d)}</p></article>' for a, c, d in ms)
            groups += f"""      <h3 class="mode-group">{esc(title)}</h3>
      <p class="note mode-lead">{esc(lead)}</p>
      <div class="modes">
          {arts}
      </div>
"""
        body += f"""
  <section class="sec" id="modes" aria-labelledby="md-title">
    <div class="wrap">
      <p class="label">Types</p>
      <h2 id="md-title">{n} types for every slice</h2>
      <p class="lead">Click a slice's type for the list. CHARACTER changes its job with the type; its name above the knob shows what it does.</p>
{groups}    </div>
  </section>
"""
    if p.get("modes"):
        modes = "\n        ".join(
            f'<article class="mode"><h3>{esc(n)}</h3>{f"<p class=s>{esc(p.get(chr(109) + "odes_word", "Character"))}: {esc(c)}</p>" if c else ""}<p>{esc(d)}</p></article>' for n, c, d in p["modes"])
        label = "SHAPE" if s == "krush" else "CHARACTER"
        body += f"""
  <section class="sec" id="modes" aria-labelledby="md-title">
    <div class="wrap">
      <p class="label">{"Styles" if p.get("modes_title") else "Modes"}</p>
      <h2 id="md-title">{p.get("modes_title", f"{len(p['modes'])} ways to break it")}</h2>
      <p class="lead">{p.get("modes_lead") or ('Each band picks one mode. SHAPE changes its name and job with the mode.' if s == 'krush' else 'CHARACTER changes its job with the mode; the label above the knob shows what it does.')}</p>
      <div class="modes">
        {modes.replace('Character:', label.title() + ':') if s == 'krush' else modes}
      </div>
    </div>
  </section>
"""
    if p.get("sidechain"):
        sc = "\n          ".join(f"<li><span>{t}</span></li>" for t in p["sidechain"])
        body += f"""
  <section class="sec" id="sidechain" aria-labelledby="sc-title">
    <div class="wrap">
      <p class="label">Sidechain</p>
      <h2 id="sc-title">{"Route the trigger" if s == "chainr" else "Duck by frequency"}</h2>
      <p class="lead">{p.get("sidechain_lead", "Classic sidechain turns the whole bass down on every kick. SPECTRAKILL only turns down the frequencies the kick is actually using.")}</p>
      <ol class="steps">
          {sc}
      </ol>
    </div>
  </section>
"""
    if p.get("presets"):
        pre = "\n        ".join(f'<li><span class="n">{esc(n)}</span><span class="d">{esc(d)}</span></li>' for n, d in p["presets"])
        d = p.get("preset_dir")
        note = (f"""{"Choose Save preset… at the bottom of the list to store your own." if p.get("presets_save") else "Click SAVE to store your own."} They are kept in <code>%APPDATA%\\{d}\\Presets</code> on Windows and <code>~/Library/Application Support/{d}/Presets</code> on a Mac, so you can back them up or share them."""
                if d else esc(p.get("presets_note", "Your own settings are saved with the project.")))
        body += f"""
  <section class="sec" id="presets" aria-labelledby="pr-title">
    <div class="wrap">
      <p class="label">Presets</p>
      <h2 id="pr-title">{preset_count (p)} factory {p.get('presets_word', 'presets')}</h2>
      <ul class="presets">
        {pre}
      </ul>
      <p class="note">{note}</p>
    </div>
  </section>
"""
    tips = "\n        ".join(f"<li>{t}</li>" for t in (p.get("site_tips") or p["tips"]))
    win = "\n            ".join(f"<li><h3>{a}</h3><p>{b}</p></li>" for a, b in for_plugin(p, INSTALL_WIN))
    mac = "\n            ".join(f"<li><h3>{a}</h3><p>{b}</p></li>" for a, b in for_plugin(p, INSTALL_MAC))
    faq = "\n      ".join(f"<details><summary>{q}</summary><p>{a}</p></details>" for q, a in p["trouble"] + for_plugin(p, TROUBLE_COMMON) + [(f"Something else is wrong", f'E-mail <a href="mailto:{SITE["email"]}">{SITE["email"]}</a> with the plugin name, version, your DAW and your operating system.')])
    others = "\n        ".join(card(R, o, small=True) for o in PLUGINS if o["slug"] != s)
    body += f"""
  <section class="sec" id="tips" aria-labelledby="tp-title">
    <div class="wrap">
      <p class="label">Tips</p>
      <h2 id="tp-title">Getting the most out of it</h2>
      <ul class="tips">
        {tips}
      </ul>
    </div>
  </section>

  <section class="sec" id="install" aria-labelledby="in-title">
    <div class="wrap">
      <p class="label">Install</p>
      <h2 id="in-title">Up and running in a minute</h2>
      <div class="os-cols">
        <div class="os-col">
          <h3 class="os-title">Windows</h3>
          <ol class="steps">
            {win}
          </ol>
          <p class="reqs">{for_plugin(p, REQUIREMENTS)[0][1]}</p>
        </div>
        <div class="os-col">
          <h3 class="os-title"><span class="kc">macOS</span></h3>
          <ol class="steps">
            {mac}
          </ol>
          <p class="reqs">{for_plugin(p, REQUIREMENTS)[1][1]}</p>
        </div>
      </div>
      <div class="manual-box">
        <div class="ico" aria-hidden="true">PDF</div>
        <div><h3>{p['name']} user manual</h3><p>Installation, every control, {'types, ' if p.get('mode_groups') else 'modes, ' if p.get('modes') else ''}{'presets, ' if p.get('presets') else ''}tips and troubleshooting in one PDF to keep next to your DAW.</p></div>
        <a class="btn ghost" href="{R}manuals/{manual_file(p)}">{ICON_PDF} Download PDF</a>
      </div>
    </div>
  </section>

  <section class="sec" id="help" aria-labelledby="hp-title">
    <div class="wrap">
      <p class="label">Help</p>
      <h2 id="hp-title">Troubleshooting</h2>
      <div class="faq">
      {faq}
      </div>
    </div>
  </section>

  <section class="sec others" aria-labelledby="ot-title">
    <div class="wrap">
      <p class="label">More from Noise Division</p>
      <h2 id="ot-title">The rest of the arsenal</h2>
      <div class="cards">
        {others}
      </div>
    </div>
  </section>

  {donate_block(R, slim=True)}
</main>

"""
    page += body + footer(R)
    write(f"plugins/{s}/index.html", page)


# ------------------------------------------------------------------ contact, donate, 404
def build_signing():
    R = "../"; e = SITE["email"]; gh = "https://github.com/noisedivision"
    ld = {"@context": "https://schema.org", "@type": "WebPage", "url": f"{URL}/code-signing-policy/", "name": "Code signing policy"}
    page = head(R, title="Code Signing Policy and Privacy | Noise Division", desc="How Noise Division's free, open-source plugins are built, who approves a release, how the Windows files get signed, and what the plugins send: nothing.",
                path="code-signing-policy/", image="img/share.jpg", ld=ld)
    page += header(R, "")
    page += f"""
<main id="main">
  <section class="page-hero" aria-labelledby="c-title">
    <div class="wrap">
      <p class="label">Trust</p>
      <h1 id="c-title">Code signing <span class="heat">policy</span></h1>
      <p class="lede">Where the downloads come from, who approves them, and what the plugins do on your computer.</p>
    </div>
  </section>

  <section class="sec" aria-labelledby="t-title">
    <div class="wrap">
      <p class="label">How it works</p>
      <h2 id="t-title">From source to download</h2>
      <div class="topics">
        <div class="topic">
          <h3>Signing</h3>
          <p>{SIGNING_STATUS}</p>
        </div>
        <div class="topic">
          <h3>Builds</h3>
          <p>Every file is built by GitHub, straight from the <a href="{gh}/noisedivision">public source code</a>. Nothing is built on a private computer or changed afterwards. The plugins are open source under the GNU AGPL v3.</p>
        </div>
        <div class="topic">
          <h3>Team roles</h3>
          <ul><li>Committers and reviewers: <a href="{gh}">noisedivision</a></li><li>Approvers: <a href="{gh}">noisedivision</a></li></ul>
          <p>Changes from anyone else are reviewed before they go in. Every release is approved by hand.</p>
        </div>
        <div class="topic">
          <h3>Privacy</h3>
          <p>These programs will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating them. There is no account, no tracking and no update check.</p>
          <p>This website counts visits, downloads and clicks with <a href="https://www.goatcounter.com/">GoatCounter</a>, to see what people use. It sets no cookies and doesn't follow you to other sites.</p>
        </div>
        <div class="topic">
          <h3>Removing a plugin</h3>
          <p>Windows: delete it from <code>C:\\Program Files\\Common Files\\VST3</code>. macOS: delete it from <code>/Library/Audio/Plug-Ins</code> (Components and VST3) and Applications.</p>
        </div>
        <div class="topic">
          <h3>Something wrong?</h3>
          <p>If a file looks suspicious, write to <a href="mailto:{e}">{e}</a>.</p>
        </div>
      </div>
    </div>
  </section>
</main>
"""
    page += footer(R)
    write("code-signing-policy/index.html", page)


def build_stats():
    """The owner's statistics page (docs/stats/, its own .css and .js beside it). Not linked and not for search."""
    d = DOCS / "stats"; v = lambda f: hashlib.sha1((d / f).read_bytes()).hexdigest()[:8]
    names = [{"slug": p["slug"], "name": p["name"], "file": "T-MINUS" if p["slug"] == "tminus" else p["name"]} for p in PLUGINS]
    write("stats/index.html", f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; font-src 'self'; manifest-src 'self'; connect-src https://noisedivision.goatcounter.com https://api.github.com; base-uri 'none'; form-action 'none'">
<meta name="robots" content="noindex">
<meta name="referrer" content="no-referrer">
<meta name="theme-color" content="#0c0d0f">
<title>Stats | Noise Division</title>
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="manifest" href="stats.webmanifest">
<link rel="stylesheet" href="stats.css?v={v("stats.css")}">
</head>
<body>
<div id="app"></div>
<noscript><p style="padding:24px">This page needs JavaScript.</p></noscript>
<template id="logo">{LOGO}</template>
<script type="application/json" id="plugins">{json.dumps(names)}</script>
<script type="module" src="stats.js?v={v("stats.js")}"></script>
</body>
</html>
""")
    write("stats/stats.webmanifest", json.dumps({"name": "Noise Division Stats", "short_name": "ND Stats", "start_url": "/stats/", "scope": "/stats/", "display": "standalone", "background_color": "#0c0d0f", "theme_color": "#0c0d0f",
          "icons": [{"src": "/icon-192.png", "sizes": "192x192", "type": "image/png"}, {"src": "/icon-512.png", "sizes": "512x512", "type": "image/png"}]}, indent=1) + "\n")


def build_contact():
    R = "../"
    faq = "\n      ".join(f"<details><summary>{q}</summary><p>{a}</p></details>" for q, a in FAQ)
    e = SITE["email"]
    ld = {"@context": "https://schema.org", "@type": "ContactPage", "url": f"{URL}/contact/", "name": "Contact Noise Division",
          "mainEntity": {"@id": f"{URL}/#org", "@type": "Organization", "name": "Noise Division", "email": e}}
    page = head(R, title="Contact Noise Division: Bugs, Ideas and Feedback", desc=f"Get in touch with Noise Division: bug reports, ideas for new plugins, feedback and everything else. E-mail {e}.",
                path="contact/", image="img/share.jpg", ld=ld)
    page += header(R, "contact")
    page += f"""
<main id="main">
  <section class="page-hero" aria-labelledby="c-title">
    <div class="wrap">
      <p class="label">Contact</p>
      <h1 id="c-title">Get in <span class="heat">touch</span></h1>
      <p class="lede">Found a bug, have an idea for a plugin, or just made something loud with one of them? Send an e-mail.</p>
      <div class="mail">
        <a class="addr" href="mailto:{e}">{e}</a>
        <div class="ctas">
          <a class="btn primary" href="mailto:{e}">Write an e-mail</a>
          <button class="btn ghost" type="button" data-copy="{e}">Copy address</button>
        </div>
      </div>
      <p class="copy-msg" id="copy-msg" role="status" aria-live="polite"></p>
    </div>
  </section>

  <section class="sec" aria-labelledby="t-title">
    <div class="wrap">
      <p class="label">What to write about</p>
      <h2 id="t-title">Help me help you</h2>
      <div class="topics">
        <div class="topic">
          <h3>Bug reports</h3>
          <p>Something crashes, sounds wrong or won't load? Include:</p>
          <ul><li>the plugin and its version</li><li>your DAW and its version</li><li>Windows or macOS, and which version</li><li>what you did just before it went wrong</li></ul>
        </div>
        <div class="topic">
          <h3>Ideas</h3>
          <p>A plugin you wish existed, a feature one of these is missing, or a preset idea. Every plugin here started as an idea.</p>
        </div>
        <div class="topic">
          <h3>Everything else</h3>
          <p>Feedback, tracks made with the plugins, collaborations, reviews and press. Before writing about a problem, the <a href="#faq">questions below</a> and the troubleshooting on each plugin's page may already have the answer.</p>
        </div>
      </div>
    </div>
  </section>

  <section class="sec" id="faq" aria-labelledby="q-title">
    <div class="wrap">
      <p class="label">FAQ</p>
      <h2 id="q-title">Common questions</h2>
      <div class="faq">
      {faq}
      </div>
    </div>
  </section>
</main>

"""
    page += footer(R)
    write("contact/index.html", page)


def build_donate():
    R = "../"
    page = head(R, title="Donate to Noise Division: Keep the Plugins Free", desc="Noise Division plugins are free and stay free. Support new plugins and updates with a beer on Buy Me a Coffee, PayPal, card or SEPA.",
                path="donate/", image="img/share.jpg", ld={"@context": "https://schema.org", "@type": "WebPage", "url": f"{URL}/donate/", "name": "Donate to Noise Division", "publisher": {"@id": f"{URL}/#org"}})
    page += header(R, "donate")
    page += f"""
<main id="main">
  <section class="page-hero" aria-labelledby="d-title">
    <div class="wrap">
      <p class="label">Donate</p>
      <h1 id="d-title">Fuel the <span class="heat">noise</span></h1>
      <p class="lede">No ads, no accounts, no paid versions. Donations are what keep the plugins free and new ones coming.</p>
    </div>
  </section>

  {donate_block(R, heading="h2")}

  <section class="sec" aria-labelledby="g-title">
    <div class="wrap">
      <p class="label">Where it goes</p>
      <h2 id="g-title">What a donation pays for</h2>
      <div class="goes">
        <div class="topic"><h3>New plugins</h3><p>Weeks of design, DSP and testing go into each one before it's released for free.</p></div>
        <div class="topic"><h3>Updates and fixes</h3><p>Keeping every plugin working with new DAWs, new macOS versions and new computers.</p></div>
        <div class="topic"><h3>Signed Mac installers</h3><p>An Apple developer account, so macOS stops asking you to allow the installer.</p></div>
      </div>
      <p class="note">Can't donate? Sharing the plugins, or a track made with them, helps just as much.</p>
    </div>
  </section>
</main>

"""
    page += footer(R)
    write("donate/index.html", page)


def build_workflows():
    # the suggested mastering workflows: the page's content is workflows_main.html; each plugin link gets its accent
    R = "../"; by_slug = {p["slug"]: p for p in PLUGINS}
    main = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "workflows_main.html"), encoding="utf-8").read()
    main = re.sub(r"\{accent:(\w+)\}", lambda m: by_slug[m.group(1)]["accent"], main).replace("{R}", R)
    desc = ("Mastering workflows with free plugins: a single-file master, stem mastering, a club mix without a master, and delivery, "
            "step by step and measured.")
    page = head(R, title="Mastering Workflows with Free Plugins | Noise Division", desc=desc, path="workflows/", image="img/share.jpg",
                ld={"@context": "https://schema.org", "@type": "WebPage", "url": f"{URL}/workflows/", "name": "Mastering workflows", "publisher": {"@id": f"{URL}/#org"}})
    page += header(R, "workflows") + "\n" + main + "\n\n" + footer(R)
    write("workflows/index.html", page)


def build_404():
    R = "/"
    page = head(R, title="Page not found | Noise Division", desc="This page doesn't exist.", path="404.html", image="img/share.jpg")
    page = page.replace('<meta name="robots" content="max-image-preview:large">', '<meta name="robots" content="noindex">', 1)
    page += header(R, "404")
    cards = "\n        ".join(card(R, p, small=True) for p in PLUGINS)
    page += f"""
<main id="main">
  <section class="page-hero" aria-labelledby="nf-title">
    <div class="wrap">
      <p class="label">Error 404</p>
      <h1 id="nf-title">Signal <span class="heat">lost</span></h1>
      <p class="lede">That page doesn't exist, or it moved when the site got a page for each plugin.</p>
      <div class="ctas"><a class="btn primary" href="/">Go to the home page</a></div>
    </div>
  </section>
  <section class="sec others" aria-label="Plugins">
    <div class="wrap">
      <div class="cards" style="grid-template-columns:repeat(auto-fill,minmax(160px,1fr))">
        {cards}
      </div>
    </div>
  </section>
</main>

"""
    page += footer(R)
    write("404.html", page)


def build_legacy():
    """Retired plugins: a short note, the manual and the last downloads (pinned to LEGACY_TAG). Their old pages redirect here."""
    R = "../"
    items = ""
    for p in LEGACY:
        s = p["slug"]
        note = LEGACY_NOTE.get(s, "Retired.")
        note = note.replace("SHEAR", f'<a href="{R}plugins/shear/">SHEAR</a>', 1)
        items += f"""
      <article class="legacy-item" id="{s}" style="--c:{p['accent']}">
        <div class="lg-shot"><img src="{R}img/{p['img']}" alt="{esc(p['alt'])}" width="{p['w']}" height="{p['h']}" loading="lazy" decoding="async"></div>
        <div class="lg-body">
          <p class="label">{esc(p.get('tagline', p['kind']))}</p>
          <h2>{p['name']}</h2>
          <p class="legacy-note">{note}</p>
          <p class="desc">{esc(p['card'])}</p>
          <div class="ctas">
            <a class="btn ghost" href="#" data-download="{s}" data-os="win" data-tag="{LEGACY_TAG}">{ICON_WIN} Windows</a>
            <a class="btn ghost" href="#" data-download="{s}" data-os="mac" data-tag="{LEGACY_TAG}">{ICON_MAC} <span class="kc">macOS</span></a>
            <a class="btn ghost" href="{R}manuals/{manual_file(p)}">{ICON_PDF} Manual (PDF)</a>
          </div>
          <p class="dl-note" data-note="{s}">Last version {esc(p.get('version', '1.0.0'))} · from release {LEGACY_TAG}</p>
        </div>
      </article>"""
    page = head(R, title="Legacy Plugins: Old Versions and Manuals | Noise Division", desc="Noise Division plugins that have been replaced or retired, with their manuals and last downloads for Windows and macOS. Still free, no longer updated.",
                path="legacy/", image="img/share.jpg",
                ld={"@context": "https://schema.org", "@type": "CollectionPage", "url": f"{URL}/legacy/", "name": "Legacy plugins", "publisher": {"@id": f"{URL}/#org"}})
    page += header(R, "legacy")
    page += f"""
<main id="main">
  <section class="page-hero" aria-labelledby="lg-title">
    <div class="wrap">
      <p class="label">Archive</p>
      <h1 id="lg-title">Legacy <span class="heat">plugins</span></h1>
      <p class="lede">Plugins that have been replaced or retired. They still work, stay free and keep their manuals, but they get no more updates. Keep them installed for older projects that use them.</p>
    </div>
  </section>
  <section class="sec legacy" aria-label="Legacy plugins">
    <div class="wrap">{items}
    </div>
  </section>
</main>

"""
    page += footer(R)
    write("legacy/index.html", page)
    for p in LEGACY:   # the old plugin pages: moved here
        write(f"plugins/{p['slug']}/index.html", f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>This page has moved · Noise Division</title>
<meta name="robots" content="noindex">
<link rel="canonical" href="{URL}/legacy/#{p['slug']}">
<meta http-equiv="refresh" content="0; url=../../legacy/#{p['slug']}">
<script>location.replace("../../legacy/#{p['slug']}");</script>
</head>
<body style="background:#0c0d0f;color:#e8e8e8;font-family:system-ui,sans-serif;padding:3rem">
<p>{p['name']} is now a legacy plugin. <a href="../../legacy/#{p['slug']}" style="color:#e8e8e8">Go to its new page</a>.</p>
</body>
</html>
""")


def build_sitemap():
    entries = [("", "1.0", [("img/share.jpg", "Noise Division free audio plugins")])]
    for p in PLUGINS:
        entries.append((f"plugins/{p['slug']}/", "0.9", [(f"img/{p['img']}", strip_tags(p["alt"]))]))
    entries += [("workflows/", "0.7", []), ("legacy/", "0.3", []), ("contact/", "0.4", []), ("donate/", "0.5", []), ("code-signing-policy/", "0.3", [])]
    out = ['<?xml version="1.0" encoding="UTF-8"?>',
           '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" xmlns:image="http://www.google.com/schemas/sitemap-image/1.1">']
    for path, prio, imgs in entries:
        out.append("  <url>")
        out.append(f"    <loc>{URL}/{path}</loc>")
        out.append(f"    <lastmod>{TODAY}</lastmod>")
        out.append(f"    <priority>{prio}</priority>")
        for src, cap in imgs:
            out.append(f"    <image:image><image:loc>{URL}/{src}</image:loc><image:title>{esc(cap.split(':')[0])}</image:title></image:image>")
        out.append("  </url>")
    out.append("</urlset>")
    write("sitemap.xml", "\n".join(out) + "\n")


if __name__ == "__main__":
    build_home()
    for p in PLUGINS:
        build_plugin(p)
    build_contact()
    build_signing()
    build_stats()
    build_donate()
    build_workflows()
    build_404()
    build_legacy()
    build_sitemap()
