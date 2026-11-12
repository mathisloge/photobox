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
