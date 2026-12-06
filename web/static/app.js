// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Ethaniel
//
// Brick Explorer : logique des pages Explorer (index.html) et Construction (build.html).

const PLATE = 0.4;            // hauteur d'une plaque en studs (3,2 mm / 8 mm)
const STUD_R = 0.3;
const STUD_H = 0.17;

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

// Taille d'une piece : [largeur x, profondeur z, hauteur en plaques]
function dims(part, rot) {
  const plate = part.startsWith("plate");
  const [W, D] = part.replace("plate", "").split("x").map(Number);
  const turned = rot === 90 || rot === 270;
  return [turned ? D : W, turned ? W : D, plate ? 1 : 3];
}

// Petite icone SVG : pile de briques aux couleurs de la construction
function brickIcon(colors) {
  const cols = (colors.length ? colors : ["#c9ced6"]).slice(0, 4);
  const ns = "http://www.w3.org/2000/svg";
  const svg = document.createElementNS(ns, "svg");
  svg.setAttribute("viewBox", "0 0 120 90");
  svg.setAttribute("aria-hidden", "true");
  const h = 16;
  cols.forEach((c, i) => {
    const y = 78 - (i + 1) * h;
    const off = (i % 2) * 14 - 7;
    const x = 26 + off;
    const g = document.createElementNS(ns, "g");
    const body = document.createElementNS(ns, "rect");
    Object.entries({ x, y, width: 68, height: h, rx: 3, fill: c }).forEach(([k, v]) => body.setAttribute(k, v));
    const shade = document.createElementNS(ns, "rect");
    Object.entries({ x, y: y + h - 4, width: 68, height: 4, rx: 2, fill: "rgba(0,0,0,.18)" }).forEach(([k, v]) => shade.setAttribute(k, v));
    g.append(body, shade);
    if (i === cols.length - 1) {
      for (let s = 0; s < 4; s++) {
        const stud = document.createElementNS(ns, "rect");
        Object.entries({ x: x + 5 + s * 16, y: y - 5, width: 10, height: 6, rx: 2, fill: c }).forEach(([k, v]) => stud.setAttribute(k, v));
        g.append(stud);
      }
    }
    svg.append(g);
  });
  return svg;
}

// --------------------------------------------------------------------------
// Explorer
// --------------------------------------------------------------------------

async function initExplorer() {
  const grid = document.getElementById("grid");
  const status = document.getElementById("status");
  const search = document.getElementById("search");
  const sort = document.getElementById("sort");
  let builds = [];

  try {
    const res = await fetch("/api/builds");
    if (!res.ok) throw new Error(res.status);
    builds = (await res.json()).builds || [];
  } catch (e) {
    status.textContent = "Impossible de charger les constructions.";
    return;
  }

  function render() {
    const q = search.value.trim().toLowerCase();
    let list = builds.filter(b =>
      !q || b.name.toLowerCase().includes(q) || b.author.toLowerCase().includes(q));
    if (sort.value === "old") list = [...list].sort((a, b) => a.created.localeCompare(b.created));
    else if (sort.value === "big") list = [...list].sort((a, b) => b.brick_count - a.brick_count);
    else list = [...list].sort((a, b) => b.created.localeCompare(a.created));

    grid.replaceChildren();
    if (!builds.length) status.textContent = "Aucune construction pour l'instant. Publie la tienne depuis l'appli !";
    else if (!list.length) status.textContent = "Aucun résultat pour cette recherche.";
    else status.textContent = plural(list.length, "construction");

    for (const b of list) {
      const thumb = el("div", { class: "thumb" }, brickIcon(b.colors));
      thumb.style.setProperty("--tint", b.colors[0] || "#c9ced6");
      const sw = el("div", { class: "swatches" });
      for (const c of b.colors) {
        const s = el("span", { class: "swatch", title: c });
        s.style.background = c;
        sw.append(s);
      }
      const card = el("a", { class: "card", href: `/build/${b.id}` },
        thumb,
        el("div", { class: "card-body" },
          el("h2", { text: b.name }),
          el("p", { class: "meta", text: `par ${b.author} · ${plural(b.brick_count, "brique")}` }),
          sw,
          el("p", { class: "date", text: formatDate(b.created) })));
      grid.append(card);
    }
  }

  search.addEventListener("input", render);
  sort.addEventListener("change", render);
  render();
}

