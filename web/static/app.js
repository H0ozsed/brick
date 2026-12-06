// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Ethaniel
//
// Brick Explorer : logique des pages Explorer (index.html) et Construction (build.html).

const PLATE = 0.4;            // hauteur d'une plaque en studs (3,2 mm / 8 mm)
const STUD_R = 0.3;
const STUD_H = 0.17;
const GAP = 0.03;             // petit jeu entre deux briques voisines

// part -> [largeur x, profondeur z, hauteur en plaques], avant rotation.
// Meme contrat que l'appli C++ et que web/server.py.
const PARTS = {
  "1x1": [1, 1, 3], "1x2": [1, 2, 3], "1x4": [1, 4, 3],
  "2x2": [2, 2, 3], "2x4": [2, 4, 3], "plate2x4": [2, 4, 1],
  "slope2x2": [2, 2, 3], "round1x1": [1, 1, 3], "tile2x2": [2, 2, 1],
};

const PART_NAMES = {
  "plate2x4": "plaque 2x4", "slope2x2": "pente 2x2",
  "round1x1": "ronde 1x1", "tile2x2": "dalle 2x2",
};

const THUMB_W = 400;
const THUMB_H = 300;
const THUMB_KEY = "brick-thumb-v2-";
const LIKED_KEY = "brick-liked";

function el(tag, attrs = {}, ...children) {
  const n = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === "class") n.className = v;
    else if (k === "text") n.textContent = v;
    else n.setAttribute(k, v);
  }
  for (const c of children) if (c) n.append(c);
  return n;
}

function formatDate(iso) {
  const d = new Date(iso);
  if (isNaN(d)) return "";
  return d.toLocaleDateString("fr-FR", { day: "numeric", month: "short", year: "numeric" });
}

function plural(n, word) {
  return `${n} ${word}${n > 1 ? "s" : ""}`;
}

function formatTime(s) {
  if (typeof s !== "number" || !isFinite(s)) return "–";
  const m = Math.floor(s / 60);
  const r = s - m * 60;
  if (m === 0) return `${r.toFixed(1).replace(".", ",")} s`;
  return `${m} min ${String(Math.floor(r)).padStart(2, "0")} s`;
}

// Taille d'une piece apres rotation : [largeur x, profondeur z, hauteur en plaques]
function dims(part, rot) {
  const [W, D, H] = PARTS[part] || [1, 1, 3];
  const turned = rot === 90 || rot === 270;
  return [turned ? D : W, turned ? W : D, H];
}

// Petits stockages locaux, jamais bloquants
function storeGet(key) {
  try { return localStorage.getItem(key); } catch (e) { return null; }
}
function storeSet(key, value) {
  try { localStorage.setItem(key, value); return true; } catch (e) { return false; }
}

function likedSet() {
  try { return new Set(JSON.parse(storeGet(LIKED_KEY) || "[]")); } catch (e) { return new Set(); }
}
function markLiked(id) {
  const s = likedSet();
  s.add(id);
  storeSet(LIKED_KEY, JSON.stringify([...s]));
}

async function copyText(text) {
  try {
    await navigator.clipboard.writeText(text);
    return true;
  } catch (e) {
    const ta = el("textarea");
    ta.value = text;
    document.body.append(ta);
    ta.select();
    let ok = false;
    try { ok = document.execCommand("copy"); } catch (_) { ok = false; }
    ta.remove();
    return ok;
  }
}

