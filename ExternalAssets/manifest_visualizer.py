#!/usr/bin/env python3
"""
Scene Manifest Visualizer

Data-driven classification and multi-view visualization for
Scene Manifest JSON files.  No hardcoded category names — categories
are derived from entry fields using a priority chain:

  Category (pre-computed) → EntryType (non-StaticMesh) →
  SourceComponentName → MeshPath leaf → SourceActorClass leaf →
  Name suffix heuristic → FolderPath → EntryType fallback

Can be used standalone:
    python manifest_visualizer.py manifest.json
    python manifest_visualizer.py manifest.json --out-dir ./images

Or imported:
    from manifest_visualizer import classify_entry, generate_views, generate_comparison
"""

import argparse
import re
from pathlib import Path
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d import Axes3D  # noqa: F401
import numpy as np


# ── Text helpers ────────────────────────────────────────────────────────────

def _prettify(token: str) -> str:
    """Convert CamelCase / snake_case / SM_-prefixed token to Title Words.

    Examples:
        "SM_Fork"           → "Fork"
        "wood_blocking"     → "Wood Blocking"
        "BP_ForkLift"       → "Forklift"
        "StaticMeshActor"   → "Static Mesh Actor"
    """
    # Strip common UE prefixes that carry no semantic value
    s = re.sub(r"^(SM|BP|MI|SK|A|ABP)_", "", token)
    # Insert space before capitals in camelCase
    s = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", s)
    # Replace underscores with spaces
    s = s.replace("_", " ")
    # Collapse multiple spaces, strip, title-case
    s = re.sub(r"\s+", " ", s).strip().title()
    return s if s else token


def _is_generic_class(class_path: str) -> bool:
    """Return True if a class path is a generic engine type that
    doesn't help distinguish actors (e.g. StaticMeshActor, TargetPoint)."""
    generic = {
        "StaticMeshActor", "Actor", "Pawn", "Character",
        "TargetPoint", "PlayerStart", "CameraActor",
        "PointLight", "SpotLight", "DirectionalLight",
    }
    leaf = class_path.rsplit(".", 1)[-1].rsplit("/", 1)[-1]
    return leaf in generic


def _extract_leaf(path: str) -> str:
    """Pull the final meaningful segment from a UE asset path.

    '/Game/Foo/Bar/SM_Chair.SM_Chair' → 'SM_Chair'
    '/Script/Engine.StaticMeshActor'  → 'StaticMeshActor'
    """
    segment = path.rsplit("/", 1)[-1]
    return segment.split(".")[0]


def _name_suffix(name: str) -> str:
    """Extract the trailing non-numeric 'component' token from a Name.

    Scene Manifest names typically encode SourceActorName + ComponentName,
    e.g. "BP_ForkLift2_SM_Fork", "Cylinder_2_5_Blocks".
    We grab everything after the last digit-boundary.
    """
    m = re.search(r"\d[_]?([A-Za-z]\w*)$", name)
    if m:
        return m.group(1)
    return ""


# ── Generic classification ──────────────────────────────────────────────────

def classify_entry(entry: dict) -> str:
    """Derive a human-readable category from whatever fields are present.

    Priority chain (first non-empty wins):
      0. Pre-computed "Category" field  (carried by simplified entries)
      1. EntryType when it isn't the default "StaticMesh"
      2. SourceComponentName
      3. MeshPath  (leaf, prettified)
      4. SourceActorClass  (leaf, if not a generic engine type)
      5. Name suffix heuristic
      6. FolderPath last segment
      7. Fallback → EntryType itself
    """
    # 0. Already classified
    cat = entry.get("Category")
    if cat:
        return cat

    entry_type = entry.get("EntryType", "Unknown")

    # 1. Non-default EntryType — these are meaningful on their own
    if entry_type not in ("StaticMesh", "Unknown", ""):
        return _prettify(entry_type)

    # 2. SourceComponentName — best signal for Blueprint sub-components
    comp = entry.get("SourceComponentName", "")
    if comp:
        return _prettify(comp)

    # 3. MeshPath leaf
    mesh = entry.get("MeshPath", "")
    if mesh:
        return _prettify(_extract_leaf(mesh))

    # 4. SourceActorClass (skip generic engine types)
    src_class = entry.get("SourceActorClass", "")
    if src_class and not _is_generic_class(src_class):
        return _prettify(_extract_leaf(src_class))

    # 5. Name suffix heuristic
    name = entry.get("Name", "")
    suffix = _name_suffix(name)
    if suffix:
        return _prettify(suffix)

    # 6. FolderPath last segment
    folder = entry.get("FolderPath", "")
    if folder:
        return _prettify(folder.rsplit("/", 1)[-1])

    # 7. Fallback
    return _prettify(entry_type) if entry_type else "Unknown"


# ── Auto palette & markers ─────────────────────────────────────────────────

