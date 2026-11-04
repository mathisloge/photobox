# Splitting BoxController

## Intent

The rewrite left a few classes doing too many jobs. This is the first step in reducing them, and the goal is maintainability: smaller classes with one reason to change, and dependencies that point only at what is used.

`BoxController` (817 lines in `Libs/Box/Source/BoxController.cpp`) comes first, ahead of `Photobox`, because its jobs barely touch each other. It mixes four things:

- settings changes and device rebuilds, its real job
- the device status rows, with their own mutexes
- requests from the admin pages, such as listing printers or copying a file
- a record of the fonts collages already know

The bridge shows the cost. `AdminBoxModel`, `CollageEditorModel` and `StorageTargetModel` each hold a whole `BoxController &` and use one or two of its calls.

## Goals

- Move the status rows into a class of their own, `DeviceStatusBoard`.
- Move the admin's requests into a class of their own, `AdminRequests`.
- Move the font record into a class of their own, `EventFonts`.
- Give each admin model only the class it uses.
- Test the new classes directly, without a whole controller.
- Leave `BoxController` responsible for settings changes and device rebuilds only.

## Non-goals

- Splitting `Photobox`. It gets its own design after this one.
- The Qt scheduler or moving the bridge to coroutines. `spawnOnGui` and `GuiDispatcher` stay as they are.
- Cleaning up `AdminViewModel`, beyond how it wires its sub-models.
- Restructuring `replaceDevices()`, `exclusive()` or the error paths around them.
- Moving code between libraries. Everything new lives in `Libs/Box`.

## Anti-goals

The refactor has failed, even if it compiles and the tests pass, if:

- guests or the admin can see any change in behaviour
- QML has to change, because a Q_PROPERTY or Q_INVOKABLE of a model changed
- the shutdown order changes in a way that lets work outlive what it uses
- a new abstraction exists only for the look of it, such as a class that only forwards calls

## Constraints

**Behaviour that must survive the move:**

- `status_mutex_` also guards the storage's lifetime. `resend()` and the waiting-photo lookup in `status()` hold it while they use the storage, and it is let go of before the storage stops.
- The status observer runs outside the rows' lock, under its own mutex. It may be called while a device holds a lock of its own, so it must not block, and the rows' lock must not be held around it.
- Each set of devices gets a generation number, so a late health report from an old set is dropped.
- The first row is always the camera. It stays when the device rows are replaced, and its health comes from the `Photobox` state.
- Listings blocked on CUPS are told to stop as soon as `BoxController::shutdown()` is called, from the calling thread. Listings queued on the settings thread run before the shutdown there, so waiting for that thread would be too late.
- Every request runs on the settings thread, because the settings files and the fonts are only touched there.
- A request made during or after shutdown completes stopped. The models' destructors `sync_wait` on their own scopes and depend on this.
- `loadEventFonts()` sorts the files, so which file wins a family does not depend on folder order. lunasvg cannot forget a font, so none is registered twice.
- `AdminViewModel`'s constructor still takes a `BoxController &`, and `Backend` and `main.cpp` do not change for this.

**Project rules:**

- Unit tests are `<Name>.test.cpp`.
- Comments explain intent in short, real sentences. Sentences are not joined with `;`.
- Doxygen fails the flake check on warnings, so new public headers need doc comments.
- Commits carry no Co-Authored-By trailer.
- Gates build in `build/gate`, with `-DQT_QML_GENERATE_QMLLS_INI=OFF`, `(ulimit -v 7000000; cmake --build build/gate -j 2)` and `ctest --test-dir build/gate -j 18`. Never delete `build/developer`.

## Approaches

Three first refactors were considered:

- **A. Split `BoxController`. Chosen.** It has the cleanest seams, and it fixes the over-wide dependency in the bridge. It leaves `Photobox` untouched for now.
- **B. Split `Photobox`.** This would stop `SessionHost` reaching into private fields, but everything there shares `state_`, one scope and one shutdown order. That is the riskiest code to start on, and the gain is mostly moving code around.
- **C. Introduce a Qt scheduler.** This makes the bridge easier to read but does not improve the architecture. It also has a deadlock risk of its own, because model destructors block the GUI thread on `sync_wait`. It stays a separate follow-up.

The user picked A.

## Design

### Dependencies after the split

```
AdminViewModel ── AdminBoxModel ─────┬─> AdminRequests ──> EventFonts
      │                              └─> DeviceStatusBoard
      │         └ StorageTargetModel ───> DeviceStatusBoard
      ├─ CollageEditorModel ────────────> AdminRequests
      └─> BoxController ─┬─ owns ─> DeviceStatusBoard
                         ├─ owns ─> AdminRequests
                         ├─ owns ─> EventFonts
                         └─ owns ─> Photobox, SettingsStore, BuiltDevices
```

`AdminViewModel` keeps its `BoxController &` for changes, `snapshot()`, `photobox()` and `cameraSettings()`. It also uses `AdminRequests::importFile` and `DeviceStatusBoard::rows`.

### DeviceStatusBoard

Takes over `status()`, `resend()`, `setStatusObserver()`, `followStatusOf()`, `forgetDeviceRows()`, `setHealth()`, `statusChanged()`, the camera row update and the members `status_mutex_`, `rows_`, `rows_generation_`, `storage_for_status_`, `status_observer_mutex_` and `status_observer_`.

Public surface:

- `rows()`: was `status()`. Safe from any thread.
- `resend(target_id)`: safe from any thread.
- `setObserver(changed)`: was `setStatusObserver()`.
- `setCameraHealth(health)`: fed by the controller's `Photobox` observer.
- `follow(BuiltDevices &, const BoxSettings &)`: was `followStatusOf()`. It takes the box settings as an argument, so the board never sees the store.
- `forget()`: was `forgetDeviceRows()`.

The constructor seeds the camera row. In `BoxController`, the board is declared before `devices_`, because the devices' health observers point at it.

### EventFonts

Takes over `known_fonts_`, `loadEventFonts()` and the font part of `importFile()`.

- `load(event_folder)`: was `loadEventFonts()`.
- `add(file)`: registers one picked font and returns the family, or why it was refused.

It is only used on the settings thread, so it has no lock.

### AdminRequests

Takes over `printerQueues()`, `paperSizes()`, `importFile()`, `templateSlots()`, `previewCollage()`, `listing_stop_`, the helpers `importTarget()` and `previewOf()`, the five sender aliases (`QueuesSender`, `PaperSender`, `ImportSender`, `SlotsSender`, `PreviewSender`) and `ImportPlace`.

It is constructed with:

- the settings thread
- the data folder
- a function that returns the current event folder, called on the settings thread, so it needs no `SettingsStore`
- two listing functions, which always exist and take a `std::stop_token`: one lists the printers, the other a printer's paper sizes
- `EventFonts &`

It does not know CUPS. `BoxController` builds the two listing functions: the real ones call `listCupsQueues` and `listPaperSizes` with `kPrinterAnswer`, which stays in `BoxController.cpp`, and an override from `BoxControllerOptions` is wrapped to ignore the token.

It owns its own `exec::async_scope`. `shutdown()` requests the stop when called, as `Photobox::shutdown()` does, which ends blocked listings at once. It returns a `ShutdownSender` that completes when nothing is left. An `AdminRequests` that is never used must be safe to destroy without a shutdown, because a `BoxController` constructor that throws never reaches one.

`BoxController::shutdown()` calls it first, in place of `listing_stop_.request_stop()`. `shutDownAll()` waits for that sender where it waits for its own scope today, so the devices still stop last.

One visible difference is accepted: a request queued but not yet started when shutdown begins now completes stopped instead of running first. Nobody waits for it then, because the box is shutting down.

### BoxController