// Bouton coeur : un like par navigateur
function likeButton(id, count, onChange) {
  const btn = el("button", { class: "like", type: "button" });
  const heart = el("span", { class: "heart", "aria-hidden": "true", text: "♥" });
  const num = el("span", { class: "like-count" });
  btn.append(heart, num);
  let n = count || 0;
  function paint() {
    const liked = likedSet().has(id);
    btn.classList.toggle("liked", liked);
    btn.setAttribute("aria-pressed", liked ? "true" : "false");
    btn.setAttribute("aria-label", liked ? `Tu aimes déjà (${n})` : `J'aime (${n})`);
    num.textContent = String(n);
  }
  btn.addEventListener("click", async (ev) => {
    ev.preventDefault();
    ev.stopPropagation();
    if (likedSet().has(id) || btn.disabled) return;
    btn.disabled = true;
    try {
      const res = await fetch(`/api/builds/${id}/like`, { method: "POST" });
      if (!res.ok) throw new Error(res.status);
      n = (await res.json()).likes;
      markLiked(id);
      btn.classList.remove("pop");
      void btn.offsetWidth;
      btn.classList.add("pop");
      onChange && onChange(n);
    } catch (e) {
      console.error(e);
    } finally {
      btn.disabled = false;
      paint();
    }
  });
  paint();
  return btn;
}

// Icone SVG de repli tant que la photo 3D n'est pas prete
function brickIcon(colors) {
  const cols = (colors.length ? colors : ["#c9ced6"]).slice(0, 4);
  const ns = "http://www.w3.org/2000/svg";
  const svg = document.createElementNS(ns, "svg");
  svg.setAttribute("viewBox", "0 0 120 90");
  svg.setAttribute("aria-hidden", "true");
  const h = 16;
  cols.forEach((c, i) => {
    const y = 78 - (i + 1) * h;
    const x = 26 + (i % 2) * 14 - 7;
    const body = document.createElementNS(ns, "rect");
    Object.entries({ x, y, width: 68, height: h, rx: 3, fill: c }).forEach(([k, v]) => body.setAttribute(k, v));
    svg.append(body);
  });
  return svg;
}

// --------------------------------------------------------------------------
// Geometrie commune : viewer et photos
// --------------------------------------------------------------------------

let THREE_P = null;
function loadThree() {
  if (!THREE_P) {
    THREE_P = Promise.all([
      import("three"),
      import("three/addons/environments/RoomEnvironment.js"),
    ]).then(([THREE, env]) => ({ THREE, RoomEnvironment: env.RoomEnvironment }));
  }
  return THREE_P;
}

let SHARED = null;
function shared(THREE) {
  if (SHARED) return SHARED;
  const H = 3 * PLATE;
  // Pente 2x2 centree : rangee haute en z local [-1, 0), descend a 1 plaque en z = +1.
  // Profil trace dans le plan (u = -z, v = y), extrude sur x puis tourne de 90 deg.
  const s = new THREE.Shape();
  s.moveTo(1, -H / 2);
  s.lineTo(1, H / 2);
  s.lineTo(0, H / 2);
  s.lineTo(-1, -H / 2 + PLATE);
  s.lineTo(-1, -H / 2);
  s.closePath();
  const slope = new THREE.ExtrudeGeometry(s, { depth: 2, bevelEnabled: false });
  slope.translate(0, 0, -1);
  slope.rotateY(Math.PI / 2);
  slope.computeVertexNormals();

  const mat = new THREE.MeshStandardMaterial({ roughness: 0.32, metalness: 0.0, envMapIntensity: 0.7 });
  const tileMat = new THREE.MeshStandardMaterial({ roughness: 0.18, metalness: 0.0, envMapIntensity: 0.9 });
  SHARED = {
    box: new THREE.BoxGeometry(1, 1, 1),
    slope,
    cyl: new THREE.CylinderGeometry(0.5 - GAP, 0.5 - GAP, H - GAP * 0.5, 28),
    stud: new THREE.CylinderGeometry(STUD_R, STUD_R, STUD_H, 18),
    mat, tileMat,
  };
  return SHARED;
}

