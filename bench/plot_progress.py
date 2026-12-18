#!/usr/bin/env python3
"""Draws the evolution of the solving time across the roadmap steps, from bench/results.csv.

For each step and test set, the most recent complete run in strong mode is kept (all positions
processed, no error) and plotted as the mean time per position, on a log scale. Runs on fewer
than 100 positions are left out. One SVG per language, with a dark variant chosen by the viewer's
color scheme. Standard library only.

Usage: bench/plot_progress.py [results.csv] [output directory]   (default: bench/results.csv bench/)
"""

import csv
import math
import sys
from pathlib import Path

SETS = ["Test_L3_R1", "Test_L2_R1", "Test_L2_R2", "Test_L1_R1", "Test_L1_R2", "Test_L1_R3"]
SET_NAMES = {"Test_L3_R1": "End-Easy", "Test_L2_R1": "Middle-Easy", "Test_L2_R2": "Middle-Medium",
             "Test_L1_R1": "Begin-Easy", "Test_L1_R2": "Begin-Medium", "Test_L1_R3": "Begin-Hard"}

# Categorical palette, fixed order (validated for color vision deficiencies), light / dark steps
LIGHT = ["#257de0", "#f47230", "#00b894", "#f2a600", "#ee7fac", "#008a17"]
DARK = ["#338ced", "#e76624", "#00a888", "#d28e05", "#e24d8b", "#0aac23"]
MARKERS = ["circle", "square", "diamond", "triangle", "triangle-down", "hexagon"]

STEP_NAMES = {
    "fr": {1: "Negamax + bitboards", 2: "Alpha-bêta", 3: "Ordre des coups", 4: "Table de transposition",
           5: "Fenêtre nulle", 6: "Coups perdants évités", 7: "Meilleur ordre des coups",
           8: "Tables améliorées", 9: "Bornes inférieures", 10: "Multithreading",
           11: "Positions miroirs", 12: "Young Brothers Wait", 13: "Optimisations bas niveau",
           14: "Moitié des coups si symétrie", 15: "Parité des menaces", 16: "Coupures ETC"},
    "en": {1: "Negamax + bitboards", 2: "Alpha-beta", 3: "Move ordering", 4: "Transposition table",
           5: "Null window", 6: "Avoid losing moves", 7: "Better move ordering",
           8: "Improved tables", 9: "Lower bounds", 10: "Multithreading",
           11: "Mirror positions", 12: "Young Brothers Wait", 13: "Low-level optimizations",
           14: "Half the moves if symmetric", 15: "Threat parity", 16: "ETC cutoffs"},
}
TEXT = {
    "fr": {"title": "Temps moyen de résolution d'une position, étape par étape",
           "subtitle": "Mode fort, échelle logarithmique. Un jeu de test n'apparaît qu'à partir de l'étape où il devient faisable.",
           "source": "Source : bench/results.csv (dernière mesure complète de chaque étape)",
           "axis": "Temps par position"},
    "en": {"title": "Mean time to solve a position, step by step",
           "subtitle": "Strong mode, log scale. A test set only appears from the step where it becomes feasible.",
           "source": "Source: bench/results.csv (latest complete run of each step)",
           "axis": "Time per position"},
}

W, H = 960, 600
PLOT_X0, PLOT_X1 = 86, W - 28
PLOT_Y0, PLOT_Y1 = 128, H - 168
LOG_MIN, LOG_MAX = -3, 4            # 1 µs .. 10 s, in ms


def load(path):
    """{(step, set): mean ms per position}, from the latest complete strong run."""
    latest = {}
    with open(path, encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f, delimiter=";"):
            complete = r["positions_traitees"] == r["positions_total"] and r["erreurs"] == "0" and r["code_sortie"] == "0"
            if r["mode"] != "strong" or not complete or int(r["positions_total"]) < 100:
                continue
            key = (int(r["etape"]), r["jeu"])
            if key not in latest or r["date"] > latest[key]["date"]:
                latest[key] = r
    return {k: int(r["temps_total_us"]) / int(r["positions_total"]) / 1000 for k, r in latest.items()}


def fmt_time(ms):
    if ms >= 1000:
        return f"{ms / 1000:g} s"
    if ms >= 1:
        return f"{ms:g} ms"
    return f"{ms * 1000:g} µs"


def y_of(ms):
    t = (math.log10(ms) - LOG_MIN) / (LOG_MAX - LOG_MIN)
    return PLOT_Y1 - t * (PLOT_Y1 - PLOT_Y0)


def marker(shape, x, y, cls):
    r = 4.5
    if shape == "circle":
        return f'<circle class="{cls}" cx="{x:.1f}" cy="{y:.1f}" r="{r}"/>'
    if shape == "square":
        return f'<rect class="{cls}" x="{x - r:.1f}" y="{y - r:.1f}" width="{2 * r}" height="{2 * r}" rx="1"/>'
    if shape == "diamond":
        pts = [(x, y - r * 1.3), (x + r * 1.3, y), (x, y + r * 1.3), (x - r * 1.3, y)]
    elif shape == "triangle":
        pts = [(x, y - r * 1.3), (x + r * 1.2, y + r), (x - r * 1.2, y + r)]
    elif shape == "triangle-down":
        pts = [(x, y + r * 1.3), (x + r * 1.2, y - r), (x - r * 1.2, y - r)]
    else:  # hexagon
        pts = [(x + r * 1.15 * math.cos(math.pi / 3 * i), y + r * 1.15 * math.sin(math.pi / 3 * i)) for i in range(6)]
    return f'<polygon class="{cls}" points="{" ".join(f"{px:.1f},{py:.1f}" for px, py in pts)}"/>'


