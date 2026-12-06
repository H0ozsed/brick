// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Ethaniel
//
// Brick Explorer : pages Suivi de chantier (chantiers.html, chantier.html).
// Reprend les briques 3D de app.js (buildMeshes, addLights).

import { loadThree, buildMeshes, addLights, PART_NAMES, el, formatDate } from "./app.js";

// Couleurs de la maquette, prises dans la charte Kaskad.
const COLOR_DEFECT = "#a3402c"; // rouge brique sourd
const COLOR_GROUND = "#f5efe4"; // sable
const COLOR_UNSUP = "#e4982b"; // safran
const COLOR_PLAN = "#4fb0aa"; // lagon

function mmss(s) {
  if (typeof s !== "number" || !isFinite(s) || s < 0) return "–";
  const t = Math.floor(s);
  return `${String(Math.floor(t / 60)).padStart(2, "0")}:${String(t % 60).padStart(2, "0")}`;
}

function pct(a, b) {
  return b > 0 ? Math.round((100 * a) / b) : 0;
}

function partName(p) {
  return PART_NAMES[p] || p;
}

// Puce de statut : tone = ok | bad | warn | neutral
function chip(tone, text) {
  return el("span", { class: `st st-${tone}`, text });
}

function quakeChip(q) {
  if (!q || !q.done) return chip("neutral", "Séisme : non testé");
  if (!q.broken) return chip("ok", "Séisme : aucune casse");
  return chip(q.broken > 5 ? "bad" : "warn", `Séisme : ${q.broken} brique${q.broken > 1 ? "s" : ""} tombée${q.broken > 1 ? "s" : ""}`);
}

function countChips(s) {
  return [
    chip(s.defects ? "bad" : "ok", s.defects ? `${s.defects} malfaçon${s.defects > 1 ? "s" : ""}` : "Conforme"),
    chip(s.reserves ? "warn" : "ok", `${s.reserves} réserve${s.reserves > 1 ? "s" : ""}`),
    chip(s.unsupported ? "warn" : "ok", `${s.unsupported} porte-à-faux`),
  ];
}

function ring(value, size = 84) {
  const r = (size - 10) / 2;
  const c = 2 * Math.PI * r;
  const v = Math.max(0, Math.min(100, value));
  const ns = "http://www.w3.org/2000/svg";
  const svg = document.createElementNS(ns, "svg");
  svg.setAttribute("viewBox", `0 0 ${size} ${size}`);
  svg.setAttribute("class", "ring");
  svg.setAttribute("role", "img");
  svg.setAttribute("aria-label", `Avancement ${v} %`);
  const mk = (cls, dash) => {
    const k = document.createElementNS(ns, "circle");
    k.setAttribute("cx", size / 2);
    k.setAttribute("cy", size / 2);
    k.setAttribute("r", r);
    k.setAttribute("class", cls);
    if (dash !== undefined) {
      k.setAttribute("stroke-dasharray", `${dash} ${c}`);
      k.setAttribute("transform", `rotate(-90 ${size / 2} ${size / 2})`);
    }
    return k;
  };
  svg.append(mk("ring-bg"), mk(v >= 100 ? "ring-fg done" : "ring-fg", (c * v) / 100));
  const t = document.createElementNS(ns, "text");
  t.setAttribute("x", "50%");
  t.setAttribute("y", "50%");
  t.setAttribute("class", "ring-txt");
  t.setAttribute("dominant-baseline", "central");
  t.setAttribute("text-anchor", "middle");
  t.textContent = `${v}%`;
  svg.append(t);
  return svg;
}

function bar(value, tone = "") {
  const b = el("div", { class: `bar ${tone}` });
  const f = el("span", { class: "bar-fill" });
  f.style.width = `${Math.max(0, Math.min(100, value))}%`;
  b.append(f);
  return b;
}

function kpi(label, value, sub = "", tone = "") {
  return el("div", { class: `kpi ${tone}` },
    el("span", { class: "kpi-label", text: label }),
    el("strong", { class: "kpi-value", text: String(value) }),
    sub ? el("span", { class: "kpi-sub", text: sub }) : null);
}

// --------------------------------------------------------------------------
// Liste des chantiers
// --------------------------------------------------------------------------

