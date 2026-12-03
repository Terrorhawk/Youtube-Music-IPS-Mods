"""Read-only validation of a frozen release; never uses another release's dylibs."""
import argparse
import hashlib
import json
import plistlib
from pathlib import Path
import zipfile

from build import LOCAL, ROOT, TARGETS, sha256
from check_signature_padding import check as check_signature_padding
from inspect_ipa import inspect


def validate(ipa, *, expected_version, expected_app, build_record=None):
    manifest = json.loads(ipa.with_suffix(".manifest.json").read_text(encoding="utf-8"))
    if sha256(ipa) != manifest["output_sha256"]:
        raise ValueError("IPA hash does not match the frozen manifest")
    checked = inspect(ipa)
    if checked["zip_crc_error"] or any(a["encrypted"] for b in checked["binary_images"] for a in b["architectures"]):
        raise ValueError("ZIP integrity or encryption check failed")
    root = checked["main_executable"].rsplit("/", 1)[0] + "/"
    with zipfile.ZipFile(ipa) as archive:
        info = plistlib.loads(archive.read(root + "Info.plist"))
        if info.get("IPSBuildVersion") != "V" + expected_version or info.get("CFBundleShortVersionString") != expected_app:
            raise ValueError("Wrong addon/app version")
        if info.get("CFBundleDisplayName") != "YT Music IPS" or not info.get("CFBundleURLTypes"):
            raise ValueError("App name or original OAuth handlers missing")
        if any("/Watch/" in p or "/PlugIns/" in p or "/com.apple.WatchPlaceholder/" in p for p in archive.namelist()):
            raise ValueError("Unexpected extension or Watch companion")
        login = "IPSFullSideloadLLVM.dylib"
        playback = TARGETS[expected_app][1] + ".dylib"
        expected = manifest.get("modules", {})
        if not expected:  # Frozen V0.5.5 manifests remain independently verifiable.
            expected = {login: {"sha256": manifest["library_sha256"]}, **manifest["additional_libraries"]}
        if set(expected) != {login, playback}:
            raise ValueError("Unexpected embedded module set")
        for name, metadata in expected.items():
            data = archive.read(root + "Frameworks/" + name)
            if hashlib.sha256(data).hexdigest() != metadata["sha256"]:
                raise ValueError("Embedded module hash mismatch: " + name)
            check_signature_padding(data)
        archive.read(root + "YTMusicUltimate.bundle/en.lproj/Localizable.strings")
    if build_record:
        record = json.loads(build_record.read_text(encoding="utf-8"))
        if record["addon"] != expected_version or record["app"] != expected_app:
            raise ValueError("Build record belongs to a different target/release")
        if {m["file"]: m["sha256"] for m in record["modules"]} != {n: v["sha256"] for n, v in expected.items()}:
            raise ValueError("Build record and packaged modules differ")
        if any(m["warnings"] for m in record["modules"]):
            raise ValueError("Compiler/linker warnings require review")
        for filename, digest in record["source_sha256"].items():
            if sha256(ROOT / filename) != digest:
                raise ValueError("Source changed since compilation: " + filename)
    return {"app": expected_app, "addon": expected_version, "sha256": checked["sha256"],
            "binary_count": len(checked["binary_images"]), "device_tested": False,
            "checks": ["zip", "hashes", "encryption", "versions", "oauth", "signing_layout", "resources"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default=(ROOT / "VERSION").read_text().strip())
    parser.add_argument("--output", type=Path, default=LOCAL / "builds")
    args = parser.parse_args()
    reports = []
    for target in TARGETS:
        ipa = args.output / f"YT-Music-IPS-{target}-v{args.version}.ipa"
        record = args.output / args.version / target / "build.json"
        reports.append(validate(ipa, expected_version=args.version, expected_app=target,
                                build_record=record if record.exists() else None))
    print(json.dumps(reports, indent=2))


if __name__ == "__main__":
    main()
