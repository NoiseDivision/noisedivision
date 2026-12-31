#!/usr/bin/env python3
"""Builds the PDF user manuals into docs/manuals/<PLUGIN>-User-Manual.pdf from the text in content.py.

    pip install playwright pypdf
    python -m playwright install chromium
    python scripts/site/manuals.py            (all plugins)
    python scripts/site/manuals.py dark       (just one)

Each manual is a dark cover page plus light, printable A4 pages with page numbers.
"""
import io
import pathlib
import sys

from playwright.sync_api import sync_playwright
from pypdf import PdfReader, PdfWriter

from content import (SITE, PLUGINS, INSTALL_WIN, INSTALL_MAC, REQUIREMENTS, DAW_RESCAN, TROUBLE_COMMON, for_plugin)

HERE = pathlib.Path(__file__).resolve().parent
DOCS = HERE.parents[1] / "docs"
FONTS = (DOCS / "assets" / "fonts").as_uri()
import tempfile
from PIL import Image

# JPEG copies of the screenshots keep the PDFs small (Chromium would embed the WebP as a lossless image)
_TMP = pathlib.Path(tempfile.mkdtemp(prefix="nd-manual-"))
for _f in (DOCS / "img").glob("*.webp"):
    _im = Image.open(_f).convert("RGB")
    _im.thumbnail((1700, 1700), Image.LANCZOS)
    _im.save(_TMP / (_f.stem + ".jpg"), quality=86, optimize=True)
IMG = _TMP.as_uri()
MANUAL_IMG = (DOCS / "img" / "manual").as_uri()     # annotated screenshots made for the manuals


def key_list(items):
    """The numbered key under an annotated screenshot (numbers match the markers on the image)."""
    li = "".join(f"<li><span>{i + 1}</span><b>{esc(n)}</b> {esc(d)}</li>" for i, (n, d) in enumerate(items))
    return f"<ol class='key{' two' if len(items) > 8 else ''}'>{li}</ol>"

# light-page versions of the accents (the bone and pale colours vanish on white paper)
PRINT_ACCENT = {"shear": "#1f6fc4", "snapline": "#14995a", "bassyncer": "#1565c0", "chainr": "#0a93c4", "spectrakill": "#9a1b22", "masterfuse": "#d9661c", "shrapnel": "#e2561e", "dark": "#a3121c", "transplant": "#0e8f86", "vitals": "#d81b66", "merge": "#5a7a00", "fever": "#c2188f", "alloy": "#b8650f", "solid": "#a8291c"}

FONT_CSS = f"""
@font-face {{ font-family: "Chakra Petch"; src: url("{FONTS}/chakra-petch-semibold.woff2"); font-weight: 600; }}
@font-face {{ font-family: "Chakra Petch"; src: url("{FONTS}/chakra-petch-bold.woff2"); font-weight: 700; }}
@font-face {{ font-family: "Montserrat"; src: url("{FONTS}/montserrat-var.woff2"); font-weight: 100 900; }}
"""


def jpg(p):
    return p["img"].rsplit(".", 1)[0] + ".jpg"


def esc(s):
    import html
    return html.escape(s)