// Positions locales des tenons (centre de la piece = origine, avant rotation)
function studOffsets(part) {
  if (part === "tile2x2") return [];
  if (part === "round1x1") return [[0, 0]];
  const [W, D] = PARTS[part] || [1, 1];
  const out = [];
  for (let sx = 0; sx < W; sx++) {
    for (let sz = 0; sz < D; sz++) {
      if (part === "slope2x2" && sz !== 0) continue; // tenons sur la rangee haute seulement
      out.push([sx - W / 2 + 0.5, sz - D / 2 + 0.5]);
    }
  }
  return out;
}

// Construit les meshes d'une construction. Retourne { group, center, size,
// radius, min, setSteps(n), dispose() }.
function buildMeshes(THREE, bricks) {
  const G = shared(THREE);
  const kinds = { box: [], slope: [], cyl: [], tile: [], stud: [] };
  const ends = { box: [0], slope: [0], cyl: [0], tile: [0], stud: [0] };

  const min = new THREE.Vector3(Infinity, Infinity, Infinity);
  const max = new THREE.Vector3(-Infinity, -Infinity, -Infinity);
  const up = new THREE.Vector3(0, 1, 0);

  for (const b of bricks) {
    const [w, d, h] = dims(b.part, b.rot);
    const hy = h * PLATE;
    const c = new THREE.Vector3(b.x + w / 2, b.y * PLATE + hy / 2, b.z + d / 2);
    min.min(new THREE.Vector3(b.x, b.y * PLATE, b.z));
    max.max(new THREE.Vector3(b.x + w, (b.y + h) * PLATE + STUD_H, b.z + d));
    const angle = THREE.MathUtils.degToRad(b.rot || 0);
    let kind = "box";
    if (b.part === "slope2x2") kind = "slope";
    else if (b.part === "round1x1") kind = "cyl";
    else if (b.part === "tile2x2") kind = "tile";
    kinds[kind].push({ c, w, d, hy, angle, color: b.color });

    const top = b.y * PLATE + hy + STUD_H / 2;
    for (const [lx, lz] of studOffsets(b.part)) {
      const v = new THREE.Vector3(lx, 0, lz).applyAxisAngle(up, angle);
      kinds.stud.push({ p: new THREE.Vector3(c.x + v.x, top, c.z + v.z), color: b.color });
    }
    for (const k of Object.keys(ends)) ends[k].push(kinds[k].length);
  }
  if (!bricks.length) { min.set(0, 0, 0); max.set(1, 1, 1); }

  const group = new THREE.Group();
  const meshes = {};
  const m = new THREE.Matrix4();
  const q = new THREE.Quaternion();
  const sc = new THREE.Vector3();
  const col = new THREE.Color();
  const geoOf = { box: G.box, slope: G.slope, cyl: G.cyl, tile: G.box, stud: G.stud };

  for (const [kind, list] of Object.entries(kinds)) {
    const mesh = new THREE.InstancedMesh(geoOf[kind], kind === "tile" ? G.tileMat : G.mat, Math.max(1, list.length));
    mesh.castShadow = true;
    mesh.receiveShadow = kind !== "stud";
    list.forEach((it, i) => {
      if (kind === "stud") {
        m.makeTranslation(it.p.x, it.p.y, it.p.z);
      } else if (kind === "box" || kind === "tile") {
        q.identity();
        sc.set(it.w - GAP, it.hy - GAP * 0.5, it.d - GAP);
        m.compose(it.c, q, sc);
      } else {
        q.setFromAxisAngle(up, it.angle);
        sc.set(kind === "slope" ? 1 - GAP / 2 : 1, kind === "slope" ? 1 - GAP / 2 : 1, kind === "slope" ? 1 - GAP / 2 : 1);
        m.compose(it.c, q, sc);
      }
      mesh.setMatrixAt(i, m);
      col.set(it.color);
      mesh.setColorAt(i, col);
    });
    mesh.count = list.length;
    meshes[kind] = mesh;
    group.add(mesh);
  }

  const center = min.clone().add(max).multiplyScalar(0.5);
  const size = max.clone().sub(min);
  const radius = Math.max(size.length() / 2, 1.5);

  return {
    group, center, size, radius, min,
    setSteps(n) {
      for (const k of Object.keys(meshes)) meshes[k].count = ends[k][n];
    },
    dispose() {
      for (const k of Object.keys(meshes)) meshes[k].dispose();
    },
  };
}