def svg(data, lang):
    steps = sorted({s for s, _ in data})
    t = TEXT[lang]
    step_x = {s: PLOT_X0 + 56 + i * (PLOT_X1 - PLOT_X0 - 74) / (len(steps) - 1) for i, s in enumerate(steps)}
    series_css = "\n".join(
        f"    .s{i} {{ stroke: {LIGHT[i]}; }} .m{i} {{ fill: {LIGHT[i]}; }}" for i in range(len(SETS)))
    series_dark = "\n".join(
        f"      .s{i} {{ stroke: {DARK[i]}; }} .m{i} {{ fill: {DARK[i]}; }}" for i in range(len(SETS)))
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
           f'role="img" aria-labelledby="title desc" font-family="system-ui, -apple-system, \'Segoe UI\', sans-serif">',
           f'<title id="title">{t["title"]}</title>',
           f'<desc id="desc">{t["subtitle"]}</desc>',
           f"""<style>
    .bg {{ fill: #ffffff; }}
    .title {{ fill: #191919; font-size: 19px; font-weight: 600; }}
    .text2 {{ fill: #666666; font-size: 13px; }}
    .tick {{ fill: #666666; font-size: 12px; }}
    .legend {{ fill: #191919; font-size: 13px; }}
    .grid {{ stroke: #e6e6e6; stroke-width: 1; }}
    .axis {{ stroke: #b3b3b3; stroke-width: 1; }}
    .line {{ fill: none; stroke-width: 2; stroke-linejoin: round; stroke-linecap: round; }}
    .ring {{ stroke: #ffffff; stroke-width: 2; }}
{series_css}
    @media (prefers-color-scheme: dark) {{
      .bg {{ fill: #191919; }}
      .title, .legend {{ fill: #efefef; }}
      .text2, .tick {{ fill: #9c9c9c; }}
      .grid {{ stroke: #2e2e2e; }}
      .axis {{ stroke: #555555; }}
      .ring {{ stroke: #191919; }}
{series_dark}
    }}
  </style>""",
           f'<rect class="bg" width="{W}" height="{H}" rx="8"/>',
           f'<text class="title" x="{PLOT_X0 - 62}" y="34">{t["title"]}</text>',
           f'<text class="text2" x="{PLOT_X0 - 62}" y="56">{t["subtitle"]}</text>']

    # Legend: one row, line swatch + marker + name
    x = PLOT_X0 - 62
    for i, s in enumerate(SETS):
        if not any(k[1] == s for k in data):
            continue
        out.append(f'<line class="line s{i}" x1="{x}" y1="88" x2="{x + 22}" y2="88"/>')
        out.append(marker(MARKERS[i], x + 11, 88, f"m{i} ring"))
        out.append(f'<text class="legend" x="{x + 30}" y="92.5">{SET_NAMES[s]}</text>')
        x += 30 + 8.2 * len(SET_NAMES[s]) + 26

    # Grid and y axis (one line per decade)
    for e in range(LOG_MIN, LOG_MAX + 1):
        y = y_of(10 ** e)
        out.append(f'<line class="grid" x1="{PLOT_X0}" y1="{y:.1f}" x2="{PLOT_X1}" y2="{y:.1f}"/>')
        out.append(f'<text class="tick" x="{PLOT_X0 - 10}" y="{y + 4:.1f}" text-anchor="end">{fmt_time(10 ** e)}</text>')
    out.append(f'<text class="text2" transform="translate(18 {(PLOT_Y0 + PLOT_Y1) / 2}) rotate(-90)" '
               f'text-anchor="middle">{t["axis"]}</text>')

    # x axis: one tick per step, rotated names
    out.append(f'<line class="axis" x1="{PLOT_X0}" y1="{PLOT_Y1}" x2="{PLOT_X1}" y2="{PLOT_Y1}"/>')
    for s in steps:
        x = step_x[s]
        out.append(f'<line class="axis" x1="{x:.1f}" y1="{PLOT_Y1}" x2="{x:.1f}" y2="{PLOT_Y1 + 5}"/>')
        out.append(f'<text class="tick" transform="translate({x + 4:.1f} {PLOT_Y1 + 16}) rotate(-38)" '
                   f'text-anchor="end">{s}. {STEP_NAMES[lang].get(s, "")}</text>')

    # Series: lines between consecutive measured steps, then markers on top
    for i, s in enumerate(SETS):
        pts = [(step, data[(step, s)]) for step in steps if (step, s) in data]
        segment = []
        for step, ms in pts:
            if segment and steps.index(step) != steps.index(segment[-1][0]) + 1:
                if len(segment) > 1:
                    out.append(f'<polyline class="line s{i}" points="{" ".join(f"{step_x[a]:.1f},{y_of(b):.1f}" for a, b in segment)}"/>')
                segment = []
            segment.append((step, ms))
        if len(segment) > 1:
            out.append(f'<polyline class="line s{i}" points="{" ".join(f"{step_x[a]:.1f},{y_of(b):.1f}" for a, b in segment)}"/>')
    for i, s in enumerate(SETS):
        for step in steps:
            if (step, s) in data:
                out.append(marker(MARKERS[i], step_x[step], y_of(data[(step, s)]), f"m{i} ring"))

    out.append(f'<text class="text2" x="{PLOT_X0 - 62}" y="{H - 14}">{t["source"]}</text>')
    out.append("</svg>")
    return "\n".join(out) + "\n"


def main():
    results = Path(sys.argv[1] if len(sys.argv) > 1 else "bench/results.csv")
    out_dir = Path(sys.argv[2] if len(sys.argv) > 2 else "bench")
    data = load(results)
    for lang in ("fr", "en"):
        path = out_dir / f"progress.{lang}.svg"
        path.write_text(svg(data, lang), encoding="utf-8")
        print(f"{path}")


if __name__ == "__main__":
    main()
