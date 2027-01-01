# SDK v2 real-device smoke and functional QA

Use only the actual PTIOS product DEB or TrollStore TIPA. Do not package or
install a test-only IPA. Fixed baseline apps confirmed installed on the
RootHide iPhone on 2027-01-01:

| App | Bundle ID | Controlled test |
|---|---|---|
| Calculator | `com.apple.calculator` | Known arithmetic, input, frame/RGB/OCR result |
| Settings | `com.apple.Preferences` | Public navigation and list scrolling; no settings mutation |
| Clock | `com.apple.mobiletimer` | Tab navigation, stopwatch/picker, state changes; do not alter alarms |
| Safari | `com.apple.mobilesafari` | Fresh test-only tab, controlled local page/forms, zoom, waits; no account or browsing history access |
| Notes | `com.apple.mobilenotes` | Temporary local note only, Unicode, keyboard/clipboard; no existing note reads |
| Files | `com.apple.DocumentsApp` | Unique local test directory/file only; never inspect or delete personal files |
| Tips | `com.apple.tips` | Public rows, scroll, swipe, text/image recognition |

Begin with independently verified app-open/foreground and the installed
candidate identity, then use the production SDK entry point. For each case
record exact OS/backend, API result, independent visible ground truth, and
cleanup. Test actions must remain on the approved app and owned temporary
fixtures. Keep content private, do not log protected data or unrelated screen
content; use the low-risk apps first. If app launch or a capability is not
available, record that explicitly rather than switching to another native route
without distinction. Screen OCR/touch results are not a UI-tree result.

`ui.snapshot`, `ui.find`, `ui.at`, `ui.tap` and `wait.element`/`elementGone`
remain production-gated until an actual authorized platform provider exists.
Only count genuine product-origin results on real applications as functional
passes. A local provider/socket fixture or syntax check cannot qualify them.
