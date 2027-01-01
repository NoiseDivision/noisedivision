// The owner's statistics page. Nothing here is secret: the numbers come from GoatCounter only with the owner's read-only key,
// which is kept in this browser, encrypted with the owner's password. ?demo shows made-up numbers instead.
import { WORLD, VIEW } from "./world.js";

const API = "https://noisedivision.goatcounter.com/api/v0", GH = "https://api.github.com/repos/noisedivision/noisedivision/releases";
const FIRST = "2026-12-31";                                             // the day counting started
const DEMO = new URLSearchParams(location.search).has("demo");
const PLUGINS = JSON.parse(document.getElementById("plugins").textContent);   // [{slug, name, file}]
const app = document.getElementById("app"), $ = (q, el = document) => el.querySelector(q);
const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
const fmt = (n) => Math.round(n).toLocaleString("en-GB");
const key = (s) => s.toLowerCase().replace(/[^a-z0-9]/g, "");
const HOUR = 36e5, DAY = 864e5;
const ymd = (d) => `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}-${String(d.getDate()).padStart(2, "0")}`;
const at = (s) => new Date(`${s}T00:00:00`), addDays = (d, n) => { const e = new Date(d); e.setDate(e.getDate() + n); return e; };
const nice = (s) => at(s).toLocaleDateString("en-GB", { weekday: "short", day: "numeric", month: "short" });
const store = { get: (k) => { try { return JSON.parse(localStorage.getItem(k)); } catch { return null; } },
                set: (k, v) => { try { localStorage.setItem(k, JSON.stringify(v)); } catch { /* full or blocked: only a convenience */ } },
                del: (k) => { try { localStorage.removeItem(k); } catch { /* same */ } } };

let token = null, S = { range: "7", metric: "views", sort: "dl", open: null, all: false }, D = null, timer = 0, runId = 0;

// ------------------------------------------------------------------ the lock: PBKDF2 from the password, AES-GCM around the key
const b64 = (b) => btoa(String.fromCharCode(...new Uint8Array(b))), un64 = (s) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0));
async function derive(pass, salt) {
  const base = await crypto.subtle.importKey("raw", new TextEncoder().encode(pass), "PBKDF2", false, ["deriveKey"]);
  return crypto.subtle.deriveKey({ name: "PBKDF2", hash: "SHA-256", salt, iterations: 600000 }, base, { name: "AES-GCM", length: 256 }, false, ["encrypt", "decrypt"]);
}
async function seal(pass, text) {
  const salt = crypto.getRandomValues(new Uint8Array(16)), iv = crypto.getRandomValues(new Uint8Array(12));
  const data = await crypto.subtle.encrypt({ name: "AES-GCM", iv }, await derive(pass, salt), new TextEncoder().encode(text));
  return { salt: b64(salt), iv: b64(iv), data: b64(data) };
}
async function unseal(pass, box) {
  return new TextDecoder().decode(await crypto.subtle.decrypt({ name: "AES-GCM", iv: un64(box.iv) }, await derive(pass, un64(box.salt)), un64(box.data)));
}

// ------------------------------------------------------------------ GoatCounter: 4 requests a second at most, one after another
// The browser asks permission (OPTIONS) before each of ours, and GoatCounter counts that too: every call is two requests. A refused
// OPTIONS reaches us only as a network error without a status, so that is tried again as well. Devices on one network may share the limit.
const GAP = 560, TRIES = 5;
let line = Promise.resolve(), last = 0;
function api(path, params = {}, tok = token) {
  if (DEMO) return demo(path, params);
  const go = async (again = TRIES) => {
    const wait = last + GAP - Date.now(); if (wait > 0) await new Promise((r) => setTimeout(r, wait)); last = Date.now();
    const q = new URLSearchParams(); for (const [k, v] of Object.entries(params)) [].concat(v).forEach((x) => q.append(k, x));
    let r = null, fail = null;
    try { r = await fetch(`${API}${path}?${q}`, { headers: { Authorization: `Bearer ${tok}`, "Content-Type": "application/json" }, credentials: "omit", referrerPolicy: "no-referrer" }); } catch (e) { fail = e; }
    if ((!r || r.status === 429 || r.status >= 500) && again) { await new Promise((k) => setTimeout(k, 1050 + Math.random() * 900)); return go(again - 1); }   // (random, so that two devices don't stay in step)
    if (!r) throw fail;
    if (!r.ok) throw Object.assign(new Error(`GoatCounter answered ${r.status}`), { status: r.status });
    return r.json();
  };
  const p = line.then(() => go()); line = p.catch(() => {}); return p;
}
async function allHits(start, end, live) {                                  // every page and click in the period (100 at a time)
  const got = new Map(); let comma = false, complete = false;
  for (let i = 0; i < 8; ++i) {
    live(); const ids = [...got.keys()], r = await api("/stats/hits", { start, end, limit: 100, group: "day", ...(ids.length ? { exclude_paths: comma ? ids.join(",") : ids } : {}) });
    const before = got.size; (r.hits || []).forEach((h) => got.set(h.path_id, h));
    if (!r.more) { complete = true; break; }
    if (got.size === before) { if (comma) break; comma = true; }
  }
  return { hits: [...got.values()], complete };
}

