# Admin menu redesign

## Intent

The operator finds the admin menu fiddly to touch, badly structured and not nice to look at. At an event they open it mostly to check how the box is doing and to fix printer or camera problems: load paper, replug the printer, or switch the camera off and on, after which the box finds it again by itself. Today the menu works against that:

- Status is the last of eight tabs in one row (`Libs/AdminUi/AdminOverlay.qml`).
- One pair of "Übernehmen / Verwerfen" buttons covers all eight tabs, so a half-typed change on one tab gets saved together with a change on another. Nothing shows which tabs hold unsaved edits.
- The Event tab mixes name and date, seven timing spin boxes, the theme, and switching or creating events in one long scroll.
- The controls are unstyled Qt Quick Controls with desktop sizes. The core rewrite's spec asked for "standard controls, no custom styling", so the menu looks like a desktop dialog on a photo box.

The redesign makes the menu a touch-first tool in the box's own look. It opens on the box's health, groups pages by when they are used, and saves each page on its own.

The guest warnings (`docs/superpowers/specs/2026-11-21-guest-warnings-design.md`) are done. Printer problems already reach guests, and the Status page builds on that.

## Goals

- A side rail with Status first, and a red dot on every page whose device has a problem.
- The pages grouped as the operator uses them, with today's crowded Event tab split up.
- Every editing page saves on its own. Leaving a page with unsaved changes asks right there.
- The box's paper look with finger-sized controls, built on Qt Labs StyleKit.
- A Status page that leads with problems and what to do about them. The log sits behind a button.
- Sessions as a list of cards, each opening its own page.
- A way to change the PIN.

## Non-goals

- Changing the guest screens, or styling them with StyleKit. They use no standard controls besides `Label`, and their look follows each event (see Approaches).
- Showing the event's colours or title font in the menu.
- An on-screen keyboard. Names are typed on a USB keyboard. Only the PIN has a pad (user decision of 2026-11-01).
- New printer or camera actions such as "reconnect" or "cancel prints". The fixes are physical, and the box recovers by itself.
- Changes below the Qt layer for saving. `BoxController` already saves the event and the box separately.
- Changing how the menu is opened (long press in a corner) or the PIN rules, apart from changing a set PIN.

## Anti-goals

- A save that writes anything the operator did not change on the page they are on.
- Unsaved changes lost without asking, except at the idle lock, where nobody is there to ask.
- A menu that becomes hard to read because of an event's colours.
- Controls smaller than a fingertip.
- One central place that knows every page or every kind of section. Pages bring their own section, as devices bring their own warnings.
- Technical words where a plain hint would do, such as raw IPP reasons on the Status page.

## Constraints

- Qt 6.12, pinned by the flake. `Qt.labs.StyleKit` ships in that Qt (`qtdeclarative-6.12.0`, library and QML module). It is a technology preview, and its types "are not guaranteed to remain compatible in future versions". The flake pin means only a deliberate Qt update can break the look.
- The reference screen is 1280 × 720, landscape, touch. A USB keyboard may be attached for names.
- The menu is a `Popup` over the guest window (`GuestWindow.qml`). The guest screens stay unchanged and keep running behind it, with new sessions held while the menu is unlocked.
- The idle lock after 5 minutes without a touch (`AdminViewModel`, `idle_timeout`) and the locked PIN pad's timeout stay as they are.
- German UI text, translatable through Qt like the rest.
- Comments state intent in short real sentences, never joined with ";". Doxygen comments on public headers. Unit tests are `<Name>.test.cpp`, QML tests are `tst_*.qml`. Commits follow Conventional Commits with no Claude attribution.

## Approaches

### Look

- **A. Our own Qt Quick Controls style module.** One file per control on `QtQuick.Templates`, Basic as the fallback. It is the documented standard path with full control, but it means about a dozen control files.
- **B. Qt Labs StyleKit (chosen).** One `Style` object styles all controls, with states, themes and variations. It is far less code. The risk is the preview status, contained by the flake pin.
- **C. The Material style tinted with box colours.** The cheapest option and touch-friendly, but it looks like Android, not like the paper look.

