#!/usr/bin/env python3
"""
Scene Manifest Simplifier

Reads a Scene Manifest JSON file and exports a simplified version
containing only essential transform data.  Optionally generates
top-down, side, and 3D visualizations via manifest_visualizer.

Usage:
    python manifest_simplifier.py input.json output.json
    python manifest_simplifier.py input.json  # outputs to input_simplified.json
    python manifest_simplifier.py input.json --summary
    python manifest_simplifier.py input.json --no-viz  # skip visualization
"""

import json
import argparse
from pathlib import Path
from collections import defaultdict

from manifest_visualizer import (
    classify_entry,
    generate_views,
    generate_comparison,
)


# ── IO ──────────────────────────────────────────────────────────────────────

def load_manifest(filepath: str) -> dict:
    """Load a Scene Manifest JSON file."""
    with open(filepath, "r", encoding="utf-8") as f:
        return json.load(f)


def save_manifest(manifest: dict, filepath: str, indent: int = 2):
    """Save manifest to JSON file."""
    with open(filepath, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=indent)


# ── Simplification ─────────────────────────────────────────────────────────

def simplify_entry(entry: dict) -> dict:
    """Extract essential fields.  Adds a Category field so the
    simplified file can be visualized without the original."""
    simplified = {
        "Name": entry.get("Name", "Unknown"),
        "EntryType": entry.get("EntryType", "StaticMesh"),
        "Category": classify_entry(entry),
        "Location": entry.get("Location", {"X": 0, "Y": 0, "Z": 0}),
        "Rotation": entry.get("Rotation", {"Pitch": 0, "Yaw": 0, "Roll": 0}),
    }
    scale = entry.get("Scale", {"X": 1, "Y": 1, "Z": 1})
    if scale != {"X": 1, "Y": 1, "Z": 1}:
        simplified["Scale"] = scale
    tags = entry.get("Tags", [])
    if tags:
        simplified["Tags"] = tags
    return simplified


def simplify_manifest(manifest: dict) -> dict:
    """Simplify an entire manifest to essential transform data."""
    simplified = {
        "Manifest": {
            "Version": manifest.get("Manifest", {}).get("Version", "1.0"),
            "CoordinateSystem": manifest.get("Manifest", {}).get("CoordinateSystem", "LH_ZUp"),
            "Units": manifest.get("Manifest", {}).get("Units", "Centimeters"),
        },
        "Entries": [simplify_entry(e) for e in manifest.get("Entries", [])],
    }
    return simplified


# ── Summary ─────────────────────────────────────────────────────────────────

def print_summary(manifest: dict):
    """Print a summary of the manifest contents."""
    entries = manifest.get("Entries", [])
    cats = defaultdict(int)
    for e in entries:
        cats[classify_entry(e)] += 1

    print(f"\nManifest Summary:")
    print(f"  Total entries: {len(entries)}")
    for cat, n in sorted(cats.items(), key=lambda x: -x[1]):
        print(f"  {cat}: {n}")

    meta = manifest.get("Manifest", {})
    print(f"\nCoordinate System: {meta.get('CoordinateSystem', 'Unknown')}")
    print(f"Units: {meta.get('Units', 'Unknown')}")


# ── CLI ─────────────────────────────────────────────────────────────────────

def main():
    parser = argparse.ArgumentParser(
        description="Simplify Scene Manifest JSON files and generate visualizations."
    )
    parser.add_argument("input", help="Input manifest JSON file")
    parser.add_argument("output", nargs="?",
                        help="Output file (default: input_simplified.json)")
    parser.add_argument("--indent", type=int, default=2,
                        help="JSON indent level (default: 2)")
    parser.add_argument("--summary", action="store_true",
                        help="Print summary only, don't save")
    parser.add_argument("--no-viz", action="store_true",
                        help="Skip visualization generation")

    args = parser.parse_args()

    input_path = Path(args.input)
    if args.output:
        output_path = Path(args.output)
    else:
        output_path = input_path.with_stem(input_path.stem + "_simplified")

    print(f"Loading: {input_path}")
    manifest = load_manifest(args.input)
    print_summary(manifest)

    if args.summary:
        return

    simplified = simplify_manifest(manifest)
    save_manifest(simplified, str(output_path), args.indent)
    print(f"\nSaved simplified manifest to: {output_path}")

    if args.no_viz:
        return

    print("\nGenerating visualizations \u2026")
    stem = input_path.stem
    out_dir = output_path.parent

    generate_views(manifest, str(out_dir / f"{stem}_full"), tag="Full")
    generate_views(simplified, str(out_dir / f"{stem}_simplified"), tag="Simplified")
    generate_comparison(manifest, simplified,
                        str(out_dir / f"{stem}_comparison.png"))

    print("\nDone.")


if __name__ == "__main__":
    main()
