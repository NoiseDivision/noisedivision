// ------------------------------------------------------------------
// Settings. GITHUB_REPO is your GitHub "name/repository". The download
// buttons point at the files the build attaches to the newest Release.
// Donation links: paste the full address; "" shows a "not set up yet" note.
// ------------------------------------------------------------------
const GITHUB_REPO = "NoiseDivision/noisedivision";
const DONATE = {
  bmc: "https://buymeacoffee.com/noisedivision",
  paypal: "https://www.paypal.com/ncp/payment/PBA2MTR9843BS",
  stripe: "https://donate.stripe.com/aFacN69Ps6FJeaZ1RPdUY00",   // while this is "", the button stays hidden
};
// Visitor statistics (GoatCounter: no cookies). The code you chose at goatcounter.com, e.g. "noisedivision"; "" = off.
const STATS = "noisedivision";
const FILES = {
  peakslayer:  { win: "PEAKSLAYER-Windows.zip",  mac: "PEAKSLAYER-macOS.pkg" },
  shear:       { win: "SHEAR-Windows.zip",       mac: "SHEAR-macOS.pkg" },
  // legacy (downloads pinned to an older release on the legacy page)
  krush:       { win: "KRUSH-Windows.zip",       mac: "KRUSH-macOS.pkg" },
  masterfuse:  { win: "MASTERFUSE-Windows.zip",  mac: "MASTERFUSE-macOS.pkg" },
  spectrakill: { win: "SPECTRAKILL-Windows.zip", mac: "SPECTRAKILL-macOS.pkg" },
  dark:        { win: "DARK-Windows.zip",        mac: "DARK-macOS.pkg" },
  shrapnel:    { win: "SHRAPNEL-Windows.zip",    mac: "SHRAPNEL-macOS.pkg" },
  chainr:      { win: "CHAINR-Windows.zip",      mac: "CHAINR-macOS.pkg" },
  flashover:   { win: "FLASHOVER-Windows.zip",   mac: "FLASHOVER-macOS.pkg" },
  snapline:    { win: "SNAPLINE-Windows.zip",    mac: "SNAPLINE-macOS.pkg" },
  transplant:  { win: "TRANSPLANT-Windows.zip",  mac: "TRANSPLANT-macOS.pkg" },
  vitals:      { win: "VITALS-Windows.zip",      mac: "VITALS-macOS.pkg" },
  merge:       { win: "MERGE-Windows.zip",       mac: "MERGE-macOS.pkg" },
  fever:       { win: "FEVER-Windows.zip",       mac: "FEVER-macOS.pkg" },
  alloy:       { win: "ALLOY-Windows.zip",       mac: "ALLOY-macOS.pkg" },
  solid:       { win: "SOLID-Windows.zip",       mac: "SOLID-macOS.pkg" },
  sauce:       { win: "SAUCE-Windows.zip",       mac: "SAUCE-macOS.pkg" },
  hazmat:      { win: "HAZMAT-Windows.zip",      mac: "HAZMAT-macOS.pkg" },
  bassyncer:   { win: "BASSYNCER-Windows.zip",   mac: "BASSYNCER-macOS.pkg" },
  azimoth:     { win: "AZIMOTH-Windows.zip",     mac: "AZIMOTH-macOS.pkg" },
  spotlight:   { win: "SPOTLIGHT-Windows.zip",   mac: "SPOTLIGHT-macOS.pkg" },
  tarnish:     { win: "TARNISH-Windows.zip",     mac: "TARNISH-macOS.pkg" },
  quench:      { win: "QUENCH-Windows.zip",      mac: "QUENCH-macOS.pkg" },
  brunt:       { win: "BRUNT-Windows.zip",       mac: "BRUNT-macOS.pkg" },
  recall:      { win: "RECALL-Windows.zip",      mac: "RECALL-macOS.pkg" },
  tare:        { win: "TARE-Windows.zip",        mac: "TARE-macOS.pkg" },
  verdict:     { win: "VERDICT-Windows.zip",     mac: "VERDICT-macOS.pkg" },
  stitch:      { win: "STITCH-Windows.zip",      mac: "STITCH-macOS.pkg" },
  alligater:   { win: "ALLIGATER-Windows.zip",   mac: "ALLIGATER-macOS.pkg" },
  waver:       { win: "WAVER-Windows.zip",       mac: "WAVER-macOS.pkg" },
  tminus:      { win: "T-MINUS-Windows.zip",     mac: "T-MINUS-macOS.pkg" },
  decant:      { win: "DECANT-Windows.zip",      mac: "DECANT-macOS.pkg" },
  backdraft:   { win: "BACKDRAFT-Windows.zip",   mac: "BACKDRAFT-macOS.pkg" },
  // every plugin in one download
  suite:       { win: "NoiseDivision-Suite-Windows.zip", mac: "NoiseDivision-Suite-macOS.pkg" },
};

