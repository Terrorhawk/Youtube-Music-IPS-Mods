# Pinned upstream dependency

Retained YTMusicUltimate sources and resources from commit `e5530b1a1323d6ae48dd4fe0f1f2b932d59962ba`. See `LICENSE`, `provenance.json` and `playback-provenance.json` for attribution and original acquisition records. Paths inside historical records describe the earlier local layout.

The supported build entry point is `../../tools/build.py`; see `../../docs/BUILD.md`. The unused 9.x login experiment was removed. Both targets retain the same full upstream sideload source that produced the previously working login module. Target-specific playback hooks live in `../../src/Adapters/`.
