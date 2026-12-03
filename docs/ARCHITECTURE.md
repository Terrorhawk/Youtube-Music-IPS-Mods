# Architecture

`src/Player.x` is the Logos entry point. The build appends exactly one file from `src/Adapters/`; it does not reconstruct the addon from historical releases. The original source order is preserved intentionally: the implementation headers form one Objective-C translation unit, and private native objects must remain on the main queue. Headers contain implementations, not public APIs. Changing include order is an architectural change.

| Directory | Responsibility |
| --- | --- |
| `Core` | Shared declarations, checked native calls, app lifecycle |
| `Network` | Keychain, HTTP responses, session reset and server sync |
| `Playback` | Command journal, user transport, factory capture, crossfade, fade, fallback, SponsorBlock and monitoring |
| `Presentation` | Track metadata, artwork, native UI binding, fallback bar, remote-action slot and system Now Playing |
| `Settings` | Settings controller, QR pairing and local emergency audio import |
| `Adapters` | Explicit 8.21.3/9.43.2 hooks and 9.x ad-hook differences |

## Ownership and invariants

- `IPSPlayer` identifies the audible active player. `IPSOwnedActive` retains a promoted crossfade player. The native watch host is a presentation surface, not a second authority over playback.
- The crossfade state machine owns the outgoing player, incoming player and coordinators. Its named phases are idle, preparing, ready, starting and mixing. Promotion occurs only when the incoming stream has started. Cancellation restores/releases the appropriate stream; failure still reports through the existing server protocol.
- Crossfade/fade intervals use system uptime. Command expiry and protocol timestamps retain wall-clock/server-offset semantics. Do not mix these clocks.
- Accepted command IDs, uncertain outcomes, ordering epochs/sequences, explicit pause and fallback policy are preserved. Cleanup must not bypass these guards.
- A busy lease prevents an older ACK from unlocking a newer sync/transport request. HTTP status belongs to that request's completion. Network recovery invalidates only its request generation; artwork has an independent generation.
- One foreground observer ends the finite background task, installs settings gestures, recovers networking and repairs presentation. Paused iOS apps can still be suspended by the OS.
- Native selectors and object expectations differ by app version. A generic Objective-C `@` encoding does not prove that `NSString` is accepted: the 9.x title setter expects a formatted object. The target adapter flag preserves this distinction.
- User defaults keys, Keychain service/account, event URL scope and server endpoints remain compatible with V0.5.5.

## Boundaries still worth improving

This pass does not replace the proven audio path with a new playback engine. Shared main-queue state still exists, but is grouped by owner and documented. Moving to independent Objective-C service objects should be a separate change with device tests, especially around player lifetime and native hook reentrancy. No server code is maintained in this repository.