// accept "name/repo" or a pasted address like "https://github.com/name/repo/"
const REPO = GITHUB_REPO.trim().replace(/^https?:\/\/(www\.)?github\.com\//i, "").replace(/\.git$/i, "").replace(/\/+$/, "");

// ---- download buttons
for (const a of document.querySelectorAll("[data-download]")) {
  const key = a.dataset.download, file = FILES[key] && FILES[key][a.dataset.os];
  // legacy plugins: pinned to the last release that built them (data-tag)
  if (REPO && file) {
    a.href = a.dataset.tag ? `https://github.com/${REPO}/releases/download/${a.dataset.tag}/${file}` : `https://github.com/${REPO}/releases/latest/download/${file}`;
    // the download starts as usual; a moment later a short thank-you suggests a donation (at most once a month)
    a.addEventListener("click", (e) => { if (e.button === 0 && !e.metaKey && !e.ctrlKey && !e.shiftKey && !e.altKey) setTimeout(() => thanks(a.href, file, key === "suite"), 450); });
    continue;
  }
  a.addEventListener("click", (e) => {
    e.preventDefault();
    const note = document.querySelector(`[data-note="${key}"]`);
    if (note) { note.dataset.state = "missing"; note.textContent = "The downloads aren't up yet. Check back soon."; }
  });
}

// ---- visitor statistics: page views, plus an event for each download, manual, donate click and first play on a page
if (STATS && location.hostname === "noisedivision.net") {
  const el = document.createElement("script");
  el.async = true; el.src = "/assets/count.js";   // (our own copy of GoatCounter's script, so no other site can change what runs here)
  el.dataset.goatcounter = `https://${STATS}.goatcounter.com/count`;
  document.head.appendChild(el);
  let played = false;
  const event = (name) => { try { window.goatcounter.count({ path: name, title: name, event: true }); } catch (e) {} };
  document.addEventListener("click", (e) => {
    const a = e.target.closest("a, button"); if (!a) return;
    const href = a.getAttribute("href") || "";
    if (/\/releases\/.*\.(zip|pkg)$/.test(href)) event("download-" + href.split("/").pop().replace(/\.(zip|pkg)$/, ""));
    else if (href.includes("apps.microsoft.com")) event("store-" + (href.includes("9PDMM2K5XJ02") ? "VITALS" : "DECANT"));
    else if (/\.pdf$/.test(href)) event("manual-" + href.split("/").pop().replace(/(-User-Manual)?\.pdf$/, ""));
    else if (href.includes("buymeacoffee.com")) event("donate-coffee");
    else if (href.includes("paypal.com")) event("donate-paypal");
    else if (href.includes("stripe.com")) event("donate-stripe");
    else if (!played && a.matches("[class*=play]")) { played = true; event("listen-" + (location.pathname.split("/").filter(Boolean).pop() || "home")); }
  }, true);
}

// ---- after a download: "your download has started", and a gentle ask to donate (once every 30 days per browser)
function thanks(href, file, suite) {
  const KEY = "nd-thanks-shown", MONTH = 30 * 24 * 3600 * 1000;
  try { if (Date.now() - Number(localStorage.getItem(KEY) || 0) < MONTH) return; localStorage.setItem(KEY, String(Date.now())); } catch (e) {}
  if (!DONATE.bmc && !DONATE.paypal) return;
  let d = document.getElementById("dl-thanks");
  if (!d) {
    d = document.createElement("dialog");
    d.id = "dl-thanks"; d.className = "dl-thanks"; d.setAttribute("aria-labelledby", "dl-thanks-title");
    d.innerHTML = `
      <button class="x" type="button" aria-label="Close">×</button>
      <p class="label">Your download has started</p>
      <h2 id="dl-thanks-title">Enjoy the plugin</h2>
      <p class="msg">Noise Division plugins are free, and they'll stay free. If they're useful in your music, a small donation helps keep new ones coming.</p>
      <div class="donate-options">
        ${DONATE.bmc ? `<a class="donate-option beer" href="${DONATE.bmc}" target="_blank" rel="noopener"><span><strong>Buy me a beer <span class="emoji" aria-hidden="true">🍺</span></strong><span>On Buy Me a Coffee</span></span><span class="go">Cheers →</span></a>` : ""}
        ${DONATE.paypal ? `<a class="donate-option paypal" href="${DONATE.paypal}" target="_blank" rel="noopener"><span><strong>PayPal</strong><span>Any amount</span></span><span class="go">Donate →</span></a>` : ""}
        ${DONATE.stripe ? `<a class="donate-option paypal" href="${DONATE.stripe}" target="_blank" rel="noopener"><span><strong>Card or SEPA</strong><span>No account needed</span></span><span class="go">Tip →</span></a>` : ""}
      </div>
      <div class="foot"><button class="no" type="button">No thanks</button><span class="again">Download didn't start? <a href="#"></a></span></div>`;
    document.body.appendChild(d);
    const close = () => d.close();
    d.querySelector(".x").addEventListener("click", close);
    d.querySelector(".no").addEventListener("click", close);
    d.querySelectorAll(".donate-option").forEach((o) => o.addEventListener("click", () => setTimeout(close, 300)));
    d.addEventListener("click", (e) => { if (e.target === d) close(); });     // a click on the dimmed backdrop
  }
  d.querySelector("h2").textContent = suite ? "Enjoy the plugins" : "Enjoy the plugin";
  const again = d.querySelector(".again a"); again.href = href; again.textContent = "Try again";
  again.setAttribute("aria-label", "Download " + file + " again");
  if (typeof d.showModal === "function") { if (!d.open) d.showModal(); } else d.setAttribute("open", "");
}

// ---- donation buttons
const donateMsg = document.getElementById("donate-msg");
for (const a of document.querySelectorAll("[data-donate]")) {
  const url = DONATE[a.dataset.donate];
  if (url) { a.href = url; a.target = "_blank"; a.rel = "noopener"; a.hidden = false; continue; }
  a.addEventListener("click", (e) => {
    e.preventDefault();
    if (donateMsg) donateMsg.textContent = a.querySelector("strong").textContent + " isn't set up yet. Thanks for wanting to help!";
  });
}

// ---- Plugins dropdown: click or tap to open, hover on a mouse, Escape or click outside to close
for (const dd of document.querySelectorAll(".dd")) {
  const btn = dd.querySelector(".dd-btn"), panel = dd.querySelector(".dd-panel");
  let timer = 0, hoverAt = 0;
  const set = (open) => { clearTimeout(timer); dd.classList.toggle("open", open); btn.setAttribute("aria-expanded", String(open)); };
  // a mouse opens the menu on hover just before the click lands, so a click right after that keeps it open
  btn.addEventListener("click", () => set(!dd.classList.contains("open") || Date.now() - hoverAt < 600));
  if (matchMedia("(hover: hover) and (pointer: fine)").matches) {
    dd.addEventListener("mouseenter", () => { if (!dd.classList.contains("open")) hoverAt = Date.now(); set(true); });
    dd.addEventListener("mouseleave", () => { timer = setTimeout(() => set(false), 220); });
  }
  document.addEventListener("click", (e) => { if (!dd.contains(e.target)) set(false); });
  dd.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && dd.classList.contains("open")) { set(false); btn.focus(); }
    if (e.key === "ArrowDown" && dd.classList.contains("open")) {
      const links = [...panel.querySelectorAll("a")], i = links.indexOf(document.activeElement);
      links[Math.min(i + 1, links.length - 1)].focus(); e.preventDefault();
    }
    if (e.key === "ArrowUp" && dd.classList.contains("open")) {
      const links = [...panel.querySelectorAll("a")], i = links.indexOf(document.activeElement);
      if (i > 0) links[i - 1].focus(); else btn.focus();
      e.preventDefault();
    }
  });
  dd.addEventListener("focusout", (e) => { if (!dd.contains(e.relatedTarget)) set(false); });
}