function addLights(THREE, scene, built, renderer, RoomEnvironment) {
  const pmrem = new THREE.PMREMGenerator(renderer);
  const env = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;
  scene.environment = env;
  pmrem.dispose();

  scene.add(new THREE.HemisphereLight(0xffffff, 0xc9b8a0, 0.55));
  const { center, radius } = built;
  const sun = new THREE.DirectionalLight(0xfff3e0, 1.9);
  sun.position.set(center.x + radius * 1.6, center.y + radius * 3, center.z + radius * 1.2);
  sun.target.position.copy(center);
  sun.castShadow = true;
  const s = sun.shadow.camera;
  s.left = s.bottom = -radius * 1.7;
  s.right = s.top = radius * 1.7;
  s.near = 0.1;
  s.far = radius * 10;
  sun.shadow.bias = -0.0005;
  sun.shadow.normalBias = 0.02;
  const fill = new THREE.DirectionalLight(0xd8e6ff, 0.45);
  fill.position.set(center.x - radius * 2, center.y + radius, center.z - radius);
  scene.add(sun, sun.target, fill);
  return { sun, env };
}

// --------------------------------------------------------------------------
// Photos 3D des cartes : un seul WebGLRenderer hors ecran, une file
// --------------------------------------------------------------------------

// Un seul essai de creation : si WebGL manque, on garde l'icone de repli.
let thumbCtx = null;
function thumbContext() {
  if (!thumbCtx) thumbCtx = makeThumbContext();
  return thumbCtx;
}
async function makeThumbContext() {
  const { THREE, RoomEnvironment } = await loadThree();
  const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true, preserveDrawingBuffer: true });
  renderer.setPixelRatio(1);
  renderer.setSize(THUMB_W, THUMB_H, false);
  renderer.setClearColor(0x000000, 0);
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.05;
  return { THREE, RoomEnvironment, renderer };
}

async function renderThumb(bricks) {
  const { THREE, RoomEnvironment, renderer } = await thumbContext();
  const scene = new THREE.Scene();
  const built = buildMeshes(THREE, bricks);
  scene.add(built.group);
  const { env, sun } = addLights(THREE, scene, built, renderer, RoomEnvironment);
  sun.shadow.mapSize.set(1024, 1024);

  const ground = new THREE.Mesh(
    new THREE.PlaneGeometry(built.radius * 12, built.radius * 12),
    new THREE.ShadowMaterial({ opacity: 0.22 }));
  ground.rotation.x = -Math.PI / 2;
  ground.position.set(built.center.x, built.min.y - 0.002, built.center.z);
  ground.receiveShadow = true;
  scene.add(ground);

  const camera = new THREE.PerspectiveCamera(30, THUMB_W / THUMB_H, 0.05, built.radius * 60);
  const dir = new THREE.Vector3(1, 0.78, 1.3).normalize();
  const fov = THREE.MathUtils.degToRad(camera.fov) / 2;
  const dist = (built.radius / Math.sin(fov)) * 0.92;
  camera.position.copy(built.center).addScaledVector(dir, dist);
  camera.lookAt(built.center);

  renderer.render(scene, camera);
  let url = renderer.domElement.toDataURL("image/webp", 0.9);
  if (!url.startsWith("data:image/webp")) url = renderer.domElement.toDataURL("image/png");

  built.dispose();
  ground.geometry.dispose();
  ground.material.dispose();
  env.dispose();
  return url;
}