The user chose B after a throwaway spike (kept in `.superpowers/brainstorm/102236-1795258525/content/stylekit-spike.html`). The spike showed:

- The paper look, 56 px controls, the rail and the primary button all work from about 130 lines of style.
- A file that imports only `QtQuick.Controls` stays unstyled. StyleKit reaches only files that import `Qt.labs.StyleKit`.
- StyleKit's `Button` in 6.12 ignores `highlighted`, because the state is never passed on. A `StyleVariation` named "primary" works instead.
- After a live colour change, the SpinBox's up and down buttons kept their old colours. This does not matter here, because the menu's colours are fixed.

Styling the guest screens with StyleKit too was considered and dropped. Their look lives on our own items, such as paper sheets, the instant photo and the print block, about 40 uses of `Theme.qml`. StyleKit could only reach those by turning each item into a `CustomControl`, which is more code. It would also bring the event's colours, and with them the readability problem, back into the menu.

### Saving per page

- **A. Sections inside `AdminViewModel`.** `apply(section)`, `discard(section)` and `isChanged(section)` on the existing view model. It is the smallest change, but it grows the largest file (762 lines) and puts one switch over every page in one place.
- **B. One small section object per page (chosen).** A generic `AdminSection` contract, with each page owning its section. The coordinator, the save bar and the leave dialog work for any section.
- **C. One draft, saving only the open page's differences.** This needs a list of which field belongs to which page, and that breaks quietly when a field moves. Dropped.

The user chose B. It follows the same idea as the warning channels: a small generic contract, with the knowledge in each page and not in a central switch.

## Design

### Navigation

A top bar and a side rail replace the tab row.

- **Top bar:** the event's name in the standard font, the note "Neue Sessions pausiert" while the menu holds sessions back, and "Sperren & schließen". It also carries the banners that concern the whole box: a box.json or event file that could not be read, with the choice to replace it on the next save, and "Bitte eine PIN festlegen" while no PIN is set.
- **Rail:** two groups, each entry about 52 px high.
  - **Am Abend:** Status, Kamera, Drucker, Speicher, Buzzer & Licht.
  - **Vorbereitung:** Event, Sessions, Ablauf, Aussehen, WLAN & Download, Box.
- **Red dots:** a red dot appears on Status and on the page of every device whose health is Error. That means Kamera, Drucker, Speicher (an upload target, or the event folder when it cannot save photos), Buzzer & Licht, and WLAN & Download (the phone download). Each page says which device health it reflects, so the rail asks the page and knows no device kinds itself.
- **Settings problems:** a page also gets a mark in the rail while one of its fields has a problem, from the files as loaded or from any save. Each page claims its own fields, for example everything under `sessions[2]` for that session's page. The claim lives in the page, not in a central list. A problem that no page claims goes into the top bar.
- **Opening:** the menu opens on Status. The guest screens stay behind it as today.

### Pages and their content

| Page | Content | Today |
|---|---|---|
| Status | Problems first, with hints, then every device's health. "Protokoll anzeigen" opens the log full screen. | last tab, log on the page |
| Kamera | Live view, ISO, aperture, shutter, exposure, focus, and the note when photos are deleted from the camera after loading | Kamera tab |
| Drucker | Printing on or off, CUPS queue or address, paper | Drucker tab |
| Speicher | Upload targets, waiting uploads, send again | Speicher tab |
| Buzzer & Licht | ESPHome buzzers and the light ring | ESPHome tab |
| Event | Name and date of the running event. "Anderes Event …" opens a full-screen list to switch to another event or create one. | top and bottom of the Event tab |
| Sessions | A list of session cards with up and down buttons, and "Session hinzufügen". A card opens the session's own page. | Sessions tab, one long list |
| Session page | Sections: Basics (name, colour), Drucken (print mode, max copies), Collage (template, slots, preview), Buzzer (picks). It has its own save bar. | one block of the list |
| Ablauf | Countdown, photo display, print wait, download time, collage photo display, wait for the next collage photo, wait for the camera's photo | middle of the Event tab |
| Aussehen | Paper, ink and accent colours and the title font for the guest screens | middle of the Event tab |
| WLAN & Download | Wi-Fi name and password, phone address and port, show codes | WLAN tab |
| Box | "Fotos auf der Kamera behalten", and change the PIN | new, the switch was on the Kamera tab |