// ---- copy the e-mail address (contact page)
for (const b of document.querySelectorAll("[data-copy]")) {
  b.addEventListener("click", async () => {
    const out = document.getElementById("copy-msg");
    try { await navigator.clipboard.writeText(b.dataset.copy); if (out) out.textContent = "Copied to the clipboard."; }
    catch { if (out) out.textContent = "Couldn't copy. Select the address and copy it by hand."; }
  });
}

// ---- plugin page: highlight the section you are reading in the sticky contents bar
const toc = document.querySelector(".toc");
if (toc && "IntersectionObserver" in window) {
  const links = new Map([...toc.querySelectorAll("a")].map((a) => [a.getAttribute("href").slice(1), a]));
  const seen = new Set();
  const io = new IntersectionObserver((entries) => {
    for (const en of entries) en.isIntersecting ? seen.add(en.target.id) : seen.delete(en.target.id);
    const first = [...links.keys()].find((id) => seen.has(id));
    for (const [id, a] of links) a.classList.toggle("on", id === first);
  }, { rootMargin: "-130px 0px -55% 0px" });
  for (const id of links.keys()) { const s = document.getElementById(id); if (s) io.observe(s); }
}

// ---- old one-page links (noisedivision.net/#krush) open the plugin's own page
if (document.body.dataset.page === "home") {
  const h = location.hash.slice(1).toLowerCase();
  if (FILES[h] && h !== "suite") location.replace(`plugins/${h}/`);
  else if (h === "donate") location.replace("donate/");
}

// ---- a sample and what was made from it (BACKDRAFT): one plays at a time; click the wave to jump
{ let now = null;
  for (const row of document.querySelectorAll(".mk-row")) {
    const wave = row.querySelector(".mk-wave"), btn = row.querySelector(".mk-play"); let au = null, raf = 0;
    const draw = () => { wave.style.setProperty("--p", au.duration ? au.currentTime / au.duration : 0); if (!au.paused) raf = requestAnimationFrame(draw); };
    const stop = () => { au.pause(); row.classList.remove("playing"); cancelAnimationFrame(raf); };
    const start = (at) => {
      if (!au) { au = new Audio(wave.dataset.src); au.addEventListener("ended", () => { stop(); au.currentTime = 0; wave.style.setProperty("--p", 0); }); }
      if (now && now !== stop) now(); now = stop;
      if (at != null) { const dur = au.duration || +row.dataset.dur; au.currentTime = at * dur; }
      au.play().then(() => { row.classList.add("playing"); cancelAnimationFrame(raf); draw(); }).catch(() => row.classList.remove("playing"));
    };
    btn.addEventListener("click", () => (row.classList.contains("playing") ? stop() : start()));
    wave.addEventListener("click", (e) => { const r = wave.getBoundingClientRect(); start(Math.min(0.99, Math.max(0, (e.clientX - r.left) / r.width))); });
  }
}