# 20 perceptually distinct colors (safe for up to 20 categories)
_COLOR_POOL = [
    "#3498db", "#e67e22", "#2ecc71", "#e74c3c", "#9b59b6",
    "#1abc9c", "#f39c12", "#c0392b", "#2980b9", "#8e44ad",
    "#27ae60", "#d35400", "#16a085", "#c0842a", "#7f8c8d",
    "#e84393", "#00cec9", "#fdcb6e", "#6c5ce7", "#636e72",
]

# Marker shapes cycled across categories
_MARKER_POOL = ["o", "s", "^", "D", "v", "P", "X", "*", "h", "<"]


def build_palette(categories: list) -> dict:
    """Auto-assign a unique color to each category, sorted by frequency
    so the most common category gets the first color."""
    freq = defaultdict(int)
    for c in categories:
        freq[c] += 1
    ordered = sorted(freq, key=lambda c: -freq[c])
    return {
        cat: _COLOR_POOL[i % len(_COLOR_POOL)]
        for i, cat in enumerate(ordered)
    }


def build_markers(categories: list) -> dict:
    """Auto-assign a unique marker to each category (same order as palette)."""
    freq = defaultdict(int)
    for c in categories:
        freq[c] += 1
    ordered = sorted(freq, key=lambda c: -freq[c])
    return {
        cat: _MARKER_POOL[i % len(_MARKER_POOL)]
        for i, cat in enumerate(ordered)
    }


# ── Plot helpers ────────────────────────────────────────────────────────────

def _prepare_plot_data(manifest: dict):
    """Return arrays: xs, ys, zs, list-of-category-strings."""
    entries = manifest.get("Entries", [])
    xs, ys, zs, cats = [], [], [], []
    for e in entries:
        loc = e.get("Location", {})
        xs.append(loc.get("X", 0))
        ys.append(loc.get("Y", 0))
        zs.append(loc.get("Z", 0))
        cats.append(classify_entry(e))
    return np.array(xs), np.array(ys), np.array(zs), cats


def _scatter_by_category(ax, h_vals, v_vals, cats, palette, markers,
                         size=48, h_label="X", v_label="Y",
                         depth_vals=None):
    """Grouped scatter on 2-D axes with depth-correct draw order.

    If *depth_vals* is provided, points are sorted by depth ascending
    so the point closest to the camera (highest depth) draws last and
    wins overlap.  Without it, falls back to category-frequency ordering.
    """
    if depth_vals is not None:
        # ── Depth-sorted: draw every point back-to-front ────────────
        order = np.argsort(depth_vals)          # ascending = far first
        labeled = set()                         # track legend entries
        for idx in order:
            cat = cats[idx]
            lbl = cat if cat not in labeled else None
            labeled.add(cat)
            ax.scatter(h_vals[idx], v_vals[idx],
                       c=palette[cat], marker=markers[cat],
                       s=size, label=lbl, edgecolors="k", linewidths=0.4,
                       alpha=0.85, zorder=3 + idx)
    else:
        # ── Fallback: largest category behind, rarest on top ────────
        grouped = defaultdict(lambda: ([], []))
        for h, v, c in zip(h_vals, v_vals, cats):
            grouped[c][0].append(h)
            grouped[c][1].append(v)

        draw_order = sorted(grouped, key=lambda c: -len(grouped[c][0]))
        for zord, cat in enumerate(draw_order, start=3):
            hh, vv = grouped[cat]
            ax.scatter(hh, vv,
                       c=palette[cat], marker=markers[cat],
                       s=size, label=cat, edgecolors="k", linewidths=0.4,
                       alpha=0.85, zorder=zord)

    ax.set_xlabel(h_label)
    ax.set_ylabel(v_label)
    ax.set_aspect("equal", adjustable="datalim")
    ax.grid(True, alpha=0.25, zorder=0)


def _scatter_3d(ax, xs, ys, zs, cats, palette, markers, size=36):
    """Grouped scatter on 3-D axes."""
    grouped = defaultdict(lambda: ([], [], []))
    for x, y, z, c in zip(xs, ys, zs, cats):
        grouped[c][0].append(x)
        grouped[c][1].append(y)
        grouped[c][2].append(z)

    draw_order = sorted(grouped, key=lambda c: -len(grouped[c][0]))

    for cat in draw_order:
        xx, yy, zz = grouped[cat]
        ax.scatter(xx, yy, zz,
                   c=palette[cat], marker=markers[cat],
                   s=size, label=cat, edgecolors="k", linewidths=0.3,
                   alpha=0.85)

    ax.set_xlabel("X")
    ax.set_ylabel("Y")
    ax.set_zlabel("Z")


# ── Public API ──────────────────────────────────────────────────────────────