async function initList() {
  const status = document.getElementById("status");
  const grid = document.getElementById("sites");
  const kpis = document.getElementById("kpis");
  let sites;
  try {
    const r = await fetch("/api/sites");
    if (!r.ok) throw new Error(r.status);
    sites = (await r.json()).sites || [];
  } catch {
    status.textContent = "Impossible de charger les chantiers.";
    return;
  }
  const n = sites.length;
  const avg = n ? Math.round(sites.reduce((a, s) => a + (s.progress || 0), 0) / n) : 0;
  const defects = sites.reduce((a, s) => a + (s.defects || 0), 0);
  const reserves = sites.reduce((a, s) => a + (s.reserves || 0), 0);
  kpis.append(
    kpi("Chantiers", n, n > 1 ? "rapports reçus" : "rapport reçu"),
    kpi("Avancement moyen", `${avg} %`, "sur l'ensemble des plans", "accent"),
    kpi("Malfaçons ouvertes", defects, "briques hors plan", defects ? "bad" : "ok"),
    kpi("Réserves", reserves, "points à lever", reserves ? "warn" : "ok"));

  if (!n) {
    status.textContent = "Aucun rapport de chantier pour l'instant. Termine un chantier dans l'appli pour l'envoyer ici.";
    return;
  }
  status.textContent = `${n} chantier${n > 1 ? "s" : ""}, du plus récent au plus ancien.`;
  for (const s of sites) {
    const card = el("a", { class: "site-card", href: `/chantier/${s.id}` });
    const head = el("div", { class: "site-card-head" },
      el("div", {},
        el("h2", { text: s.name }),
        el("p", { class: "site-card-meta", text: `${s.author} · ${formatDate(s.created)}` })),
      ring(s.progress || 0));
    const prog = el("div", { class: "site-card-prog" },
      el("span", { text: `${s.built}/${s.total} briques posées` }),
      el("span", { class: "muted", text: `Durée ${mmss(s.elapsed_seconds)}` }));
    const chips = el("div", { class: "chips-row" }, ...countChips(s), quakeChip(s.quake));
    card.append(head, bar(s.progress || 0), prog, chips);
    grid.append(card);
  }
}

// --------------------------------------------------------------------------
// Detail d'un chantier
// --------------------------------------------------------------------------

