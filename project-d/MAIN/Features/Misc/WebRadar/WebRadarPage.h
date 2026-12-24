#pragma once

namespace WebRadarPage
{
    inline const char* const kParts[] = {
R"HTML(<!doctype html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="dmacs-radar-build" content="2026-11-15.1">
<title>RNA Radar</title>
<style>
:root { --bg:#0b0b0d; --panel:#141417; --line:#232328; --text:#e8e8ee; --dim:#8b8b96; --accent:#8f87f5;
        --ct:#1683ff; --t:#ff7800; --ok:#5fd27a; }
* { box-sizing:border-box; }
html, body { margin:0; height:100%; background:var(--bg); color:var(--text);
             font:13px/1.35 "Segoe UI", system-ui, sans-serif; }
header { display:flex; align-items:center; gap:12px; padding:8px 14px; border-bottom:1px solid var(--line); flex-wrap:wrap; }
header b { font-size:14px; letter-spacing:.02em; }
header b i { color:var(--accent); font-style:normal; }
#map { color:var(--dim); }
#bomb { display:none; padding:3px 10px; border-radius:4px; background:#2a1414; color:#ff8a65; font-weight:600; }
#state { margin-left:auto; color:var(--dim); }
#team { display:flex; gap:6px; flex-wrap:wrap; }
#team button { display:flex; align-items:center; gap:6px; height:28px; max-width:150px; padding:0 10px;
               background:var(--panel); color:var(--dim); border:1px solid var(--line); border-radius:14px;
               font:inherit; cursor:pointer; }
#team button span { overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
#team button i { width:8px; height:8px; border-radius:50%; flex:none; }
#team button.on { color:var(--text); border-color:var(--accent); background:#1d1b30; }
#team button.dead { opacity:.45; }
#state.live { color:var(--ok); }
#timing { color:var(--dim); font-size:11px; }
.ctrl { display:flex; gap:10px; align-items:center; color:var(--dim); }
.ctrl label { display:flex; gap:4px; align-items:center; cursor:pointer; user-select:none; }
.ctrl button { background:var(--panel); color:var(--text); border:1px solid var(--line); border-radius:4px;
               width:36px; height:36px; cursor:pointer; }
main { padding:0; }
#wrap { position:relative; min-width:0; overflow:hidden; }
canvas { display:block; touch-action:none; }
#mapcv { position:absolute; inset:0; background:#000; }
#cv { position:relative; cursor:grab; }
#cv.dragging { cursor:grabbing; }
#wait { position:absolute; inset:0; display:flex; align-items:center; justify-content:center; color:var(--dim);
        background:rgba(11,11,13,.75); border-radius:6px; font-size:14px; }
@media (max-width: 540px) {
  header { gap:8px; padding:8px 10px; }
  .ctrl { flex-wrap:wrap; gap:8px; }
  .ctrl label { min-height:36px; }
}
</style>
</head>
<body>
<header>
  <b>RNA <i>Radar</i></b>
  <span id="map">-</span>
  <div id="team" title="Jugador de tu equipo a seguir: define el piso del mapa (Nuke, Vertigo, Train) y a quién sigue Seguir"></div>
  <span id="bomb"></span>
  <div class="ctrl">
    <label><input type="checkbox" id="follow"> Seguir</label>
    <label><input type="checkbox" id="names" checked> Nombres</label>
    <button id="zout" title="Alejar">-</button><button id="zin" title="Acercar">+</button>
    <button id="fit" title="Ver el mapa completo">Todo</button>
  </div>
  <span id="state">conectando...</span>
  <span id="timing" title="Muestras nuevas recibidas por segundo y edad mínima estimada del dato; no incluye la latencia inicial de la red. Versión 2026-11-15.1">-</span>
</header>
<main>
  <div id="wrap"><canvas id="mapcv" aria-hidden="true"></canvas><canvas id="cv"></canvas><div id="wait">Esperando datos del juego...</div></div>
</main>
)HTML",
R"HTML(<script>
"use strict";
const css = n => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
const COLORS = { ct: css("--ct"), t: css("--t") }, ACCENT = css("--accent");