let thumbQueue = Promise.resolve();
// Pose la photo dans `img` : depuis le cache local, sinon rendu puis cache.
function loadThumb(id, img, holder) {
  const show = (url) => {
    img.src = url;
    img.onload = () => holder.classList.add("ready");
  };
  const cached = storeGet(THUMB_KEY + id);
  if (cached) { show(cached); return; }
  thumbQueue = thumbQueue.then(async () => {
    const again = storeGet(THUMB_KEY + id);
    if (again) { show(again); return; }
    try {
      const res = await fetch(`/api/builds/${id}`);
      if (!res.ok) throw new Error(res.status);
      const build = await res.json();
      const url = await renderThumb(build.bricks || []);
      storeSet(THUMB_KEY + id, url);
      show(url);
    } catch (e) {
      console.warn("photo 3D indisponible pour", id, e);
    }
    await new Promise(r => setTimeout(r, 0));
  });
}

function thumbBlock(b, extraClass = "") {
  const holder = el("div", { class: `thumb ${extraClass}`.trim() }, brickIcon(b.colors || []));
  holder.style.setProperty("--tint", (b.colors && b.colors[0]) || "#c9ced6");
  const img = el("img", { alt: `Vue 3D de ${b.name}`, width: THUMB_W, height: THUMB_H, decoding: "async" });
  holder.append(img);
  loadThumb(b.id, img, holder);
  return holder;
}

// --------------------------------------------------------------------------
// Explorer
// --------------------------------------------------------------------------

const SIZES = {
  all: () => true,
  small: (n) => n <= 15,
  medium: (n) => n > 15 && n <= 30,
  large: (n) => n > 30,
};

function dayIndex(n) {
  const d = new Date();
  const key = `${d.getFullYear()}-${d.getMonth() + 1}-${d.getDate()}`;
  let h = 2166136261;
  for (const ch of key) { h ^= ch.charCodeAt(0); h = Math.imul(h, 16777619); }
  return (h >>> 0) % n;
}

async function initExplorer() {
  const grid = document.getElementById("grid");
  const status = document.getElementById("status");
  const search = document.getElementById("search");
  const sort = document.getElementById("sort");
  const chips = document.getElementById("chips");
  const daily = document.getElementById("daily");
  const randomBtn = document.getElementById("random");
  let builds = [];
  let size = "all";

  try {
    const res = await fetch("/api/builds");
    if (!res.ok) throw new Error(res.status);
    builds = (await res.json()).builds || [];
  } catch (e) {
    status.textContent = "Impossible de charger les constructions.";
    return;
  }

  randomBtn.disabled = !builds.length;
  randomBtn.addEventListener("click", () => {
    if (!builds.length) return;
    const b = builds[Math.floor(Math.random() * builds.length)];
    location.href = `/build/${b.id}`;
  });

  // Construction du jour : choix stable pour une date donnee
  if (builds.length) {
    const sorted = [...builds].sort((a, b) => a.id.localeCompare(b.id));
    const b = sorted[dayIndex(sorted.length)];
    const link = el("a", { class: "daily-link", href: `/build/${b.id}` },
      thumbBlock(b, "daily-thumb"),
      el("div", { class: "daily-body" },
        el("p", { class: "eyebrow", text: "Construction du jour" }),
        el("h2", { text: b.name }),
        el("p", { class: "meta", text: `par ${b.author} · ${plural(b.brick_count, "brique")}` }),
        b.best_seconds != null ? el("p", { class: "meta", text: `Record du défi chrono : ${formatTime(b.best_seconds)}` }) : null,
        el("span", { class: "btn primary", text: "Voir la construction" })));
    daily.replaceChildren(link, likeButton(b.id, b.likes, (n) => {
      b.likes = n;
      render();
    }));
    daily.hidden = false;
  }

  function render() {
    const q = search.value.trim().toLowerCase();
    let list = builds.filter(b =>
      (!q || b.name.toLowerCase().includes(q) || b.author.toLowerCase().includes(q))
      && SIZES[size](b.brick_count));
    if (sort.value === "old") list.sort((a, b) => a.created.localeCompare(b.created));
    else if (sort.value === "big") list.sort((a, b) => b.brick_count - a.brick_count);
    else if (sort.value === "likes") list.sort((a, b) => (b.likes - a.likes) || b.created.localeCompare(a.created));
    else list.sort((a, b) => b.created.localeCompare(a.created));

    grid.replaceChildren();
    if (!builds.length) status.textContent = "Aucune construction pour l'instant. Publie la tienne depuis l'appli !";
    else if (!list.length) status.textContent = "Aucun résultat pour ce filtre.";
    else status.textContent = plural(list.length, "construction");

    for (const b of list) {
      const sw = el("div", { class: "swatches" });
      for (const c of b.colors) {
        const s = el("span", { class: "swatch", title: c });
        s.style.background = c;
        sw.append(s);
      }
      const foot = el("div", { class: "card-foot" },
        el("span", { class: "date", text: formatDate(b.created) }),
        b.best_seconds != null ? el("span", { class: "record", title: "Record du défi chrono", text: `⏱ ${formatTime(b.best_seconds)}` }) : null);
      const card = el("article", { class: "card" },
        el("a", { class: "card-link", href: `/build/${b.id}` },
          thumbBlock(b),
          el("div", { class: "card-body" },
            el("h2", { text: b.name }),
            el("p", { class: "meta", text: `par ${b.author} · ${plural(b.brick_count, "brique")}` }),
            sw, foot)),
        likeButton(b.id, b.likes, (n) => { b.likes = n; }));
      grid.append(card);
    }
  }

  chips.addEventListener("click", (ev) => {
    const btn = ev.target.closest("button[data-size]");
    if (!btn) return;
    size = btn.dataset.size;
    for (const c of chips.querySelectorAll("button")) c.setAttribute("aria-pressed", c === btn ? "true" : "false");
    render();
  });
  search.addEventListener("input", render);
  sort.addEventListener("change", render);
  render();
}