The Status page has three parts:

- **"Das sehen die Gäste gerade" (what guests see right now).** The current guest warnings, each with a hint for the staff, such as "Papier einlegen. Die Drucke kommen danach von selbst."
- **Device health.** One row per device, problems first, with today's details. The camera in Error says "Kamera aus- und wieder einschalten. Die Box findet sie danach von selbst."
- **"Protokoll anzeigen".** A button that opens the log full screen.

### Saving per page

- **`AdminSection`.** A generic contract in the admin bridge. It offers:
  - `changed`
  - `busy`
  - a short `label` for the save bar and the leave dialog, such as "Drucker"
  - `apply()` and `discard()`
  - the problems of its last save, shown in its save bar and next to its fields

  A section holds the draft of its own part. On apply, it takes the saved settings, puts in only its part, and saves through `BoxController::applyBox` or `applyEvent`. Afterwards it reloads only its own draft from what was saved.
- **Sections per page:** Drucker, Speicher, Buzzer & Licht, WLAN & Download and Box carry parts of the box settings. Box holds "Fotos auf der Kamera behalten". Event (name and date), Ablauf and Aussehen carry parts of the event. A session page carries one session. Sessions adds, removes and orders sessions as its own small section. Kamera carries the event's camera values. Status has no section.
- **Coordinator.** `AdminViewModel` becomes the coordinator. It knows which page is open and the section of that page, and nothing about what a section holds.
- **Leaving.** Leaving a page whose section has `changed` set, through the rail, a session card's back button or "Sperren & schließen", opens one dialog: "Änderungen an <label> übernehmen?" with "Zurück", "Verwerfen" and "Übernehmen". So at most one section holds unsaved changes at any time.
- **Idle lock.** The idle lock discards the unsaved changes, because nobody is there to ask.
- **Save bar.** Every page with a section has a bar at the bottom: a note with what changed, then "Verwerfen" and "Übernehmen". "Übernehmen" uses the "primary" variation. Both are disabled until something changed. Changed fields are marked.
- **Saves that wait for guests.** For changes that wait for the running session (devices, events), the note says "Gilt, sobald die Gäste fertig sind", and while it waits, "Wartet, bis die Gäste fertig sind …".
- **While a save runs**, the editing pages hold still as today. The save's end reloads the saved values, and typing meanwhile would be lost. Status stays usable.
- **Camera live preview.** The camera values still go to the camera at once, so the live view shows the effect. Discarding the camera section sends the saved values back, as `discard()` does today. Saving stores them with the event.
- **One page, one section, one file.** Every section writes only the box settings or only the event. That is why "Fotos auf der Kamera behalten", a box setting, moves from Kamera to Box.
- **Removing a buzzer that sessions use.** Saving "Buzzer & Licht" writes only `box.json`, so it does not drop the buzzer from the sessions' picks. Instead, removing a buzzer that a session picked warns first, for example "Session „Foto“ nutzt diesen Buzzer". After the save, the session cards and the session page show the missing buzzer until the operator removes or replaces the pick on that session's page.
- **Switching or creating an event** is an action, not a section. It asks first if the open page has unsaved changes, as leaving does.

### Look

- **Style.** One `PhotoboxStyle` built on StyleKit, set with `StyleKit.style` in the admin overlay (`AdminOverlay.qml`), so no guest file changes. `StyleKit.style` applies to the whole app, but only files that import `Qt.labs.StyleKit` are styled. Only the admin QML files import `Qt.labs.StyleKit`. The guest files keep their plain imports and do not change.
- **Colours.** Fixed box colours: paper `#F2E9DC`, ink `#2B1D17` and accent `#C2185B`, the defaults of `GuestLook`, plus a fixed alarm red `#C62828` for red dots, devices in Error and the "danger" variation, so problems never look like the accent. The standard font. No event colours and no event font.
- **Sizes.** Controls at least 56 px high. Switches, check boxes and slider handles at least 40 px. Spin box buttons 56 px wide. Rail entries about 52 px.
- **Variations.**
  - "primary": accent background with white text, for main actions.
  - "danger": for removing a session, a target or a buzzer.