// ---- before / after player (plugin pages)
// Both versions play in sync; the switch crossfades between them in 15 ms, so you hear the
// difference at the same point in the music. Audio loads only when you press play.
for (const ab of document.querySelectorAll(".ab")) {
  const data = JSON.parse(ab.querySelector(".ab-data").textContent);
  const playBtn = ab.querySelector(".ab-play"), wave = ab.querySelector(".ab-wave"), canvas = wave.querySelector("canvas");
  const tabs = [...ab.querySelectorAll("[data-clip]")], sides = [...ab.querySelectorAll("[data-side]")].filter((b) => b.tagName === "BUTTON");
  const settingEl = ab.querySelector(".ab-setting"), levelEl = ab.querySelector(".ab-level"), matchBox = ab.querySelector(".ab-match input");
  const accent = getComputedStyle(document.documentElement).getPropertyValue("--accent").trim() || "#ff3038";
  let ctx = null, gB = null, gA = null, srcs = [], buffers = {}, clip = data.clips[0], side = "before";   // every player starts on BEFORE
  let playing = false, startAt = 0, offset = 0, raf = 0, token = 0;

  const url = (which, id) => `${data.base}${which}/${id}.mp3`;
  const duration = () => (buffers[url("before", clip.id)] || {}).duration || 0;
  const pos = () => { const d = duration(); if (!d) return 0; const t = playing ? offset + ctx.currentTime - startAt : offset; return ((t % d) + d) % d; };
  const afterGain = () => (data.keepLevel && matchBox && matchBox.checked ? Math.pow(10, -clip.louder / 20) : 1);

  function levelText() {
    if (!data.keepLevel) return "";
    if (matchBox && matchBox.checked) return `After turned down ${Math.abs(clip.louder).toFixed(1)} dB to match`;
    const v = clip.louder;
    return Math.abs(v) < 0.3 ? "Same loudness" : `After is ${Math.abs(v).toFixed(1)} dB ${v > 0 ? "louder" : "quieter"}`;
  }
  function showClip() {
    settingEl.textContent = clip.setting;
    levelEl.textContent = levelText();
    tabs.forEach((t) => t.setAttribute("aria-selected", String(t.dataset.clip === clip.id)));
    draw();
  }
  function applyGains(fade = 0.015) {
    if (!ctx) return;
    const t = ctx.currentTime;
    for (const [g, v] of [[gB, side === "before" ? 1 : 0], [gA, side === "after" ? afterGain() : 0]]) {
      g.gain.cancelScheduledValues(t); g.gain.setValueAtTime(g.gain.value, t); g.gain.linearRampToValueAtTime(v, t + fade);
    }
  }
  function setSide(s) {
    side = s; ab.dataset.side = s;
    sides.forEach((b) => b.setAttribute("aria-pressed", String(b.dataset.side === s)));
    applyGains(); draw();
  }
  async function load(id) {
    const need = [url("before", id), url(data.plugin, id)].filter((u) => !buffers[u]);
    await Promise.all(need.map(async (u) => {
      const r = await fetch(u); if (!r.ok) throw new Error(u);
      buffers[u] = await ctx.decodeAudioData(await r.arrayBuffer());
    }));
  }
  function stopSources() { srcs.forEach((s) => { try { s.stop(); } catch {} s.disconnect(); }); srcs = []; }
  function startSources(at) {
    stopSources();
    const t = ctx.currentTime + 0.03;
    for (const [which, g] of [["before", gB], [data.plugin, gA]]) {
      const s = ctx.createBufferSource(); s.buffer = buffers[url(which, clip.id)]; s.loop = true;
      s.connect(g); s.start(t, at); srcs.push(s);
    }
    startAt = t; offset = at;
  }
  async function play() {
    if (!ctx) {
      try { if (navigator.audioSession) navigator.audioSession.type = "playback"; } catch {}   // iPhone: play even with the ring switch on silent
      ctx = new (window.AudioContext || window.webkitAudioContext)();
      gB = ctx.createGain(); gA = ctx.createGain(); gB.connect(ctx.destination); gA.connect(ctx.destination);
      gB.gain.value = 0; gA.gain.value = 0;
    }
    await ctx.resume();
    const my = ++token;
    ab.classList.add("loading");
    try { await load(clip.id); } catch { ab.classList.remove("loading"); levelEl.innerHTML = '<span class="ab-err">Couldn\'t load the audio.</span>'; return; }
    ab.classList.remove("loading");
    if (my !== token) return;
    // stop any other player on the page
    document.querySelectorAll(".ab.playing").forEach((o) => o !== ab && o.querySelector(".ab-play").click());
    startSources(pos());
    playing = true; ab.classList.add("playing"); playBtn.setAttribute("aria-label", "Pause");
    applyGains(0.01); tick();
  }
  function pause() {
    if (!playing) return;
    offset = pos(); playing = false; token++;
    applyGains(0.01); gB.gain.linearRampToValueAtTime(0, ctx.currentTime + 0.02); gA.gain.linearRampToValueAtTime(0, ctx.currentTime + 0.02);
    setTimeout(() => { if (!playing) stopSources(); }, 40);
    ab.classList.remove("playing"); playBtn.setAttribute("aria-label", "Play");
    cancelAnimationFrame(raf); draw();
  }
  function tick() { draw(); if (playing) raf = requestAnimationFrame(tick); }

  function draw() {
    const dpr = window.devicePixelRatio || 1, w = canvas.clientWidth, h = canvas.clientHeight;
    if (!w) return;
    if (canvas.width !== Math.round(w * dpr)) { canvas.width = Math.round(w * dpr); canvas.height = Math.round(h * dpr); }
    const g = canvas.getContext("2d"); g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, w, h);
    const d = duration(), p = d ? pos() / d : 0, mid = h / 2;
    const top = Math.max(1, ...clip.wb, ...clip.wa);      // fill the height with the louder of the two
    const bars = (src, color, alpha, played) => {
      const n = Math.min(src.length, Math.floor(w / 3)), bw = w / n, vals = [];
      for (let i = 0; i < n; i++) {                           // fewer, wider bars on a narrow screen
        let m = 0; for (let j = Math.floor(i * src.length / n); j < Math.floor((i + 1) * src.length / n); j++) m = Math.max(m, src[j]);
        vals.push(m);
      }
      for (let i = 0; i < n; i++) {
        const x = i * bw, a = (played && x / w < p) ? 1 : alpha, v = Math.max(1, (vals[i] / top) * (h / 2 - 6));
        g.globalAlpha = a; g.fillStyle = color; g.fillRect(x + 0.5, mid - v, Math.max(1, bw - 1.5), v * 2);
      }
      g.globalAlpha = 1;
    };
    const after = side === "after";
    bars(after ? clip.wb : clip.wa, "#5a5d65", 0.35, false);                 // the other version, faint, behind
    bars(after ? clip.wa : clip.wb, after ? accent : "#c6c8cc", 0.45, true);  // the one you hear
    if (d) { g.fillStyle = "#fff"; g.fillRect(Math.round(p * w), 0, 2, h); }
    wave.setAttribute("aria-valuenow", String(Math.round(p * 100)));
  }

  playBtn.addEventListener("click", () => (playing ? pause() : play()));
  sides.forEach((b) => b.addEventListener("click", () => setSide(b.dataset.side)));
  tabs.forEach((t) => t.addEventListener("click", async () => {
    if (t.dataset.clip === clip.id) return;
    const was = playing; if (was) pause();
    clip = data.clips.find((c) => c.id === t.dataset.clip); offset = 0; showClip();
    if (was) play();
  }));
  if (matchBox) matchBox.addEventListener("change", () => { levelEl.textContent = levelText(); applyGains(0.03); });
  const seek = (frac) => { const d = duration(); offset = Math.min(Math.max(frac, 0), 0.999) * (d || 0); if (playing) startSources(offset); draw(); };
  wave.addEventListener("click", (e) => { const r = wave.getBoundingClientRect(); if (duration()) seek((e.clientX - r.left) / r.width); else play(); });
  wave.addEventListener("keydown", (e) => {
    const d = duration(); if (!d) return;
    if (e.key === "ArrowRight" || e.key === "ArrowLeft") { seek(pos() / d + (e.key === "ArrowRight" ? 0.05 : -0.05)); e.preventDefault(); }
  });
  document.addEventListener("keydown", (e) => {
    if (e.target.closest("input, textarea, select") || e.ctrlKey || e.metaKey || e.altKey) return;
    if (e.key === "b" || e.key === "B") setSide(side === "after" ? "before" : "after");
  });
  window.addEventListener("resize", draw);
  showClip();
}