async function initDetail() {
  const id = location.pathname.split("/").filter(Boolean).pop();
  const status = document.getElementById("status");
  let site;
  try {
    const r = await fetch(`/api/sites/${encodeURIComponent(id)}`);
    if (!r.ok) throw new Error(r.status);
    site = await r.json();
  } catch {
    status.hidden = false;
    status.textContent = "Ce chantier est introuvable.";
    document.getElementById("title").textContent = "Chantier introuvable";
    document.getElementById("viewer-msg").textContent = "";
    return;
  }
  document.title = `${site.name} · Suivi de chantier`;
  document.getElementById("title").textContent = site.name;
  document.getElementById("meta").textContent =
    `${site.author} · rapport du ${formatDate(site.created)} · durée ${mmss(site.elapsed_seconds)}`;

  const q = site.quake || {};
  document.getElementById("kpis").append(
    kpi("Avancement", `${site.progress} %`, `${site.built}/${site.total} briques du plan`, "accent"),
    kpi("Malfaçons", site.defects, "briques hors plan", site.defects ? "bad" : "ok"),
    kpi("Réserves", site.reserves, "points à lever", site.reserves ? "warn" : "ok"),
    kpi("Porte-à-faux", site.unsupported, "sans appui au sol", site.unsupported ? "warn" : "ok"),
    kpi("Test sismique", q.done ? (q.broken ? `${q.broken} chute${q.broken > 1 ? "s" : ""}` : "OK") : "—",
      q.done ? "briques tombées" : "non réalisé", !q.done ? "" : q.broken > 5 ? "bad" : q.broken ? "warn" : "ok"),
    kpi("Durée", mmss(site.elapsed_seconds), "temps de chantier"));

  // Phases
  const ph = document.getElementById("phases");
  if (!site.phases.length) ph.append(el("p", { class: "muted", text: "Aucune phase dans ce plan." }));
  site.phases.forEach((p, i) => {
    const v = pct(p.built, p.total);
    const state = v >= 100 ? chip("ok", "Terminée") : p.built ? chip("warn", "En cours") : chip("neutral", "À venir");
    ph.append(el("div", { class: "phase" },
      el("div", { class: "phase-name" }, el("span", { class: "phase-n", text: String(i + 1).padStart(2, "0") }), el("span", { text: p.name })),
      bar(v, v >= 100 ? "done" : ""),
      el("div", { class: "phase-meta" }, el("span", { text: `${p.built}/${p.total} · ${v} %` }), state)));
  });

  // Tables
  const tbD = document.getElementById("defects");
  document.getElementById("d-count").textContent = String(site.defect_list.length);
  if (!site.defect_list.length) tbD.append(emptyRow(4, "Aucune malfaçon : ouvrage conforme au plan."));
  site.defect_list.forEach((d, i) => tbD.append(el("tr", {},
    el("td", { text: String(i + 1) }), el("td", { text: partName(d.part) }),
    el("td", { class: "mono", text: `${d.x}, ${d.y}, ${d.z}` }),
    el("td", {}, chip("bad", d.reason)))));
  const tbR = document.getElementById("reserves");
  document.getElementById("r-count").textContent = String(site.reserve_list.length);
  if (!site.reserve_list.length) tbR.append(emptyRow(3, "Aucune réserve."));
  site.reserve_list.forEach((r) => tbR.append(el("tr", {},
    el("td", { text: String(r.id) }), el("td", { class: "mono", text: `${r.x}, ${r.y}, ${r.z}` }),
    el("td", { text: r.note }))));

  // Journal
  const ev = document.getElementById("events");
  if (!site.events.length) ev.append(el("li", { class: "muted", text: "Journal vide." }));
  for (const e of site.events) {
    const t = e.text.toLowerCase();
    const tone = /malfa|d[ée]faut/.test(t) ? "bad" : /r[ée]serve|porte|faux|s[ée]isme|sismique/.test(t) ? "warn" : /termin/.test(t) ? "ok" : "";
    ev.append(el("li", { class: tone }, el("time", { class: "mono", text: mmss(e.t) }), el("span", { text: e.text })));
  }

  // Boutons
  document.getElementById("btn-json").addEventListener("click", () => {
    const blob = new Blob([JSON.stringify(site, null, 2)], { type: "application/json" });
    const a = el("a", { href: URL.createObjectURL(blob), download: `chantier-${site.id}.json` });
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  });
  document.getElementById("btn-print").addEventListener("click", () => window.print());

  initViewer(site);
}

function emptyRow(cols, text) {
  const td = el("td", { class: "muted", text });
  td.colSpan = cols;
  return el("tr", {}, td);
}

async function initViewer(site) {
  const container = document.getElementById("viewer");
  const msg = document.getElementById("viewer-msg");
  const cut = document.getElementById("cut");
  const cutLabel = document.getElementById("cut-label");
  const all = [...site.plan, ...site.placed];
  const ys = all.map((b) => b.y);
  const lo = Math.min(...ys), hi = Math.max(...ys);
  cut.min = lo;
  cut.max = hi;
  cut.value = hi;
  const label = () => {
    cutLabel.textContent = Number(cut.value) >= hi ? "Tout afficher" : `Niveau ≤ ${cut.value}`;
  };
  label();

  let viewer;
  try {
    viewer = await createSiteViewer(container, site);
    msg.remove();
  } catch (err) {
    console.warn(err);
    msg.textContent = "Vue 3D indisponible (WebGL ou connexion requis).";
    return;
  }
  let mode = "realise";
  const seg = document.querySelectorAll(".seg button");
  seg.forEach((b) => b.addEventListener("click", () => {
    mode = b.dataset.mode;
    seg.forEach((o) => o.setAttribute("aria-pressed", String(o === b)));
    viewer.show(mode, Number(cut.value));
  }));
  cut.addEventListener("input", () => {
    label();
    viewer.show(mode, Number(cut.value));
  });
  viewer.show(mode, Number(cut.value));

  // A l'impression, le canvas WebGL est remplace par une image fixe.
  const img = document.getElementById("viewer-print");
  window.addEventListener("beforeprint", () => {
    try { img.src = viewer.snapshot(); } catch { /* rien */ }
  });
}

