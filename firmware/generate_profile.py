#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Jason (Freakdesign)

"""Generate the compile-time panel profile header from a public example profile."""
import argparse
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from profile import load

parser = argparse.ArgumentParser()
parser.add_argument("profile", nargs="?", default=ROOT / "energy-profile.example.json")
parser.add_argument("--output", default=ROOT / "build/generated/panel_profile.h")
args = parser.parse_args()
p = load(args.profile)
if p["board"] != "waveshare-s3-lcd-2.8c" or p["pages"][0].get("layout") != "clock-energy":
    raise SystemExit("This firmware target currently requires a round energy-clock profile")
page = p["pages"][0]
definitions = {
    "PANEL_DEVICE": p["device"],
    "PANEL_PROFILE_HASH": p["hash"],
    "PANEL_SOURCE": page["tiles"][0]["source"],
    "PANEL_TITLE": page["title"],
    "PANEL_HOME_SOURCE": page["tiles"][1]["source"],
    "PANEL_POWER_SOURCE": page["tiles"][2]["source"],
    "PANEL_GRID_SOURCE": page["tiles"][3]["source"],
}
content = "#pragma once\n#define PANEL_CLOCK_ENERGY 1\n" + "".join(
    f"#define {key} {json.dumps(value)}\n" for key, value in definitions.items()
)
out = Path(args.output)
out.parent.mkdir(parents=True, exist_ok=True)
if not out.exists() or out.read_text() != content:
    out.write_text(content)
print(f"Generated {out}")