- **PIN pad.** The lock screen and the PIN pad use the same style, with big keys.
- **Our own pieces.** The status cards, the colour swatches and the rail's red dots read the style's colours through `StyleReader` or `CustomControl`. That way they hold no colours of their own.

### Guest warnings with hints

A guest warning gets an optional hint for the staff, defined by the module that raises it, next to its guest text. It uses the same `WarningText` and the same translation route. The admin bridge exposes the current guest warnings with their hints for the Status page. The CUPS printer and the event storage give their four warnings a hint each.

## Testing

- **Each section on its own (C++, QtBridge):**
  - It is changed after an edit and unchanged after a discard.
  - Apply writes only its part of the settings. A printer save leaves an unsaved Ablauf edit untouched, and a session page saves only its session.
  - After apply it reloads only its own draft.
  - A failed save keeps the draft and shows the problems.
- **Coordinator:**
  - Leaving a changed page asks, and leaving an unchanged one does not.
  - The idle lock discards.
  - Switching events asks first.
  - While a save runs, the other editing pages hold still.
- **QML:**
  - The rail shows the red dots for pages whose devices are in Error.
  - The save bar's buttons follow `changed`.
  - The leave dialog appears and its three answers do what they say.
  - The session list opens a session page and its back button is guarded.
  - Every interactive control meets the minimum sizes. A test walks the pages and checks `implicitHeight`.
- **Status:**
  - Guest warnings appear with their hints.
  - The camera's Error detail carries the hint.
  - The log opens full screen.
- Removing a buzzer that a session uses warns first. After the Buzzer save the event file is unchanged, and the session shows the missing buzzer.
- A problem in the files at load marks the page that claims its field. A problem no page claims shows in the top bar.
- **The existing admin tests move to the new pages.** No current behaviour is lost: field problems, broken files, the PIN pad, file import, the collage preview, the camera page's note.
- **Hand test on the real screen:** reach every control with a finger, read every page at arm's length, and check that the 11 rail entries fit at 720 p.

## Left to the builder

- The QML file layout of the pages, and whether a page and its section share a name.
- How a page tells the rail which device health it reflects.
- The exact StyleKit properties, as long as the sizes and colours above hold.
- How `AdminBoxModel`, `AdminEventModel` and `AdminSessionModel` are split into sections, as long as no central switch over pages appears.
- The wording of hints and notes, in the tone of the existing German texts.

## Calls made

These are the designer's calls, not asked of the user. The user decided that removing a buzzer warns and the sessions show the missing pick, and that "Fotos auf der Kamera behalten" moves to Box.

- **Sizes:** 56 px controls and 52 px rail entries. Those are the spike's sizes, and they fit 11 entries on 720 p.
- **Idle lock:** it discards unsaved changes.
- **Holding still:** while a save runs, the editing pages hold still as today.
- **Box page:** it holds "Fotos auf der Kamera behalten" and changing the PIN, and is the place for box-wide settings that may come later.
- **Changing the PIN:** this needs the menu unlocked, and uses today's `NewPinPopup`.
- **"danger" variation:** used for removals.
- **Staff hints:** the hints come from the modules, as an optional part of a guest warning. The camera's hint is a status detail in `DeviceStatusBoard`, because the camera raises no guest warning.
- **Top-bar banners:** the broken-file and PIN banners move into the top bar. The problems of a save go to that page's save bar.
- **Settings problems:** problems mark the rail entry of the page that claims the field, and the ones no page claims go into the top bar.
- **Red dots:** the event folder's health marks Speicher, and the phone download's health marks WLAN & Download.
- **Broken files:** while "Beim nächsten Speichern ersetzen" is ticked, every section of that file counts as changed, so it can be saved without an edit. Leaving such a page then asks once.
- **Rail height:** with both banners up, the rail may scroll. Every entry stays reachable.
- **Saving box and event together** is gone on purpose. Each save writes one file.
- **Kamera and Box saves** do not wait for guests. The camera takes its values at once, and "keep photos" rebuilds no device.
- **Alarm red `#C62828`** was added to the fixed colours, so problems never look like the accent.