// ---- video demo (plugin pages): BEFORE / AFTER with the plugin's window playing along, and a slider through the
// passes the clip was bounced at. All passes play in sync; the slider crossfades between the two nearest passes
// (equal power) and shows the nearest one's picture; BEFORE greys the picture out. Nothing loads before play.
for (const vd of document.querySelectorAll(".vd")) {
  const data = JSON.parse(vd.querySelector(".vd-data").textContent);
  const q = (s) => vd.querySelector(s);
  const screen = q(".vd-screen"), poster = q(".vd-poster"), big = q(".vd-big"), badge = q(".vd-badge"), loadingEl = q(".vd-loading");
  const playBtn = q(".ab-play"), range = q(".vd-range"), amount = q(".vd-amount"), nameEl = q(".vd-name"), valEl = q(".vd-val"), ticks = q(".vd-ticks");
  const settingEl = q(".ab-setting"), levelEl = q(".ab-level"), matchBox = q(".ab-match input");
  const tabs = [...vd.querySelectorAll("[data-clip]")], sides = [...vd.querySelectorAll(".ab-switch button")];
  let clip = data.clips[0], vids = [], ctx = null, gB = null, gains = [], srcs = [], buffers = null, loadedFor = null;
  let side = "before", playing = false, t0 = 0, offset = 0, dur = 0, token = 0;

  const ctl = () => clip.control || null;
  const vals = () => clip.passes.map((p) => p.v);
  const valueAt = (t) => { const v = vals(); return v[0] + (v[v.length - 1] - v[0]) * t; };      // t: 0..1 along the slider
  const tOf = (x) => { const v = vals(); return v.length > 1 ? (x - v[0]) / (v[v.length - 1] - v[0]) : 1; };
  const fmt = (x) => { const c = ctl(); const s = Math.abs(x) < 1e-9 ? 0 : x; return (c.prefix && s > 0 ? c.prefix : "") + s.toFixed(c.dec).replace("-", "−") + c.suffix; };
  const choices = () => (clip.control && clip.control.choices) || null;    // a choice between passes (buttons) instead of a slider
  function weights() {
    const n = clip.passes.length, w = new Array(n).fill(0);
    if (n === 1) { w[0] = 1; return { w, near: 0 }; }
    if (choices()) { const k = side === "after2" ? 1 : 0; w[k] = 1; return { w, near: k, i: k, t: 0, pick: k }; }
    const v = vals(), x = valueAt(range.value / 1000);
    let i = 0; while (i < n - 2 && (x - v[i + 1]) * Math.sign(v[n - 1] - v[0]) > 0) i++;
    const t = Math.min(1, Math.max(0, (x - v[i]) / (v[i + 1] - v[i])));
    w[i] = Math.cos(t * Math.PI / 2); w[i + 1] = Math.sin(t * Math.PI / 2);
    return { w, near: t < 0.5 ? i : i + 1, i, t };
  }
  function louder() {
    const { w, i, t, pick } = weights(), P = clip.passes;
    const l = P.length === 1 ? P[0].lufs : pick !== undefined ? P[pick].lufs : P[i].lufs + (P[i + 1].lufs - P[i].lufs) * t;
    return l - clip.beforeLufs;
  }
  function apply(ramp = 0.03) {
    const c = ctl(), { w, near } = weights();
    if (c && !choices()) { const x = valueAt(range.value / 1000); valEl.textContent = fmt(x); range.style.setProperty("--p", (range.value / 10) + "%"); range.setAttribute("aria-valuetext", fmt(x)); }
    vids.forEach((v, k) => v.classList.toggle("on", k === near));
    if (data.keepLevel) {
      const L = louder();
      levelEl.textContent = matchBox && matchBox.checked ? `After turned down ${Math.abs(L).toFixed(1)} dB to match`
        : Math.abs(L) < 0.3 ? "Same loudness" : `After is ${Math.abs(L).toFixed(1)} dB ${L > 0 ? "louder" : "quieter"}`;
    } else levelEl.textContent = "";
    if (!ctx || !gB) return;
    const now = ctx.currentTime, match = data.keepLevel && matchBox && matchBox.checked;
    gB.gain.setTargetAtTime(side === "before" ? 1 : 0, now, ramp);
    gains.forEach((g, k) => g.gain.setTargetAtTime(side !== "before" ? w[k] * (match && !clip.passes[k].fixed ? Math.pow(10, -(clip.passes[k].lufs - clip.beforeLufs) / 20) : 1) : 0, now, ramp));   // (fixed: turned up on purpose, never matched)
  }
  function setSide(s) {
    side = s; vd.dataset.side = s;
    sides.forEach((b) => b.setAttribute("aria-pressed", String(b.dataset.side === s)));
    const ch = choices();
    badge.textContent = s === "before" ? "Before · plugin off" : ch ? `${ch[s === "after2" ? 1 : 0]} · ${data.name} on` : `After · ${data.name} on`;
    apply(0.015);
  }
  function showClip() {
    const c = ctl();
    screen.style.aspectRatio = `${clip.w}/${clip.h}`;
    screen.style.maxWidth = `calc(72vh * ${(clip.w / clip.h).toFixed(4)})`;      // (a tall window stays on screen)
    poster.src = `${data.base}${clip.id}/poster.jpg`; poster.width = clip.w; poster.height = clip.h; poster.classList.remove("gone");
    settingEl.textContent = clip.setting;
    tabs.forEach((t) => t.setAttribute("aria-selected", String(+t.dataset.clip === data.clips.indexOf(clip))));
    vids.forEach((v) => { v.pause(); v.removeAttribute("src"); v.load(); v.remove(); }); vids = [];
    if (!clip.still) clip.passes.forEach((p, k) => {      // (a still: bounced elsewhere; the picture is the plugin's window)
      const v = document.createElement("video");
      v.muted = true; v.playsInline = true; v.loop = true; v.preload = "none"; v.dataset.src = `${data.base}${clip.id}/p${k}.mp4`;
      v.setAttribute("aria-hidden", "true"); v.style.zIndex = k + 1; screen.insertBefore(v, badge); vids.push(v);
    });
    // a choice between passes: a button for each next to Before, no slider
    const ch = choices(), sw = vd.querySelector(".ab-switch"), a1 = sw.querySelector('[data-side="after"]'), a2 = sw.querySelector('[data-side="after2"]');
    sw.classList.toggle("three", !!ch); a2.hidden = !ch; a1.textContent = ch ? ch[0] : "After"; if (ch) a2.textContent = ch[1];
    if (!ch && side === "after2") { side = "after"; vd.dataset.side = side; sides.forEach((b) => b.setAttribute("aria-pressed", String(b.dataset.side === side))); }
    amount.hidden = !c || !!ch;
    if (c && !ch) {
      nameEl.textContent = c.name;
      range.setAttribute("aria-label", c.name);
      range.value = Math.round(tOf(c.start) * 1000);
      ticks.innerHTML = "";
      for (const p of clip.passes) {
        const s = document.createElement("span"); s.style.left = (tOf(p.v) * 100) + "%"; s.textContent = fmt(p.v).replace(c.suffix, "");
        if (c.mark !== null && Math.abs(p.v - c.mark) < 1e-6) { s.className = "mark"; s.title = c.markLabel; }
        ticks.append(s);
      }
    }
    vd.classList.toggle("no-amount", !c || !!ch);
    apply();
  }
  async function load() {
    if (loadedFor === clip) return;
    const my = ++token;
    if (!ctx) ctx = new (window.AudioContext || window.webkitAudioContext)();
    vd.classList.add("loading"); loadingEl.hidden = false;
    const files = ["before", ...clip.passes.map((p, k) => `p${k}`)];
    const bufs = await Promise.all(files.map((f) => fetch(`${data.base}${clip.id}/${f}.mp3`).then((r) => { if (!r.ok) throw new Error(r.status); return r.arrayBuffer(); }).then((a) => ctx.decodeAudioData(a))));
    if (my !== token) throw new Error("stale");
    buffers = bufs; dur = Math.min(...bufs.map((b) => b.duration)); loadedFor = clip;
    if (gB) { gB.disconnect(); gains.forEach((g) => g.disconnect()); }
    gB = ctx.createGain(); gB.connect(ctx.destination);
    gains = clip.passes.map(() => { const g = ctx.createGain(); g.gain.value = 0; g.connect(ctx.destination); return g; });
    vd.classList.remove("loading"); loadingEl.hidden = true;
  }
  const pos = () => (playing ? ((ctx.currentTime - t0) % dur + dur) % dur : offset);
  function stopSources() { srcs.forEach((s) => { try { s.stop(); } catch (e) {} s.disconnect(); }); srcs = []; }
  async function play() {
    try { await load(); } catch (e) { if (e.message !== "stale") { vd.classList.remove("loading"); loadingEl.hidden = true; levelEl.innerHTML = '<span class="ab-err">Couldn\'t load the demo.</span>'; } return; }
    if (ctx.state === "suspended") await ctx.resume();
    document.querySelectorAll(".vd.playing, .ab.playing").forEach((o) => o !== vd && o.querySelector(".ab-play").click());
    const when = ctx.currentTime + 0.08;
    stopSources();
    srcs = buffers.map((b, k) => { const s = ctx.createBufferSource(); s.buffer = b; s.loop = true; s.loopEnd = dur; s.connect(k === 0 ? gB : gains[k - 1]); s.start(when, offset % dur); return s; });
    t0 = when - offset; playing = true; vd.classList.add("playing"); playBtn.setAttribute("aria-label", "Pause"); big.setAttribute("aria-label", "Pause");
    vids.forEach((v) => { if (!v.src) { v.src = v.dataset.src; v.preload = "auto"; } v.currentTime = offset; const pr = v.play(); if (pr) pr.catch(() => {}); });
    if (!clip.still) poster.classList.add("gone");
    apply(); requestAnimationFrame(sync);
  }
  function pause() {
    if (!playing) return;
    offset = pos(); playing = false; stopSources(); vids.forEach((v) => v.pause());
    vd.classList.remove("playing"); playBtn.setAttribute("aria-label", "Play"); big.setAttribute("aria-label", "Play");
  }
  function sync() {      // keep every picture on the sound's clock
    if (!playing) return;
    const t = pos();
    vids.forEach((v) => {
      if (v.seeking || v.readyState < 2) return;
      const d = Math.abs(v.currentTime - t);
      if (d > 0.1 && d < dur - 0.1) v.currentTime = t;
      if (v.paused) { const pr = v.play(); if (pr) pr.catch(() => {}); }
    });
    requestAnimationFrame(sync);
  }
  const toggle = () => (playing ? pause() : play());
  playBtn.addEventListener("click", toggle); big.addEventListener("click", (e) => { e.stopPropagation(); toggle(); }); screen.addEventListener("click", toggle);
  sides.forEach((b) => b.addEventListener("click", () => setSide(b.dataset.side)));
  range.addEventListener("input", () => apply());
  if (matchBox) matchBox.addEventListener("change", () => apply());
  tabs.forEach((t) => t.addEventListener("click", () => {
    const c = data.clips[+t.dataset.clip]; if (c === clip) return;
    const was = playing; pause(); token++; clip = c; offset = 0; showClip();
    if (was) play();
  }));
  document.addEventListener("keydown", (e) => {
    if (e.target.closest("textarea, select, input:not([type=range])") || e.ctrlKey || e.metaKey || e.altKey) return;
    if (e.key === "b" || e.key === "B") setSide(side === "after" ? "before" : "after");
  });
  if (matchBox && data.matchOn) matchBox.checked = true;      // (FLASHOVER: starts matched, it gets a lot louder)
  showClip();
}

