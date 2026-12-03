# Dependency provenance

- YTMusicUltimate: commit `e5530b1a1323d6ae48dd4fe0f1f2b932d59962ba`, attributed GPL-3.0 code in `vendor/YTMusicUltimate`, including the full sideload workaround, resources, background playback and ad/autoplay tweaks. Original download hashes are recorded in its provenance JSON files.
- Logos: commit `365a4e7028234e90bc2cbc724e5c87607130d3b3`, internal runtime hook backend.
- Zig: Windows x86_64 0.13.0, Objective-C object compilation.
- LLVM Mach-O LLD: existing `llvm-mingw-20261020` distribution; actual LLD linking is required by the established signing layout.
- iOS SDK: existing 16.5 cache from the historical pinned Theos SDK acquisition. Its provenance records local hashes; these are not an independent authenticity guarantee.
- clang-format 18.1.8 is a development-only formatter, installed locally in the build cache. It is not embedded in either app.

The build applies the existing nil-default dictionary correction to a temporary copy of upstream `BackgroundPlayback.x`. The 9.x ad hook is maintained explicitly in `src/Adapters/Ads943.x`. Vendor Objective-C code remains otherwise unchanged during this refactor. Historical download scripts and unused login experiments are not part of the current build interface.

No Apple SDK, toolchain binary, decrypted base app or IPA is distributed in this source tree. Consult the respective upstream projects/licenses when provisioning another build environment.
