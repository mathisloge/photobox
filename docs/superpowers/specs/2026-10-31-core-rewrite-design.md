# Photobox rewrite: Qt-free core, admin menu, new guest UI

Date: 2026-10-31
Status: draft, awaiting approval

## Why

The photobox works, but the code has grown into a tangle. Qt runs through every layer: sessions are QObjects driven by QTimers, images are QImage, the camera owns a QVideoSink, and the GPhoto2 library depends on Core. That makes the logic hard to test and hard to change. Configuration lives only in a hand-edited JSON file, the collage editor is a separate, unbuilt app, and the guest UI is plain.

The goal is a rewrite with a clean architecture. A Qt-free core built on stdexec and asio holds all behaviour. Qt is a thin layer on top that only presents state and forwards input. Everything an operator needs is configurable from an admin menu inside the app. Guests get a polished, guided experience. Tests exist from the first line.

Nothing in the current code has to survive. Every line may be rewritten.

## Goals

- A Qt-free core (no Qt headers, types or build dependency) that owns all photobox behaviour and is fully testable with fakes.
- A clean, async GPhoto2 library with typed camera-settings access.
- An in-app admin menu that configures everything: event, sessions, collage templates, camera, printer, ESPHome devices, storage targets, Wi-Fi QR and look.
- A guest UI following the agreed storyboard (below).
- Printing with copy selection, usable with a touch screen or with buzzers only.
- Extensible storage: local plus further targets, Nextcloud first.
- Phone download through QR codes served by the box itself.
- Thorough automated tests at every layer, running in CI through the Nix flake.
- Doxygen documentation with the comment rules below.

## Non-goals

- An SVG or collage editor. Templates are designed in Inkscape.
- Contracts (`pre`/`post`). GCC 16 supports them but the Clang-based tools do not. Revisit later.
- Running the core as a separate process or service, and a web-based admin.
- Trying effects on the Raspberry Pi 3 or tuning for it. The Pi 5 is the reference. If the Pi 3 cannot keep up, the hardware gets upgraded.
- Public cloud share links in the QR code. Possible later.
- Setting up the Wi-Fi network from the app. The operator creates it as today. A separate guest network (so guests cannot reach the buzzers) is a later hardware setup step.
- Deployment on the Raspberry Pi: kiosk start-up, systemd service, CUPS daemon setup, NixOS module or image. That is a later, separate piece of work. This plan stops at the flake package.
- Adding printers from the admin. Printers are set up once with CUPS's own tools.
- Watching the settings files for hand edits while the app runs.
- Video, GIF or boomerang sessions.

## Anti-goals

These would make the rewrite a failure even if it technically works.

- Qt types or headers leaking into the core.
- Core behaviour that can only be tested with real hardware or real waiting.
- Guests seeing technical errors, or being blocked by a slow upload or a busy printer.
- Losing a photo because an upload or print failed silently.
- Memory use that grows with camera resolution (decoding full-size images where a small one would do).
- Comments that restate the code instead of explaining intent.

## Constraints

- **Hardware.** Raspberry Pi 5 (8 GB) is the reference. A Raspberry Pi 3 (1 GB) should still run thanks to the memory rules below, but is not tuned for.
- **Toolchain.** GCC 16, C++26, CMake, Nix flake (x86_64 and aarch64), Qt 6.12. Builds for the Pi are cross-compiled through the flake.
- **Libraries.** stdexec (with asioexec), Boost.Asio and Boost.Beast, simdjson 5.x, libgphoto2, libcups 2.4, lunasvg, quill, cpptrace, Catch2 3, a QR code library (for example nayuki qrcodegen), OpenSSL for HTTPS. nlohmann_json is removed.
- **Packaging gaps.** simdjson 5.x needs an overlay bump (nixpkgs has 4.6.11). Qt Canvas Painter (Canvas2D) is not in nixpkgs and needs a package in the overlay. qtlottie is available.
- **C++26 reflection.** Works with GCC 16 and simdjson 5.0.5 (verified for structs, vectors, nested structs, enums as names, optionals as null). `std::filesystem::path` and `std::chrono` durations need small hand-written serializers. clangd and clang-tidy (LLVM 22) cannot parse reflection, so reflection is confined to one source file (settings serialization) and `-freflection` is set only for that target.
- **Qt guidance.** The Qt development skills plugin is enabled in the project. Use it for QML, CMake and review work.
- **Commits.** No Claude co-author or attribution line in commit messages.

## Comment and documentation rules

Documentation is generated with Doxygen.

- Comments say the intent: why the code exists and what it protects against. They do not restate what the code does.
- Comments are real sentences that are easy to understand.
- Keep them short enough that people actually read them. No walls of text.
- Never join sentences with `;`.
- No comment is better than one that only repeats the code. "Gets the capture manager" style comments are not wanted.