def cover_html(p):
    return f"""<!doctype html><html><head><meta charset="utf-8"><style>{FONT_CSS}
@page {{ size: A4; margin: 0; }}
html, body {{ margin: 0; }}
body {{ width: 210mm; height: 296mm; background: #0c0d0f; color: #e4e5e8; font-family: Montserrat, sans-serif; position: relative; overflow: hidden; }}
.glow {{ position: absolute; inset: 40% -30% -30% -30%; background: radial-gradient(ellipse at 50% 60%, {p['accent']}55, transparent 60%); }}
.top {{ position: absolute; left: 18mm; top: 18mm; right: 18mm; display: flex; justify-content: space-between; font-family: "Chakra Petch"; font-weight: 700; letter-spacing: .22em; font-size: 11pt; color: #c6c8cc; }}
.top b {{ color: #ff3038; }}
.top span {{ color: #8a8d95; font-weight: 600; letter-spacing: .18em; font-size: 9pt; }}
.title {{ position: absolute; left: 18mm; top: 42mm; right: 18mm; }}
.kind {{ font-family: "Chakra Petch"; font-weight: 600; font-size: 11pt; letter-spacing: .2em; text-transform: uppercase; color: {p['accent']}; }}
h1 {{ font-family: "Chakra Petch"; font-weight: 700; font-size: 56pt; line-height: 1; margin: 4mm 0 0; letter-spacing: .03em; color: #fff; }}
.sub {{ margin-top: 5mm; font-family: "Chakra Petch"; font-weight: 600; font-size: 16pt; letter-spacing: .14em; text-transform: uppercase; color: #c6c8cc; }}
.bar {{ width: 26mm; height: 1.2mm; background: linear-gradient(90deg, #ff3038, #ff7138); margin-top: 7mm; }}
.shot {{ position: absolute; left: 18mm; right: 18mm; top: 108mm; bottom: 34mm; display: flex; align-items: center; justify-content: center; }}
.shot img {{ max-width: 100%; max-height: 100%; border-radius: 2mm; border: .3mm solid #2c2e33; box-shadow: 0 8mm 20mm rgba(0,0,0,.7); }}
.foot {{ position: absolute; left: 18mm; right: 18mm; bottom: 16mm; display: flex; justify-content: space-between; font-size: 9pt; color: #8a8d95; }}
</style></head><body>
<div class="glow"></div>
<div class="top"><div>NOISE <b>DIVISION</b></div><span>Version {p.get('version', SITE['version'])}</span></div>
<div class="title"><div class="kind">{esc(p['kind'])}</div><h1>{p['name']}</h1><div class="sub">User manual</div><div class="bar"></div></div>
<div class="shot"><img src="{IMG}/{jpg(p)}"></div>
<div class="foot"><span>{"VST3 · AU · Standalone" if p.get("standalone", False) else "VST3 · AU"} · Windows &amp; macOS</span><span>noisedivision.net</span></div>
</body></html>"""