/* clips that play one after another, on a loop (VITALS: the strip). Two <video>s: one plays while the next loads. */
document.querySelectorAll("[data-playlist]").forEach((box) => {
  const files = JSON.parse(box.dataset.playlist), vids = [...box.querySelectorAll("video")], dots = [...box.querySelectorAll(".pl-dots button")];
  if (files.length < 2 || vids.length < 2) return;
  const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
  let at = 0, front = 0, visible = true;
  vids.forEach((v) => { v.loop = false; v.muted = true; });
  if (still) { vids[0].autoplay = false; vids[0].pause(); vids[0].controls = true; }
  const mark = () => dots.forEach((d, i) => d.setAttribute("aria-current", i === at ? "true" : "false"));
  const preload = () => { const back = vids[1 - front]; back.src = files[(at + 1) % files.length]; back.load(); };
  const play = (v) => { if (visible && !(still && !v.controls)) { const p = v.play(); if (p) p.catch(() => {}); } };
  const swapTo = (k, v) => {
    const old = vids[front]; front = vids.indexOf(v); at = k;
    v.classList.add("on"); old.classList.remove("on"); old.pause(); old.removeAttribute("aria-label");
    v.setAttribute("aria-label", vids[0].getAttribute("aria-label") || ""); if (still) { v.controls = true; old.controls = false; }
    mark(); setTimeout(preload, 300);
  };
  vids.forEach((v) => v.addEventListener("ended", () => {
    if (v !== vids[front]) return;
    const next = vids[1 - front]; next.currentTime = 0; swapTo((at + 1) % files.length, next); play(next);
  }));
  dots.forEach((d, k) => d.addEventListener("click", () => {
    if (k === at) return;
    const next = vids[1 - front]; next.src = files[k]; next.load(); swapTo(k, next); play(next);
  }));
  mark(); preload();
  if ("IntersectionObserver" in window) new IntersectionObserver((es) => es.forEach((e) => {
    visible = e.isIntersecting; if (visible) play(vids[front]); else vids[front].pause();
  })).observe(box);
});

