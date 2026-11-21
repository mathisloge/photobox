# Guest warnings

## Intent

At an event the operator needs to know about printer problems fast, so they can fix them fast. Often the operator is not standing at the box. Guests are, and at some events they refill the printer themselves. So the guest screen should tell guests when the printer is out of paper, and when it has any other problem, and ask them to tell the staff.

The guest screen already has one such warning: the storage strip from the RAW+JPEG work ("Speicher fast voll … Bitte sagt dem Personal Bescheid."). It is wired through the core by hand: `Photobox::checkSpace()` (`Libs/Core/Source/Photobox.cpp`) reads the storage and fills `GuestState::space_warning`, `GuestViewModel` turns it into three properties, and `SpaceWarning.qml` holds the texts. A printer warning built the same way would be a second hand-made path.

The user wants a generic way instead. Each device module defines its own warnings, and the core only knows an abstract warning type. Adding a warning later should only touch the module that raises it.

This is the first of two pieces. The second is the admin menu redesign (status first, side rail, touch-friendly), which gets its own design.

## Goals

- One abstract guest warning type in the core. The core collects, orders and publishes warnings without knowing any kind.
- Devices define and raise their own warnings, and clear them when the cause is gone.
- The CUPS printer raises "Der Drucker hat kein Papier mehr. Bitte sagt dem Personal Bescheid." when it is out of paper, and "Der Drucker hat ein technisches Problem. Bitte sagt dem Personal Bescheid." for any other problem.
- The storage warnings move onto the same path, and guests see exactly the texts they see today.
- Warning texts are written in the module, in German as the source language, and still go through Qt's translations.
- The guest screen shows one strip. With several warnings it cycles through them.

## Non-goals

- Telling guests how to fix a problem, such as where the paper lies. Both printer texts only ask them to tell the staff, which the user said is enough for now.
- Camera warnings. Guests already get the "one moment" screen while the camera reconnects.
- Upload or storage-target warnings. A target falling behind is the operator's business, not the guests'.
- Showing these warnings in the admin menu. The admin redesign may use them, and decides that itself.
- New printer fix actions (retry, cancel jobs). The printer resumes on its own once it is fixed.

## Anti-goals

- Technical words in front of guests, such as IPP reasons or "CUPS".
- A warning that blocks guests or a session. Warnings only inform.
- Warning kinds known in the core, or a switch over them anywhere outside the module that owns them.
- A printer warning at an event that prints nothing, when the printer is just not plugged in.
- A strip that flickers on and off while the printer works through a job.

## Constraints

- The core and the device libraries stay Qt-free.
- Guest text is German at the source (`QT_I18N_SOURCE_LANGUAGE de` in `Libs/GuestUi/CMakeLists.txt`) and translatable. Only plural forms need entries in `photobox_guest_de.ts` today.
- Devices report from their own threads. The core only touches its state on the core thread, as `followSpace()` does today.
- A device handed back must not call into the box any more, as with `unfollowSpace()`.
- The admin status (`DeviceStatusBoard`) keeps reading `PhotoStorage::freeBytes()` and `savesFailing()`. Those accessors stay.

## Approaches

**A. A printer warning next to the storage warning.** Add a typed `PrinterWarning` to `GuestState` beside `space_warning`, with its texts in QML. Least new code, and it follows a path that works. But every new warning repeats the path through core, bridge and QML, and the core has to know every kind.

**B. A generic warning list, defined by the modules (chosen).** The core knows one abstract warning type. Devices raise and clear their own warnings, the core merges and orders them into the guest state, and the guest screen shows whatever comes. Storage moves onto it. It costs more up front, but a new warning only touches its module.

**C. Read the printer's problem text in the Qt layer.** No core change. It puts behaviour into the Qt layer, which the rewrite exists to avoid, so it was dropped.

The user chose B, so there is one generic way to issue warnings, with the warnings defined in the modules.

## Design

### Core type

A guest warning carries:

- **id.** Stable and unique per warning, such as `cups.no-paper` or `storage.low-space`. The module raises and clears by it, and the guest screen uses it to keep its place while the list changes.
- **importance.** A small ordered scale, such as notice, problem and critical. The list is ordered by it, most important first. Within the same importance, the warning raised first comes first.
- **text.** A translation context and the German source text, as the module wrote them, plus optional values for placeholders (`%1`, `%2`). A value may be text, a whole number or a decimal number. A whole number may be marked as the count for plural forms (`%n`).

The warning is plain data, cheap to copy and comparable, like the rest of `GuestState`.

### Warning channels

Revised during the implementation (2026-11-21), after Tasks 1 to 4. The first version had the core follow the printer and the storage by name and know the printing rule. The user ruled that this is not generic: the core must not hold a list of device kinds or raw pointers to them.

- **Board and channel.** A core `WarningBoard` hands out `WarningChannel`s. A channel is a move-only RAII handle with a `std::weak_ptr` to the board's shared state. Publishing replaces the channel's whole set, from any thread. Dropping the channel takes its set back. A channel used after the board was closed or destroyed does nothing. This is the scoped-connection and tracked-`weak_ptr` idiom known from Boost.Signals2 and sigslot. The channel itself is the identity, so the core needs no device list, no kind enum and no generation numbers.
- **Devices.** A device that can warn guests implements `WarningSource::useWarningChannel(WarningChannel)`, which takes a channel and hands back the one it had. It publishes its current set into a new channel at once, then every change. `Printer` and `PhotoStorage` are warning sources. Sending the whole set, not raise and clear events, means a missed call can never leave a stale warning behind.
- **Core.** `Photobox` owns the board and opens channels for anyone (`openWarningChannel()`). It merges every channel's set in order and publishes the list as `GuestState::warnings`, only when it really changed. It replaces `space_warning`, `checkSpace()` and `followSpace()`. Shutdown closes the board, so no device reaches the box afterwards.
- **Composition.** `BoxController` builds the devices and knows the settings, so it decides who holds a channel:
  - It takes a device's channel back before it shuts that device down, and hands it to the new device. The last set stays while the devices change, as the storage warning does today, and the new device's first report replaces it. With no device of that kind afterwards, the channel is dropped and its warnings go.
  - The printer holds a channel only while the event has a session with a print mode other than off. Otherwise its channel is taken back and dropped. That decision is made after every new event or device change, because session edits apply without new devices.
  - The printer gate follows saved settings. It moves as soon as the admin saves, even while a session still runs on the old ones.
  - A new storage publishes nothing before its first measurement, and a new printer nothing before its second health check, so the warning they inherit stays until they know better.
  - A new warning device later needs one line in the box layer and no core change.
  - Its library also joins the guest translation's SOURCE_TARGETS in Libs/GuestUi/CMakeLists.txt, so its texts can be translated.

Approaches considered for the sources (the user chose A):

- **A. Channels handed out by the core (chosen).** It is described above. It removes the raw pointers rather than wrapping them, and the printing rule becomes who holds a channel.
- **B. A list of non-owning references in `ServiceDevices`** (`std::reference_wrapper`, a `not_null`). Only the spelling changes. Lifetimes still hold by convention, and the generations stay.
- **C. Boost.Signals2.** A signal per device and a tracked `scoped_connection`. Its `disconnect()` does not wait for a running slot, so the hop and guard stay, and it pulls a signals library into the Qt-free core for one use.
- Asio's experimental channels were also looked at and dropped. They complete only on an asio executor, but the core tests run on the hand-written manual executor with virtual time. They queue events where warnings are latest state, so a full buffer drops the newest set.

### CUPS printer

`printerState()` (`Libs/Devices/Cups/Source/PrinterState.cpp`) already sorts IPP reasons into problem or not. It also tells "no paper" apart: a counted reason that starts with `media-empty` or `media-needed`. Any other counted reason, or a printer that stopped without a counted reason, is a technical problem. A printer that stopped because it has no paper is only out of paper. If the printer cannot be reached at all, that counts as a technical problem too. With no paper and another reason at once, both warnings are raised.

