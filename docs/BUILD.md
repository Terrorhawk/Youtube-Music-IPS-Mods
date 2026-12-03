# Build and package

Requires Python 3.10+, Perl/Logos, Zig 0.13.0, an iOS SDK compatible with the preserved 16.5 build, and the real LLVM Mach-O LLD linker. The historical Windows linker distribution is `llvm-mingw-20261020`. LLD's ad-hoc signature generation and `0x4000` header padding are intentional; replacing the linker with the earlier experiment can break signing on newer iOS versions.

The existing local cache is reused. No dependency or IPA is downloaded by the build. Override paths with `--cache`, `--output`, `--perl`, `--zig`, `--lld` and `--sdk`; run `python tools/build.py --help` for options. On another machine supply your own SDK/toolchain and compatible decrypted app. The supported compiler entry point is `tools/build.py`; there is no historical Theos Makefile or patch-generation step.

Default layout beside the source repository:

```text
ipad-player-prototype/
  .build-tools/
    inputs/                      private base apps, never uploaded
    full-sideload/
      iPhoneOS16.5.sdk/
      logos-365a4e7028234e90bc2cbc724e5c87607130d3b3/
      Locale-Maketext-Simple-0.21/
    zig-windows-x86_64-0.13.0/
    llvm-linker/
    method-types.json            optional local 8.x ABI evidence
    method-types-943.json        optional local 9.x ABI evidence
    work/<addon>/<app>/          generated code, objects and logs
  builds/
    <addon>/<app>/               separate dylibs and frozen build.json
    YT-Music-IPS-<app>-v<addon>.ipa
```

Compile both targets:

```powershell
python tools/build.py --target all
```

Compile and package one target with your own local input:

```powershell
python tools/build.py --target 8.21.3 --ipa ../ipad-player-prototype/.build-tools/inputs/YouTubeMusic-8.21.3.ipa
python tools/build.py --target 9.43.2 --ipa ../ipad-player-prototype/.build-tools/inputs/YouTubeMusic-9.43.2.ipa
python tools/validate.py
```

The packager refuses to overwrite an existing IPA. Bump `VERSION` for a new release. Compilation outputs may be refreshed within a version, but validation will reject a frozen release whose sources/modules no longer match. Do not rebuild a published version to change its contents.

Logos output, localization output and the nil-safe background tweak are generated only in the work directory. Authoritative sources remain untouched. Login uses the pinned full upstream sideload module. Packaging preserves original OAuth routes and app identity before the user's signing tool adds its suffix. Watch/extensions are removed by the preserved baseline normalization, and executable sections are never shifted to insert load commands.

Generated modules are ad-hoc signed for structural compatibility. The IPA still needs signing/installing with the user's tool. A structural signing check is not a successful device-signing test.

For native header formatting use clang-format 18.1.8 and the repository `.clang-format`. Leave Logos directives intact; automatic C formatting of `.x` files is not part of this pipeline.