const cv = document.getElementById("cv"), ctx = cv.getContext("2d");
const el = id => document.getElementById(id);
let data = null, lastOk = 0, streamOk = 0, streamRevision = 0, zoom = 1, width = 600, height = 600;
const mapcv = el("mapcv"), mapctx = mapcv.getContext("2d");
let animation = 0, backgroundKey = "", backgroundImage = null;
let clockFloor = Infinity, sampleAge = null, receivedAt = 0, lastSample = null;
const arrivals = [];
function transportLag(d, now) {
  if (!Number.isFinite(d.sent_ms)) return 0;
  const offset = now - d.sent_ms;
  clockFloor = Math.min(clockFloor, offset);
  return Math.max(0, offset - clockFloor);
}
function observeTiming(d) {
  const now = performance.now(), lag = transportLag(d, now);
  sampleAge = Number.isFinite(d.sent_ms) && Number.isFinite(d.sample_ms) ?
    Math.max(0, d.sent_ms - d.sample_ms) + lag : null;
  receivedAt = now;
  if (Number.isFinite(d.sample_ms) && d.sample_ms !== lastSample) {
    arrivals.push(now); lastSample = d.sample_ms;
    if (arrivals.length > 240) arrivals.shift();
  }
}
let panX = 0, panY = 0, view = null, drag = null;
const mapZoom = () => data?.map === "de_nuke" ? 1.5 : 1;
// One pending paint, always using the newest snapshot. No playback queue or delay.
let canvasKey = "", imageRevision = 0;
function requestDraw() {
  if (!animation) animation = requestAnimationFrame(() => { animation = 0; draw(); });
}
function setText(id, text) {
  const node = el(id);
  if (node.textContent !== text) node.textContent = text;
}
// Teammate chosen in the header (null = you): picks the floor on multi-level maps,
// the player "Seguir" keeps centered and the reference for the up / down marks.
let focusName = null, teamKey = "";
function teammates() {
  return data ? data.players.filter(p => !p.enemy)
    .sort((a, b) => (b.me - a.me) || a.name.localeCompare(b.name)).slice(0, 5) : [];
}
function focusPlayer(players) {
  const f = focusName && players.find(p => p.name === focusName && !p.enemy && p.hp > 0);
  return f || players.find(p => p.me);
}
function updateTeam() {
  const team = teammates();
  const key = team.map(p => p.name + (p.hp > 0 ? "" : "~") + p.team).join("|") + "|" + focusName;
  if (key === teamKey) return;
  teamKey = key;
  const box = el("team");
  box.textContent = "";
  for (const p of team) {
    const b = document.createElement("button"), dot = document.createElement("i"), label = document.createElement("span");
    const on = focusName ? p.name === focusName : !!p.me;
    b.className = (on ? "on" : "") + (p.hp > 0 ? "" : " dead");
    b.title = p.name;
    dot.style.background = teamColor(p);
    label.textContent = p.me ? "Yo" : p.name;
    b.append(dot, label);
    b.onclick = () => { focusName = p.me ? null : p.name; teamKey = ""; updateTeam(); requestDraw(); };
    box.append(b);
  }
}
function updateHeader() {
  if (!data) return;
  setText("map", data.map || "-");
  updateTeam();
  const b = data.bomb, bombDisplay = b ? "inline-block" : "none";
  if (el("bomb").style.display !== bombDisplay) el("bomb").style.display = bombDisplay;
  if (b) setText("bomb", "C4 " + b.site + "  " + b.left.toFixed(1) + "s" +
    (b.defusing ? "  (defuse " + b.defuse_left.toFixed(1) + "s)" : ""));
  el("wait").style.display = data.overview ? "none" : "flex";
  if (!data.overview) setText("wait", data.map ? "Mapa sin overview: " + data.map : "Esperando datos del juego...");
}
const KEY = new URLSearchParams(location.search).get("k") || "";
const Q = KEY ? "?k=" + encodeURIComponent(KEY) : "";
// BEGIN GENERATED MAP BOUNDS (Tests/GenerateWebRadarBounds.py)
const bounds = {
  "ar_baggage": [
    63,
    0,
    996,
    1024
  ],
  "ar_baggage_lower": [
    103,
    0,
    925,
    1024
  ],
  "ar_shoots": [
    0,
    0,
    1024,
    1024
  ],
  "ar_shoots_night": [
    0,
    0,
    1024,
    1024
  ],
  "cs_italy": [
    0,
    0,
    1024,
    1024
  ],
  "cs_office": [
    3,
    137,
    1022,
    999
  ],
  "de_ancient": [
    120,
    69,
    881,
    944
  ],
  "de_ancient_night": [
    119,
    68,
    881,
    945
  ],
  "de_ancient_v1": [
    120,
    69,
    881,
    944
  ],
  "de_anubis": [
    147,
    20,
    892,
    993
  ],
  "de_cache": [
    23,
    168,
    974,
    884
  ],
  "de_cbble": [
    23,
    0,
    954,
    997
  ],
  "de_dust2": [
    47,
    7,
    981,
    1013
  ],
  "de_inferno": [
    62,
    58,
    981,
    957
  ],
  "de_mirage": [
    97,
    150,
    952,
    882
  ],
  "de_nuke": [
    55,
    273,
    1007,
    778
  ],
  "de_nuke_lower": [
    486,
    273,
    738,
    773
  ],
  "de_overpass": [
    156,
    12,
    942,
    1024
  ],
  "de_train": [
    21,
    61,
    1014,
    963
  ],
  "de_train_lower": [
    21,
    61,
    1014,
    964
  ],
  "de_vertigo": [
    120,
    137,
    826,
    874
  ],
  "de_vertigo_lower": [
    120,
    318,
    732,
    874
  ],
  "rush_001": [
    0,
    0,
    1024,
    1024
  ],
  "workshop_preview": [
    0,
    0,
    1024,
    1024
  ]
};
// END GENERATED MAP BOUNDS
const images = {};     // name -> Image (or false when missing)
const mapSurfaces = {}; // monochrome geometry, prepared once per loaded map/floor

