"""Build either supported IPS iOS adapter with one explicit, isolated pipeline."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess

from localization import load_catalog, render
from check_signature_padding import check as check_signature_padding

ROOT = Path(__file__).resolve().parents[1]
LOCAL = ROOT.parent / "ipad-player-prototype"
FRAMEWORKS = ("Foundation", "UIKit", "Security", "AVFoundation", "AudioToolbox", "MediaPlayer")
TARGETS = {
    "8.21.3": ("YTM8213.x", "IPSPlaybackRemoteLegacyLLVM", True),
    "9.43.2": ("YTM9432.x", "IPSPlaybackRemoteLLVM", False),
}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, log, *, cwd=None, env=None):
    result = subprocess.run(list(map(str, command)), cwd=cwd, env=env, capture_output=True)
    log.parent.mkdir(parents=True, exist_ok=True)
    log.write_bytes(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(f"Command failed; see {log}\n" + result.stderr.decode(errors="replace")[-6000:])
    return result


def find_tool(explicit, fallback):
    path = Path(explicit).resolve() if explicit else fallback
    if not path or not path.is_file():
        raise FileNotFoundError(f"Required tool not found: {path}")
    return path


def verify_abi(target, metadata):
    contracts = json.loads((ROOT / "contracts/native-abi.json").read_text(encoding="utf-8"))[target]
    for selector, encoding in contracts.items():
        if metadata.get(selector) != encoding:
            raise ValueError(f"Native ABI mismatch for {target}: {selector}")
    return len(contracts)


def compile_target(target, *, cache, output, perl=None, zig=None, lld=None, sdk=None):
    adapter, module, legacy = TARGETS[target]
    version = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
    work = cache / "work" / version / target
    work.mkdir(parents=True, exist_ok=True)
    target_output = output / version / target
    target_output.mkdir(parents=True, exist_ok=True)
    vendor = ROOT / "vendor/YTMusicUltimate"
    logos = cache / "full-sideload/logos-365a4e7028234e90bc2cbc724e5c87607130d3b3/bin/logos.pl"
    perl_library = cache / "full-sideload/Locale-Maketext-Simple-0.21/lib"
    perl = find_tool(perl, Path(shutil.which("perl") or "C:/Program Files/Git/usr/bin/perl.exe"))
    zig = find_tool(zig, cache / "zig-windows-x86_64-0.13.0/zig.exe")
    linker = next((cache / "llvm-linker").rglob("lld.exe"), None)
    lld = find_tool(lld, linker)
    sdk = Path(sdk).resolve() if sdk else cache / "full-sideload/iPhoneOS16.5.sdk"
    if not (sdk / "usr/include").is_dir() or not logos.is_file():
        raise FileNotFoundError("Missing pinned iOS SDK or Logos; see docs/BUILD.md")

    env = os.environ.copy()
    for key, directory in {"ZIG_GLOBAL_CACHE_DIR": cache / "cache", "ZIG_LOCAL_CACHE_DIR": work / "zig-cache", "TMP": work / "tmp", "TEMP": work / "tmp"}.items():
        directory.mkdir(parents=True, exist_ok=True)
        env[key] = str(directory)
    (work / "Localization.h").write_text(render(load_catalog(ROOT / "localization/strings.json")), encoding="utf-8")

    # Assemble two maintained fragments, not a series of edits to old releases.
    player = work / "Player.x"
    player.write_text((ROOT / "src/Player.x").read_text(encoding="utf-8") + "\n" +
                      (ROOT / "src/Adapters" / adapter).read_text(encoding="utf-8"), encoding="utf-8")
    background = work / "BackgroundPlayback.x"
    background.write_text((vendor / "Source/BackgroundPlayback.x").read_text(encoding="utf-8").replace(
        'dictionaryWithDictionary:[[NSUserDefaults standardUserDefaults] dictionaryForKey:@"YTMUltimate"]',
        'dictionaryWithDictionary:([[NSUserDefaults standardUserDefaults] dictionaryForKey:@"YTMUltimate"] ?: @{})'), encoding="utf-8")

    groups = {
        "IPSFullSideloadLLVM": [vendor / "Source/Sideloading.x", vendor / "Source/Utils/NSBundle+YTMU.m"],
        module: [player, vendor / "Source/RemoveAds.x" if legacy else ROOT / "src/Adapters/Ads943.x",
                 background, vendor / "Source/DisableAutoPlay.x"],
    }
    metadata_file = cache / ("method-types.json" if legacy else "method-types-943.json")
    abi = verify_abi(target, json.loads(metadata_file.read_text(encoding="utf-8"))) if metadata_file.exists() else None
    report = {"addon": version, "app": target, "device_tested": False, "native_contracts_checked": abi, "modules": [], "source_sha256": {}}
    for path in sorted([*(ROOT / "src").rglob("*"), *(ROOT / "vendor").rglob("*"), ROOT / "VERSION", ROOT / "localization/strings.json", ROOT / "contracts/native-abi.json", *Path(__file__).parent.glob("*.py")]):
        if path.is_file() and "__pycache__" not in path.parts:
            report["source_sha256"][path.relative_to(ROOT).as_posix()] = sha256(path)
    for name, sources in groups.items():
        objects = []
        warnings = 0
        for index, source in enumerate(sources):
            if source.suffix == ".x":
                generated = work / (name + f"-{index}.m")
                result = run([perl, "-I" + perl_library.as_posix(), logos, "-c", "generator=internal", source.as_posix()],
                             work / f"{name}-{index}-logos.log", cwd=logos.parent, env=env)
                generated.write_bytes(result.stdout)
                warnings += result.stderr.decode(errors="replace").count("warning:")
                source = generated
            obj = work / f"{name}-{index}.o"
            result = run([zig, "cc", "-target", "aarch64-ios.15.0", "-x", "objective-c", "-fobjc-arc", "-fblocks", "-c", source, "-o", obj,
                "-isysroot", sdk, "-iframework", sdk / "System/Library/Frameworks", "-isystem", sdk / "usr/include",
                "-I", ROOT / "src", "-I", work, "-I", vendor, "-I", vendor / "support",
                "-include", vendor / "support/BuildSupport.h", f"-DIPS_LEGACY={int(legacy)}",
                "-O2", "-Wno-deprecated-declarations", "-fno-stack-protector",
                *(["-Wunused-function", "-Wunused-variable"] if name == module and index == 0 else [])], work / f"{name}-{index}-compile.log", env=env)
            warnings += result.stderr.decode(errors="replace").count("warning:")
            objects.append(obj)
        dylib = target_output / (name + ".dylib")
        framework_flags = [flag for framework in FRAMEWORKS for flag in ("-framework", framework)]
        result = run([lld, "-flavor", "darwin", "-dylib", "-arch", "arm64", "-platform_version", "ios", "15.0", "16.5",
            "-syslibroot", sdk, "-undefined", "dynamic_lookup", "-adhoc_codesign", "-headerpad", "0x4000",
            "-install_name", "@executable_path/Frameworks/" + dylib.name, "-L", sdk / "usr/lib", "-F", sdk / "System/Library/Frameworks",
            "-lSystem", "-lobjc", *framework_flags, *objects, "-o", dylib], work / f"{name}-link.log", env=env)
        warnings += result.stderr.decode(errors="replace").count("warning:")
        report["modules"].append({"file": dylib.name, "sha256": sha256(dylib), "warnings": warnings,
                                  "signing_layout": check_signature_padding(dylib.read_bytes())})
    (target_output / "build.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    return target_output, work, vendor, report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", choices=[*TARGETS, "all"], default="all")
    parser.add_argument("--cache", type=Path, default=LOCAL / ".build-tools")
    parser.add_argument("--output", type=Path, default=LOCAL / "builds")
    parser.add_argument("--ipa", type=Path, help="User-supplied decrypted base IPA; requires one --target")
    for tool in ("perl", "zig", "lld", "sdk"):
        parser.add_argument("--" + tool)
    args = parser.parse_args()
    if args.ipa and args.target == "all":
        parser.error("--ipa requires one explicit target")
    for target in TARGETS if args.target == "all" else [args.target]:
        output, work, vendor, report = compile_target(target, cache=args.cache.resolve(), output=args.output.resolve(),
            **{name: getattr(args, name) for name in ("perl", "zig", "lld", "sdk")})
        if args.ipa:
            from package_ipa import package
            package(args.ipa.resolve(), args.output.resolve() / f"YT-Music-IPS-{target}-v{report['addon']}.ipa",
                    report["addon"], target, [output / m["file"] for m in report["modules"]], work, vendor)
        print(json.dumps({"target": target, "version": report["addon"], "output": str(output),
                          "warnings": sum(m["warnings"] for m in report["modules"])}))


if __name__ == "__main__":
    main()