// ---- a looping clip with a cut for narrow screens: choose before anything loads
for (const v of document.querySelectorAll("video[data-src]")) {
  const narrow = v.dataset.srcMobile && window.matchMedia("(max-width: 700px)").matches;
  if (narrow) {
    v.poster = v.dataset.posterMobile;
    const [w, h] = v.dataset.arMobile.split("/");
    v.width = +w; v.height = +h; v.closest("figure").style.setProperty("--ar", `${w}/${h}`);
  }
  v.src = narrow ? v.dataset.srcMobile : v.dataset.src;
  v.play().catch(() => {});
}

// ---- SCREENS: a picture opens over the page; the X, a click anywhere or Esc closes it (arrows: the next / previous)
(() => {
  const links = [...document.querySelectorAll(".gal-item a, a.sc-zoom")];
  if (!links.length) return;
  const box = document.createElement("div");
  box.className = "lightbox"; box.hidden = true;
  box.setAttribute("role", "dialog"); box.setAttribute("aria-modal", "true"); box.setAttribute("aria-label", "Picture");
  box.innerHTML = '<button type="button" class="lb-close" aria-label="Close">&times;</button><figure><img alt=""><figcaption></figcaption></figure>';
  document.body.append(box);
  const img = box.querySelector("img"), cap = box.querySelector("figcaption"), close = box.querySelector(".lb-close");
  let at = -1, back = null;
  const show = (i) => {
    at = (i + links.length) % links.length;
    const a = links[at], fig = a.closest("figure");
    img.src = a.href; img.alt = a.querySelector("img").alt;
    cap.textContent = a.dataset.cap ? a.dataset.cap : fig.querySelector("h3") ? fig.querySelector("h3").textContent : (fig.querySelector("figcaption") || {}).textContent || "";
  };
  const open = (i) => { back = document.activeElement; show(i); box.hidden = false; document.documentElement.classList.add("lb-open"); close.focus(); };
  const shut = () => { box.hidden = true; img.removeAttribute("src"); document.documentElement.classList.remove("lb-open"); if (back) back.focus(); };
  links.forEach((a, i) => a.addEventListener("click", (e) => { if (e.metaKey || e.ctrlKey || e.shiftKey) return; e.preventDefault(); open(i); }));
  box.addEventListener("click", shut);   // anywhere, the picture too
  document.addEventListener("keydown", (e) => {
    if (box.hidden) return;
    if (e.key === "Escape") shut();
    else if (e.key === "ArrowRight") show(at + 1);
    else if (e.key === "ArrowLeft") show(at - 1);
    else if (e.key === "Tab") { e.preventDefault(); close.focus(); }
  });
})();

// ---- mode cards (plugin pages' SCREENS): one card at a time, the arrows flip to the next one.
// Also a swipe on touch screens and the arrow keys once the cards have focus. Click a picture: full size (lightbox).
document.querySelectorAll(".flip").forEach((flip) => {
  const cards = [...flip.querySelectorAll(".gal-item")], n = cards.length;
  if (n < 2) return;
  flip.classList.add("js");
  const count = flip.querySelector(".flip-count b"), dotsBox = flip.querySelector(".flip-dots");
  const dots = cards.map((c, i) => {
    const d = document.createElement("button"); d.type = "button";
    d.setAttribute("aria-label", `Screen ${i + 1}: ${(c.querySelector("h3") || {}).textContent || ""}`);
    d.addEventListener("click", () => go(i)); dotsBox.appendChild(d); return d;
  });
  let at = 0;
  const stage = flip.querySelector(".flip-stage");
  // the cards lie on top of each other: the stage takes the open card's height, the arrows its picture's middle
  const fit = () => { const c = cards[at], im = c.querySelector("img");
    stage.style.height = `${c.offsetHeight}px`; flip.style.setProperty("--ih", `${im.offsetHeight || im.getBoundingClientRect().height}px`); };
  const go = (i, dir) => {
    i = (i + n) % n; if (i === at) return;
    flip.classList.toggle("back", dir ? dir < 0 : i < at);
    cards[at].classList.remove("on"); cards[i].classList.add("on"); at = i;
    count.textContent = i + 1; dots.forEach((d, k) => d.classList.toggle("on", k === i)); fit();
    const next = cards[(i + 1) % n].querySelector("img"); if (next) next.loading = "eager";   // have the next one ready
  };
  dots[0].classList.add("on");
  flip.querySelector(".flip-prev").addEventListener("click", () => go(at - 1, -1));
  flip.querySelector(".flip-next").addEventListener("click", () => go(at + 1, 1));
  flip.tabIndex = -1;
  flip.addEventListener("keydown", (e) => {
    if (document.documentElement.classList.contains("lb-open")) return;
    if (e.key === "ArrowRight") { go(at + 1, 1); e.preventDefault(); }
    if (e.key === "ArrowLeft") { go(at - 1, -1); e.preventDefault(); }
  });
  let x0 = null, y0 = 0;
  flip.addEventListener("touchstart", (e) => { x0 = e.touches[0].clientX; y0 = e.touches[0].clientY; }, { passive: true });
  flip.addEventListener("touchend", (e) => {
    if (x0 === null) return;
    const dx = e.changedTouches[0].clientX - x0, dy = e.changedTouches[0].clientY - y0; x0 = null;
    if (Math.abs(dx) > 45 && Math.abs(dx) > Math.abs(dy) * 1.4) go(at + (dx < 0 ? 1 : -1), dx < 0 ? 1 : -1);
  });
  const first = cards[1].querySelector("img"); if (first) first.loading = "eager";
  cards.forEach((c) => c.querySelector("img").addEventListener("load", fit));
  window.addEventListener("resize", fit); fit();
});

