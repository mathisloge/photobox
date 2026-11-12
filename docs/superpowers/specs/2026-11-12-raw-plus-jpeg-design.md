# RAW+JPEG captures

## Intent

Some cameras at an event are set to RAW+JPEG, so the photographer or host can edit the photos later. The box handles this badly today. `LibGPhoto2Device::capturePhoto()` (`Libs/Devices/GPhoto2/Source/LibGPhoto2Device.cpp`) takes the single path `gp_camera_capture` returns, downloads it and deletes it. With RAW+JPEG the camera saves two files, and libgphoto2 reports the second only as a `GP_EVENT_FILE_ADDED` event that nobody reads. If the returned path is the RAW, `decodeJpegScaled` in `ShotRunner` fails and the shot fails. The other file stays in the camera, where it can make later captures busy or hang. This was not checked on hardware.

The user wants:

- The RAW goes to the storage backends: the event folder and every upload target.
- The JPEG is used for everything guests see: the shot preview, the collage, the prints and the phone download.
- A camera set to JPEG only keeps working as today.
- An admin option to keep the photos on the camera's memory card instead of deleting them after the download. When it is on, the box also switches the camera to save onto its card on every connect, so the option really leaves a copy behind. Photos must not pile up in the camera's internal RAM. This answers plan 12's open question whether the box should keep deleting photos from the camera.
- RAWs fill the box's disk about ten times faster. When less than 2 GB is left, the guest screen shows a clear warning with the space that is left, so guests can tell the staff. Otherwise nobody notices before photos stop being saved.

## Goals

- One capture brings back the JPEG and, when the camera made one, the RAW.
- The RAW is written next to its JPEG in the event folder, under the same name with the camera's extension, such as `2026-11-14_20-15-03_abc_photo.jpg` and `2026-11-14_20-15-03_abc_photo.CR3`.
- The RAW is queued for every upload target, after its JPEG.
- Every capture leaves the camera with no files waiting, so the next capture starts clean.
- A box setting "keep photos on the camera", shown as a toggle on the admin camera page.
- A low-space warning on the guest screen below 2 GB free.
- The default `capture_timeout` rises from 10 s to 15 s.

## Non-goals