## Approaches considered

**A. New layered tree, built bottom-up (chosen).** Qt-free libraries at the bottom, a thin Qt layer above, QML apps on top. One thread owns the core state. The old code stays in place until the new app reaches parity, then it is removed. A walking skeleton (fake camera to session to QML screen) comes early so the layers meet soon.

**B. Strangle the current code piece by piece.** Keeps the app running throughout, but Qt runs through nearly every class, so every step needs temporary adapters that are thrown away later. The old layout would keep pulling the new design toward it.

**C. Core as a separate process with the Qt UI as a client.** The hardest boundary, and remote admin comes almost free. It adds an IPC protocol, two processes to supervise and versioning between them, none of which was asked for.

A was chosen because it gives the cleanest Qt-free core and the best testability without paying for scaffolding (B) or a protocol (C).

## Architecture

### Layers

```
QML apps        Photobox.Guest (guest screens)   Photobox.Admin (admin menu)
                       |                                |
Qt layer        view models, live-view sink, image provider, QR item
                (QObject adapters only, no behaviour of their own)
                       |  commands down, state snapshots and events up
Core            event, sessions, print flow, storage fan-out, settings,
                QR generation, device supervision (Qt-free, stdexec + asio)
                       |  interfaces defined by the core
Devices         GPhoto2 camera, CUPS printer, ESPHome trigger and LED,
                Nextcloud storage, local storage, download web server
                (Qt-free, each its own library)
```

Dependencies point down only. Device libraries implement interfaces that the core defines, so the core can be tested with fakes and never depends on a device library. The application binary wires real devices into the core.

### Concurrency model

- One core thread owns all core state. It runs an asio `io_context` and is exposed as a stdexec scheduler. Core code never locks because only this thread touches the state.
- Blocking or heavy work runs on a worker pool and reports back to the core thread: gphoto2 calls, JPEG decoding, collage rendering, CUPS calls, file writes.
- Time comes from a timed scheduler abstraction (stdexec `schedule_after` style). Production uses asio timers. Tests use a manual scheduler with virtual time, so countdowns, timeouts and retries run instantly and deterministically.
- All async work is owned by async scopes and is stopped and drained on shutdown. No detached work.
- The Qt layer receives state on the GUI thread through a Qt event-loop scheduler (the existing `QThreadScheduler` idea, rewritten).

### Core to Qt boundary

- The core publishes immutable state snapshots (current screen state, session progress, countdown, print offer, device health) and discrete events (photo captured, collage ready).
- The Qt layer turns snapshots into QML properties through view models. QML never calls into the core directly.
- Input flows down as commands: start session, add copy, print now, apply settings. Buzzer presses enter the core directly from the ESPHome device library, not through Qt.
- Images cross the boundary as encoded bytes or decoded pixel buffers owned by the core types. The Qt layer wraps them (QImage, QVideoFrame) without copying where possible.

### Memory rules

- The camera's original JPEG is stored and uploaded as is. It is never decoded at full size.
- Live view frames and on-screen previews are decoded at screen size, using scaled JPEG decoding (libjpeg-turbo DCT scaling) in the core.
- Collage slots are filled with images decoded and scaled to the slot's size before rendering.
- The collage renders at print resolution (about 1800×1200 for a 10×15 cm print at 300 dpi, derived from the template and printer settings), not at a fixed 3840×2160.

## Core behaviour

### Box settings and events

Settings come in two layers.

- **Box settings** belong to the hardware and travel with the box: ESPHome device addresses, printer and its options, storage targets including the Nextcloud URL and app password, Wi-Fi name and password for the QR code, the download address, the admin PIN, developer mode with the fake camera, and which event is current. They live in one JSON file outside the event folders.
- **Event settings** belong to one occasion: event name and date, look (colours, fonts), countdown and timeouts, sessions, collage templates and camera values. Each event is a folder holding its JSON and its assets (templates, fonts, output).
- A new event starts as a copy of the current event's sessions and look. The admin can switch events and edit everything from inside the app.
- Settings changes apply live without restarting. Device and storage changes reconfigure the affected services. Session changes take effect for the next session, never in the middle of one.
- Hand-editing the JSON files is supported while the app is stopped. The app does not watch them while running.
- The Nextcloud app password is stored as plain text in the box settings.

### Sessions