The printer's health check stays at its 10 s interval. A warning is raised only when two checks in a row agree, and cleared on the first check without the reason, so a reason that shows up once during a job does not flash a strip at guests.

### Storage

`EventStorage` (`Libs/Storage`) raises "Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid." below `kLowSpaceBytes`, with the free space in steps of `kFreeSpaceStep`. When saves fail, it raises "Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid." instead. Unknown free space on its own raises nothing, exactly as today: it never alarms guests before the first measurement or while saves work. Failing saves are critical, the printer warnings are problems, and low space is a notice.

### Translation

The modules mark their texts with a Qt-free macro that expands to the text, taking a context and a source string. `lupdate` is told to read it like `QT_TRANSLATE_NOOP` (`-tr-function-alias`), and the device libraries' sources join the guest translation's source targets. The Qt layer translates each warning with `QCoreApplication::translate`, using the count for plural forms. It fills the values in with the German locale, so a decimal reads like "1,5".

### Qt layer

`GuestViewModel` exposes the warnings as a small list model with the id and the finished, translated text. `spaceWarning`, `freeGigabytes` and `savesFailing` go away.

### Guest screen

`SpaceWarning.qml` becomes a generic warning strip that takes the list. It looks as it does today: one line, bottom edge, pulsing border, badge. With one warning it just shows it. With several it shows each for 5 s, most important first, and a small "1/2" at the strip's right end. The strip tracks the shown warning by its id:

- A warning with a new id starts the cycle again from the most important warning, with a fresh 5 s. A new problem gets seen soon.
- A changed text under the same id, such as the free GB going down, updates in place. The place and the timer stay, so a filling disk never resets the cycle.
- Another warning going away keeps the place and the timer. Only the counter changes.
- The shown warning going away moves on at once to the next one in the order, with a fresh 5 s. `reservedBottom` keeps working, because there is only ever one strip. The strip stays over the live view during the countdown as today.

## Testing

- Core: channels publish, move and take their warnings back when dropped, and do nothing after the board closed or is gone. The merged order, and no publish without a real change.
- Box: the printer holds a channel only while a session prints, warnings stay while the devices are replaced, and a printer that is gone afterwards takes its warnings along.
- CUPS: `printerState()` sorts `media-empty-error`, `media-needed` and a jam correctly, and two agreeing checks are needed before a warning shows.
- Storage: the same thresholds and texts as the current low-space and failing-saves cases, moved over from `Photobox.test.cpp`.
- Qt layer: the list model translates, fills in values with the German locale and follows changes.
- QML: the strip cycles every 5 s with the counter, follows each of the four rules above, and hides with an empty list. `tst_GuestFlow.qml`'s storage cases keep passing.
- Hand test on the real printer: does the SELPHY report `media-empty` when it runs out of paper, or something else? If it reports something else, it shows as the technical problem, and the rule needs that reason added.

## Left to the builder

- The names of the type, the interface and the macro, and where the macro's header lives.
- How the importance scale is spelled, as long as it has the three levels above.
- How the value list is represented.
- Whether the guest view model's list is a `QAbstractListModel` or a list of maps, if the strip works with either.

## Calls made

These were not asked of the user. They are the designer's calls.

- The counter sits at the strip's right end, where it reads better than beside the badge.
- Cycling shows each warning for 5 s with a "1/2" counter. A new warning restarts from the top, a changed text updates in place.
- A device's last warnings stay while the devices change, as the storage warning does today.
- The printer holds a warning channel only while a session prints, so an unplugged printer at an event without printing stays quiet. The box layer decides this, not the core.
- Two agreeing printer checks before a warning shows, about 10–20 s in practice.
- Failing saves outrank printer warnings, which outrank low space.
- A printer stopped for lack of paper shows only "kein Papier", not the technical problem too, so one empty tray gives one warning.
- The strip stays over the live view during the countdown, as it does today. That question stays in the RAW+JPEG hand tests.