- RAW-only cameras. A capture that brings back no JPEG fails with a message that says the camera must save a JPEG too (see [Calls made](#calls-made)).
- Decoding RAW files, or taking the preview JPEG out of a RAW.
- Guests never get the RAW. The download page lists `.jpg` only (`Libs/Devices/Download/Source/Routes.cpp`, `Pages.cpp`), and that stays.
- Choosing which targets get RAWs. Every target gets everything, as today.
- Upload priority. Each target sends its files in the order they were kept, as today. A RAW can hold up later JPEGs on a slow target, and the user accepts that.
- Skipping RAWs when the disk gets low. They are always written. The warning is the answer.
- Fetching photos from the card later, or a list of what is on the card.
- Handling a full memory card in any special way. A capture that fails because the card is full fails through the existing error and health path.

## Anti-goals

The change has failed, even if the tests pass, if:

- a JPEG-only camera behaves differently than today, or gets slower by more than a short event wait,
- a shot fails or is lost because only its RAW could not be downloaded or written,
- a RAW and its JPEG end up with names that do not match,
- the shot preview or a print ever uses the RAW.

## Constraints

- The time between collage shots is usually 5–10 s. The user accepts that the RAW download (typically 25–50 MB, about 1–2 s over USB) delays the shot preview and the next capture. A camera that is not ready yet is already retried by the busy logic in `GPhoto2Camera::captureOldest()`.
- Nothing may hold many photos in memory. A RAW lives in memory only from its download until storage has written it, one shot at a time. A collage keeps each shot as it arrives (`CollageSession::keepShot`), so its RAWs never pile up. The upload queue holds paths, and `WebDavTarget` streams each file from disk. Both stay that way.
- The session's `capture_timeout` (10 s by default today) covers the whole capture, now including the RAW download. A capture that runs past it loses the JPEG too. The default rises to 15 s. Saved events keep their stored value and can be changed on the event page.
- libgphoto2 is used from one camera thread only (`Device` doc).
- A photo must never be lost (`PhotoStorage` doc). `keep()` cannot fail or be stopped.
- The camera's capture target is a gphoto2 config widget named `capturetarget` on Canon and Nikon. Canon's default is internal RAM. The choice labels differ by camera, such as "Internal RAM" and "Memory card".
- Today the box never sets the capture target.

## Approaches

The device part is the same for all of them: after `gp_camera_capture`, read camera events until the camera reports the capture complete, collect every added file, download each, sort them into JPEG and RAW, and delete them unless the photos stay on the camera.

**A. The capture brings back both files at once (chosen).** `Camera::capture()` completes with a typed result that holds the JPEG and an optional RAW. Sessions keep both through `keep()`. The shot shows up only after both files are downloaded, about 1–2 s later than today with RAW+JPEG. It is the smallest change, and naming, never losing a photo and shutdown keep working as they are.

**B. The JPEG first, the RAW following on its own sender.** The shot shows up as fast as today. A session that ends or is stopped while its RAW is still coming needs new rules so the RAW is not lost, especially at shutdown. That brings back the kind of lifetime logic the recent commits removed.

**C. The camera hands the RAW straight to storage.** Dropped, because the camera does not know the session's photo name, so the RAW could not be paired with its JPEG.

The user picked A and asked for a proper type instead of a `std::pair`, where the RAW can be missing.

## Design

### Core types

In `Libs/Core/Include/Pbox/Core/Camera.hpp` (or a header of its own next to it):

```cpp
/// The RAW a camera saved next to its JPEG, kept for later editing.
struct RawPhoto
{
    EncodedImage bytes;
    /// The camera's own extension without the dot, such as "CR3" or "NEF".
    std::string extension;
};

/// What one capture brings back. The JPEG is always there. The RAW only when the camera is set to RAW+JPEG.
struct CameraPhoto
{
    EncodedImage jpeg;
    std::optional<RawPhoto> raw;
};
```

`CaptureCompletions` and `CaptureSender` complete with `CameraPhoto` instead of `EncodedImage`.

### GPhoto2 device

`GPhoto2::Device::capturePhoto()` returns `CameraPhoto`. `LibGPhoto2Device`:

1. Calls `gp_camera_capture` and remembers the returned path.
2. Calls `gp_camera_wait_for_event` in a loop and collects the path of every `GP_EVENT_FILE_ADDED`, until `GP_EVENT_CAPTURE_COMPLETE` or `GP_EVENT_TIMEOUT`. Paths are collected without duplicates, because some cameras report the returned path again.
3. Downloads every collected file. A file whose MIME type (`gp_file_get_mime_type`) or extension says JPEG becomes `jpeg`, the first other file becomes `raw` with its extension. More files than that are logged and dropped.
4. Deletes every collected file from the camera, unless the photos stay on the camera. A failed delete is logged, as today.
5. Without a JPEG it throws an error that says the camera saved no JPEG and must be set to JPEG or RAW+JPEG. Files are still deleted first (unless they stay), so the camera does not fill up.
6. A RAW whose download fails is logged and left out. The JPEG still comes back.

The device learns whether photos stay on the camera through a new call, such as `Device::keepPhotosOnCamera(bool)`, or a parameter to `capturePhoto`. The builder picks.

### Keeping photos on the camera

- `BoxSettings` gets `bool keep_photos_on_camera{false}`, with JSON and validation like the other box fields.
- `CameraSettings` gets a call such as `setKeepPhotosOnCamera(bool)`. `BoxController` calls it when the box settings load or change, next to `giveCameraItsValues()`. `FakeCamera` accepts and ignores it.
- `GPhoto2Camera` remembers the value. On every connect, and right away when it changes while connected, it writes `capturetarget` to the card when the value is on. It picks the choice that names the card (a case-insensitive match on "card").
- The device skips the deletes only while that write succeeded on the current connection. If the camera has no `capturetarget`, no card choice, or the write fails, the box logs a warning once per connect and deletes the files as if the option were off, so nothing piles up in the camera's RAM. The camera page then shows a short note under the toggle that this camera does not keep the photos.
- When the value is off, the box does not touch the capture target and deletes the files after the download, as today.
- The admin camera page (`Libs/AdminUi/CameraPage.qml`, `CameraPageModel`) gets a toggle with a German label in the style of the page, such as "Fotos auf der Kamera behalten". It saves to the box settings like the other admin box fields do (`AdminBoxModel`).

### Sessions

- `ShotRunner` decodes `CameraPhoto::jpeg` only. `TakenShot::original` becomes a `CameraPhoto`, so the RAW travels with its shot.
- `SessionContext::keep()` takes the RAW as well, and still hands back the JPEG. The rendered collage has no RAW and passes none. The builder picks the shape, for example an extra `std::optional<RawPhoto>` parameter or a `CameraPhoto`.
- `SingleSession` keeps the photo with its RAW. `CollageSession` keeps each `shot-N` with its RAW and the collage without one.

### Storage

- `PhotoStorage::keep()` takes the optional RAW too. `KeptPhoto` still returns the JPEG and its file, so the share page only ever points at the JPEG.
- `EventStorage::write()` picks one free stem for both files. `freeName` must check the JPEG and the RAW name together, so a `_2` goes on both or neither.
- The JPEG is written first. A RAW that cannot be written is logged as an error and does not set `saves_failing_` on its own. Otherwise the JPEG counts as kept as today.
- Both files are queued for every target, the JPEG first. `resend()` already queues every file in `photos/`, so RAWs are included without a change.
- `WebDavTarget` sends `image/jpeg` for `.jpg` and `application/octet-stream` for anything else, instead of always `image/jpeg`.

### Low-space warning

- `PhotoStorage` gets a thread-safe call such as `freeSpace()` that returns the free bytes on the event folder's file system, or nothing when it cannot tell. `EventStorage` measures it with `std::filesystem::space` on the storage thread after every write and at a fixed interval (about 30 s), so a stick that fills from elsewhere is noticed too. It tells its observer when the low state or the shown value changes.
- Below 2 GB (a constant, not a setting) the box puts the free space into what guests see, for example a field in the guest state next to the camera health. The warning also shows while `savesFailing()` is true, because then the disk is most likely full.
- The guest screen shows a clear warning on every screen, including during a session, without covering the photo or the buttons. German text in the style of the guest UI, such as "Speicher fast voll: noch 1,4 GB frei. Bitte sagt dem Personal Bescheid." The space is shown with one decimal in GB.
- The admin status page shows the free space in the event folder's row too. The builder may add the row only when space is low.

### Test doubles

`TestCamera` and `FakeCamera` complete with `CameraPhoto`. `TestCamera` can be told to add a RAW, so the session and storage tests can cover the pair. `FakeDevice` in the GPhoto2 tests can report extra added files and a file without a JPEG.

## Testing

- GPhoto2 unit tests with `FakeDevice`/a fake event source: JPEG only, RAW+JPEG with the RAW as the returned path, RAW+JPEG with the JPEG as the returned path, RAW only (fails, files deleted), RAW download failing (JPEG still delivered), keep-on-camera skips the deletes, capture target written on connect and on change.
- Storage: the pair gets matching names, including on a name clash. Both are queued, the JPEG first. A failed RAW write keeps the JPEG.
- Sessions: a single and a collage session with a RAW keep it under the right part. The collage keeps no RAW.
- WebDAV content type by extension.
- Settings: the new box field reads, writes and validates. The new `capture_timeout` default.
- Low space: a storage with a faked free-space source crosses 2 GB both ways and reports it. The guest state carries it. The guest screen QML shows and hides the warning, also during a session.
- QML: the toggle on the camera page and its note for a camera that cannot keep photos.
- Hand test with a real camera set to RAW+JPEG, with the option on and off: both files in `photos/` and on a WebDAV target, the card holding the files only with the option on, and several shots in a row without a busy hang. `Libs/Devices/GPhoto2/Tests/Hardware.test.cpp` may get a RAW+JPEG case for this.

## Left to the builder

- Whether the new Core types get a header of their own.
- How the device learns that photos stay on the camera.
- The exact shape of the `keep()` parameters.
- The event wait timeout per `gp_camera_wait_for_event` call and in total. It must be long enough for a RAW to be written to the card, and short enough that a JPEG-only capture does not visibly slow down.
- Where exactly the low-space warning sits on the guest screens, and how it looks. It must be hard to miss and must not cover photos or buttons. Use the qt-ui-design skill.
- How the free space travels from storage to the guest state.
- Commit order. Each commit must leave the gates green.

## Calls made

These were not discussed with the user. They are the designer's calls and can be changed:

- A capture without a JPEG fails instead of falling back to the RAW.
- A RAW that fails to download or to write is logged, and the shot goes on with its JPEG.
- RAWs keep the camera's extension as the camera wrote it, upper case included.
- Turning the option off does not switch the capture target back to internal RAM.
- The setting lives in `BoxSettings`, because it is about the camera hardware rather than one event.
- The capture target choice is found by matching "card" in its label.
- If the box cannot switch the camera to its card, it deletes the photos as if the option were off, and the camera page says so.
- The 2 GB limit is a constant. The warning also shows while photos fail to save.
- The free space is checked after every write and about every 30 s.
