# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Jason (Freakdesign)

"""Release checks for the public profile and compile-time header."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "firmware"))
from profile import load


class ProfileTests(unittest.TestCase):
    def setUp(self):
        self.example = ROOT / "firmware/energy-profile.example.json"
        self.profile = json.loads(self.example.read_text())
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / "profile.json"

    def write_profile(self):
        self.path.write_text(json.dumps(self.profile))
        return self.path

    def test_snapshot_matches_exact_public_profile(self):
        profile = load(self.example)
        snapshot = json.loads((ROOT / "examples/snapshot-response.json").read_text())
        self.assertEqual(profile["hash"], hashlib.sha256(self.example.read_bytes()).hexdigest())
        self.assertEqual(snapshot["profile"], profile["hash"])
        self.assertEqual(snapshot["device"], profile["device"])
        for tile in profile["pages"][0]["tiles"]:
            self.assertEqual(snapshot["values"][tile["source"]], tile["demo"])

    def test_generator_supports_custom_build_directory_and_c_escaping(self):
        self.profile["device"] = "another-clock"
        self.profile["pages"][0]["title"] = 'A "CLOCK"'
        path = self.write_profile()
        output = Path(self.temp.name) / "custom build/generated/panel_profile.h"
        subprocess.run([sys.executable, str(ROOT / "firmware/generate_profile.py"),
                        str(path), "--output", str(output)], check=True, capture_output=True)
        definitions = dict(line.split(" ", 2)[1:] for line in output.read_text().splitlines()
                           if line.startswith("#define PANEL_") and "CLOCK_ENERGY" not in line)
        self.assertEqual(json.loads(definitions["PANEL_DEVICE"]), "another-clock")
        self.assertEqual(json.loads(definitions["PANEL_TITLE"]), 'A "CLOCK"')
        self.assertEqual(json.loads(definitions["PANEL_PROFILE_HASH"]),
                         hashlib.sha256(path.read_bytes()).hexdigest())

    def test_duplicate_sources_are_rejected(self):
        self.profile["pages"][0]["tiles"][1]["source"] = "energy.battery"
        with self.assertRaises(ValueError):
            load(self.write_profile())

    def test_actions_are_rejected_for_round_display(self):
        self.profile["pages"][0]["actions"] = [{"label": "Switch", "event": "switch"}]
        with self.assertRaises(ValueError):
            load(self.write_profile())

    def test_private_configuration_fields_are_rejected(self):
        self.profile["password"] = "example-only"
        with self.assertRaises(ValueError):
            load(self.write_profile())

    def test_generator_rejects_other_board(self):
        self.profile["board"] = "waveshare-c6-amoled-1.8"
        output = Path(self.temp.name) / "panel_profile.h"
        result = subprocess.run([sys.executable, str(ROOT / "firmware/generate_profile.py"),
                                 str(self.write_profile()), "--output", str(output)],
                                capture_output=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
