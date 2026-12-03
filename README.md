# YouTube Music IPS Mods

Source for **YT Music IPS**, the iPhone/iPad player addon for [Interactive Playlist System](https://github.com/Terrorhawk/InteractivePlaylistSystem).

**Addon V0.6.0** supports YouTube Music **8.21.3** and **9.43.2** from one maintained source tree, with explicit version adapters.

- Pair with an IPS event using a QR code or HTTPS server settings.
- Remote and local playback controls, two-player crossfade or separate fade-in/out, and fallback playback.
- Active-track metadata, artwork, native player controls and lockscreen integration.
- Audio-only and quality preferences, optional SponsorBlock, existing loudness normalization and selected promotional-dialog suppression.
- English, Dutch, German and French system-language selection, with English fallback for unavailable translations.

`src/` contains the addon; `vendor/` contains attributed upstream code. Build and packaging tools live in `tools/`. The default local build cache/output stays outside this source repository, in the adjacent `ipad-player-prototype/` directory.

```powershell
python tools/build.py --target all
python -m unittest discover -s tests -v
python tools/validate.py --version 0.6.0
```

See [build instructions](docs/BUILD.md), [architecture](docs/ARCHITECTURE.md), [device test checklist](docs/TESTING.md) and [changes](docs/CHANGELOG.md). Tool paths and output locations are configurable. IPA packaging needs your own compatible decrypted base app.

Both targets compile locally; automated checks do **not** establish uninterrupted audio, login or native UI behavior on a physical device. See [known limitations](docs/KNOWN-ISSUES.md).

This repository contains **no IPAs, YouTube Music app, signing credentials or server implementation**. Derived YTMusicUltimate code retains GPL-3.0 attribution; see [LICENSE](LICENSE) and [dependency provenance](docs/DEPENDENCIES.md).