def body_html(p):
    acc = PRINT_ACCENT.get(p["slug"], p["accent"])
    secs = []   # (id, title, html)

    feats = "".join(f"<li>{f}</li>" for f in p["features"])
    intro = "".join(f"<p>{t}</p>" for t in p["intro"])
    uses = ", ".join(u[0].lower() + u[1:] if not u[:3].isupper() else u for u in p["uses"])
    secs.append(("Introduction", f"{intro}<h3>Highlights</h3><ul class='feat'>{feats}</ul><p class='muted'><b>Good for:</b> {esc(uses)}.</p>"))

    win = "".join(f"<li><b>{a}.</b> {b}</li>" for a, b in for_plugin(p, INSTALL_WIN))
    mac = "".join(f"<li><b>{a}.</b> {b}</li>" for a, b in for_plugin(p, INSTALL_MAC))
    req = "".join(f"<tr><th>{a}</th><td>{b}</td></tr>" for a, b in for_plugin(p, REQUIREMENTS))
    daw = "".join(f"<tr><th>{a}</th><td>{b}</td></tr>" for a, b in DAW_RESCAN)
    secs.append(("Installation", f"""
<p>Download the installer for your system from <b>noisedivision.net/plugins/{p['slug']}/</b>.</p>
<div class="cols"><div><h3>Windows</h3><ol>{win}</ol></div><div><h3><span style='text-transform:none'>macOS</span></h3><ol>{mac}</ol></div></div>
<h3>System requirements</h3><table class="kv">{req}</table>
<h3>Finding the plugin in your DAW</h3><table class="kv">{daw}</table>"""))

    quick = "".join(f"<li>{t}</li>" for t in p["quick"])
    secs.append(("Quick start", f"<ol class='steps'>{quick}</ol>"))
    if p.get("workflow"):
        wf = "".join(f"<li>{t}</li>" for t in p["workflow"])
        secs.append((p.get("workflow_title", "Workflow"), f"<p>{p.get('workflow_lead', '')}</p><ol class='steps'>{wf}</ol>"))

    for sp in p.get("spotlights", []) + ([p["spotlight"]] if p.get("spotlight") else []):
        paras = "".join(f"<p>{t}</p>" for t in sp["paras"])
        fig = ""
        if sp.get("figure"):
            img, w, h, alt, cap = sp["figure"]
            fig = f"<figure class='annot' style='width:{'100%' if w > 4 * h else '62%'}'><img src='{IMG}/{img.rsplit('.', 1)[0]}.jpg'></figure><p class='cap'>{cap}</p>"
        steps = "".join(f"<li>{t}</li>" for t in sp["steps"])
        facts = "".join(f"<div><b>{a}</b><p>{b}</p></div>" for a, b in sp.get("facts", []))
        secs.append((sp["title"], f"<p><b>{sp['lead']}</b></p>{paras}{fig}<h3>{sp.get('steps_title', 'How to use it')}</h3><ol class='steps'>{steps}</ol><h3>Good to know</h3><div class='facts3'>{facts}</div>"))

    help_line = " Turn on the <b>?</b> button to get a pop-up explanation when you hover any control." if p["slug"] in ("krush", "spectrakill", "shrapnel", "chainr", "flashover", "snapline", "fever", "alloy", "solid", "sauce", "peakslayer", "bassyncer") else " Hover a control to see a short explanation."
    if p.get("overview"):
        ov_img, ov_items = p["overview"]
        _w, _h = Image.open(DOCS / "img" / "manual" / ov_img).size       # a tall window at full width is taller than the page: it was cut in two
        tall = " class='annot tall'" if _h > 1.25 * _w else " class='annot'"
        shot = f"<figure{tall}><img src='{MANUAL_IMG}/{ov_img}'></figure>{key_list(ov_items)}"
    else:
        shot = f"<figure><img src=\"{IMG}/{jpg(p)}\" class=\"ui {p['shape']}\"></figure>"
    secs.append(("The interface", f"""{shot}
{p.get("interface_notes") or f'''<ul><li><b>Resize:</b> drag the bottom-right corner. The window scales from 60% to 200% and remembers its size.</li>
<li><b>Reset:</b> double-click a knob to return it to its default value.</li>
<li><b>Help:</b>{help_line}</li>
<li><b>Automation:</b> every control can be automated from your DAW.</li></ul>'''}"""))

    if p.get("visuals"):
        v = ""
        for title, img, lead, items in p["visuals"]:
            from PIL import Image as _I
            TWO, ONE = "class='key two'", "class='key'"
            w, h = _I.open(DOCS / "img" / "manual" / img).size
            if h > w:   # a tall picture (a drawer): the key beside it, not under it
                v += f"<div class='vis side'><div><h3>{esc(title)}</h3><p>{esc(lead)}</p><figure class='annot'><img src='{MANUAL_IMG}/{img}'></figure></div><div class='sidekey'>{key_list(items).replace(TWO, ONE)}</div></div>"
            else:
                v += f"<div class='vis'><h3>{esc(title)}</h3><p>{esc(lead)}</p><figure class='annot'><img src='{MANUAL_IMG}/{img}'></figure></div>{key_list(items)}"
        secs.append(("Reading the display", "<p>The numbers on each picture match the list under it.</p>" + v))

    if p.get("chain"):
        ch = "".join(f"<tr><th>{esc(a)}</th><td>{esc(b)}</td></tr>" for a, b in p["chain"])
        secs.append(("How it works", f"<p>{p.get('chain_lead', 'Everything below moves together when you turn the main knob, in this order.')}</p><table class='kv num'>{ch}</table>"))

    ctl = ""
    for g, rows in p["controls"]:
        r = "".join(f"<tr><th>{n}</th><td class='rng'>{esc(rg)}</td><td>{d}</td></tr>" for n, rg, d in rows)
        ctl += f"<h3>{esc(g)}</h3><table class='ctl'><thead><tr><th>Control</th><th>Range</th><th>What it does</th></tr></thead><tbody>{r}</tbody></table>"
    if p.get("quality"):
        r = "".join(f"<tr><th>{a}</th><td class='rng'>{b}</td><td>{esc(c)}</td></tr>" for a, b, c in p["quality"])
        ctl += f"<h3>Quality settings</h3><table class='ctl'><thead><tr><th>Setting</th><th>Latency</th><th>Best for</th></tr></thead><tbody>{r}</tbody></table>"
    secs.append(("Controls reference", ctl))

    if p.get("guide"):
        g = f"<p>{esc(p.get('guide_lead', ''))}</p>"
        for axis, lead, rows in p["guide"]:
            r = "".join(f"<tr><th>{esc(a)}</th><td class='rng'>{esc(b)}</td><td>{esc(c)}</td></tr>" for a, b, c in rows)
            g += f"<h3>{esc(axis)}</h3><p>{esc(lead)}</p><table class='ctl'><thead><tr><th>Slice</th><th>Put on it</th><th>How it sounds</th></tr></thead><tbody>{r}</tbody></table>"
        secs.append((p.get("guide_title", "What to put on the slices"), g))

    if p.get("mode_groups"):
        n = sum(len(m) for _, _, m in p["mode_groups"])
        t = f"<p>{n} types, in the families and groups of the type list. CHARACTER changes its job with the type; its name above the knob shows what it does. DRIVE pushes the slice into the type and the slice keeps its level.</p>"
        for title, lead, ms in p["mode_groups"]:
            r = "".join(f"<tr><th>{esc(a)}</th><td class='rng'>{esc(c)}</td><td>{esc(d)}</td></tr>" for a, c, d in ms)
            t += f"<h3>{esc(title)}</h3><p>{esc(lead)}</p><table class='ctl'><thead><tr><th>Type</th><th>Character</th><th>What it does and how it sounds</th></tr></thead><tbody>{r}</tbody></table>"
        secs.append(("Types", t))

    if p.get("modes"):
        word = "SHAPE" if p["slug"] == "krush" else "CHARACTER"
        r = "".join(f"<tr><th>{esc(n)}</th><td class='rng'>{esc(c)}</td><td>{esc(d)}</td></tr>" for n, c, d in p["modes"])
        if p.get("modes_title"):
            c0, c2 = p.get("modes_cols", ("Style", "Sound"))
            secs.append((p.get("modes_section", "Styles"), f"<p>{esc(p['modes_lead'])}</p><table class='ctl'><thead><tr><th>{esc(c0)}</th><th>{esc(p['modes_word'])}</th><th>{esc(c2)}</th></tr></thead><tbody>{r}</tbody></table>"))
        else:
            secs.append(("Modes", f"<p>{word} changes its job with the mode; its label in the plugin shows what it does.</p><table class='ctl'><thead><tr><th>Mode</th><th>{word.title()}</th><th>Sound</th></tr></thead><tbody>{r}</tbody></table>"))

    if p.get("sidechain"):
        sc = "".join(f"<li>{t}</li>" for t in p["sidechain"])
        secs.append(("Sidechain", f"<p>{p.get('sidechain_lead', 'Classic sidechain compression turns the whole bass down on every kick. SPECTRAKILL only turns down the frequencies the kick is actually using, at the moment it uses them.')}</p><ol class='steps'>{sc}</ol>"))

    if p.get("presets") and not p.get("preset_dir"):
        r = "".join(f"<tr><th>{esc(n)}</th><td>{esc(d)}</td></tr>" for n, d in p["presets"])
        secs.append(("Presets", f"""<p>{p.get("presets_lead", "Pick a preset from the list at the top of the window, or step through them with the arrows. Each preset has a short description in the list.")}</p>
<table class="kv">{r}</table><p>{esc(p.get('presets_note', ''))}</p>"""))
    elif p.get("presets"):
        r = "".join(f"<tr><th>{esc(n)}</th><td>{esc(d)}</td></tr>" for n, d in p["presets"])
        d = p["preset_dir"]
        secs.append(("Presets", f"""<p>{p.get("presets_lead", "Pick a preset from the list at the top of the window, or step through them with the arrows. Each preset has a short description in the list.")}</p>
<table class="kv">{r}</table>
<h3>Your own presets</h3><p>{p.get("presets_save", "Click <b>SAVE</b> to store the current settings as a preset; <b>DELETE</b> removes one of your own.")} They are stored as files you can back up or share:</p>
<table class="kv"><tr><th>Windows</th><td><code>%APPDATA%\\{d}\\Presets</code></td></tr><tr><th>macOS</th><td><code>~/Library/Application Support/{d}/Presets</code></td></tr></table>"""))
    else:
        secs.append(("Saving your settings", "<p>All settings are saved with your project. To reuse a setting in other projects, use your DAW's own preset function for the plugin.</p>"))

    secs.append(("Latency", f"<p><b>{esc(p['latency'])}.</b> {p['latency_text']}</p>") if p.get("latency_text") else ("Latency", f"<p><b>{esc(p['latency'])}.</b> Your DAW reads the plugin's latency and delays the other tracks to match, so everything stays in time on playback. " + ("When recording through the plugin live, choose the lowest-latency setting." if p.get("quality") or "depending on" in p["latency"] else "When recording through the plugin live, bypass it.") + "</p>"))

    tips = "".join(f"<li>{t}</li>" for t in p["tips"])
    secs.append(("Tips", f"<ul class='tips'>{tips}</ul>"))

    tr = "".join(f"<tr><th>{q}</th><td>{a}</td></tr>" for q, a in p["trouble"] + for_plugin(p, TROUBLE_COMMON))
    secs.append(("Troubleshooting", f"<table class='kv wide'>{tr}</table>"))

    secs.append(("Support and contact", f"""
<p>Questions, bug reports and ideas: <b>{SITE['email']}</b>. For a bug, include the plugin name and version, your DAW and its version, your operating system, and what you did just before it went wrong.</p>
<p>Updates and the other Noise Division plugins: <b>noisedivision.net</b></p>
<p>{p['name']} is free. If it made it into your tracks, you can support new plugins and updates at <b>noisedivision.net/donate</b>.</p>
<h3>Terms</h3>
<p class="muted">{p['name']} is free to use in commercial and personal music. It is provided as is, without warranty of any kind. VST is a trademark of Steinberg Media Technologies GmbH. Audio Units, macOS and Logic Pro are trademarks of Apple Inc. All other product names are trademarks of their respective owners.</p>"""))

    toc = "".join(f"<li><span>{i + 1:02d}</span>{esc(t)}</li>" for i, (t, _) in enumerate(secs))
    body = "".join(f"<section class='{"brk" if t == "Installation" or (t == "Controls reference" and p["slug"] != "transplant") or (t == "Reading the display" and p["slug"] not in ("snapline", "transplant")) or (t == "The interface" and p.get("overview")) or t == p.get("spotlight", {}).get("title") else ""}{" keep" if t in ("Quick start", "Latency", "Tips", "Sidechain", "Styles", "The helpers") or (t == "How it works" and p["slug"] != "transplant") else ""}'><h2><span>{i + 1:02d}</span>{esc(t)}</h2>{h}</section>" for i, (t, h) in enumerate(secs))
    return f"""<!doctype html><html><head><meta charset="utf-8"><style>{FONT_CSS}
@page {{ size: A4; margin: 18mm 17mm 20mm; }}
body {{ margin: 0; font-family: Montserrat, sans-serif; font-size: 9.6pt; line-height: 1.55; color: #1b1c1f; }}
h2, h3, th, .toc li span, h2 span {{ font-family: "Chakra Petch", sans-serif; }}
h2 {{ font-size: 19pt; font-weight: 700; letter-spacing: .06em; text-transform: uppercase; margin: 0 0 5mm; padding-top: 3mm; border-top: .8mm solid #111214; display: flex; gap: 4mm; align-items: baseline; break-after: avoid; }}
h2 span {{ color: {acc}; font-size: 12pt; letter-spacing: .1em; }}
h3 {{ font-size: 11pt; font-weight: 700; letter-spacing: .12em; text-transform: uppercase; color: {acc}; margin: 6mm 0 2.5mm; break-after: avoid; }}
section {{ margin-bottom: 10mm; }}
section.brk {{ break-before: page; }}
section.keep {{ break-inside: avoid; }}
p {{ margin: 0 0 3mm; }}
ul, ol {{ margin: 0 0 3mm; padding-left: 5mm; }}
li {{ margin-bottom: 1.6mm; }}
b {{ font-weight: 650; }}
code {{ font-family: Consolas, monospace; font-size: 8.6pt; background: #f0f0f2; padding: .2mm 1.2mm; border-radius: .6mm; }}
.muted {{ color: #55585f; }}
ul.feat {{ list-style: none; padding: 0; }}
ul.feat li {{ padding-left: 5mm; position: relative; }}
ul.feat li::before {{ content: ""; position: absolute; left: 0; top: 1.8mm; width: 2mm; height: 2mm; background: {acc}; }}
.cols {{ display: grid; grid-template-columns: 1fr 1fr; gap: 8mm; }}
table {{ width: 100%; border-collapse: collapse; margin: 0 0 3mm; }}
th, td {{ text-align: left; vertical-align: top; padding: 2.2mm 3mm 2.2mm 0; border-bottom: .25mm solid #dcdde1; }}
tr {{ break-inside: avoid; }}
th {{ font-weight: 700; letter-spacing: .05em; white-space: nowrap; }}
table.kv th {{ width: 34mm; }}
table.kv.wide th {{ width: 62mm; white-space: normal; }}
table.ctl thead th {{ font-size: 7.6pt; letter-spacing: .16em; text-transform: uppercase; color: #6b6e75; font-weight: 600; border-bottom: .4mm solid #1b1c1f; }}
table.ctl tbody th {{ width: 34mm; white-space: normal; }}
table.ctl td.rng {{ width: 40mm; color: #55585f; font-size: 8.6pt; }}
ol.steps {{ counter-reset: s; list-style: none; padding: 0; }}
ol.steps li {{ counter-increment: s; position: relative; padding-left: 10mm; min-height: 7mm; }}
ol.steps li::before {{ content: counter(s); position: absolute; left: 0; top: -.4mm; width: 6.4mm; height: 6.4mm; border-radius: 50%; background: #111214; color: #fff; font-family: "Chakra Petch"; font-weight: 700; font-size: 9pt; display: flex; align-items: center; justify-content: center; }}
ul.tips {{ list-style: none; padding: 0; }}
ul.tips li {{ border-left: .8mm solid {acc}; padding: 1mm 0 1mm 4mm; margin-bottom: 3mm; }}
figure {{ margin: 0 0 5mm; text-align: center; }}
figure.annot {{ margin: 0 0 3mm; }}
figure.annot img {{ width: 100%; border-radius: 1.5mm; display: block; }}
figure.annot.tall img {{ width: auto; max-width: 100%; max-height: 222mm; margin: 0 auto; }}
div.facts3 {{ display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 5mm; font-size: 8pt; line-height: 1.45; }}
div.facts3 p {{ margin: 1mm 0 0; }}
p.cap {{ font-size: 8pt; color: #6a6d74; margin: -1mm 0 4mm; line-height: 1.45; }}
.vis {{ break-inside: avoid; margin-top: 6mm; }}
.vis.side {{ display: grid; grid-template-columns: 46% 1fr; gap: 7mm; align-items: start; }}
.vis.side .sidekey {{ padding-top: 14mm; }}
ol.key {{ list-style: none; padding: 0; margin: 0 0 4mm; }}
ol.key.two {{ columns: 2; column-gap: 8mm; }}
ol.key li {{ position: relative; padding-left: 8mm; margin-bottom: 1.8mm; break-inside: avoid; font-size: 9pt; line-height: 1.45; }}
ol.key li span {{ position: absolute; left: 0; top: .1mm; width: 5.4mm; height: 5.4mm; border-radius: 50%; background: {dict(snapline="#46f08f", peakslayer="#ff3038", bassyncer="#3d9bff", transplant="#2ee6d6", vitals="#ff3d8b", chainr="#2fd0ff", merge="#c8ff1f", fever="#ff4fd8", alloy="#ff9a3c", solid="#e65a48").get(p["slug"], "#ff7a3d")}; color: #111214; font-family: "Chakra Petch"; font-weight: 700; font-size: 8pt; display: flex; align-items: center; justify-content: center; }}
ol.key li b {{ font-family: "Chakra Petch"; font-weight: 700; letter-spacing: .04em; margin-right: 1mm; }}
img.ui {{ max-width: 100%; border-radius: 1.5mm; }}
img.ui.tall {{ max-height: 128mm; }}
img.ui.square {{ max-height: 120mm; }}
.toc {{ margin-bottom: 10mm; }}
.toc ol {{ list-style: none; padding: 0; columns: 2; column-gap: 10mm; }}
.toc li {{ display: flex; gap: 4mm; padding: 1.6mm 0; border-bottom: .25mm solid #dcdde1; font-weight: 500; break-inside: avoid; }}
.toc li span {{ color: {acc}; font-weight: 700; }}
.toc .label {{ font-family: "Chakra Petch"; font-weight: 700; font-size: 19pt; letter-spacing: .06em; text-transform: uppercase; border-top: .8mm solid #111214; padding-top: 3mm; margin-bottom: 4mm; }}
</style></head><body>
<div class="toc"><div class="label">Contents</div><ol>{toc}</ol></div>
{body}
</body></html>"""