def generate_views(manifest: dict, out_prefix: str, tag: str = ""):
    """Generate top-down, side, and 3D PNGs.

    Returns list of saved file paths.
    """
    xs, ys, zs, cats = _prepare_plot_data(manifest)
    palette = build_palette(cats)
    markers = build_markers(cats)

    meta = manifest.get("Manifest", {})
    units = meta.get("Units", "?")
    coord = meta.get("CoordinateSystem", "?")
    subtitle = f"Coord: {coord}  |  Units: {units}  |  {len(xs)} entries"
    if tag:
        subtitle = f"{tag}  \u2014  {subtitle}"

    # Top-down (XY) — depth = Z, highest Z closest to camera
    fig, ax = plt.subplots(figsize=(10, 8))
    _scatter_by_category(ax, xs, ys, cats, palette, markers,
                         h_label=f"X ({units})", v_label=f"Y ({units})",
                         depth_vals=zs)
    ax.set_title(f"Top-Down View (X\u2013Y)\n{subtitle}", fontsize=11)
    ax.legend(loc="best", fontsize=8, framealpha=0.9)
    fig.tight_layout()
    path_td = f"{out_prefix}_topdown.png"
    fig.savefig(path_td, dpi=180)
    plt.close(fig)
    print(f"  Saved: {path_td}")

    # Side (XZ) — depth = Y, highest Y closest to camera
    fig, ax = plt.subplots(figsize=(10, 4))
    _scatter_by_category(ax, xs, zs, cats, palette, markers, size=48,
                         h_label=f"X ({units})", v_label=f"Z ({units})",
                         depth_vals=ys)
    ax.set_title(f"Side View (X\u2013Z)\n{subtitle}", fontsize=11)
    ax.legend(loc="best", fontsize=8, framealpha=0.9)
    fig.tight_layout()
    path_side = f"{out_prefix}_side.png"
    fig.savefig(path_side, dpi=180)
    plt.close(fig)
    print(f"  Saved: {path_side}")

    # 3D
    fig = plt.figure(figsize=(10, 8))
    ax = fig.add_subplot(111, projection="3d")
    _scatter_3d(ax, xs, ys, zs, cats, palette, markers)
    ax.set_title(f"3D View\n{subtitle}", fontsize=11)
    ax.legend(loc="best", fontsize=8, framealpha=0.9)
    ax.view_init(elev=30, azim=-60)
    fig.tight_layout()
    path_3d = f"{out_prefix}_3d.png"
    fig.savefig(path_3d, dpi=180)
    plt.close(fig)
    print(f"  Saved: {path_3d}")

    return [path_td, path_side, path_3d]


def generate_comparison(full: dict, simplified: dict, out_path: str):
    """Six-panel figure: top row = full, bottom row = simplified.
    Columns: top-down | side | 3D."""
    datasets = [
        ("Full Manifest", full),
        ("Simplified Manifest", simplified),
    ]

    fig = plt.figure(figsize=(18, 11))

    for row_idx, (label, manifest) in enumerate(datasets):
        xs, ys, zs, cats = _prepare_plot_data(manifest)
        palette = build_palette(cats)
        markers = build_markers(cats)

        meta = manifest.get("Manifest", {})
        units = meta.get("Units", "?")
        n = len(xs)

        ax = fig.add_subplot(2, 3, row_idx * 3 + 1)
        _scatter_by_category(ax, xs, ys, cats, palette, markers,
                             h_label=f"X ({units})", v_label=f"Y ({units})",
                             depth_vals=zs)
        ax.set_title(f"{label} \u2014 Top-Down\n({n} entries)", fontsize=10)
        ax.legend(fontsize=7, framealpha=0.9)

        ax = fig.add_subplot(2, 3, row_idx * 3 + 2)
        _scatter_by_category(ax, xs, zs, cats, palette, markers, size=40,
                             h_label=f"X ({units})", v_label=f"Z ({units})",
                             depth_vals=ys)
        ax.set_title(f"{label} \u2014 Side", fontsize=10)
        ax.legend(fontsize=7, framealpha=0.9)

        ax = fig.add_subplot(2, 3, row_idx * 3 + 3, projection="3d")
        _scatter_3d(ax, xs, ys, zs, cats, palette, markers, size=28)
        ax.set_title(f"{label} \u2014 3D", fontsize=10)
        ax.legend(fontsize=7, framealpha=0.9)
        ax.view_init(elev=30, azim=-60)

    fig.suptitle("Scene Manifest: Full vs Simplified", fontsize=14, y=0.99)
    fig.tight_layout(rect=[0, 0, 1, 0.97])
    fig.savefig(out_path, dpi=180)
    plt.close(fig)
    print(f"  Saved comparison: {out_path}")


# ── Standalone CLI ──────────────────────────────────────────────────────────

def main():
    """Visualize a manifest JSON directly (without simplification)."""
    import json

    parser = argparse.ArgumentParser(
        description="Visualize a Scene Manifest JSON with top-down, side, and 3D views."
    )
    parser.add_argument("input", help="Manifest JSON file")
    parser.add_argument("--out-dir", default=".",
                        help="Directory for output PNGs (default: cwd)")
    parser.add_argument("--tag", default="",
                        help="Label added to figure titles")

    args = parser.parse_args()
    input_path = Path(args.input)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    with open(input_path, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    print(f"Visualizing: {input_path}")
    generate_views(manifest, str(out_dir / input_path.stem), tag=args.tag)
    print("Done.")


if __name__ == "__main__":
    main()