function tacticalMap(img, name) {
  const surface = document.createElement("canvas");
  const w = surface.width = img.naturalWidth, h = surface.height = img.naturalHeight;
  const c = surface.getContext("2d", { willReadFrequently: true });
  c.drawImage(img, 0, 0);
  const source = c.getImageData(0, 0, w, h), pixels = source.data;
  const solid = new Uint8Array(w * h), light = new Uint8Array(w * h);
  // The autogenerated Cobblestone texture includes an opaque black background;
  // exclude it from geometry so it cannot become a rectangular wall contour.
  for (let i = 0; i < solid.length; ++i) {
    const p = i * 4;
    light[i] = (pixels[p] * 54 + pixels[p + 1] * 183 + pixels[p + 2] * 19) >> 8;
    solid[i] = pixels[p + 3] >= 192 && (name !== "de_cbble" || light[i] > 2) ? 1 : 0;
  }
  // Preserve the original pixel geometry: white wall contours, subdued internal
  // stairs/cover, black floors. Ignore the translucent grid outside the map.
  for (let y = 0; y < h; ++y) for (let x = 0; x < w; ++x) {
    const i = y * w + x, p = i * 4;
    let value = 0;
    if (solid[i]) {
      if (!x || !y || x === w - 1 || y === h - 1 ||
          !solid[i - 1] || !solid[i + 1] || !solid[i - w] || !solid[i + w]) value = 235;
      else {
        const edge = Math.max(Math.abs(light[i + 1] - light[i - 1]),
          Math.abs(light[i + w] - light[i - w]));
        if (edge > 16) value = Math.min(195, 70 + edge * 2);
      }
    }
    pixels[p] = pixels[p + 1] = pixels[p + 2] = value;
    pixels[p + 3] = 255;
  }
  c.putImageData(source, 0, 0);
  return surface;
}