// ---- home page scroll motion. One scroll handler (in requestAnimationFrame) for what follows the scroll
// position, IntersectionObserver for the reveals. The page's <head> puts class "m" on <html> before anything
// draws, so nothing jumps when this starts. With "reduce motion" on, the hero doesn't drift.
(() => {
  const root = document.documentElement;
  const home = document.querySelector(".hero .stack");
  if (!home) { root.classList.remove("m"); return; }
  root.classList.add("m");
  const reduce = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  const phone = window.matchMedia("(max-width: 960px)");
  const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v));
  const vh = () => window.innerHeight;
  const each = [];   // functions run once a frame while scrolling
  const $$ = (q) => [...document.querySelectorAll(q)];

  // ---- the bar along the top: how far down the page you are
  const bar = document.createElement("div"); bar.className = "scroll-bar"; document.body.prepend(bar);
  each.push((y) => bar.style.setProperty("--p", clamp(y / (root.scrollHeight - vh()))));

  // ---- reveals: things slide up into place as they come into view, staggered in rows
  const io = new IntersectionObserver((es) => es.forEach((e) => { if (e.isIntersecting) { e.target.classList.add("in"); io.unobserve(e.target); } }), { rootMargin: "0px 0px -10% 0px" });
  const mark = (els, step = 0.08, cols = 3) => els.forEach((el, i) => { el.classList.add("rv"); el.style.setProperty("--d", `${(i % cols) * step}s`); io.observe(el); });

  // ---- hero: the windows come in one after another, then (on wide screens) drift apart at different speeds
  const hero = document.querySelector(".hero"), copy = hero.querySelector(".wrap > div");
  requestAnimationFrame(() => { hero.classList.add("in"); home.classList.add("in"); });
  const [s1, s2, s3] = [".s-1", ".s-2", ".s-3"].map((q) => home.querySelector(q));
  each.push((y) => {
    const p = reduce || phone.matches ? 0 : clamp(y / Math.max(1, hero.offsetHeight));
    s1.style.transform = p ? `translate3d(0, ${-30 * p}px, 0) scale(${1 + 0.05 * p})` : "";
    s2.style.transform = p ? `translate3d(${40 * p}px, ${-110 * p}px, 0) rotate(${2.5 * p}deg)` : "";
    s3.style.transform = p ? `translate3d(${-40 * p}px, ${70 * p}px, 0) rotate(${-2.5 * p}deg)` : "";
    copy.style.transform = p ? `translate3d(0, ${70 * p}px, 0)` : ""; copy.style.opacity = p ? 1 - 0.85 * p : "";
  });
  mark($$(".card"));
  mark($$(".section-head, .suite .txt, .suite-dl, .donate .wrap > *"), 0.1, 2);
  mark($$(".facts .f"), 0.12, 3);

  // ---- the suite's number counts up when it comes into view
  const num = (() => { const h = document.querySelector("#su-title"); if (!h) return null;
    h.innerHTML = h.innerHTML.replace(/(\d+)/, '<span class="count-up" data-n="$1">$1</span>'); return h.querySelector(".count-up"); })();
  if (num) new IntersectionObserver((es, o) => es.forEach((e) => {
    if (!e.isIntersecting) return; o.disconnect();
    const n = +num.dataset.n, t0 = performance.now();
    const tick = (t) => { const k = clamp((t - t0) / 900); num.textContent = Math.round(n * (1 - Math.pow(1 - k, 3))); if (k < 1) requestAnimationFrame(tick); };
    requestAnimationFrame(tick);
  }), { threshold: .6 }).observe(num);

  // ---- the plugins by job: each job gets a lead-in, then a stretch of scroll per plugin.
  // Clicking a plugin's name scrolls to its stretch, so its picture and line open.
  const chs = document.querySelector(".chapters");
  if (chs) {
    const chapters = [...chs.querySelectorAll(".ch")], navBtns = [...chs.querySelectorAll(".ch-nav button")];
    const LEAD = 0.55, PER = 0.42;   // in screen heights
    const spans = chapters.map((c) => LEAD + PER * +c.dataset.n), total = spans.reduce((a, b) => a + b, 0);
    const size = () => { chs.style.height = `${vh() * (total + 1)}px`; };
    size(); window.addEventListener("resize", size);
    let chOn = -1; const plOn = chapters.map(() => -1);
    const set = (i, k) => {
      if (i !== chOn) {
        chOn = i;
        chapters.forEach((c, j) => { c.classList.toggle("on", j === i); c.classList.toggle("past", j < i); });
        navBtns.forEach((b, j) => b.classList.toggle("on", j === i));
      }
      if (k !== plOn[i]) {
        plOn[i] = k;
        const imgs = [...chapters[i].querySelectorAll(".ch-stage img")], rows = [...chapters[i].querySelectorAll(".ch-list li")];
        imgs.forEach((im, j) => { const d = j - k; im.classList.toggle("gone", d < 0); im.style.setProperty("--d", Math.max(0, Math.min(d, 3))); im.style.zIndex = 10 - Math.abs(d); });
        rows.forEach((r, j) => { r.classList.toggle("on", j === k); r.querySelector(".ch-pick").setAttribute("aria-expanded", j === k); });
        chs.style.setProperty("--ac", rows[k].style.getPropertyValue("--c"));
      }
    };
    const startOf = (i) => vh() * spans.slice(0, i).reduce((a, b) => a + b, 0);
    const jump = (y) => window.scrollTo({ top: chs.offsetTop + y, behavior: reduce ? "auto" : "smooth" });
    navBtns.forEach((b, i) => b.addEventListener("click", () => jump(startOf(i) + vh() * 0.05)));
    chapters.forEach((c, i) => c.querySelectorAll(".ch-pick").forEach((b, k) =>
      b.addEventListener("click", () => jump(startOf(i) + vh() * (LEAD * 0.4 + PER * (k + 0.5))))));
    each.push(() => {
      const pos = Math.max(0, -chs.getBoundingClientRect().top) / vh();   // screens scrolled into the section
      let acc = 0, i = 0;
      while (i < chapters.length - 1 && pos >= acc + spans[i]) { acc += spans[i]; i++; }
      const into = pos - acc, n = +chapters[i].dataset.n;
      set(i, Math.max(0, Math.min(n - 1, Math.floor((into - LEAD * 0.4) / PER))));
      navBtns.forEach((b, j) => b.style.setProperty("--f", j < i ? 1 : j > i ? 0 : Math.min(1, into / spans[i])));
    });
  }

  let ticking = false;
  const frame = () => { ticking = false; const y = window.scrollY; each.forEach((f) => f(y)); };
  const onScroll = () => { if (!ticking) { ticking = true; requestAnimationFrame(frame); } };
  window.addEventListener("scroll", onScroll, { passive: true }); window.addEventListener("resize", onScroll);
  frame();
})();
