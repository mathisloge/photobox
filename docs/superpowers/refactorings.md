# Refactorings for later

Refactorings that would make the code clearly more readable, less coupled or easier to maintain, but that did not fit the task at hand. Each entry says where, what is wrong, and what would be better. Remove an entry once it is done.

## WebDav forwards stops by hand

- **Where:** `Libs/Devices/WebDav/Source/WebDavTarget.cpp`, `Impl::send()`.
- **What is wrong:** two stop callbacks of `Pbox::ForwardStop` pass the caller's stop and the target's shutdown on to the upload's own stop source.
- **Better:** `stdexec::counting_scope` with `associate` may pass the caller's stop through without help. The target's shutdown can then be the scope's stop.

## The devices repeat their scope and shutdown

- **Where:** `GPhoto2Camera`, `CupsPrinter`, `EspHomeClient`, `WebDavTarget`, `DownloadServer`, `EventStorage`, `Photobox`, `BoxController`.
- **What is wrong:** each holds an async scope and a `shut_down_` flag, terminates in its destructor when shutdown did not finish, and builds the same `unstoppable(scope.on_empty() | then(...))` in `shutdown()`.
- **Better:** a small class that owns the scope, the flag and the destructor check, and offers `shutdown()`. Weigh it against the anti-goal of an abstraction for its looks only, once the GUI tasks have shown how such a class reads.

## The storage thread writes RAWs and JPEGs in one line

- **Where:** `Libs/Storage/Source/EventStorage.cpp`, `PendingKeep::run` and `spawnRawWrite`.
- **What is wrong:** a keep hands its JPEG back before its RAW is written, but the storage thread is serial. A later keep, such as a collage's own keep, waits behind every RAW write still running. On a slow stick a collage can appear seconds late, and RAWs can wait in memory.
- **Better:** let JPEG writes go ahead of waiting RAW writes, for example with a second queue on the same thread that is only served when no JPEG waits. The RAW still has to follow its own JPEG in the upload queue. Measure on the Pi's stick first.

## Three tests record warning deliveries by hand

- **Where:** `Libs/Core/Tests/WarningBoard.test.cpp` (`Recorder`), `Libs/Devices/Cups/Tests/CupsPrinter.test.cpp` and `Libs/Storage/Tests/EventStorage.test.cpp` (`Heard`).
- **What is wrong:** each builds its own board with a delivery that records the channel and the set, with nearly the same helpers.
- **Better:** one `WarningRecorder` in `Libs/TestSupport` that owns a board, records every delivery under a lock, and offers the newest set and the ids. Another warning device would then reuse it.

## Two ways to tell whether a change saved anything

- **Where:** `Libs/QtBridge/Source/AdminViewModel.cpp`, `finished()` and `finishSave()`.
- **What is wrong:** both compare the new snapshot with `saved_` field by field to learn whether a file changed, and both keep the other file's problems by hand. The menu-wide `apply()` is gone, but `finished()` stays for the new PIN and another event, next to the sections' `finishSave()`.
- **Better:** one small function that returns what the snapshot changed, and one that takes the saved file's problems while keeping the other file's. Both flows would call them. A new PIN could also become a small section of its own, which would leave `finished()` only for another event.

## Three pages draw a card by hand

- **Where:** `Libs/AdminUi/StatusPage.qml` (guest warnings and device rows) and `Libs/AdminUi/SessionCard.qml`.
- **What is wrong:** each reads `cardType` through a `StyleReader` and draws the same `Rectangle` with its radius, colour and border. The device row also has to remember that a StyleKit size reaches a layout only as an implicit size, because a `Layout.preferredWidth` bound to a `StyleReader` kept the control's 100 × 56 box.
- **Better:** a small `Card.qml` (and a `HealthDot.qml`) in `Libs/AdminUi` that read the style once and size themselves through their implicit sizes. The pages would only place them.

## StyleKit leaks its state changes on the box

- **Where:** every styled control in `Libs/AdminUi`. The cheap mitigations sit in `Libs/AdminUi/SessionsPage.qml` (the `Loader` per row, about lines 155-176), `Libs/QtBridge/Source/AdminSessionModel.cpp` (`setSessions`, about line 77), `Libs/AdminUi/CameraPage.qml` (the `Repeater`, about lines 91-99) and `Libs/QtBridge/Source/CameraPageModel.cpp` (`setSettings`, about lines 310-334).
- **What is wrong:** Qt Labs StyleKit 6.12 creates the `PropertyChanges` of a control's states without a parent and never deletes them. Each styled control that is touched and then destroyed leaks about 16 KB at run time, not only under asan. Measured, that is about 0.2-0.3 MB per session page opened and closed after editing, and about 0.7 MB per camera-row rebuild. A typical night costs 1-3 MB and a heavy one under about 30 MB. The asan run hides it with suppressions in `CMake/lsan.supp`.
- **Better:** the full fix is upstream, in `QQStyleKitReader::instantiatePropertyChanges`, which should give the created object a parent. Until then three cheap mitigations help. Keep a session page alive once it has been opened. Update `AdminSessionModel` in place instead of resetting it in `setSessions`. Update the camera settings in place instead of handing the `Repeater` a fresh list.