function image(name) {
  if (images[name] === undefined) {
    const img = new Image();
    images[name] = img;
    img.onload = () => {
      mapSurfaces[name] = tacticalMap(img, name);
      ++imageRevision; requestDraw();
    };
    img.onerror = () => { images[name] = false; ++imageRevision; requestDraw(); };
    img.src = "/maps/" + name + ".png" + Q;
  }
  return images[name] && images[name].complete ? images[name] : null;
}

function resize() {
  const viewportHeight = globalThis.visualViewport ? visualViewport.height : innerHeight;
  const wrap = el("wrap"), top = wrap.getBoundingClientRect().top + scrollY;
  const nextWidth = Math.max(1, Math.floor(wrap.clientWidth));
  const availableHeight = Math.max(1, Math.floor(viewportHeight - top));
  const nextHeight = availableHeight;
  const dpr = Math.min(2, devicePixelRatio || 1);
  if (width === nextWidth && height === nextHeight && cv.width === Math.round(width * dpr)) return;
  width = nextWidth; height = nextHeight;
  cv.style.width = width + "px"; cv.style.height = height + "px";
  cv.width = Math.round(width * dpr); cv.height = Math.round(height * dpr);
  ctx.setTransform(cv.width / width, 0, 0, cv.height / height, 0, 0);
  mapcv.width = cv.width; mapcv.height = cv.height;
  mapcv.style.width = cv.style.width; mapcv.style.height = cv.style.height;
  mapctx.setTransform(cv.width / width, 0, 0, cv.height / height, 0, 0);
  backgroundKey = ""; canvasKey = "";
  requestDraw();
}
addEventListener("resize", resize);
if (globalThis.visualViewport) visualViewport.addEventListener("resize", resize);
if (globalThis.ResizeObserver) {
  const observer = new ResizeObserver(resize);
  observer.observe(el("wrap")); observer.observe(document.querySelector("header"));
}
el("zin").onclick = () => { zoom = Math.min(4, zoom * 1.25); requestDraw(); };
el("zout").onclick = () => { zoom = Math.max(.5, zoom / 1.25); requestDraw(); };
el("fit").onclick = () => { zoom = 1 / mapZoom(); panX = panY = 0; requestDraw(); };
cv.addEventListener("wheel", e => { e.preventDefault(); zoom = Math.max(.5, Math.min(4, zoom * (e.deltaY < 0 ? 1.15 : 1 / 1.15))); requestDraw(); }, { passive: false });
cv.addEventListener("pointerdown", e => {
  if (!view || e.isPrimary === false || e.button !== 0) return;
  drag = { id: e.pointerId, x: e.clientX, y: e.clientY, view };
  cv.setPointerCapture(e.pointerId); cv.classList.add("dragging");
});
cv.addEventListener("pointermove", e => {
  if (!drag || drag.id !== e.pointerId) return;
  const v = drag.view;
  panX = v.cx - v.centerX - (e.clientX - drag.x) / v.k;
  panY = v.cy - v.centerY - (e.clientY - drag.y) / v.k;
  el("follow").checked = false;
  requestDraw();
});
const endDrag = e => {
  if (!drag || drag.id !== e.pointerId) return;
  drag = null; cv.classList.remove("dragging");
  if (cv.hasPointerCapture(e.pointerId)) cv.releasePointerCapture(e.pointerId);
};
cv.addEventListener("pointerup", endDrag);
cv.addEventListener("pointercancel", endDrag);
cv.addEventListener("lostpointercapture", endDrag);
el("follow").onchange = el("names").onchange = requestDraw;

// World -> overview pixels (0..1024).
const toMap = (o, x, y) => [(x - o.x) / o.scale, (o.y - y) / o.scale];