async function createSiteViewer(container, site) {
  const { THREE, RoomEnvironment } = await loadThree();
  const { OrbitControls } = await import("three/addons/controls/OrbitControls.js");

  const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.05;
  container.append(renderer.domElement);

  const scene = new THREE.Scene();
  scene.background = new THREE.Color(COLOR_GROUND);
  const camera = new THREE.PerspectiveCamera(38, 1, 0.1, 2000);
  const controls = new OrbitControls(camera, renderer.domElement);
  controls.enableDamping = true;

  // Emprise totale (plan + realise) : cadrage, lumieres et sol fixes.
  const bounds = buildMeshes(THREE, [...site.plan, ...site.placed]);
  const { center, size, radius } = bounds;
  const { sun } = addLights(THREE, scene, bounds, renderer, RoomEnvironment);
  sun.shadow.mapSize.set(2048, 2048);
  const groundY = Math.min(0, bounds.min.y) - 0.001;
  bounds.dispose();

  const span = Math.ceil(Math.max(size.x, size.z) + 8);
  const grid = new THREE.GridHelper(span, span, 0xa89f8f, 0xe2d9c8);
  grid.position.set(Math.round(center.x), groundY, Math.round(center.z));
  const ground = new THREE.Mesh(new THREE.PlaneGeometry(span * 3, span * 3),
    new THREE.ShadowMaterial({ opacity: 0.16 }));
  ground.rotation.x = -Math.PI / 2;
  ground.position.set(center.x, groundY - 0.002, center.z);
  ground.receiveShadow = true;
  scene.add(grid, ground);

  // Materiau "calque" : lagon translucide, ne masque pas les briques posees.
  const ghostMat = new THREE.MeshStandardMaterial({
    color: 0xffffff, transparent: true, opacity: 0.22, depthWrite: false, roughness: 0.7,
  });

  let layers = [];
  function addLayer(bricks, ghost) {
    if (!bricks.length) return;
    const built = buildMeshes(THREE, bricks);
    built.group.traverse((o) => {
      if (!o.isInstancedMesh) return;
      if (ghost) {
        o.material = ghostMat;
        o.castShadow = false;
        o.receiveShadow = false;
        o.renderOrder = 1;
      }
    });
    scene.add(built.group);
    layers.push(built);
  }

  function statusColor(b) {
    if (b.status === "defect") return COLOR_DEFECT;
    if (b.status === "unsupported") return COLOR_UNSUP;
    return b.color;
  }

  function show(mode, maxY) {
    for (const l of layers) {
      scene.remove(l.group);
      l.dispose();
    }
    layers = [];
    const keep = (b) => b.y <= maxY;
    const plan = site.plan.filter(keep);
    const placed = site.placed.filter(keep);
    const blue = (b) => ({ ...b, color: COLOR_PLAN });
    if (mode === "plan") {
      addLayer(plan.filter((b) => b.status !== "missing"), false);
      addLayer(plan.filter((b) => b.status === "missing").map(blue), true);
    } else if (mode === "defauts") {
      addLayer(placed.filter((b) => b.status !== "ok").map((b) => ({ ...b, color: statusColor(b) })), false);
      addLayer(plan.map(blue), true);
    } else {
      addLayer(placed.map((b) => ({ ...b, color: statusColor(b) })), false);
      addLayer(plan.filter((b) => b.status === "missing").map(blue), true);
    }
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
  const dist = radius * 2.5;
  camera.position.set(center.x + dist * 0.8, center.y + dist * 0.65, center.z + dist * 0.95);
  camera.near = Math.max(0.05, radius / 100);
  camera.far = radius * 50;
  camera.updateProjectionMatrix();
  controls.target.copy(center);
  controls.update();

  renderer.setAnimationLoop(() => {
    controls.update();
    renderer.render(scene, camera);
  });

  return {
    show,
    snapshot() {
      renderer.render(scene, camera);
      return renderer.domElement.toDataURL("image/png");
    },
  };
}

const page = document.body.dataset.page;
if (page === "chantiers") initList();
else if (page === "chantier") initDetail();