// --------------------------------------------------------------------------
// Page construction
// --------------------------------------------------------------------------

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
  document.getElementById("cmd").textContent = cmd;
  document.getElementById("btn-rebuild").addEventListener("click", () => {
    const box = document.getElementById("rebuild");
    box.hidden = !box.hidden;
  });
  const copyBtn = document.getElementById("copy");
  copyBtn.addEventListener("click", async () => {
    let ok = false;
    try {
      await navigator.clipboard.writeText(cmd);
      ok = true;
    } catch (e) {
      const ta = el("textarea");
      ta.value = cmd;
      document.body.append(ta);
      ta.select();
      try { ok = document.execCommand("copy"); } catch (_) { ok = false; }
      ta.remove();
    }
    copyBtn.textContent = ok ? "Copié !" : "Sélectionne et copie";
    setTimeout(() => (copyBtn.textContent = "Copier"), 1800);
  });

  document.getElementById("btn-download").addEventListener("click", () => {
    const { id: _id, ...data } = build;
    const blob = new Blob([JSON.stringify(data, null, 2)], { type: "application/json" });
    const a = el("a", { href: URL.createObjectURL(blob) });
    const safe = (build.name || "construction").replace(/[^\p{L}\p{N}_-]+/gu, "_").replace(/^_+|_+$/g, "") || "construction";
    a.download = `${safe}.brick.json`;
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  });

  // Vue 3D
  try {
    viewer = await createViewer(viewerEl, bricks);
    msg.remove();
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
      info.textContent = `Brique ${n} : ${b.part.replace("plate", "plaque ")} · (${b.x}, ${b.y}, ${b.z}) · ${b.rot}°`;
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

async function createViewer(container, bricks) {
  const THREE = await import("three");
  const { OrbitControls } = await import("three/addons/controls/OrbitControls.js");

  const renderer = new THREE.WebGLRenderer({ antialias: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;
  container.append(renderer.domElement);

  const scene = new THREE.Scene();
  scene.background = new THREE.Color("#eef1f6");

  const camera = new THREE.PerspectiveCamera(40, 1, 0.1, 2000);
  const controls = new OrbitControls(camera, renderer.domElement);
  controls.enableDamping = true;

  scene.add(new THREE.HemisphereLight(0xffffff, 0xb9c2d0, 1.1));
  const sun = new THREE.DirectionalLight(0xffffff, 1.6);
  scene.add(sun, sun.target);

  // Emprise
  const min = new THREE.Vector3(Infinity, Infinity, Infinity);
  const max = new THREE.Vector3(-Infinity, -Infinity, -Infinity);
  let studTotal = 0;
  const info = bricks.map(b => {
    const [w, d, h] = dims(b.part, b.rot);
    min.min(new THREE.Vector3(b.x, b.y * PLATE, b.z));
    max.max(new THREE.Vector3(b.x + w, (b.y + h) * PLATE, b.z + d));
    studTotal += w * d;
    return { w, d, h };
  });
  if (!bricks.length) { min.set(0, 0, 0); max.set(1, 1, 1); }
  const center = min.clone().add(max).multiplyScalar(0.5);
  const size = max.clone().sub(min);
  const radius = Math.max(size.length() / 2, 2);

  // Briques : un InstancedMesh pour les corps, un pour les tenons
  const boxGeo = new THREE.BoxGeometry(1, 1, 1);
  const mat = new THREE.MeshStandardMaterial({ roughness: 0.35, metalness: 0.0 });
  const boxes = new THREE.InstancedMesh(boxGeo, mat, Math.max(1, bricks.length));
  const studGeo = new THREE.CylinderGeometry(STUD_R, STUD_R, STUD_H, 16);
  const studs = new THREE.InstancedMesh(studGeo, mat, Math.max(1, studTotal));
  boxes.castShadow = boxes.receiveShadow = true;
  studs.castShadow = true;

  const m = new THREE.Matrix4();
  const col = new THREE.Color();
  const studEnd = [0];
  const gap = 0.03;
  let si = 0;
  bricks.forEach((b, i) => {
    const { w, d, h } = info[i];
    const hy = h * PLATE;
    m.makeScale(w - gap, hy - gap * 0.5, d - gap);
    m.setPosition(b.x + w / 2, b.y * PLATE + hy / 2, b.z + d / 2);
    boxes.setMatrixAt(i, m);
    col.set(b.color);
    boxes.setColorAt(i, col);
    const top = b.y * PLATE + hy + STUD_H / 2;
    for (let sx = 0; sx < w; sx++) {
      for (let sz = 0; sz < d; sz++) {
        m.makeTranslation(b.x + sx + 0.5, top, b.z + sz + 0.5);
        studs.setMatrixAt(si, m);
        studs.setColorAt(si, col);
        si++;
      }
    }
    studEnd.push(si);
  });
  scene.add(boxes, studs);

  // Sol
  const span = Math.ceil(Math.max(size.x, size.z) + 8);
  const groundY = Math.min(0, min.y) - 0.001;
  const grid = new THREE.GridHelper(span, span, 0xb7c0cf, 0xd5dbe5);
  grid.position.set(Math.round(center.x), groundY, Math.round(center.z));
  const ground = new THREE.Mesh(
    new THREE.PlaneGeometry(span * 3, span * 3),
    new THREE.ShadowMaterial({ opacity: 0.18 }));
  ground.rotation.x = -Math.PI / 2;
  ground.position.set(center.x, groundY - 0.002, center.z);
  ground.receiveShadow = true;
  scene.add(grid, ground);

  sun.position.set(center.x + radius * 1.5, center.y + radius * 3, center.z + radius);
  sun.target.position.copy(center);
  sun.castShadow = true;
  const sc = sun.shadow.camera;
  sc.left = sc.bottom = -radius * 1.6;
  sc.right = sc.top = radius * 1.6;
  sc.near = 0.1;
  sc.far = radius * 10;
  sun.shadow.mapSize.set(2048, 2048);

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
    showSteps(n) {
      boxes.count = n;
      studs.count = studEnd[n];
    },
  };
}

const page = document.body.dataset.page;
if (page === "explorer") initExplorer();
else if (page === "build") initBuild();