// --------------------------------------------------------------------------
// Page construction
// --------------------------------------------------------------------------

async function loadScores(id, list, empty) {
  try {
    const res = await fetch(`/api/builds/${id}/scores`);
    if (!res.ok) throw new Error(res.status);
    const scores = ((await res.json()).scores || []).slice(0, 10);
    list.replaceChildren();
    empty.hidden = scores.length > 0;
    scores.forEach((s) => {
      list.append(el("li", {},
        el("span", { class: "who", text: s.name }),
        el("span", { class: "when", text: formatDate(s.date) }),
        el("span", { class: "time", text: formatTime(s.seconds) })));
    });
  } catch (e) {
    empty.hidden = false;
    empty.textContent = "Classement indisponible.";
  }
}

async function initBuild() {
  const id = location.pathname.split("/").filter(Boolean).pop();
  const msg = document.getElementById("viewer-msg");

  let build;
  try {
    const res = await fetch(`/api/builds/${id}`);
    if (!res.ok) throw new Error(res.status);
    build = await res.json();
  } catch (e) {
    msg.textContent = "Construction introuvable.";
    document.getElementById("title").textContent = "Introuvable";
    return;
  }

  const bricks = build.bricks || [];
  document.title = `${build.name} · Brick Explorer`;
  document.getElementById("title").textContent = build.name;
  document.getElementById("author").textContent = `par ${build.author}`;
  document.getElementById("count").textContent = plural(bricks.length, "brique");
  document.getElementById("date").textContent = formatDate(build.created);
  document.getElementById("like-slot").replaceChildren(likeButton(id, build.likes || 0));

  const counts = {};
  for (const b of bricks) counts[b.color] = (counts[b.color] || 0) + 1;
  const sw = document.getElementById("swatches");
  for (const [c, n] of Object.entries(counts).sort((a, b) => b[1] - a[1]).slice(0, 8)) {
    const s = el("span", { class: "swatch", title: `${c} · ${n}` });
    s.style.background = c;
    sw.append(s);
  }

  let viewer = null;

  // Boutons
  const viewerEl = document.getElementById("viewer");
  document.getElementById("btn-3d").addEventListener("click", () => {
    viewerEl.scrollIntoView({ behavior: "smooth", block: "center" });
    viewerEl.focus({ preventScroll: true });
    viewerEl.classList.remove("pulse");
    void viewerEl.offsetWidth;
    viewerEl.classList.add("pulse");
    viewer && viewer.resetView();
  });

  const cmd = `./build/bin/brick --rebuild ${location.protocol}//${location.host}/api/builds/${id}`;
  for (const c of document.querySelectorAll(".cmd-text")) c.textContent = cmd;
  document.getElementById("btn-rebuild").addEventListener("click", () => {
    const box = document.getElementById("rebuild");
    box.hidden = !box.hidden;
  });
  for (const btn of document.querySelectorAll(".copy-cmd")) {
    btn.addEventListener("click", async () => {
      const ok = await copyText(cmd);
      btn.textContent = ok ? "Copié !" : "Sélectionne et copie";
      setTimeout(() => (btn.textContent = "Copier"), 1800);
    });
  }

  const share = document.getElementById("btn-share");
  share.addEventListener("click", async () => {
    const ok = await copyText(location.href);
    share.textContent = ok ? "Lien copié !" : "Copie impossible";
    setTimeout(() => (share.textContent = "Partager"), 1800);
  });

  document.getElementById("btn-download").addEventListener("click", () => {
    const { id: _id, likes: _l, best_seconds: _b, ...data } = build;
    const blob = new Blob([JSON.stringify(data, null, 2)], { type: "application/json" });
    const a = el("a", { href: URL.createObjectURL(blob) });
    const safe = (build.name || "construction").replace(/[^\p{L}\p{N}_-]+/gu, "_").replace(/^_+|_+$/g, "") || "construction";
    a.download = `${safe}.brick.json`;
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  });

  // Defi chrono
  loadScores(id, document.getElementById("scores"), document.getElementById("scores-empty"));
  document.getElementById("scores-refresh").addEventListener("click", () =>
    loadScores(id, document.getElementById("scores"), document.getElementById("scores-empty")));

  // Vue 3D
  const spin = document.getElementById("spin");
  try {
    viewer = await createViewer(viewerEl, bricks, (on) => {
      spin.setAttribute("aria-pressed", on ? "true" : "false");
    });
    msg.remove();
    spin.hidden = false;
    spin.addEventListener("click", () => viewer.setAutoRotate(!viewer.autoRotate()));
  } catch (e) {
    console.error(e);
    msg.textContent = "La vue 3D n'a pas pu démarrer (WebGL indisponible ?).";
  }

  // Etapes
  const slider = document.getElementById("step");
  const label = document.getElementById("step-label");
  const info = document.getElementById("step-info");
  const play = document.getElementById("play");
  slider.max = bricks.length;
  slider.value = bricks.length;
  let timer = null;

  function setStep(n) {
    slider.value = n;
    label.textContent = `Étape ${n} / ${bricks.length}`;
    if (n > 0) {
      const b = bricks[n - 1];
      const name = PART_NAMES[b.part] || b.part;
      info.textContent = `Brique ${n} : ${name} · (${b.x}, ${b.y}, ${b.z}) · ${b.rot}°`;
      info.style.setProperty("--c", b.color);
    } else {
      info.textContent = "Rien de posé pour l'instant.";
    }
    viewer && viewer.showSteps(n);
  }

  function stop() {
    clearInterval(timer);
    timer = null;
    play.textContent = "▶";
    play.setAttribute("aria-label", "Lecture");
  }

  slider.addEventListener("input", () => { stop(); setStep(Number(slider.value)); });
  play.addEventListener("click", () => {
    if (timer) return stop();
    let n = Number(slider.value);
    if (n >= bricks.length) n = 0;
    setStep(n);
    play.textContent = "❚❚";
    play.setAttribute("aria-label", "Pause");
    const delay = Math.max(40, Math.min(400, 8000 / Math.max(1, bricks.length)));
    timer = setInterval(() => {
      n += 1;
      setStep(n);
      if (n >= bricks.length) stop();
    }, delay);
  });
  setStep(bricks.length);
}

