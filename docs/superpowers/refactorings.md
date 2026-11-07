# Refactorings for later

Refactorings that would make the code clearly more readable, less coupled or easier to maintain, but that did not fit the task at hand. Each entry says where, what is wrong, and what would be better. Remove an entry once it is done.

## `ExecutorScheduler` writes its "cannot be stopped" condition twice

- **Where:** `Libs/Core/Include/Pbox/Core/Scheduler.hpp`, `ScheduleOperation::start` and `ScheduleSender::get_completion_signatures`.
- **What is wrong:** both spell out `stdexec::unstoppable_token<stdexec::stop_token_of_t<...>>`. If one changes and the other does not, the declared completions and the real ones disagree.
- **Better:** one named concept, for example `template <class Env> concept CannotBeStopped = ...`, used by both.

## `ForwardStop` exists three times

- **Where:** `Libs/Sessions/Source/ShotRunner.cpp`, `Libs/Core/Source/Photobox.cpp`, `Libs/Devices/WebDav/Source/WebDavTarget.cpp`.
- **What is wrong:** the same small callback that passes a stop request on to another `inplace_stop_source` is written in each file.
- **Better:** one shared helper in Core. In WebDav the need may go away entirely with `stdexec::counting_scope` and `associate`, which pass the caller's stop through without help.

## "A stop as false" is spelled out by hand

- **Where:** `Libs/Box/Source/BoxController.cpp` (`detach()`), `Libs/Core/Source/Photobox.cpp` (`detachWhenQuiet()` and `SessionHost::spawn`), `Libs/Devices/WebDav/Source/WebDavTarget.cpp` (`send()`).
- **What is wrong:** `| then([] { return true; }) | upon_stopped([] { return false; })` repeats a small idea in long form. `stdexec::stopped_as_optional` does it for senders with a value, but not for those without one.
- **Better:** one named helper such as `completed(sender)` for value-less senders, and `stopped_as_optional` where there is a value. `detach()` can then go, because `DetachSender` has a value.

## The devices repeat their scope and shutdown

- **Where:** `GPhoto2Camera`, `CupsPrinter`, `EspHomeClient`, `WebDavTarget`, `DownloadServer`, `EventStorage`, `Photobox`, `BoxController`.
- **What is wrong:** each holds an async scope and a `shut_down_` flag, terminates in its destructor when shutdown did not finish, and builds the same `unstoppable(scope.on_empty() | then(...))` in `shutdown()`.
- **Better:** a small class that owns the scope, the flag and the destructor check, and offers `shutdown()`. Weigh it against the anti-goal of an abstraction for its looks only, once the GUI tasks have shown how such a class reads.

## ESPHome keeps its own `describe`

- **Where:** `Libs/Devices/EspHome/Source/EspHomeClient.cpp`, the file-local `describe(const std::exception_ptr &)`.
- **What is wrong:** it has the name and the signature of `Pbox::describe`, but answers through `describeFailure`, so it gives another text. Once `Pbox/Core/Describe.hpp` reaches that file, directly or through another header, every unqualified call is ambiguous.
- **Better:** a name that says what it gives, such as `describeForLog`, or one `describe` in Net that both use.

## Reasons that `stdexec::task` made stale

`stdexec::task` destroys a stopped coroutine's frame at once, on the thread where it ends, before it reports the stop. `exec::task` destroyed it later, with the operation that held it. Three places were written around the old rule. They still work, but their reason no longer holds:

- **Where:** `Libs/Box/Source/BoxController.cpp`, `exclusive()`. **What is wrong:** `busy_` is set and cleared by hand because "a stopped coroutine's frame may go away later on another thread". **Better:** a `boost::scope::scope_exit` that clears `busy_`, which also covers the stop.
- **Where:** `Libs/Devices/WebDav/Source/WebDavTarget.cpp`, `send()`. **What is wrong:** the inner block exists so the stop source and its callbacks end before the caller hears of the result, "and they would otherwise refer to a target that may be gone". **Better:** check whether the block is still needed, and drop it with its comment if not.
- **Where:** `Libs/Core/Source/Photobox.cpp`, `SessionHost::workDone()` and `retireLater()`. **What is wrong:** retiring later was first justified by the coroutine frame outliving `workDone()`. That part no longer holds, only the scope's own operation does. **Better:** check whether a host can be retired at once, and simplify if so.

## A guard's signal reaches a half-destroyed AdminViewModel

- **Where:** `Libs/QtBridge/Source/AdminViewModel.cpp`, the connect from `CameraPageModel::writingChanged` to `AdminViewModel::busyChanged`.
- **What is wrong:** when the camera page goes away inside `AdminViewModel`'s destruction, the guards of its open flows call `endWrite()`, which emits `writingChanged`, which is forwarded as `busyChanged`. Members declared after `camera_` are already gone then. Nothing listens today, because QML is gone, but a later C++ slot on `busyChanged` would run on a partly destroyed object.
- **Better:** disconnect the forward in `~AdminViewModel()`, or let the guards end the write without the signal while the model closes.
