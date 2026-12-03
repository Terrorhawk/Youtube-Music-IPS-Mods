"""Package a user-supplied decrypted app; preserve executable sections and OAuth."""
import hashlib
import json
import plistlib
import struct
import zipfile

from build_baseline import build
from check_signature_padding import check as check_signature_padding
from inspect_ipa import inspect


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def inject_libraries(data, libraries):
    """Use only existing zero header padding; never shift executable sections."""
    if data[:4] != b"\xcf\xfa\xed\xfe":
        raise ValueError("Expected a thin arm64 executable")
    count, size = struct.unpack_from("<II", data, 16)
    offset, first_section = 32, len(data)
    for _ in range(count):
        command, length = struct.unpack_from("<II", data, offset)
        if command == 25:  # LC_SEGMENT_64
            sections = struct.unpack_from("<I", data, offset + 64)[0]
            for index in range(sections):
                position = struct.unpack_from("<I", data, offset + 72 + index * 80 + 48)[0]
                if position:
                    first_section = min(first_section, position)
        offset += length
    commands = bytearray()
    for library in libraries:
        path = ("@executable_path/Frameworks/" + library + "\0").encode()
        length = (24 + len(path) + 7) & ~7
        command = struct.pack("<6I", 12, length, 24, 0, 0x10000, 0x10000) + path
        commands.extend(command + bytes(length - len(command)))
    end = 32 + size
    if end + len(commands) > first_section or any(data[end:end + len(commands)]):
        raise ValueError("Insufficient zero header padding; no rewriting attempted")
    patched = bytearray(data)
    patched[end:end + len(commands)] = commands
    struct.pack_into("<II", patched, 16, count + len(libraries), size + len(commands))
    if patched[first_section:] != data[first_section:]:
        raise ValueError("Executable sections changed")
    return bytes(patched)


def package(source, target, addon_version, app_version, libraries, work, vendor):
    if target.exists() or source.resolve() == target.resolve():
        raise ValueError("Refusing to overwrite an existing IPA")
    if len({lib.name for lib in libraries}) != len(libraries):
        raise ValueError("Duplicate embedded library names")
    resources = vendor / "YTMusicUltimate.bundle"
    if not (resources / "en.lproj/Localizable.strings").is_file():
        raise ValueError("Missing upstream login resources")
    checked = inspect(source)
    if checked["app"]["CFBundleShortVersionString"] != app_version:
        raise ValueError("The supplied IPA does not match the selected app target")
    root = checked["main_executable"].rsplit("/", 1)[0] + "/"
    layouts = {lib.name: check_signature_padding(lib.read_bytes()) for lib in libraries}
    staging = work / "packaging-base.ipa"
    partial = target.with_suffix(".ipa.partial")
    if staging.exists() or partial.exists():
        raise ValueError("Incomplete packaging files exist; inspect them before retrying")
    build(source, staging)
    with zipfile.ZipFile(source) as original, zipfile.ZipFile(staging) as baseline, \
            zipfile.ZipFile(partial, "x", compression=zipfile.ZIP_DEFLATED) as out:
        original_info = plistlib.loads(original.read(root + "Info.plist"))
        for member in baseline.infolist():
            data = baseline.read(member)
            if member.filename == checked["main_executable"]:
                data = inject_libraries(data, [lib.name for lib in libraries])
            elif member.filename == root + "Info.plist":
                info = plistlib.loads(data)
                info.update(CFBundleDisplayName="YT Music IPS", CFBundleName="YT Music IPS",
                            IPSBuildVersion="V" + addon_version,
                            CFBundleIdentifier=original_info["CFBundleIdentifier"],
                            NSCameraUsageDescription="Scan a one-time QR code to pair this device with your IPS event.")
                # Restore OAuth return routes before the signing tool adds its suffix.
                if "CFBundleURLTypes" in original_info:
                    info["CFBundleURLTypes"] = original_info["CFBundleURLTypes"]
                data = plistlib.dumps(info, fmt=plistlib.FMT_BINARY)
            out.writestr(member, data, compress_type=zipfile.ZIP_DEFLATED)
        for lib in libraries:
            out.writestr(root + "Frameworks/" + lib.name, lib.read_bytes())
        for resource in sorted(resources.rglob("*")):
            if resource.is_file():
                out.writestr(root + "YTMusicUltimate.bundle/" + resource.relative_to(resources).as_posix(), resource.read_bytes())
    result = inspect(partial)
    main = next(b for b in result["binary_images"] if b["path"] == result["main_executable"])
    expected = ["@executable_path/Frameworks/" + lib.name for lib in libraries]
    if result["zip_crc_error"] or not all(p in main["architectures"][0]["libraries"] for p in expected):
        raise ValueError("Packaged IPA failed ZIP or load-command checks")
    if len(result["binary_images"]) != 1 + len(libraries) or \
            any(a["encrypted"] for b in result["binary_images"] for a in b["architectures"]):
        raise ValueError("Unexpected embedded binaries or encrypted image")
    manifest = {
        "build": "v" + addon_version, "app": result["app"],
        "source_sha256": checked["sha256"], "output_sha256": result["sha256"],
        "binary_images": result["binary_images"], "signed": False, "device_tested": False,
        "login_verified": False, "restored_original_oauth_handlers": True,
        "full_upstream_sideload": True, "upstream_commit": "e5530b1a1323d6ae48dd4fe0f1f2b932d59962ba",
        "modules": {lib.name: {"sha256": sha256(lib.read_bytes()), "signing_layout": layouts[lib.name]} for lib in libraries},
    }
    partial.rename(target)
    target.with_suffix(".manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    staging.unlink()
    staging.with_suffix(".manifest.json").unlink()
    return manifest