async function createViewer(container, bricks, onAutoRotate) {
  const { THREE, RoomEnvironment } = await loadThree();
  const { OrbitControls } = await import("three/addons/controls/OrbitControls.js");

  const renderer = new THREE.WebGLRenderer({ antialias: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.05;
  container.append(renderer.domElement);

  const scene = new THREE.Scene();
  scene.background = new THREE.Color("#eef1f6");

  const camera = new THREE.PerspectiveCamera(40, 1, 0.1, 2000);
  const controls = new OrbitControls(camera, renderer.domElement);
  controls.enableDamping = true;
  controls.autoRotate = !matchMedia("(prefers-reduced-motion: reduce)").matches;
  controls.autoRotateSpeed = 1.2;
  onAutoRotate(controls.autoRotate);
  // Des que l'utilisateur fait tourner la vue, la rotation auto s'arrete.
  controls.addEventListener("start", () => {
    if (controls.autoRotate) {
      controls.autoRotate = false;
      onAutoRotate(false);
    }
  });

  const built = buildMeshes(THREE, bricks);
  scene.add(built.group);
  const { sun } = addLights(THREE, scene, built, renderer, RoomEnvironment);
  sun.shadow.mapSize.set(2048, 2048);
  const { center, size, radius } = built;

  // Sol
  const span = Math.ceil(Math.max(size.x, size.z) + 8);
  const groundY = Math.min(0, built.min.y) - 0.001;
  const grid = new THREE.GridHelper(span, span, 0xb7c0cf, 0xd5dbe5);
  grid.position.set(Math.round(center.x), groundY, Math.round(center.z));
  const ground = new THREE.Mesh(
    new THREE.PlaneGeometry(span * 3, span * 3),
    new THREE.ShadowMaterial({ opacity: 0.18 }));
  ground.rotation.x = -Math.PI / 2;
  ground.position.set(center.x, groundY - 0.002, center.z);
  ground.receiveShadow = true;
  scene.add(grid, ground);

  function resetView() {
    const dist = radius * 2.6;
    camera.position.set(center.x + dist * 0.75, center.y + dist * 0.6, center.z + dist * 0.9);
    camera.near = Math.max(0.05, radius / 100);
    camera.far = radius * 50;
    camera.updateProjectionMatrix();
    controls.target.copy(center);
    controls.update();
  }

  function resize() {
    const w = container.clientWidth, h = container.clientHeight;
    renderer.setSize(w, h, false);
    renderer.domElement.style.width = "100%";
    renderer.domElement.style.height = "100%";
    camera.aspect = w / Math.max(1, h);
    camera.updateProjectionMatrix();
  }
  new ResizeObserver(resize).observe(container);
  resize();
  resetView();

  renderer.setAnimationLoop(() => {
    controls.update();
    renderer.render(scene, camera);
  });

  return {
    resetView,
    showSteps(n) { built.setSteps(n); },
    autoRotate() { return controls.autoRotate; },
    setAutoRotate(on) {
      controls.autoRotate = on;
      onAutoRotate(on);
    },
  };
}

const page = document.body.dataset.page;
if (page === "explorer") initExplorer();
else if (page === "build") initBuild();

// Briques et vue 3D reutilisees par les pages Suivi de chantier (chantiers.js).
export { loadThree, buildMeshes, addLights, dims, PARTS, PART_NAMES, PLATE, el, formatDate };