// Every player keeps their team color; a white border identifies the local player.
function teamColor(p) {
  return p.team === 3 ? COLORS.ct : COLORS.t;
}
const outline = p => p.me ? "#ffffff" : "#000";
// Keep partially visible names even when their player dot is outside the viewport.
const nameMetrics = new Map();
function playerVisible(p, x, y, r, showNames) {
  if (x >= -16 && x <= width + 16 && y >= -16 && y <= height + 16) return true;
  if (!showNames || p.me) return false;
  let m = nameMetrics.get(p.name);
  if (!m) {
    ctx.font = "11px Segoe UI, sans-serif"; ctx.textAlign = "center";
    m = ctx.measureText(p.name);
    if (nameMetrics.size >= 128) nameMetrics.clear();
    nameMetrics.set(p.name, m);
  }
  const baseline = y - r - 5, pad = 3;
  if (![m.actualBoundingBoxRight, m.actualBoundingBoxLeft, m.actualBoundingBoxDescent,
      m.actualBoundingBoxAscent].every(Number.isFinite)) return true;
  return x + m.actualBoundingBoxRight + pad >= 0 && x - m.actualBoundingBoxLeft - pad <= width &&
    baseline + m.actualBoundingBoxDescent + pad >= 0 && baseline - m.actualBoundingBoxAscent - pad <= height;
}
)HTML",
R"HTML(
function draw() {
  updateHeader();
  const showNames = el("names").checked, follow = el("follow").checked;
  // Timestamp-only observations and C4 timer ticks need no canvas repaint.
  const key = JSON.stringify([width, height, cv.width, cv.height, zoom, panX, panY, showNames, follow, focusName,
    imageRevision, data?.map, data?.style, data?.overview, data?.players, data?.bomb?.x, data?.bomb?.y]);
  if (key === canvasKey) return;
  canvasKey = key;
  ctx.clearRect(0, 0, width, height);
  if (!data || !data.overview) {
    view = null;
    mapctx.clearRect(0, 0, width, height); backgroundKey = ""; backgroundImage = null;
    return;
  }
  const players = data.players.slice().sort((a, b) => (a.me - b.me) || (a.enemy - b.enemy));
  // `focus` = the teammate chosen in the header (you by default).
  const o = data.overview, focus = focusPlayer(players);
  const lower = o.lower && focus && focus.z < o.lower;
  let mapName = data.map;
  const baseImage = image(data.map), lowerImage = o.lower ? image(data.map + "_lower") : null;
  if (lower && lowerImage) mapName += "_lower";
  const img = lower && lowerImage ? lowerImage : baseImage;
  let box = bounds[data.map] || [0, 0, 1024, 1024];
  const other = bounds[data.map + "_lower"];
  if (o.lower && other) box = [Math.min(box[0], other[0]), Math.min(box[1], other[1]),
    Math.max(box[2], other[2]), Math.max(box[3], other[3])];
  const [left, top, right, bottom] = box;
  const effectiveZoom = zoom * mapZoom();
  const k = Math.min(width / (right - left), height / (bottom - top)) * effectiveZoom;
  const centerX = (left + right) / 2, centerY = (top + bottom) / 2;
  let cx = centerX + panX, cy = centerY + panY;
  if (effectiveZoom > 1 && follow && focus) [cx, cy] = toMap(o, focus.x, focus.y);
  const halfX = width / (2 * k), halfY = height / (2 * k);
  cx = halfX * 2 >= right - left ? (left + right) / 2 : Math.max(left + halfX, Math.min(right - halfX, cx));
  cy = halfY * 2 >= bottom - top ? (top + bottom) / 2 : Math.max(top + halfY, Math.min(bottom - halfY, cy));
  view = { k, cx, cy, centerX, centerY };
  const sx = px => (px - cx) * k + width / 2, sy = py => (py - cy) * k + height / 2;

  // The browser retains the map layer; ordinary player motion only paints icons.
  // Map style chosen in the RNA menu: "black" = white walls on black, "original" = the CS2 radar image.
  const original = data.style === "original";
  const mapKey = [mapName, original ? 1 : 0, imageRevision, width, height, k, cx, cy].join(":");
  if (mapKey !== backgroundKey || img !== backgroundImage) {
    mapctx.clearRect(0, 0, width, height);
    if (img && original) mapctx.drawImage(img, sx(0), sy(0), 1024 * k, 1024 * k);
    else if (img && mapSurfaces[mapName]) mapctx.drawImage(mapSurfaces[mapName], sx(0), sy(0), 1024 * k, 1024 * k);
    backgroundKey = mapKey; backgroundImage = img;
  }

  if (data.bomb) {
    const [bx, by] = toMap(o, data.bomb.x, data.bomb.y);
    const x = sx(bx), y = sy(by), r = 7;
    ctx.fillStyle = "#ff8a3d"; ctx.strokeStyle = "#000"; ctx.lineWidth = 2;
    ctx.beginPath(); ctx.rect(x - r, y - r, 2 * r, 2 * r); ctx.fill(); ctx.stroke();
  }

  for (const p of players) {
    if (p.hp <= 0) continue;
    const [px, py] = toMap(o, p.x, p.y);
    const x = sx(px), y = sy(py), r = p.me ? 5.5 : 4.5;
    if (!playerVisible(p, x, y, r, showNames)) continue;
    const col = teamColor(p), a = p.yaw * Math.PI / 180;
    ctx.globalAlpha = p.dormant ? 0.45 : 1;
    // View direction: a short wedge in front of the dot.
    ctx.fillStyle = col;
    ctx.beginPath();
    ctx.moveTo(x + Math.cos(a) * (r + 6), y - Math.sin(a) * (r + 6));
    ctx.lineTo(x + Math.cos(a + 0.5) * r, y - Math.sin(a + 0.5) * r);
    ctx.lineTo(x + Math.cos(a - 0.5) * r, y - Math.sin(a - 0.5) * r);
    ctx.closePath(); ctx.fill();
    ctx.beginPath(); ctx.arc(x, y, r, 0, Math.PI * 2);
    ctx.fill();
    ctx.lineWidth = 2; ctx.strokeStyle = p === focus && !p.me ? ACCENT : outline(p); ctx.stroke();
    if (o.lower && focus && (p.z < o.lower) !== (focus.z < o.lower)) {   // on the other floor than the followed player
      ctx.fillStyle = "#000"; ctx.font = "bold 9px Segoe UI, sans-serif"; ctx.textAlign = "center";
      ctx.fillText(p.z < o.lower ? "v" : "^", x, y + 3);
    }
    if (showNames && !p.me) {
      ctx.font = "11px Segoe UI, sans-serif"; ctx.textAlign = "center";
      ctx.lineWidth = 3; ctx.strokeStyle = "rgba(0,0,0,.85)"; ctx.strokeText(p.name, x, y - r - 5);
      ctx.fillStyle = "#fff"; ctx.fillText(p.name, x, y - r - 5);
    }
    ctx.globalAlpha = 1;
  }
}