- Session types: single photo and collage. Each session has a name, colour, trigger list, print mode and, for collages, a template and slot list.
- A collage template is an Inkscape SVG. The admin picks a file, the app lists the image slots (elements by id) it finds, and shows a preview filled with test photos.
- Flow: idle, countdown, capture, short preview, then either the next shot (collage) or completion. A collage then assembles and renders. Completion leads to the presentation screen with the print offer and QR codes, then back to idle after a configurable timeout.
- Collages have two capture modes, set per session. Automatic counts down to the next shot on its own. Manual waits for a buzzer press or tap before each shot's countdown. The screen tells guests to press for the next photo.
- If the camera drops mid-session, guests see a friendly "one moment" screen while it reconnects, and the session resumes. If it does not come back within a timeout, the session ends. Photos already taken are kept, stored and uploaded. Details go to the log and the admin status page.

### Input on the presentation screen

- Only the completed session's buzzer and the on-screen print buttons add copies.
- Any other session's buzzer, and the same buzzer when that session's print mode is off, ends the presentation and starts that session right away.
- Copies already counted always print, even when the screen moves on. A print job outlives its screen state.

### Printing

- Each session has a print mode: off, on request, or always.
- On request: when the session completes, the guest can print by tapping on screen or by pressing that session's buzzer again.
- Each further press or tap adds a copy, up to a configurable maximum per session. A short idle time (configurable) confirms and prints. The screen guides the whole time ("2 copies, press again for another, printing in 4 s").
- Always: one copy prints automatically on completion, and further copies can be added the same way.
- While the print offer is open, a buzzer press means "add copy", not "start a session". The buzzer LED shows a distinct print effect during that window. This needs a new effect in the ESPHome device YAML.
- What gets printed: the photo for a single session, the collage for a collage session.
- Printing runs in the background and never blocks the next guest. Printer problems (missing, out of paper, error) appear in the device status.
- Printing uses libcups directly, wrapped in small RAII types. Printers are set up beforehand with CUPS's own tools. The printer settings page lists the existing CUPS destinations and their options (paper size, borderless where the driver offers it). A Qt-based printer could be added later behind the same core interface.

### Storage

- The local folder is always the primary target and the source of truth.
- Further targets are configured in the admin. Each new photo and collage is copied to every target in the background.
- Failed uploads are queued and retried, and the queue survives restarts. A target that falls behind shows in the device status. Uploads never block guests.
- Targets implement one core interface. Adding a new kind of target means writing one class.
- First remote target: Nextcloud through WebDAV, authenticated with an app password, uploading into a folder per event. HTTPS through Boost.Beast and OpenSSL.

### Phone download

- The box runs a small HTTP server (Boost.Beast). It is a device library behind a core interface, like the other devices. Each completed session gets a download page with its photo or collage.
- Download links carry an unguessable token. Nothing lists or links other guests' photos.
- The admin sets the address used in the QR code, either typed in or chosen from the box's network interfaces. The box cannot reliably guess which network guests are on.
- The presentation screen shows two numbered QR codes: one to join the Wi-Fi, one to open the session's download page.
- The admin enters the Wi-Fi name and an optional password. The join QR supports open and WPA networks. With no Wi-Fi configured, the QR block is hidden.
- The QR matrix is generated in the core. The Qt layer only draws it.

### Camera

- The GPhoto2 library is rewritten as an async, Qt-free library. It detects and connects the camera, reconnects after drop-outs, streams live view frames, captures photos and exposes camera settings.
- Settings access is generic and typed: read and write any setting by name and list its choices. A small alias table maps differing names between brands (for example aperture vs f-number). Only settings the connected camera reports are offered.
- The admin menu shows a curated first set: autofocus mode, a "focus now" button, ISO, aperture, shutter speed and exposure compensation, with live view on the same page. Adding a setting later means adding it to the curated list.
- Camera settings are saved in the event and applied every time the camera connects.
- A fake camera (test images or a generated pattern) replaces the real one in developer mode and in tests.

### ESPHome devices

- Buzzer triggers and the camera LED are ESPHome devices reached over their HTTP API and server-sent event stream. The client is rewritten in the core layer's device library on asio and Beast. JSON events are parsed with simdjson.
- Each device reports its health. Trigger LED effects: idle, countdown, and the new print-window effect.

### Settings and JSON

- simdjson 5.x reads and writes the settings file. Reflection generates serialization for the settings structs in a single source file. Paths and durations use small custom serializers.
- Unknown or invalid fields produce clear errors in the admin and the log, never a crash.

### Admin menu

- Opened from the guest screen by a hidden gesture (for example a long press in a corner) or, on boxes without a touch screen, by a keyboard shortcut or mouse. Protected by a PIN from the box settings.
- Files such as collage templates and fonts are chosen with a file picker that also browses mounted USB sticks. The chosen file is copied into the event folder, so the event stays self-contained.
- Uses standard Qt Quick Controls with no custom styling.
- Pages: event (name, date, theme colours and fonts, countdown, idle timeout, switch or create event), sessions, collage templates with preview, camera, printer, ESPHome devices, storage targets, Wi-Fi and download QR, device status and logs.
- Changes apply live.

