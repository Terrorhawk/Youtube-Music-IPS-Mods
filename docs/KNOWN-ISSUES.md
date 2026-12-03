# Device behavior and remaining work

The last reported issues concerned the first crossfade from a minimized player, playback recovery after sleep, and rotation. V0.5.5 contained targeted native-host preparation; V0.6.0 preserves that path while reorganizing code. No physical iPad/iPhone was controlled during this refactor. Use `TESTING.md` before unattended deployment.

## Initial user feedback — 3 December 2026

The user's first V0.6.0 tests were positive: no unexpected behavior at the first transition, and sleep/resume and rotation appeared to work correctly. The report did not specify the device/app combination, so it does not establish that both targets passed these checks. Longer unattended playback and network-loss recovery still need testing.

## Remaining limitations

- Native app hooks remain private and version-specific. Object lifetime and reentrancy still deserve device traces if a player disappears or rotation freezes the UI.
- iOS may suspend an app while paused. A finite background handover task and playback audio category are used; there is no indefinite silent-audio keepalive. Foreground return triggers one recovery path.
- Cached fallback track IDs require YouTube connectivity. Complete internet loss requires the selected local emergency audio file.
- Loudness normalization uses the app's existing setting; a custom AGC/limiter has not been implemented or measured.
- Quality hooks request available audio quality; the addon cannot guarantee streams the source/account does not provide.
- Scrubbing remains under native app control. The previous no-op routing hooks were removed; no new seek engine was added.
- The existing server decides recovery after a failed crossfade. Server behavior was explicitly outside this cleanup.
- DE/FR translations are partial; untranslated entries use English. The fallback behavior is tested; translation completeness is not claimed.
- Shared state is still main-queue scoped within one compilation unit. Future ownership changes should be isolated from mechanical cleanup and tested on both devices.
