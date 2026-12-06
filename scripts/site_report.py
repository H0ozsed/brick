"""Site report (BTP) as a standalone HTML page.

The workshop sends a `brick-site/1` JSON document (see siteReport() in
platforms/desktop/Workshop.cpp); render() turns it into a printable A4-ready
page with KPIs, work-package progress, defects, reserves and the site diary.

Standard library only, so it also runs on a headset.
"""

import base64
import html


def _fmt_time(seconds):
    seconds = int(seconds or 0)
    return f"{seconds // 60:02d}:{seconds % 60:02d}"


def _bar(done, total, colour):
    pct = 0 if not total else round(100 * done / total)
    return (f'<div class="bar"><div class="fill" style="width:{pct}%;'
            f'background:{colour}"></div></div><span class="pct">{pct} %</span>')


def _sheet_section(sheet):
    """The architect's sheet as an image: an SVG in <img> runs no script."""
    if not sheet:
        return ""
    data = base64.b64encode(sheet.encode("utf-8")).decode("ascii")
    return ("<section><h2>Plan d'architecte</h2><div class=\"sheet\">"
            f"<img alt=\"Plan d'architecte\" src=\"data:image/svg+xml;base64,{data}\">"
            "</div></section>")


def render(doc, sheet=""):
    e = html.escape
    progress = int(doc.get("progress", 0))
    quake = doc.get("quake") or {}
    if quake.get("done"):
        broken = int(quake.get("broken", 0))
        quake_text = ("Aucune liaison cassee" if broken == 0
                      else f"{broken} liaison(s) cassee(s)")
        quake_class = "ok" if broken == 0 else "warn"
    else:
        quake_text, quake_class = "Non realise", "muted"

    phases = "".join(
        f'<tr><td>{e(p["name"])}</td><td>{p["built"]} / {p["total"]}</td>'
        f'<td class="barcell">{_bar(p["built"], p["total"], "#e4982b" if p["built"] < p["total"] else "#4fb0aa")}</td></tr>'
        for p in doc.get("phases", []))
    defects = "".join(
        f'<tr><td>{e(d["part"])}</td><td>({d["x"]}, {d["z"]})</td>'
        f'<td>{d["y"]} plaques</td><td><span class="chip red">{e(d["reason"])}</span></td></tr>'
        for d in doc.get("defect_list", [])) or '<tr><td colspan="4">Aucune malfacon.</td></tr>'
    reserves = "".join(
        f'<tr><td>n{r["id"]}</td><td>({r["x"]}, {r["z"]})</td>'
        f'<td>{e(r["note"])}</td><td><span class="chip orange">ouverte</span></td></tr>'
        for r in doc.get("reserve_list", [])) or '<tr><td colspan="4">Aucune reserve.</td></tr>'
    events = "".join(
        f'<li><time>{_fmt_time(ev["t"])}</time>{e(ev["text"])}</li>'
        for ev in doc.get("events", []))

    return f"""<!doctype html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Rapport de chantier - {e(doc.get("name", ""))}</title>
<style>
:root {{ --ink:#1c2a2e; --muted:#6b7280; --line:#e5e7eb; --accent:#e4982b; }}
* {{ box-sizing:border-box; }}
body {{ margin:0; font:15px/1.5 "Familjen Grotesk", system-ui, sans-serif; color:var(--ink); background:#f5efe4; }}
header {{ background:#1c2a2e; color:#fff; padding:28px 40px; border-bottom:6px solid var(--accent); }}
header h1 {{ margin:0 0 4px; font-size:26px; }}
header p {{ margin:0; color:#cbd5e1; }}
main {{ max-width:1000px; margin:24px auto; padding:0 20px; }}
.kpis {{ display:grid; grid-template-columns:repeat(auto-fit,minmax(150px,1fr)); gap:12px; }}
.kpi {{ background:#fff; border:1px solid var(--line); border-radius:12px; padding:14px 16px; }}
.kpi b {{ display:block; font-size:28px; }}
.kpi span {{ color:var(--muted); font-size:13px; }}
.kpi.red b {{ color:#e53935; }} .kpi.orange b {{ color:#fb8c00; }} .kpi.green b {{ color:#2f8f89; }}
section {{ background:#fff; border:1px solid var(--line); border-radius:12px; padding:18px 20px; margin-top:16px; }}
h2 {{ margin:0 0 12px; font-size:18px; }}
table {{ width:100%; border-collapse:collapse; }}
td, th {{ text-align:left; padding:7px 8px; border-bottom:1px solid var(--line); vertical-align:middle; }}
.barcell {{ width:45%; white-space:nowrap; }}
.bar {{ display:inline-block; width:80%; height:10px; background:#eef0f3; border-radius:6px; overflow:hidden; vertical-align:middle; }}
.fill {{ height:100%; }}
.pct {{ margin-left:8px; color:var(--muted); font-size:13px; }}
.big {{ height:16px; }}
.chip {{ padding:2px 10px; border-radius:20px; font-size:12px; font-weight:600; }}
.chip.red {{ background:#fde8e8; color:#c62828; }} .chip.orange {{ background:#fff3e0; color:#e65100; }}
.ok {{ color:#2e7d32; font-weight:600; }} .warn {{ color:#e65100; font-weight:600; }} .muted {{ color:var(--muted); }}
ol.timeline {{ list-style:none; margin:0; padding:0 0 0 18px; border-left:3px solid var(--accent); }}
ol.timeline li {{ margin:0 0 8px; position:relative; }}
ol.timeline li::before {{ content:""; position:absolute; left:-25px; top:7px; width:11px; height:11px; border-radius:50%; background:var(--accent); }}
time {{ display:inline-block; width:54px; color:var(--muted); font-variant-numeric:tabular-nums; }}
.sheet img {{ width:100%; height:auto; border:1px solid var(--line); border-radius:8px; }}
footer {{ text-align:center; color:var(--muted); font-size:12px; margin:24px 0 40px; }}
@media print {{ body {{ background:#fff; }} section, .kpi {{ break-inside:avoid; }} header {{ -webkit-print-color-adjust:exact; print-color-adjust:exact; }} }}
</style></head><body>
<header><h1>Rapport de chantier</h1>
<p>{e(doc.get("name", "Chantier"))} &middot; {e(doc.get("author", ""))} &middot; {e(doc.get("created", ""))}</p></header>
<main>
<div class="kpis">
 <div class="kpi green"><b>{progress} %</b><span>Avancement ({doc.get("built", 0)} / {doc.get("total", 0)} briques)</span></div>
 <div class="kpi red"><b>{doc.get("defects", 0)}</b><span>Malfacons</span></div>
 <div class="kpi orange"><b>{doc.get("unsupported", 0)}</b><span>Porte-a-faux</span></div>
 <div class="kpi orange"><b>{doc.get("reserves", 0)}</b><span>Reserves ouvertes</span></div>
 <div class="kpi"><b>{_fmt_time(doc.get("elapsed_seconds"))}</b><span>Duree du chantier</span></div>
</div>
{_sheet_section(sheet)}
<section><h2>Avancement global</h2>{_bar(progress, 100, "#4fb0aa").replace('class="bar"', 'class="bar big"')}</section>
<section><h2>Avancement par lot</h2><table>{phases}</table></section>
<section><h2>Test de solidite (seisme)</h2><p class="{quake_class}">{quake_text}</p></section>
<section><h2>Malfacons</h2><table><tr><th>Piece</th><th>Position</th><th>Hauteur</th><th>Motif</th></tr>{defects}</table></section>
<section><h2>Reserves</h2><table><tr><th>N</th><th>Position</th><th>Description</th><th>Statut</th></tr>{reserves}</table></section>
<section><h2>Journal de chantier</h2><ol class="timeline">{events}</ol></section>
</main>
<footer>Brick Chantier par Kaskad &middot; kaskad.re &middot; moteur XIDER</footer>
</body></html>
"""