## Guest UI

Agreed through mockups (kept in `.superpowers/brainstorm/`).

1. **Idle.** Warm paper look. The live view sits as a slightly tilted instant photo. The last few shots of the evening lie scattered around it as an attract loop. The event name in a script font, and one button per session in its colour, with a hint that the buzzer works too.
2. **Start.** The instant photo straightens and grows until the live view fills the whole screen. The countdown runs on top.
3. **Multiple photos.** After each shot, the photo shows big for a moment, then shrinks and drops onto a growing stack in a corner while the next countdown already runs.
4. **Collage assembly.** Back on paper, the stacked photos fly into their slots in the template. This covers the render time.
5. **Presentation (16:9).** The finished collage or photo on the left, like a fresh print. On the right, two stacked, numbered blocks: "Print" (each press or tap adds a copy, copy cards fill up, a timer bar shows when it prints) and "To your phone" (QR 1 joins the Wi-Fi, QR 2 opens the download). Blocks that do not apply are hidden. A small note shows when the next round starts.

- The Pi 5 is the reference for effects. Qt Canvas Painter and Lottie are used where they look clearly better. Otherwise plain Qt Quick animations.
- Event name, colours and fonts come from the event settings, so the look can be re-themed per event without code changes.
- Guest-facing text is translatable, with German shipped.

## Testing

- **Core unit tests** with the manual scheduler and virtual time: session flows, countdowns, print-copy counting and timeouts, storage fan-out and retry, settings round-trips, live reconfiguration.
- **Fakes** for every device interface: camera, printer, storage target, ESPHome device, clock. Scenarios include the camera dropping on photo 3 of 4, the printer out of paper, and Nextcloud offline for an hour.
- **Device library tests** against recorded or fake responses: gphoto2 settings handling, the ESPHome event stream, Nextcloud WebDAV, the download server.
- **Optional hardware tests** against a real camera, off by default.
- **Golden image tests** for collage rendering with a pixel-difference threshold.
- **QML tests** with Qt Quick Test for the guest flow and the admin pages, driven by fake core state.
- All tests run in CI through the Nix flake. No test depends on a path that exists only on one machine.

## Decided in conversation

- Rewrite with approach A, new layered tree, old code removed at parity.
- Qt-free core on stdexec and asio. ESPHome networking moves into the device layer on asio.
- simdjson 5.x with reflection confined to one file.
- Admin configures everything, inside the main app, with standard controls.
- Curated first set of camera settings.
- Print modes off, on request and always, with copies up to a maximum, via touch or buzzer.
- Printing via libcups.
- Extensible storage with Nextcloud first, persistent retry queue.
- Phone download from the box itself with Wi-Fi and download QR codes, open or WPA Wi-Fi.
- Guest UI per the storyboard above, Pi 5 as reference, no Pi 3 trials.
- Doxygen, no contracts, comment rules as above.
- Collages keep a manual mode that waits for a press before each shot.
- A separate guest network is possible later as a hardware step, not part of this work.
- Raspberry Pi deployment is a later, separate session.

## Calls made by Claude (check these)

- Box settings and event settings as two layers, and a new event copies the current one's sessions and look.
- Presentation input rules: only the completed session's buzzer adds copies, other buzzers start their session at once, counted copies always print.
- File picker with USB browsing that copies files into the event folder. Keyboard or mouse route into the admin for boxes without touch.
- Unguessable download tokens, and an admin-set address for the QR code.
- Printers are set up with CUPS tools, not from the admin.
- The download web server is a device library behind a core interface.
- If the camera does not return within a timeout, the session ends and the photos taken so far are kept.
- JSON is hand-edited only while the app is stopped.
- The Nextcloud app password is stored as plain text.
- Admin access by hidden gesture plus PIN.
- Always mode prints one copy right away and then offers more copies the same way as On request.
- Upload queue persisted as a small file in the event folder.
- QR generation lives in the core.
- Session setting changes never affect a session in progress.
- Guest text translatable, German shipped.
- The crash handler (cpptrace with the signal tracer helper) is kept, rewritten as needed.

## Left to the builder

- Library, module and folder names, and the exact CMake target layout.
- The exact shape of state snapshots, commands and view models.
- Choice of QR library and HTTP routing details.
- The upload queue file format and retry backoff.
- How the collage slot images are fed to lunasvg at slot size.
- Which animations use Canvas Painter or Lottie and which use plain Qt Quick.
- Nix packaging for simdjson 5.x and Qt Canvas Painter.
- Migration order beyond the walking skeleton coming first.