// ------------------------------------------------------------------ what a hit is
const KINDS = { views: "Page visits", dl: "Download clicks", play: "Demo plays", manual: "Manuals opened", donate: "Donate clicks" };
const UNIT = { views: "visits", dl: "downloads", play: "plays", manual: "manuals", donate: "clicks" };
function kind(h) {
  const p = h.path;
  if (h.event) { const m = /^(download|listen|manual|donate|store)-(.+)$/.exec(p); return m ? { store: "store", download: "dl", listen: "play", manual: "manual", donate: "donate" }[m[1]] : null; }
  return p.startsWith("/stats") ? null : "views";
}
const byKey = new Map(); PLUGINS.forEach((p) => { byKey.set(key(p.slug), p.slug); byKey.set(key(p.file), p.slug); });
function plugin(h) {
  const m = h.event ? /^(?:download|listen|manual|store)-(.+?)(?:-(Windows|macOS))?$/.exec(h.path) : /^\/plugins\/([^/?#]+)/.exec(h.path);
  return m ? byKey.get(key(m[1])) || null : null;
}
function digest(hits) {
  const k = {}; for (const m in KINDS) k[m] = { n: 0, days: new Map(), win: 0, mac: 0 };
  k.store = { n: 0, days: new Map() };
  const pl = new Map(PLUGINS.map((p) => [p.slug, { ...p, views: 0, dl: 0, play: 0, manual: 0, store: 0, win: 0, mac: 0, id: null, days: new Map() }])), donate = [], pages = [];
  for (const h of hits) {
    const t = kind(h); if (!t) continue; k[t].n += h.count;
    const s = plugin(h), row = s && pl.get(s);
    for (const d of h.stats || []) {
      const o = k[t].days.get(d.day) || { n: 0, h: new Array(24).fill(0) }; o.n += d.daily; (d.hourly || []).forEach((x, i) => { o.h[i] += x; }); k[t].days.set(d.day, o);
      if (row && t === "views") row.days.set(d.day, (row.days.get(d.day) || 0) + d.daily);
    }
    if (row) { row[t] += h.count; if (t === "views") row.id = h.path_id; }
    if (t === "dl") { const w = /-Windows$/.test(h.path) ? "win" : "mac"; k.dl[w] += h.count; if (row) row[w] += h.count; else if (/suite/i.test(h.path)) k.dl.suite = (k.dl.suite || 0) + h.count; }
    if (t === "donate") donate.push({ name: { "donate-stripe": "Card or SEPA", "donate-paypal": "PayPal", "donate-coffee": "Buy Me a Coffee" }[h.path] || h.path, count: h.count });
    if (t === "views") pages.push({ name: h.path === "/" ? "Home" : h.path.replace(/^\/|\/$/g, "").replace(/^plugins\//, ""), count: h.count });
  }
  return { k, pl, donate, pages };
}

// ------------------------------------------------------------------ GitHub's own counts (public, no key; kept for half an hour)
async function github() {
  if (DEMO) return demoGithub();
  const old = store.get("nd-stats-gh"); if (old && Date.now() - old.when < 18e5) return old;
  try {
    const rel = [], by = {};
    for (let page = 1; page < 6; ++page) {
      const r = await fetch(`${GH}?per_page=100&page=${page}`, { credentials: "omit" }); if (!r.ok) throw new Error(r.status); const j = await r.json();
      for (const x of j) { if (!/^v\d/.test(x.tag_name)) continue; let win = 0, mac = 0;   // (the other releases are the build's own storage)
        for (const a of x.assets) { const m = /^(.+)-(Windows|macOS)\./.exec(a.name); if (!m) continue; if (m[2] === "Windows") win += a.download_count; else mac += a.download_count;
          const s = byKey.get(key(m[1])) || (/suite/i.test(m[1]) ? "suite" : "other"); by[s] = (by[s] || 0) + a.download_count; }
        rel.push({ tag: x.tag_name, when: x.published_at, win, mac }); }
      if (j.length < 100) break;
    }
    const g = { when: Date.now(), rel, by }; store.set("nd-stats-gh", g); return g;
  } catch { return old; }
}

// ------------------------------------------------------------------ load a period
function period() {
  const now = new Date(), today = at(ymd(now)), first = DEMO ? addDays(today, -120) : at(FIRST);
  const end = new Date(Math.ceil((+now + 1) / HOUR) * HOUR);
  if (S.range === "all") return { start: first, end, prev: null, first };
  const n = +S.range, start = addDays(today, 1 - n), ps = addDays(start, -n);
  return { start, end, first, prev: ps >= first ? { start: ps, end: addDays(end, -n) } : null };
}
async function load(quiet) {
  const id = ++runId; if (!quiet) document.body.classList.add("busy");
  const live = () => { if (id !== runId) throw new Error("replaced by a newer load"); };     // another period was picked: ask nothing more for this one
  const P = period(), q = { start: P.start.toISOString(), end: P.end.toISOString() };
  try {
    const gh = github(), cur = await allHits(q.start, q.end, live);
    const list = async (page) => { live(); try { return (await api(`/stats/${page}`, { ...q, limit: 100 })).stats || []; } catch (e) { if (e.status === 401) throw e; return []; } };
    const refs = await list("toprefs"), locations = await list("locations"), systems = await list("systems"), sizes = await list("sizes"), campaigns = await list("campaigns");
    const prev = P.prev ? await allHits(P.prev.start.toISOString(), P.prev.end.toISOString(), live) : null;
    const G = await gh; if (id !== runId) return;
    D = { P, cur: digest(cur.hits), complete: cur.complete, prev: prev && digest(prev.hits), refs, locations, systems, sizes, campaigns, gh: G, when: new Date() };
    draw();
  } catch (e) {
    if (id !== runId) return;
    if (e.status === 401 || e.status === 403) return gate(e.status === 401 ? "GoatCounter no longer accepts the key. Set this device up again with a new one." : "The key isn't allowed to read statistics. Make a new one with \"Read statistics\" ticked.", true);
    const why = e.status === 429 ? "GoatCounter is busy with too many requests. Wait a minute." : e.status ? `GoatCounter answered with an error (${e.status}).` : "Couldn't reach GoatCounter. Check your connection, or an ad blocker that stops goatcounter.com.";
    if (!D) app.querySelector("main").innerHTML = `<div class="wrap"><p class="note">${why} <button class="btn" data-act="reload">Try again</button></p></div>`;
    else $("#when").textContent = "Couldn't refresh. Showing the numbers from " + D.when.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" });
  } finally { if (id === runId) document.body.classList.remove("busy"); }
}

// ------------------------------------------------------------------ the page
const LOGO = document.getElementById("logo").innerHTML;
function shell() {
  const ranges = [["1", "Today"], ["7", "7 days"], ["30", "30 days"], ["90", "90 days"], ["all", "All"]];
  app.innerHTML = `<header class="bar"><div class="wrap"><a class="brand" href="../">${LOGO} STATS</a>
    <div class="seg" role="group" aria-label="Period">${ranges.map(([v, t]) => `<button type="button" data-range="${v}" aria-pressed="${S.range === v}">${t}</button>`).join("")}</div>
    ${DEMO ? "" : `<button class="btn" type="button" data-act="lock">Lock</button>`}</div></header>
    <main><div class="wrap"><p class="note">Getting the numbers…</p></div></main>`;
}
function delta(m) {
  if (!D.prev) return `<span class="d">${S.range === "all" ? "since counting started" : "nothing to compare with yet"}</span>`;
  const a = D.cur.k[m].n, b = D.prev.k[m].n, vs = S.range === "1" ? "yesterday" : `the ${S.range} days before`;
  if (!b) return `<span class="d">${a ? "none" : "also none"} ${S.range === "1" ? "yesterday" : "before"}</span>`;
  const p = Math.round((a / b - 1) * 100); return p === 0 ? `<span class="d">same as ${vs}</span>` : `<span class="d ${p > 0 ? "up" : "down"}"><b>${p > 0 ? "▲" : "▼"} ${Math.abs(p)}%</b> vs ${vs}</span>`;
}
const rows = (list, total, none) => { list = list.filter((x) => x.count > 0); const top = Math.max(1, ...list.map((x) => x.count));
  return list.length ? `<ul class="rows">${list.map((x) => `<li class="row"><span class="nm" title="${esc(x.name)}">${esc(x.name)}</span><span class="vl">${fmt(x.count)}${total ? ` <span class="muted">${Math.round(100 * x.count / total)}%</span>` : ""}</span><i style="--w:${(100 * x.count / top).toFixed(1)}%"></i></li>`).join("")}</ul>` : `<p class="empty">${none}</p>`; };
const sum = (l) => l.reduce((a, x) => a + x.count, 0);
function sources(list) {                                                // one name for each place, whatever address it uses
  const N = [[/instagram/i, "Instagram"], [/youtu/i, "YouTube"], [/google\./i, "Google"], [/^google$/i, "Google"], [/bing/i, "Bing"], [/duckduckgo/i, "DuckDuckGo"], [/reddit/i, "Reddit"], [/facebook|fb\.me/i, "Facebook"], [/tiktok/i, "TikTok"], [/^t\.co|twitter|^x\.com/i, "X"], [/github/i, "GitHub"], [/kvraudio/i, "KVR Audio"], [/chatgpt|openai/i, "ChatGPT"], [/discord/i, "Discord"]];
  const m = new Map(); for (const r of list) { if (/noisedivision\.net/i.test(r.name)) continue; const n = !r.name ? "Direct or unknown" : r.ref_scheme === "c" ? `Tag: ${r.name}` : (N.find(([q]) => q.test(r.name)) || [0, r.name.replace(/^www\./, "")])[1]; m.set(n, (m.get(n) || 0) + r.count); }
  return [...m].map(([name, count]) => ({ name, count })).sort((a, b) => b.count - a.count);
}

function draw() {
  const { k, pl, donate } = D.cur, V = k.views.n;
  const src = sources(D.refs), camp = D.campaigns.filter((c) => c.name), tz = D.locations;
  const steps = [["Visited a page", V], ["Played a demo", k.play.n], ["Clicked a download", k.dl.n], ["Clicked donate", k.donate.n]];
  const g = D.gh, gt = g && g.rel.reduce((a, r) => a + r.win + r.mac, 0), gw = g && g.rel.reduce((a, r) => a + r.win, 0);
  const SZ = { phone: "Phone", largephone: "Large phone", tablet: "Tablet", desktop: "Computer", desktophd: "Large screen", unknown: "Unknown" };
  const y = scrollY;
  $("main").innerHTML = `<div class="wrap">
    ${DEMO ? `<p class="note"><b>Demo.</b> Every number on this page is made up. <a href="./">Open the real one</a></p>` : ""}
    ${D.complete ? "" : `<p class="note">There are more pages than could be fetched: small numbers may be missing.</p>`}
    <div class="grid">
    <div class="tiles">${Object.keys(KINDS).map((m) => `<button type="button" class="tile" data-metric="${m}" aria-pressed="${S.metric === m}"><span class="k">${KINDS[m]}</span><span class="v">${fmt(k[m].n)}</span>${delta(m)}</button>`).join("")}</div>
    <section class="card"><div class="head"><h2 id="ct"></h2><span class="muted small">◆ a new release</span></div><div class="chart" id="chart"></div><details class="data"><summary>Show as a table</summary><div id="ctab"></div></details></section>
    <section class="card w8"><div class="head"><h2>Plugins</h2><span class="muted small">Tap one for details</span></div><div id="plugins-t"></div></section>
    <section class="card w4"><div class="head"><h2>From visit to download</h2></div><div class="steps">${steps.map(([t, n]) => `<div class="step"><div class="t"><span>${t}</span><b>${fmt(n)}</b></div><i style="--w:${Math.min(100, 100 * n / Math.max(1, V, k.dl.n)).toFixed(1)}%"></i></div>`).join("")}</div>
      <p class="small muted" style="margin-top:14px">${V ? `<b>${(100 * k.dl.n / V).toFixed(k.dl.n / V < .1 ? 1 : 0)}</b> download clicks for every 100 page visits. ` : ""}Counted separately, so read it as a rough picture.</p>
      <h2 style="margin:22px 0 12px">Windows or Mac</h2>${rows([{ name: "Windows downloads", count: k.dl.win }, { name: "Mac downloads", count: k.dl.mac }, { name: "Microsoft Store clicks", count: k.store.n }], k.dl.n + k.store.n, "No downloads in this period yet.")}
      <h2 style="margin:22px 0 12px">Donate buttons</h2>${rows(donate.sort((a, b) => b.count - a.count), 0, "No clicks in this period yet.")}</section>
    <section class="card w8"><div class="head"><h2>Where they are</h2></div><div class="map" id="map"></div></section>
    <section class="card w4"><div class="head"><h2>Countries</h2><span class="muted small">visits</span></div>${rows(tz.map((x) => ({ name: x.name || "Unknown", count: x.count })).slice(0, 10), sum(tz), "No countries yet.")}</section>
    <section class="card w6"><div class="head"><h2>Where they came from</h2><span class="muted small">visits</span></div>${rows(src.slice(0, 10), 0, "No sources yet.")}</section>
    <section class="card w6"><div class="head"><h2>Your tagged links</h2><span class="muted small">visits</span></div>${rows(camp.slice(0, 10), 0, `None yet. Add a tag to links you post, such as <code>noisedivision.net/?ref=instagram-bio</code>, and each one shows up here.`)}</section>
    <section class="card w7"><div class="head"><h2>When they visit</h2><span class="muted small">page visits by weekday and hour</span></div><div id="heat"></div></section>
    <section class="card w5"><div class="head"><h2>Devices</h2></div>${rows(D.sizes.map((x) => ({ name: SZ[x.id] || SZ[key(x.name || "")] || x.name || "Unknown", count: x.count })), sum(D.sizes), "Nothing yet.")}<h2 style="margin:22px 0 12px">Systems</h2>${rows(D.systems.slice(0, 6).map((x) => ({ name: x.name || "Unknown", count: x.count })), sum(D.systems), "Nothing yet.")}</section>
    <section class="card"><div class="head"><h2>All downloads, counted by GitHub</h2><span class="muted small">since the first release, whatever period is chosen</span></div>${g ? `<div class="grid" style="margin-top:0"><div class="w5" style="grid-column-end:span 12"><p class="tile" style="border:0;padding:0;background:none"><span class="v" style="font-size:2.5rem">${fmt(gt)}</span><span class="small muted">${fmt(gw)} Windows, ${fmt(gt - gw)} Mac. The suite: ${fmt(g.by.suite || 0)}.</span></p></div>
      <div style="grid-column:span 12"><details class="data" open><summary>The last releases</summary><div><table><tr><th>Release</th><th>Out</th><th class="n">Windows</th><th class="n">Mac</th></tr>${g.rel.slice(0, 8).map((r) => `<tr><td>${esc(r.tag)}</td><td>${nice(ymd(new Date(r.when)))}</td><td class="n">${fmt(r.win)}</td><td class="n">${fmt(r.mac)}</td></tr>`).join("")}</table></div></details></div></div>` : `<p class="empty">GitHub didn't answer. It allows 60 requests an hour: try again later.</p>`}</section>
    </div>
    <div class="foot"><span id="when">Updated ${D.when.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })}. Refreshes every minute.</span><button class="btn" type="button" data-act="reload">Refresh now</button>
    ${DEMO ? "" : `<label class="switch"><input type="checkbox" id="skip"${skipped() ? " checked" : ""}> Don't count my own visits on this device</label><button class="btn" type="button" data-act="forget">Remove from this device</button>`}</div></div>`;
  chart(); table(); map(); heat(); scrollTo(0, y);
}

// ------------------------------------------------------------------ the chart: hours for one day, days, or weeks for a long time
function series(m) {
  const days = D.cur.k[m].days, out = [], today = ymd(new Date());
  if (S.range === "1") { const o = days.get(today); for (let h = 0; h <= new Date().getHours(); ++h) out.push({ n: o ? o.h[h] : 0, label: `${String(h).padStart(2, "0")}:00`, ax: String(h).padStart(2, "0"), a: +at(today) + h * HOUR, b: +at(today) + (h + 1) * HOUR }); return out; }
  for (let d = D.P.start; ymd(d) <= today; d = addDays(d, 1)) { const s = ymd(d); out.push({ n: days.get(s)?.n || 0, label: nice(s), ax: d.toLocaleDateString("en-GB", { day: "numeric", month: "short" }), a: +d, b: +addDays(d, 1) }); }
  if (out.length <= 100) return out;
  const w = []; for (let i = out.length; i > 0; i -= 7) { const c = out.slice(Math.max(0, i - 7), i); w.unshift({ n: c.reduce((a, x) => a + x.n, 0), label: `Week from ${c[0].label}`, ax: c[0].ax, a: c[0].a, b: c[c.length - 1].b }); } return w;
}
function chart() {
  const el = $("#chart"), s = series(S.metric), W = Math.max(280, el.clientWidth), H = 220, L = 34, B = 24, T = 20, w = (W - L) / s.length;
  $("#ct").textContent = KINDS[S.metric] + (S.range === "1" ? " by hour" : s.length && s[0].label.startsWith("Week") ? " by week" : " by day");
  const max = Math.max(4, ...s.map((x) => x.n)), pow = 10 ** Math.floor(Math.log10(max / 2)), step = Math.max(1, [1, 2, 2.5, 5, 10].map((k) => k * pow).find((k) => max / k <= 4 && Number.isInteger(k)) || 5 * pow), top = Math.ceil(max / step) * step;
  const y = (v) => T + (H - T - B) * (1 - v / top), rels = (D.gh?.rel || []).map((r) => ({ ...r, i: s.findIndex((x) => +new Date(r.when) >= x.a && +new Date(r.when) < x.b) })).filter((r) => r.i >= 0);
  const bw = Math.min(28, Math.max(1.5, w - 2)), r = Math.min(4, bw / 2), every = Math.ceil(s.length / Math.max(2, Math.floor((W - L) / 62)));
  let g = ""; for (let v = 0; v <= top; v += step) g += `<line class="gl" x1="${L}" x2="${W}" y1="${y(v)}" y2="${y(v)}"/><text x="${L - 6}" y="${y(v) + 4}" text-anchor="end">${fmt(v)}</text>`;
  s.forEach((d, i) => { const x = L + w * i + (w - bw) / 2, h = y(0) - y(d.n), q = Math.min(r, h);
    if (d.n) g += `<path class="bar1" data-i="${i}" d="M${x} ${y(0)}v${-(h - q)}q0 ${-q} ${q} ${-q}h${bw - 2 * q}q${q} 0 ${q} ${q}v${h - q}z"/>`;
    if ((s.length - 1 - i) % every === 0) g += `<text x="${Math.min(W - 16, L + w * (i + .5))}" y="${H - 6}" text-anchor="middle">${esc(d.ax)}</text>`; });
  [...new Set(rels.map((x) => x.i))].forEach((i) => { const x = L + w * (i + .5); g += `<path class="rel" d="M${x} 4l4 5l-4 5l-4 -5z"/>`; });
  el.innerHTML = `<svg viewBox="0 0 ${W} ${H}" height="${H}" role="img" tabindex="0" aria-label="${KINDS[S.metric]}: ${s.map((d) => `${d.label} ${d.n}`).slice(-31).join(", ")}">${g}</svg><div class="tip" hidden></div>`;
  const svg = $("svg", el), tip = $(".tip", el); let on = -1;
  const show = (i) => { i = Math.max(0, Math.min(s.length - 1, i)); on = i; const d = s[i], v = rels.filter((q) => q.i === i).map((q) => q.tag);
    tip.innerHTML = `<b>${fmt(d.n)}</b> ${UNIT[S.metric]}<br>${esc(d.label)}${v.length ? `<br>◆ ${esc(v.slice(0, 3).join(", "))}${v.length > 3 ? ` and ${v.length - 3} more` : ""}` : ""}`; tip.hidden = false;
    const half = tip.offsetWidth / 2; tip.style.left = Math.max(half, Math.min(W - half, L + w * (i + .5))) + "px"; tip.style.top = Math.max(tip.offsetHeight, y(d.n) - 6) + "px";
    el.querySelectorAll(".bar1").forEach((b) => b.classList.toggle("dim", +b.dataset.i !== i)); };
  const hide = () => { tip.hidden = true; on = -1; el.querySelectorAll(".bar1").forEach((b) => b.classList.remove("dim")); };
  const over = (e) => show(Math.floor((e.clientX - svg.getBoundingClientRect().left - L) / w));
  svg.onpointermove = over; svg.onpointerdown = over; svg.onpointerleave = (e) => { if (e.pointerType === "mouse") hide(); }; svg.onblur = hide;
  svg.onkeydown = (e) => { if (e.key === "ArrowLeft" || e.key === "ArrowRight") { e.preventDefault(); show(on < 0 ? s.length - 1 : on + (e.key === "ArrowLeft" ? -1 : 1)); } if (e.key === "Escape") hide(); };
  $("#ctab").innerHTML = `<table><tr><th>When</th><th class="n">${KINDS[S.metric]}</th></tr>${s.slice().reverse().map((d) => `<tr><td>${esc(d.label)}</td><td class="n">${fmt(d.n)}</td></tr>`).join("")}</table>`;
}

// ------------------------------------------------------------------ the plugins
function table() {
  const c = { views: "Visits", play: "Plays", dl: "Downloads", rate: "Per 100", gh: "GitHub" }, val = (p, m) => m === "rate" ? (p.views >= 10 ? 100 * p.dl / p.views : -1) : m === "gh" ? D.gh?.by[p.slug] || 0 : p[m];
  const list = [...D.cur.pl.values()].sort((a, b) => val(b, S.sort) - val(a, S.sort) || b.views - a.views || a.name.localeCompare(b.name)), top = Math.max(1, ...list.map((p) => val(p, S.sort)));
  $("#plugins-t").innerHTML = `<table class="pl"><thead><tr><th>Sort by</th>${Object.entries(c).map(([m, t]) => `<th class="${m === "play" || m === "rate" ? "opt" : ""}"><button type="button" data-sort="${m}" aria-pressed="${S.sort === m}"${m === "rate" ? ' title="Download clicks for every 100 page visits (from 10 visits)"' : m === "gh" ? ' title="All downloads since the first release, counted by GitHub"' : ""}>${t}</button></th>`).join("")}</tr></thead><tbody>${list.filter((p, i) => S.all || i < 10 || S.open === p.slug).map((p) => `<tr><td><button type="button" class="who" data-plugin="${p.slug}" aria-expanded="${S.open === p.slug}"><img src="icons/${p.slug}.webp" alt="" loading="lazy"><span>${esc(p.name)}<i style="--w:${(100 * Math.max(0, val(p, S.sort)) / top).toFixed(1)}%"></i></span></button></td>${Object.keys(c).map((m) => `<td class="${m === "play" || m === "rate" ? "opt" : ""}">${m === "rate" && val(p, m) < 0 ? '<span class="muted">–</span>' : fmt(val(p, m))}</td>`).join("")}</tr>${S.open === p.slug ? `<tr class="more"><td colspan="6"><div class="sub" id="sub"><p class="empty">Getting the details…</p></div></td></tr>` : ""}`).join("")}</tbody></table><button type="button" class="btn all" data-act="all">${S.all ? "Show the top 10" : `Show all ${list.length}`}</button>`;
  if (S.open) detail(S.open);
}
async function detail(slug) {
  const p = D.cur.pl.get(slug); let refs = [];
  if (p.id != null) try { const r = await api(`/stats/hits/${p.id}`, { start: D.P.start.toISOString(), end: D.P.end.toISOString(), limit: 50 }); refs = sources(r.refs || r.stats || r.hits || []); } catch { /* shown as none */ }
  const el = $("#sub"); if (!el || S.open !== slug) return;
  el.innerHTML = `<div><h3>Where visitors to this page came from</h3>${rows(refs.slice(0, 6), 0, "No sources in this period yet.")}</div><div><h3>In this period</h3>${rows([{ name: "Page visits", count: p.views }, { name: "Demo plays", count: p.play }, { name: "Manual opened", count: p.manual }, { name: "Windows downloads", count: p.win }, { name: "Mac downloads", count: p.mac }, { name: "Microsoft Store clicks", count: p.store }], 0, "Nothing yet.")}</div>`;
}

// ------------------------------------------------------------------ the map and the hours
const HUE = ["--h1", "--h2", "--h3", "--h4", "--h5"];
const level = (n, max, f = (x) => x) => n <= 0 ? "--h0" : HUE[Math.min(4, Math.max(0, Math.ceil(5 * f(n / max)) - 1))];
const scale = (max) => `<div class="scale"><span>1</span>${HUE.map((h) => `<i style="background:var(${h})"></i>`).join("")}<span>${fmt(max)}</span></div>`;
function map() {
  const by = new Map(); for (const l of D.locations) { const c = String(l.id || "").slice(0, 2).toUpperCase(); if (c) by.set(c, (by.get(c) || 0) + l.count); }
  const max = Math.max(1, ...by.values()), el = $("#map");
  el.innerHTML = `<svg viewBox="0 0 ${VIEW[0]} ${VIEW[1]}" role="img" aria-label="World map of visits. The countries are listed beside it.">${WORLD.map(([c, n, d]) => { const v = by.get(c) || 0; return `<path d="${d}"${v ? ` data-n="${v}" data-c="${esc(n)}" style="fill:var(${level(v, max, Math.sqrt)})"` : ""}/>`; }).join("")}</svg>${by.size ? scale(max) : ""}<div class="tip" hidden></div>`;
  const tip = $(".tip", el), f = (e) => { const t = e.target; if (!t.dataset?.n) { tip.hidden = true; return; } tip.innerHTML = `<b>${fmt(+t.dataset.n)}</b> visits<br>${esc(t.dataset.c)}`; tip.hidden = false; const r = el.getBoundingClientRect(), h = tip.offsetWidth / 2; tip.style.left = Math.max(h, Math.min(r.width - h, e.clientX - r.left)) + "px"; tip.style.top = Math.max(tip.offsetHeight, e.clientY - r.top - 10) + "px"; };
  const svg = $("svg", el); svg.onpointermove = f; svg.onpointerdown = f; svg.onpointerleave = (e) => { if (e.pointerType === "mouse") tip.hidden = true; };
}
function heat() {
  const m = Array.from({ length: 7 }, () => new Array(24).fill(0)); for (const [d, o] of D.cur.k.views.days) { const w = (at(d).getDay() + 6) % 7; o.h.forEach((n, i) => { m[w][i] += n; }); }
  const max = Math.max(0, ...m.flat()), el = $("#heat"), N = ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"];
  if (!max) { el.innerHTML = `<p class="empty">Nothing yet.</p>`; return; }
  let b = [0, 0]; m.forEach((r, i) => r.forEach((n, h) => { if (n > m[b[0]][b[1]]) b = [i, h]; }));
  el.innerHTML = `<div class="heat" role="img" aria-label="Busiest: ${N[b[0]]} at ${b[1]}:00">${m.map((r, i) => `<span>${N[i]}</span>${r.map((n, h) => `<i style="background:var(${level(n, max)})" title="${N[i]} ${String(h).padStart(2, "0")}:00: ${fmt(n)} visits"></i>`).join("")}`).join("")}<span></span>${["00", "06", "12", "18"].map((h) => `<span class="hr">${h}:00</span>`).join("")}</div>${scale(max)}<p class="small muted" style="margin-top:8px">Busiest: ${N[b[0]]} ${String(b[1]).padStart(2, "0")}:00 to ${String((b[1] + 1) % 24).padStart(2, "0")}:00, ${fmt(max)} visits.</p>`;
}

// ------------------------------------------------------------------ the gate
const skipped = () => { try { return localStorage.getItem("skipgc") === "t"; } catch { return false; } };   // (GoatCounter's own switch: its script then counts nothing here)
function gate(msg = "", setup = false) {
  clearInterval(timer); ++runId; token = null; D = null; document.body.classList.remove("busy");
  const box = setup ? null : store.get("nd-stats-key");
  app.innerHTML = `<div class="gate"><form autocomplete="on">${LOGO.replace("<svg", '<svg class="logo"')}<h1>${box ? "Statistics" : "Set up this device"}</h1>
    <input type="text" name="username" autocomplete="username" value="Noise Division stats" hidden>
    ${box ? "" : `<ol><li>In <a href="https://noisedivision.goatcounter.com/user/api" target="_blank" rel="noopener noreferrer">GoatCounter's API page</a>, add a key with only "Read statistics" ticked.</li><li>Paste it here and choose a password.</li></ol>
    <label>GoatCounter key<input name="key" type="password" autocomplete="off" required spellcheck="false"></label>`}
    <label>${box ? "Password" : "New password, at least 10 characters"}<input name="pass" type="password" autocomplete="${box ? "current-password" : "new-password"}" required${box ? "" : ' minlength="10"'}></label>
    <p class="err" role="alert">${esc(msg)}</p><button class="btn hot">${box ? "Unlock" : "Save and open"}</button>
    ${box ? `<button class="btn" type="button" data-act="resetup">Forgot it? Set up again</button>` : `<p class="small muted">The key is kept only in this browser, encrypted with your password.</p>`}</form></div>`;
  const f = $("form", app), err = $(".err", f), go = $(".hot", f); $(box ? "[name=pass]" : "[name=key]", f).focus();
  f.onsubmit = async (e) => {
    e.preventDefault(); err.textContent = ""; go.disabled = true; const pass = f.elements.pass.value;
    try {
      if (box) { try { token = await unseal(pass, box); } catch { err.textContent = "That's not the password."; f.elements.pass.select(); return; } }
      else {
        const k = f.elements.key.value.trim();
        try { const now = Date.now(); await api("/stats/total", { start: new Date(Math.floor(now / HOUR) * HOUR - HOUR).toISOString(), end: new Date(Math.ceil(now / HOUR) * HOUR).toISOString() }, k); }
        catch (x) { err.textContent = x.status === 401 ? "GoatCounter doesn't know this key." : x.status === 403 ? 'This key may not read statistics: tick "Read statistics" when you make it.' : "Couldn't reach GoatCounter. An ad blocker may be stopping it."; return; }
        store.set("nd-stats-key", await seal(pass, k)); token = k; try { localStorage.setItem("skipgc", "t"); } catch { /* not kept */ }
      }
      open();
    } finally { go.disabled = false; }
  };
}
function open() { shell(); load(); clearInterval(timer); timer = setInterval(() => { if (!document.hidden && !DEMO) load(true); }, 60000); }

document.addEventListener("click", (e) => {
  const b = e.target.closest("button"); if (!b) return; const d = b.dataset;
  if (d.range) { S.range = d.range; document.querySelectorAll("[data-range]").forEach((x) => x.setAttribute("aria-pressed", x.dataset.range === d.range)); load(); }
  else if (d.metric) { S.metric = d.metric; document.querySelectorAll("[data-metric]").forEach((x) => x.setAttribute("aria-pressed", x.dataset.metric === d.metric)); chart(); }
  else if (d.sort) { S.sort = d.sort; table(); $(`[data-sort="${d.sort}"]`).focus(); }
  else if (d.plugin) { S.open = S.open === d.plugin ? null : d.plugin; table(); $(`[data-plugin="${d.plugin}"]`).focus(); }
  else if (d.act === "reload") load();
  else if (d.act === "all") { S.all = !S.all; table(); $('[data-act="all"]').focus(); }
  else if (d.act === "lock") gate();
  else if (d.act === "resetup") gate("", true);
  else if (d.act === "forget") { store.del("nd-stats-key"); store.del("nd-stats-gh"); gate("Removed. To cancel the key itself, delete it in GoatCounter."); }
});
document.addEventListener("change", (e) => { if (e.target.id === "skip") try { if (e.target.checked) localStorage.setItem("skipgc", "t"); else localStorage.removeItem("skipgc"); } catch { /* not kept */ } });
let rz = 0; addEventListener("resize", () => { clearTimeout(rz); rz = setTimeout(() => { if (D && $("#chart")) chart(); }, 120); });

// ------------------------------------------------------------------ the demo: made-up numbers in GoatCounter's own form
const rnd = (s) => { let h = 2166136261; for (const c of s) h = Math.imul(h ^ c.charCodeAt(0), 16777619); h ^= h >>> 13; h = Math.imul(h, 1540483477); return ((h ^ (h >>> 15)) >>> 0) / 4294967296; };
async function demo(path, q) {
  const a = new Date(q.start), z = new Date(q.end), first = addDays(at(ymd(new Date())), -120), days = Math.max(1, (z - a) / DAY);
  if (path === "/stats/hits") {
    const P = [["/", 0, 60]]; PLUGINS.forEach((p) => { const w = 3 + 22 * rnd(p.slug) ** 2; P.push([`/plugins/${p.slug}/`, 0, w], [`listen-${p.slug}`, 1, w * .3], [`download-${p.file}-Windows`, 1, w * .28 * (0.6 + rnd("w" + p.slug))], [`download-${p.file}-macOS`, 1, w * .15 * (0.6 + rnd("m" + p.slug))], [`manual-${p.file}`, 1, w * .06]); });
    P.push(["download-NoiseDivision-Suite-Windows", 1, 6], ["download-NoiseDivision-Suite-macOS", 1, 3], ["/donate/", 0, 3], ["donate-stripe", 1, .4], ["donate-paypal", 1, .3], ["donate-coffee", 1, .5]);
    const all = P.map(([p, ev, w], id) => { const stats = []; let count = 0;
      for (let d = at(ymd(a)); d < z; d = addDays(d, 1)) { const s = ymd(d), age = (d - first) / DAY, hourly = []; let n = 0; for (let h = 0; h < 24; ++h) { const t = +d + h * HOUR; const v = t >= z || t < a ? 0 : w / 24 * (.4 + age / 110) * (1 + Math.sin((h - 13) / 24 * 6.283) * .8) * (rnd("d" + s) * .8 + .6) * (d.getDay() % 6 ? 1 : 1.35); const x = Math.floor(v + rnd(p + s + h)); hourly.push(x); n += x; } stats.push({ day: s, daily: n, hourly }); count += n; }
      return { path: p, path_id: id + 1, event: !!ev, count, stats, title: p }; }).filter((h) => h.count).sort((x, y) => y.count - x.count);
    const ex = new Set([].concat(q.exclude_paths || []).map(Number)), rest = all.filter((h) => !ex.has(h.path_id)); return { hits: rest.slice(0, 100), more: rest.length > 100 };
  }
  const L = { toprefs: [["", 34], ["www.instagram.com", 17], ["Google", 13], ["www.youtube.com", 11], ["www.reddit.com", 6], ["github.com", 4], ["www.kvraudio.com", 3], ["Bing", 2]],
    locations: [["US", "United States", 24], ["DE", "Germany", 15], ["FI", "Finland", 9], ["GB", "United Kingdom", 9], ["FR", "France", 7], ["BR", "Brazil", 6], ["JP", "Japan", 5], ["PL", "Poland", 4], ["NL", "Netherlands", 4], ["CA", "Canada", 4], ["AU", "Australia", 2], ["MX", "Mexico", 2], ["IN", "India", 2], ["ZA", "South Africa", 1]],
    systems: [["Windows", 48], ["iOS", 19], ["Android", 16], ["macOS", 14], ["Linux", 3]], sizes: [["phone", "Phones", 30], ["desktop", "Computer monitors", 48], ["desktophd", "HD monitors", 17], ["tablet", "Tablets", 5]], campaigns: [["instagram-bio", 8], ["yt-backdraft", 5], ["ig-vitals", 3]] }[path.split("/")[2]] || [];
  if (path.startsWith("/stats/hits/")) return { refs: [["", 20], ["www.instagram.com", 12], ["www.youtube.com", 7], ["Google", 5]].map(([name, n]) => ({ name, count: Math.ceil(n * days * rnd(path + name)) })) };
  return { stats: L.map((x) => ({ id: x[0], name: x[x.length - 2], count: Math.round(x[x.length - 1] * days * 3.1) })) };
}
function demoGithub() { const t = at(ymd(new Date())), by = { suite: 96 }; PLUGINS.forEach((p) => { by[p.slug] = Math.round(15 + 50 * rnd("g" + p.slug)); }); return { by, rel: [3, 9, 16, 24, 38, 52, 70, 95].map((n, i) => ({ tag: `v9.${8 - i}.0`, when: +addDays(t, -n) + 5 * HOUR, win: Math.round(60 + 90 * rnd("r" + n)), mac: Math.round(30 + 60 * rnd("q" + n)) })) }; }

if (DEMO) { S.range = "30"; open(); }
else if (!crypto?.subtle) app.innerHTML = `<div class="gate"><p>This page needs a secure connection. Open it with https.</p></div>`;
else gate();
