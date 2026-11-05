# A shared vocabulary for stdexec

## Intent

The async code is hard to read on first sight. The same raw stdexec pieces are spelled out again in many files, and a worker step mixes the thread hop, the captures, the error handling and the real work in one expression. The measure for this work comes from the user: code must be understood on first reading, without having to stop and think.

This covers steps 1 and 2 of four:

1. Update stdexec to `081ab7fc36eacc603806f188fa2a013d992947f6`, the first commit of [the vocabulary step](2026-11-04-stdexec-vocabulary-design.md).
2. [The vocabulary](2026-11-04-stdexec-vocabulary-design.md), which also prepares `ExecutorScheduler`.
3. [The core on `stdexec::task`](2026-11-05-core-stdexec-task-design.md).
4. [The GUI tasks](2026-11-04-gui-tasks-design.md).


## Goals

- stdexec at the newest commit, `081ab7fc36eacc603806f188fa2a013d992947f6`, before anything else.
- One name for each repeated piece, in place of the spelled-out form.
- Worker steps that read as "do this on the workers".
- `ShotRunner::attempt()` readable from top to bottom.
- `ExecutorScheduler` ready for `stdexec::task`, so the later move of the core has one obstacle fewer.

## Non-goals

- Moving the core to `stdexec::task`. That is [step 3](2026-11-05-core-stdexec-task-design.md), and this step only prepares `ExecutorScheduler` for it.
- Turning existing coroutines into plain functions. The user did not ask for that.
- `handlePrint`, `SessionHost::spawn`, `exclusive()`, `counting_scope` and `spawn_future`.
- Anything in `Libs/QtBridge` beyond renamed senders.

## Anti-goals

The work has failed, even if the tests pass, if behaviour changes anywhere, or if a helper hides what a reader needs to see, such as a thread hop.

## Approaches

There is one sensible way, because the pieces already exist and only lack a name. A base class or a wrapper type for devices was considered and left out, because it is a bigger step that this work should first make easier to judge.

## Design

**Update stdexec first.** The user wants `Nix/stdexec.nix` moved from `362cdc7` to `081ab7fc36eacc603806f188fa2a013d992947f6` (5 November 2026), in a commit of its own, ahead of the rest. It brings 52 commits. Those that touch this project:

- `exec::asio::use_sender` computes its completions differently. WebDav, the download server and ESPHome use it.
- `exec::async_scope`, `when_any`, `stop_when` and the task's stop callbacks moved to a shared stoppable base.
- `affine` and `starts_on` forward non-completion queries.
- `associate` and `spawn_future` take lvalue scope tokens.

The throwaway probes behind both designs were run again at the new commit, with the same results: `finally`, `associate`, `spawn_future`, `stopped_as_optional`, the `exec::task` hop, the patched `ExecutorScheduler` and the whole GUI spike, which is clean under ThreadSanitizer and AddressSanitizer. One thing got better: `stdexec::task` now awaits an `any_sender` directly.

The version string and the hash in the Nix file change with it. The installed headers need the generated `exec/asio/asio_config.hpp`, which the build makes from `asio_config.hpp.in`. All gates must stay green before the next step starts.

The user's rule applies here too: use what stdexec offers as `stdexec::`, the parts of C++26 `std::execution`, first, look at `exec::` only after that, and follow the standard wherever possible. `stdexec::unstoppable` (P3284) and `stdexec::stopped_as_optional` are standard. `exec::any_sender` and `exec::when_any` stay, because the standard has nothing for them.

**Aliases.** `ResultSender<Values...>` in `Libs/Core/Include/Pbox/Core/DeviceSenders.hpp` names the type-erased sender with a value, `std::exception_ptr` as error, a stop and `StopQuery`. It replaces `RequestSender` in `AdminRequests.hpp` and the spelled-out forms for `ApplySender`, `DetachSender`, `UploadSender`, `PrintSender`, `CaptureSender`, `SettingsSender` and `DoneSender`. `ShutdownSender` and `KeepSender` keep their own form, because they have no error and no stop.

**`describe`.** One `std::string describe(const std::exception_ptr &)` in Core replaces the copies in `Photobox.cpp`, `EventStorage.cpp`, `GPhoto2Camera.cpp`, `BoxController.cpp` (there `describeError`) and `Sessions/Source/Describe.hpp`. The copy in `EspHomeClient.cpp` stays, because it answers through `describeFailure` and so gives another text.

**`stdexec::unstoppable`.** It replaces every `write_env(..., prop{get_stop_token, never_stop_token{}})`. `EventStorage::never_stopped_` and the local source in `SessionHost::keep` were written because a type-erased sender asks for an `inplace_stop_token`. A small probe compiled `unstoppable` around such a sender but did not run it. Replace them only if the existing tests still pass, and keep the source where they do not.

**`offload`.** In Core:

```cpp
auto decoded = co_await offload(workers, [&original, slot = slot_, size] { return decodeShot(original, slot, size); });
```

It runs the function on the scheduler and completes with `std::expected<R, std::string>`, turning an exception into `describe`'s text. It has no error completion, and a stop stays a stop. A result beats `try/catch` here, because the code after the await starts with a check such as `attempt != current_attempt_`, which would otherwise be needed in both branches. It is a plain sender, so it works with both task types.

It replaces the worker steps in `ShotRunner.cpp`, `CollageSession.cpp` and `GPhoto2Camera.cpp`. Their work moves into named functions such as `decodeShot`. Captures stay explicit, so a member like `slot_` is copied on the core and not read on a worker.

**`ShotRunner::attempt()`.** The chain for `from_camera` and `timeout` moves into a named function that returns the sender for "the photo, or why there is none". `attempt()` then reads as ask, check, decode, check, report. All its `attempt != current_attempt_` checks stay: a coroutine runs the code after an await even when it was stopped, as long as the awaited sender ended with a value.

**`ExecutorScheduler`.** Its schedule sender declares `set_stopped` only when the receiver's stop token can be stopped, the same way stdexec's `run_loop` does. `stdexec::task` needs this. On a copy of the header this took about 15 lines. Nothing changes for `exec::task`, because its token can be stopped. [Step 3](2026-11-05-core-stdexec-task-design.md) needs it: without it, `stdexec::task` does not compile on this scheduler.

## Testing

The stdexec update changes no test. It passes when every gate is green, including the flake check, because that builds the Nix package.

No existing assertion changes. New tests:

- `describe` and `offload`: a value, an exception that becomes text, a stop that stays a stop.
- `ExecutorScheduler`: a `stdexec::task` resumes on it and awaits its timer. That pins the point of the change, because nothing else uses it yet.

Gates as in the project rules: developer preset, ASan and TSan, then the flake check once at the end, because Doxygen warnings fail there.

## While building

The user asked to note refactorings that would make the code clearly more readable, less coupled or easier to maintain, but that do not fit the current task. They go into `docs/superpowers/refactorings.md`, one entry each with the place, what is wrong and what would be better, and are listed in the step's closing report. Do not do them in this step.

## Calls made in this design

The user decided the stdexec update, its commit and that it comes first. Not yet ruled on by the user: the name `ResultSender`, the home of `describe` and `offload` in Core, that `offload` returns `std::expected`, and that the scheduler change is part of this step.

## Left to the builder

File layout within Core, the exact name of the function for "the photo, or why there is none", and the order of the commits.
