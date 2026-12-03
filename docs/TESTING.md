# Validation

## Automated

Run `python -m unittest discover -s tests -v`. Tests cover Mach-O load-command insertion without modifying executable sections, insufficient/nonzero header padding rejection, language-region and English-fallback behavior, translation format parameters, catalogue references and ABI mismatch rejection.

Compile both targets after changes. Build reports contain actual warning counts, source hashes and the number of ABI contracts checked against optional local metadata. A missing metadata file is reported as `null`, not as a successful native validation.

Run `python tools/validate.py` after packaging. It checks frozen hashes, source/build correspondence, ZIP integrity, encryption, app/addon versions, OAuth routes, module signing layout and login resources. Previous V0.5.5 release manifests can be validated independently with `--version 0.5.5`; they do not depend on today's loose dylibs. No server tests are run or claimed by this iOS-only process.

## Device regression matrix

Perform these checks independently on 8.21.3 and 9.43.2. Keep V0.5.5 available for rollback.

1. Sign, install, launch, log in if required, and verify addon/app version.
2. Verify pairing, local pause/resume and server pause/resume/next.
3. From a cold start, keep only the native miniplayer visible through the complete first track and crossfade. Open/close the full player afterwards.
4. Repeat with the full player visible for the first transition. Check title, artwork, timing and controls after subsequent transitions.
5. Test portrait/landscape changes before/during/after an overlap. Test Home, lockscreen and Bluetooth metadata/controls.
6. Pause, let the device sleep, wake and resume. Allow at least three tracks to play without restarting the app.
7. Interrupt server connectivity, then restore it. Check cached fallback, local emergency audio, explicit pause and live-show policy.
8. Test crossfade failure with an unavailable track. Confirm normal playback recovery and inspect the server's existing error policy; this refactor does not change it.
9. Test fade-in/out separately, including zero duration, and confirm mutual exclusion with crossfade.
10. Check EN/NL/DE/FR plus an unsupported system language; missing translations must show English. Verify QR/camera permission prompts.
11. Run an unattended overnight test and record audio gaps, memory, network use and recovery.

Desktop compilation and unit tests cannot establish audible continuity, UIKit correctness, OS suspension behavior or successful OAuth on a device.
