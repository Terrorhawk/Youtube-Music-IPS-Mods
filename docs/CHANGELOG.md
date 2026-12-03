# Changelog

## V0.6.0 — iOS source and build cleanup

- One canonical source tree for 8.21.3 and 9.43.2; removed the historical text-patch build chain and duplicated source export.
- Split playback, networking, settings, presentation and lifecycle responsibilities, retaining the existing main-queue audio ownership and protocol.
- Removed dead probe state, no-op audio/seek wrappers, permanently hidden top overlay and unused settings/footer paths. Production player-factory capture and fallback controls remain.
- Named crossfade phases and monotonic fade/crossfade timing.
- Per-request HTTP status and busy-request leases; artwork no longer shares network recovery's generation counter.
- Consolidated foreground handling. Stable UTF-8 localization keys and deterministic English fallback; unavailable German/French messages retain English fallback.
- Isolated build directories, configurable tool paths, frozen manifests, honest device-test status and consolidated host-side checks.
- New installs require their own server URL or QR pairing; an existing saved URL/token is retained.

No IPS server files, protocol endpoints, persistent pairing keys or event settings were migrated. V0.6.0 requires device regression testing; it is not an overnight stability certification.

V0.5.5 remains the previous installable release and rollback option. Older source history is retained in the local maintenance backup, not in this source-only distribution.