Keeps the settings changes, `replaceDevices()`, `snapshot()`, the buzzer press wiring, `photobox()`, `cameraSettings()` and `shutdown()`. It gains two accessors, `deviceStatus()` and `adminRequests()`. Each returns a reference that lives as long as the controller. The forwarding methods go, so tests and models move to the new classes.

`BoxControllerOptions` keeps its fields and their signatures, including the no-argument `list_printers`, so `ControllerRig` and the other test rigs do not change.

### Bridge

- `AdminBoxModel` takes `AdminRequests &` and `DeviceStatusBoard &`, and passes the board on to `StorageTargetModel`.
- `StorageTargetModel` takes `DeviceStatusBoard &`.
- `CollageEditorModel` takes `AdminRequests &`.
- Their headers include the new, smaller headers in place of `BoxController.hpp`.

## Steps

Each step is its own commit or small group of commits, and leaves all gates green.

1. **`DeviceStatusBoard`.** Add the class and `DeviceStatusBoard.test.cpp`. Move `StorageTargetModel` and `AdminViewModel`'s status use over. Update tests that call the old methods.
2. **`EventFonts` and `AdminRequests`.** Add the classes and their tests. Move `AdminBoxModel`, `CollageEditorModel` and `AdminViewModel::importFile` over. Update tests.
3. **Tidy `BoxController`.** Remove includes it no longer needs from its header and source, and update its class comment to say what it still does.

## Testing

The existing tests pin today's behaviour. Keep their assertions and only change what they call, because a changed assertion would mean a changed behaviour. The 34 cases in `BoxController.test.cpp` may stay there when they exercise the controller's wiring, such as a rebuild updating the rows.

New direct tests:

- **`DeviceStatusBoard`:** a report from an old generation is ignored, rows are correct after `follow()` and `forget()`, `resend()` after `forget()` does nothing, the camera row survives a replacement, and the observer is not called while the rows' lock is held.
- **`EventFonts`:** a font is not registered twice, and a file that is no font is reported as refused.
- **`AdminRequests`:** a request after `shutdown()` completes stopped, and an instance that was never used can be destroyed without a shutdown. A listing function that blocks until its token is stopped ends when `shutdown()` is called. Nothing tests that behaviour today. It needs a real settings thread rather than the rig's `ManualExecutor`, so it is a threaded case and must run under TSan.

Gates at the end of each step: the developer preset, ASan, and TSan for the Box and QtBridge tests. The QML suites run in the developer preset and stay out of TSan. Run the flake check once at the end, because Doxygen warnings fail there.

## Calls made in this design

The user picked approach A. These were decided while writing it up, and the user has not ruled on them yet:

- The new classes are concrete, with no abstract interfaces. Each has one implementation, and tests already swap at a lower level through the listing functions and fake devices.
- There is one `AdminRequests` class rather than separate printer, template and import classes, because they share a thread and a lifetime.
- `importFile` lives in `AdminRequests` even though it writes, hence the name "requests" rather than "queries".
- `AdminRequests` owns its scope instead of borrowing the controller's.
- The forwarding methods on `BoxController` are removed, so the tests that use them change what they call.
- The listing functions take a `std::stop_token`, and `BoxControllerOptions` stays as it is.

## Left to the builder

- Exact function signatures and file layout within `Libs/Box`.
- Whether the five sender aliases collapse into one template alias, and whether `ApplySender` joins it.
- Where the small test helpers for the new classes live, for example whether `FakeDevices.hpp` is reused as it is.
- Which existing tests move next to the new classes, if a test reads better there.

## Later

These came up here and are out of scope. They are recorded so they are not lost:

- `describeError` in `BoxController.cpp` and `describe` in `Photobox.cpp` are the same function.
- `BoxControllerOptions` still carries the listing overrides on behalf of `AdminRequests`.
- `AdminRequests` may split further if its printer and template sides start to change for different reasons.
