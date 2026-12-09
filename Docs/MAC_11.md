# FlowGpt 1.1 on Mac

## Start recording

1. Open FlowGpt and connect your own ChatGPT account in Settings.
2. Allow Microphone, Accessibility, and Input Monitoring when macOS asks.
3. Click where you want text to appear. Press **Fn + Space**, speak, then press it again.
4. Find returned text in History if the destination cannot accept insertion.

Closing the window keeps FlowGpt in the menu bar. Choose **Quit FlowGpt** from its menu to exit. **Settings → Start FlowGpt when I log in** enables background login launch using Apple's Service Management. macOS may ask you to approve it in Login Items; FlowGpt never changes another app's permissions.

## Output
FlowGpt delivers ChatGPT's transcript without adding lists, bullets, numbering, currency substitutions or rewriting. The original and delivered transcript are identical. History preserves the result if insertion fails.

## Input compatibility
Standard editable text, search and address fields use the same focused-field insertion path across browsers and native apps. Password, explicitly read-only and disabled fields remain blocked. Focus must remain in the original destination; no automatic submit or Enter is sent. Protected applications and custom controls without usable accessibility support may require copying from History.

## Updates

Starting with 1.1.1, FlowGpt checks GitHub shortly after launch and every six hours while it runs. A small notice appears without taking keyboard focus, even when the main window is closed. Choose **Download update** or **Later**. Each available version is announced once per launch, after any active dictation finishes. Fully quitting the menu-bar app stops checks; they resume on the next launch.

Choose **About → Check for updates**. FlowGpt checks this repository's published releases, including previews, for a newer DMG compatible with your Mac. **Download & open installer** verifies the published SHA-256 checksum before opening the installer. Quit FlowGpt, then replace the application in Applications. Connection and history stay in the existing application-support folder. Permission refresh may still be required when the application's signing identity changes. This preview does not silently replace the app or bypass Gatekeeper; automatic signed installation is not enabled without the developer's real signing/notarization credentials.

Checksums detect corruption or a mismatched release download. They do not replace publisher signing. Developer ID signing and Apple notarization require the developer's real Apple credentials. The distribution script refuses to claim a signed/notarized release without them; local preview builds remain ad hoc signed and Gatekeeper may warn.

## What was changed

- Home is shorter, with one recording action and the latest transcript. History, Settings, and About remain easy to reach.
- Rich editors can advertise a caret/text range without a writable whole-document value. Word can return a false enabled value for an attribute it does not actually advertise; only advertised flags are authoritative. Explicitly disabled fields, passwords, read-only fields, and changed targets still block insertion.
- A native foreground keyboard paste handles editors that do not accept accessibility text writes. Dispatch returns promptly as an attempted paste, without blocking on a synchronous read of the destination. Clipboard restoration happens separately after 700 ms, and any newer user copy wins. Quitting waits for that restoration. FlowGpt never overwrites the entire document or retries an uncertain paste. Three independent Word checks confirmed exact mixed-language delivery and clipboard restoration, with adapter return times of 23.0–112.8 ms; these are insertion times, not total transcription latency.
- Completion requires the provider's ready state, no active recording/transcription, and unchanged text for 200 ms. Polling is 50 ms instead of 150 ms. Audio drain and provider completion are still required; internet/ChatGPT processing time cannot be guaranteed at 50–200 ms.
- The small nonactivating recording strip stays at the usable bottom edge and disappears after completion without reopening the main window.

## Verification limits

Automated tests cover preservation, numbered-list limits, rich-editor capability gates, focus/security policies, completion timing, compatible release selection, and checksum rejection. Isolated preview/window fixtures do not sign in, capture speech, alter installed FlowGpt, or change privacy permissions.

A disposable native Word document received and confirmed the complete English/Hindi/Marathi test payload through the production insertion adapter, and the original clipboard was restored. Native PowerPoint exposes the same focus proxy and range-mutation marker for both an active text caret and a selected shape. This build refuses that ambiguous target rather than creating a new text box unexpectedly. Universal PowerPoint insertion remains unresolved on this Mac. Actual microphone/ChatGPT transcription, signed release update installation, and login startup still need authorized user-machine checks.


For 1.2 permission and formatting details, see [the release notes](FLOWGPT_12.md). Indicators now use the running app’s actual grants. Idle ChatGPT pages do not show another microphone prompt. A new ad hoc preview build may still need renewed macOS grants after installation; a stable Developer ID certificate is needed across upgrades.


[FlowGPT 1.3 changes and verification](https://github.com/rachitkothadia/FlowGPT/blob/main/Docs/FLOWGPT_13.md).

## Menu bar and custom editors (1.3.4)
FlowGpt registers a stable, template menu-bar icon and restores it if removed by the menu-bar service. A Dock icon provides a second way to reopen History and settings when macOS has insufficient menu-bar space. Closing the window keeps dictation running.

Electron accessibility is prepared when you activate the destination app, before the dictation shortcut. Custom editors exposing a caret plus range-replacement capability can accept paste without a writable whole-document value. Explicit read-only/disabled fields and changed destinations stay blocked. Live Codex input verification is unavailable because the computer-control tool blocks access to Codex; this release does not claim that live check passed.

On Windows the notification icon is restored after Explorer restarts or icon registration fails. Windows may place it under the ^ hidden-icons menu; users control promotion to the visible taskbar notification area.

## Capsule recovery (1.3.5)
The waveform has a larger height range and more response at low input levels. Empty output or a failed operation shows a short damped jiggle, then dismisses the capsule. Reduce Motion disables the jiggle. Browser calls have a five-second limit; transcription has a thirty-second overall limit, with bounded cleanup. Click the loader or press the shortcut again to cancel processing. A stalled browser promise cannot hold the session busy indefinitely; History and settings remain available and a new dictation can start after cleanup. No words or formatting are added to ChatGPT output.

## Live delivery and clipboard fallback (1.4.0)
ChatGPT text exposed during recording is mirrored as revisions, without formatting changes. Live replacement requires a readable editable value and a safely replaceable selection. Only the captured selection is owned; edits or focus changes stop further writing. Finalization replaces the last partial instead of appending a duplicate. If the destination cannot safely accept text, the complete transcript is copied and the capsule briefly shows Copied. The original remains in History.

This is capability-based support, not a promise that protected or inaccessible controls work. Windows live updates require UI Automation Value and Text patterns; unsupported live targets use final paste, then clipboard fallback if needed. Mac live updates require writable selected-text/range attributes. Website live text must be exposed by the ChatGPT account; no separate speech model invents partial text. Live Codex acceptance remains unverified because computer-control access to Codex is blocked.

Windows Settings now has one ChatGPT action, microphone selection and permission help, shortcut, launch toggle and appearance. Duplicate reconnect/startup-settings actions and long notes are removed.