function update(d) {
  // A fallback request may finish after a newer source frame has already arrived.
  if (data && d.map === data.map && Number.isFinite(d.sample_ms) &&
      Number.isFinite(data.sample_ms) && d.sample_ms < data.sample_ms) return;
  if (data && d.map !== data.map) {
    nameMetrics.clear();
    focusName = null; teamKey = "";
    zoom = 1; panX = panY = 0; drag = null; view = null; cv.classList.remove("dragging");
  }
  data = d; lastOk = Date.now();
  observeTiming(d);
  requestDraw();
}

// Quick Tunnels do not support SSE. Prefer WebSocket; use SSE fallback only elsewhere.
const quickTunnel = (location.hostname || "").endsWith(".trycloudflare.com");
let useSocket = typeof WebSocket !== "undefined", transportName = "HTTP";
let activeStream = null, reconnectTimer = 0, socketDeadline = 0, pollTimer = 0, pollBusy = false, pollAbort = null;
let retryMs = 250, lastRecovery = -Infinity;
function schedulePoll(ms) {
  clearTimeout(pollTimer);
  if (!document.hidden) pollTimer = setTimeout(poll, ms);
}
function reconnect(ms) {
  clearTimeout(reconnectTimer);
  clearTimeout(socketDeadline);
  if (activeStream) activeStream.close();
  activeStream = null; streamOk = 0;
  clockFloor = Infinity;
  if (!document.hidden) reconnectTimer = setTimeout(stream, ms);
}
function stream() {
  if (document.hidden) return;
  clearTimeout(reconnectTimer);
  clearTimeout(socketDeadline);
  if (activeStream) activeStream.close();
  const socket = useSocket;
  if (!socket && quickTunnel) { schedulePoll(0); return; }
  const es = activeStream = socket ?
    new WebSocket((location.protocol === "https:" ? "wss://" : "ws://") + location.host + "/ws" + Q) :
    new EventSource("/stream" + Q);
  transportName = socket ? "WS" : "SSE";
  es.onmessage = e => {
    if (es !== activeStream) return;
    try {
      const snapshot = JSON.parse(e.data), now = performance.now();
      if (snapshot.type === "ping") { streamOk = Date.now(); if (data) lastOk = streamOk; return; }
      if (transportLag(snapshot, now) > 250 && now - lastRecovery > 5000) {
        lastRecovery = now;
        reconnect(0); schedulePoll(0);
        return; // Do not display a backlog of old packets while catching up.
      }
      update(snapshot); ++streamRevision; streamOk = Date.now(); retryMs = 250;
    } catch (x) { }
  };
  es.addEventListener("ping", () => {
    if (es !== activeStream) return;
    streamOk = Date.now(); if (data) lastOk = streamOk;
  });
  es.onerror = () => {
    if (es !== activeStream) return;
    if (socket && !quickTunnel) useSocket = false;
    reconnect(retryMs); retryMs = Math.min(2000, retryMs * 2); schedulePoll(0);
  };
  if (socket) {
    es.onclose = es.onerror;
    es.onopen = () => { if (es === activeStream) clearTimeout(socketDeadline); };
    socketDeadline = setTimeout(() => es.onerror(), 2500);
  }
}

