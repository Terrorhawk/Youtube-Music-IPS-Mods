"""Host-side regression tests; these do not simulate UIKit or audible playback."""
import copy
import json
from pathlib import Path
import re
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from localization import load_catalog, render, translation
from package_ipa import inject_libraries
from inspect_ipa import macho
from build import verify_abi


class LocalizationTests(unittest.TestCase):
    def setUp(self):
        self.catalog = load_catalog(ROOT / "localization/strings.json")

    def test_system_language_regions(self):
        for language in ("en-US", "nl-NL", "de_DE", "fr-CA"):
            key = "ui.not_connected_yet"
            self.assertEqual(translation(self.catalog, key, language), self.catalog[key][language[:2]])

    def test_unknown_language_falls_back_to_english(self):
        for key in self.catalog:
            self.assertEqual(translation(self.catalog, key, "es-MX"), self.catalog[key]["en"])

    def test_missing_translation_falls_back_to_english(self):
        for key, values in self.catalog.items():
            for language in ("de", "fr"):
                if values.get(language) is None:
                    self.assertEqual(translation(self.catalog, key, language), values["en"])

    def test_bad_format_parameter_is_rejected(self):
        changed = copy.deepcopy(self.catalog)
        key = next(k for k, v in changed.items() if "%@" in v["en"])
        changed[key]["fr"] = "%ld"
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "strings.json"
            path.write_text(json.dumps(changed), encoding="utf-8")
            with self.assertRaises(ValueError):
                load_catalog(path)

    def test_used_keys_have_english_fallback(self):
        for path in (ROOT / "src").rglob("*"):
            if path.suffix in (".h", ".x"):
                for key in re.findall(r'IPSL\(@"([^"\n]+)"\)', path.read_text(encoding="utf-8")):
                    self.assertIn(key, self.catalog, str(path))

    def test_catalogue_generation_is_deterministic(self):
        self.assertEqual(render(self.catalog), render(dict(reversed(list(self.catalog.items())))))


class ExecutablePackagingTests(unittest.TestCase):
    def executable(self, first=4096):
        data = bytearray(8192)
        struct.pack_into("<8I", data, 0, 0xFEEDFACF, 0x0100000C, 0, 2, 1, 152, 0, 0)
        struct.pack_into("<II", data, 32, 25, 152)
        struct.pack_into("<I", data, 32 + 64, 1)
        struct.pack_into("<I", data, 32 + 72 + 48, first)
        data[first:] = bytes((n % 251 for n in range(len(data) - first)))
        return bytes(data)

    def test_load_commands_preserve_executable_sections(self):
        source = self.executable()
        result = inject_libraries(source, ["Login.dylib", "Playback.dylib"])
        self.assertEqual(result[4096:], source[4096:])
        self.assertEqual(len(result), len(source))
        self.assertEqual(macho(result)[0]["libraries"], ["@executable_path/Frameworks/Login.dylib", "@executable_path/Frameworks/Playback.dylib"])

    def test_nonzero_header_padding_is_rejected(self):
        source = bytearray(self.executable())
        source[184] = 1
        with self.assertRaises(ValueError):
            inject_libraries(bytes(source), ["Playback.dylib"])

    def test_insufficient_padding_is_rejected(self):
        with self.assertRaises(ValueError):
            inject_libraries(self.executable(192), ["Playback.dylib"])

    def test_wrong_executable_format_is_rejected(self):
        with self.assertRaises(ValueError):
            inject_libraries(b"not a mach-o", ["Playback.dylib"])


class NativeContractTests(unittest.TestCase):
    def test_every_required_native_signature_is_checked(self):
        contracts = json.loads((ROOT / "contracts/native-abi.json").read_text())
        for target, metadata in contracts.items():
            self.assertEqual(verify_abi(target, metadata), len(metadata))
            for selector in metadata:
                changed = dict(metadata)
                changed[selector] = "v16@0:8" if metadata[selector] != "v16@0:8" else "@16@0:8"
                with self.assertRaises(ValueError, msg=target + selector):
                    verify_abi(target, changed)


if __name__ == "__main__":
    unittest.main()