def footer(p):
    return f"""<div style="width:100%;font-family:Montserrat,Arial,sans-serif;font-size:7.5pt;color:#8a8d95;padding:0 17mm;display:flex;justify-content:space-between;">
<span><b style="color:#1b1c1f;letter-spacing:.12em">{p['name']}</b> &nbsp;User manual &nbsp;·&nbsp; v{p.get('version', SITE['version'])}</span><span>noisedivision.net &nbsp;·&nbsp; <span class="pageNumber"></span> / <span class="totalPages"></span></span></div>"""


def main(only):
    out_dir = DOCS / "manuals"
    out_dir.mkdir(exist_ok=True)
    with sync_playwright() as pw:
        browser = pw.chromium.launch()
        page = browser.new_page()
        tmp = DOCS / "manuals" / "_render.html"     # rendered from a file so the fonts and images load
        for p in PLUGINS:
            if only and p["slug"] not in only:
                continue
            tmp.write_text(cover_html(p), encoding="utf-8"); page.goto(tmp.as_uri(), wait_until="networkidle")
            cover = page.pdf(format="A4", print_background=True, margin={"top": "0", "bottom": "0", "left": "0", "right": "0"})
            tmp.write_text(body_html(p), encoding="utf-8"); page.goto(tmp.as_uri(), wait_until="networkidle")
            body = page.pdf(format="A4", print_background=True, prefer_css_page_size=True, display_header_footer=True,
                            header_template="<span></span>", footer_template=footer(p))
            w = PdfWriter()
            w.add_page(PdfReader(io.BytesIO(cover)).pages[0])
            for pg in PdfReader(io.BytesIO(body)).pages:
                w.add_page(pg)
            w.add_metadata({"/Title": f"{p['name']} User Manual", "/Author": "Noise Division",
                            "/Subject": f"{p['name']} {p['kind']} plugin, version {p.get('version', SITE['version'])}"})
            dest = out_dir / f"{p['name']}-User-Manual.pdf"
            with open(dest, "wb") as f:
                w.write(f)
            print("wrote", dest.relative_to(HERE.parents[1]), len(w.pages), "pages")
        tmp.unlink(missing_ok=True)
        browser.close()


if __name__ == "__main__":
    main(sys.argv[1:])