async function poll() {
  clearTimeout(pollTimer);
  if (pollBusy || document.hidden) return;
  pollBusy = true;
  let nextPoll = 100;
  if (!data || Date.now() - streamOk > 3000) {
    const controller = pollAbort = new AbortController();
    const deadline = setTimeout(() => controller.abort(), 1500);
    const started = performance.now();
    try {
      const previousStream = streamRevision;
      const r = await fetch("/data" + Q, { cache: "no-store", signal: controller.signal });
      if (r.ok) {
        const snapshot = await r.json();
        if (!controller.signal.aborted && streamRevision === previousStream) update(snapshot);
        // No extra 100 ms on top of HTTP/network time, and never parallel requests.
        nextPoll = snapshot.overview ? Math.max(0, 16 - (performance.now() - started)) : 250;
      } else nextPoll = 250;
    } catch (e) { nextPoll = 250; }
    finally { clearTimeout(deadline); if (pollAbort === controller) pollAbort = null; }
  }
  const connected = Date.now() - lastOk < 3000;
  const live = connected && !!data?.overview;
  el("state").textContent = live ? "en vivo · " + (Date.now() - streamOk < 3000 ? transportName : "HTTP") : connected ? "esperando juego" : "sin conexión";
  el("state").className = live ? "live" : "";
  if (!live) {
    el("wait").style.display = "flex";
    el("wait").textContent = !connected ? "Sin conexi\u00f3n. Reconectando..." :
      data?.map ? "Mapa sin overview: " + data.map : "Esperando datos del juego...";
  }
  else if (data && data.overview) el("wait").style.display = "none";
  const now = performance.now();
  while (arrivals.length && now - arrivals[0] > 1000) arrivals.shift();
  const age = sampleAge === null ? "-" : Math.round(sampleAge + now - receivedAt) + " ms";
  setText("timing", arrivals.length + "/s" + (sampleAge === null ? "" : " · dato ≥ " + age));
  pollBusy = false;
  schedulePoll(nextPoll);
}
document.addEventListener("visibilitychange", () => {
  if (document.hidden) {
    reconnect(0); clearTimeout(pollTimer);
    if (pollAbort) pollAbort.abort();
  } else {
    clockFloor = Infinity; arrivals.length = 0; lastSample = null;
    stream(); schedulePoll(0);
  }
});
resize();
stream();
poll();
</script>
</body>
</html>
)HTML",
    };
}
