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
