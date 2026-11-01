# Phone Download Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Guests take their photo or collage home on their phone. The presentation screen shows a QR code that joins the box's Wi-Fi and one that opens the session's own download page, which the box serves itself.

**Architecture:**
- **The core** gets a `PhotoShare` interface. Each session that keeps a photo gets one page with an unguessable link, and every file the session keeps is added to it.
  - `PhotoStorage::keep` now also says which file it wrote, so the core knows what to share.
  - While the session presents, `GuestState::phone` carries the download link and the Wi-Fi join text.
- **QR codes** are made in the core with nayuki's qrcodegen. The Qt layer only draws them through an image provider.
- **`Libs/Devices/Download`** is a small HTTP server written with `exec::task` coroutines over Boost.Beast and `exec::asio::use_sender`, like the ESPHome client.
  - It runs on its own thread and serves only the files added to a page.
  - It remembers its pages in the event folder, so links still work after a restart.
- **The app** builds the server and the Wi-Fi text from box.json in its own file, so `main` stays free of the backend.

**Tech Stack:** C++26 (GCC 16), stdexec with `exec/asio/use_sender.hpp`, Boost.Asio and Beast 1.91, OpenSSL 3 (`RAND_bytes`), qrcodegen 1.8 (C library from nixpkgs, through pkg-config), Qt 6.12 for the image provider and QML, Catch2 3, Qt Quick Test.

**Spec:** `docs/superpowers/specs/2026-10-31-core-rewrite-design.md`. The relevant sections are:
- "Phone download";
- "Box settings and events" (Wi-Fi name and password, the download address);
- "Guest UI", item 5 (the presentation screen);
- "Concurrency model";
- "Testing" (the download server against a real client).

## Plan series

This is plan 8 of 10. Plans 1–7 are done.
- **Plan 6:** `EventStorage` writes `photos/<name>.jpg` atomically through a `.tmp` file. Its `keep()` changes here to report the file.
- **Plan 9 (admin):**
  - The admin sets the Wi-Fi and the download address, and picks the address from the box's network interfaces.
  - It recreates the server when the event changes.
  - It shows whether the server runs.

## Global Constraints

- No Qt headers, types or link dependency in any library under `Libs/` except `Libs/QtBridge` and `Libs/GuestUi`. `Libs/Devices/Download` is Qt-free.
- C++26 with GCC 16. No C++26 contracts. Reflection stays confined to `Libs/Settings/Source/Json.cpp`.
- One thread owns core state. Core code never locks. The server's network and file I/O run on the server's own thread.
- All async work is owned by an async scope and is stopped and drained on shutdown. No detached threads. A call that hands work to another thread spawns that hop into the scope.
- Guests never see a technical error. A server that cannot start never stops the box. The box then runs without phone download, and the reason goes to the log.
- Every piece of data has one owner. No `std::shared_ptr` for data ownership in public interfaces. An internal one needs a comment saying why. Image data is move-only.
- No nested conditional operators.
- `main.cpp` does not know any device library by name. It only wires what a builder function in the app returns.
- The Wi-Fi password is never logged. It only shows in the join QR code, which is what it is for.
- Comments explain intent, are real and easy sentences, are short, and never join sentences with `;`. Doc comments use Doxygen syntax.
- Commit messages follow Conventional Commits and carry no Claude co-author or attribution line.
- Every new library has its tests in `Tests/` next to it, named `<Name>.test.cpp`, run through CTest and `nix flake check`. No test depends on a path that exists only on one machine.
- Builds on this machine run with at most 4 parallel jobs (`-j 4`, `--option cores 6 --max-jobs 1`).

### Rules decided for this plan

- **Settings** (box.json):
  - `"wifi": {"ssid": "Photobox", "password": "…"}`. An empty password means an open network.
  - `"phone_download": {"address": "http://192.168.4.1:8080", "port": 8080}`. `port` is where the server listens. `address` is what the QR code points at. They differ when a router forwards the port.
- **What guests see:**
  - The "To your phone" block shows only when phone download is set up and the session kept at least one file.
  - With Wi-Fi set up, it shows two numbered codes: "1" joins the Wi-Fi and "2" opens the page.
  - Without Wi-Fi, it shows the page's code alone, without a number.
  - **This differs from the spec,** which hides the block without Wi-Fi. A box on the venue's own Wi-Fi still lets guests download that way. The user confirms it at plan review.
- **The Wi-Fi join text:**
  - It follows the common `WIFI:` format: `WIFI:T:WPA;S:<ssid>;P:<password>;;`, or `WIFI:T:nopass;S:<ssid>;;` for an open network.
  - `\`, `;`, `,`, `:` and `"` in the name or the password are escaped with `\`.
  - `T:WPA` also covers WPA2 and WPA3 transition networks on current phones.
- **Pages and links:**
  - A page id is 16 bytes from OpenSSL's `RAND_bytes`, written as 32 lowercase hex digits.
  - Its link is `<address>/d/<id>/`, which is also the text of the download QR.
  - One page per session run, created on the first file the session keeps.
  - A page lists its files with the newest first, then the rest in the order they were kept. A collage then comes first and its shots follow in order, because a collage is kept after its shots.
- **Routes**, all `GET` or `HEAD`:
  - `/d/<id>/` gives the page as HTML. `/d/<id>` without the slash redirects there with a 308.
  - `/d/<id>/<n>.jpg` gives the n-th file of the page, counted from 1 in the page's order. It is shown inline.
  - `/d/<id>/<n>.jpg?save` gives the same file as an attachment under its own file name.
  - **Everything else is 404 with the same short page,** including an unknown id, a file number out of range, a file that is gone from the disk, and `/`. Nothing tells a guessed id from a wrong path.
  - Other methods give 405.
- **What is served:**
  - Only files added to a page.
  - Only names of the form `photos/<name>.jpg`, where `<name>` uses letters, digits, `-` and `_`. Anything else is refused when it is added or loaded, so `.jpg.tmp` files and paths with `..` never get out.
  - A request path never becomes a file path. Only the page's own list does.
- **Response headers:**
  - Pages: `Content-Type: text/html; charset=utf-8`, `Cache-Control: no-store`, `Referrer-Policy: no-referrer` (so the link never leaks to another site), and `X-Robots-Tag: noindex`.
  - Photos: `Content-Type: image/jpeg` and `Cache-Control: private, max-age=86400`.
- **The page itself:**
  - Plain HTML with a small inline style, no scripts and nothing loaded from elsewhere. The box's network may have no internet.
  - Each photo is an `<img loading="lazy">` with a "save" link under it.
  - Texts come from `DownloadTexts`, with German defaults like the guest UI's. All text and file names are HTML-escaped.
- **Memory of pages:**
  - Every added file is appended as `<id>\t<file>` to `downloads.txt` in the event folder, and flushed.
  - At start, the server reads the file back. Lines that do not parse are skipped, so a line cut short by a power cut costs one photo at most.
  - The file is only ever appended to, so an unreadable file is never overwritten.
- **Connections:**
  - Keep-alive is supported, because a phone fetches the page and its photos over one connection.
  - At most `max_connections` (default 16) are served at once. One more is accepted and closed at once.
  - A connection that sends or reads nothing for `idle_timeout` (default 15 s) is closed. That covers a phone that walks away mid-download.
  - Request headers are capped at 8 KiB, and a request with a body is refused with 413.
  - The server listens on `0.0.0.0` (IPv4), which is what a hotspot hands out.
- **Start:** a port that cannot be bound makes the server's constructor throw. The app logs the reason and runs without phone download.

## Review Focus

1. **A guest scans the code after the screen moved on, hours later, or after the box restarted.** Expected: the page still lists their photos. Tests in Task 4.
2. **A guest edits the link:** another id, `..`, `%2e%2e`, a number out of range, `/photos/…`, or `/`. Expected: the same 404, never another guest's photo or a file listing. Tests in Task 4.
3. **Several phones download big originals at once, and one walks out of Wi-Fi range mid-file.** Expected: the others are served, the stalled connection closes after `idle_timeout`, and shutdown completes promptly. Tests in Task 4.
4. **A photo could not be written, storage is off, or phone download is off.** Expected: no phone block and no page with a broken image. A session that kept some of its files shares those. Tests in Task 3.
5. **A Wi-Fi name or password with `;`, `,`, `:`, `\` or `"`.** Expected: the join text escapes them, so the phone joins the right network. Tests in Task 1.

---

### Task 1: QR codes in the core

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/QrCode.hpp`, `Libs/Core/Source/QrCode.cpp`
- Modify: `Libs/Core/CMakeLists.txt`, `CMakeLists.txt` (`pkg_check_modules(qrcodegen REQUIRED IMPORTED_TARGET qrcodegen)`), `Nix/photobox.nix` (`qrcodegen` in `buildInputs`)
- Test: `Libs/Core/Tests/QrCode.test.cpp`

**Interfaces:**
- Produces (namespace `Pbox`):
  - `struct QrCode { int size{0}; std::vector<std::uint8_t> modules; bool dark(int x, int y) const noexcept; bool operator==(const QrCode &) const = default; };`, where `modules` holds `size * size` entries, row by row, 1 for dark.
  - `std::optional<QrCode> encodeQr(std::string_view text);` encodes in byte mode with error correction Medium, boosted when that still fits. It is empty when the text is too long for any QR version.
  - `std::string wifiJoinText(std::string_view ssid, std::string_view password);` follows the rules above.

- [ ] **Step 1: Write the failing tests** in `QrCode.test.cpp`:
  - `"a short text fits the smallest code"`: `encodeQr("HELLO")` has `size == 21`. The three finder corners `(0,0)`, `(20,0)` and `(0,20)` are dark, and `(7,7)` is light.
  - `"a download link gives a square code"`: `encodeQr("http://192.168.4.1:8080/d/" + 32 hex digits + "/")` is set, its `size` is between 25 and 41, and `modules.size() == size * size`.
  - `"too long a text gives no code"`: `encodeQr(std::string(3000, 'x'))` is empty.
  - `"open and protected Wi-Fi"`:
    - `wifiJoinText("Photobox", "") == "WIFI:T:nopass;S:Photobox;;"`;
    - `wifiJoinText("Photobox", "geheim123") == "WIFI:T:WPA;S:Photobox;P:geheim123;;"`.
  - `"special characters are escaped"`: `wifiJoinText(R"(a;b,c:d\e"f)", "p;w") == R"(WIFI:T:WPA;S:a\;b\,c\:d\\e\"f;P:p\;w;;)"`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target CoreTests -j 4`. Expected: compile errors, because `QrCode.hpp` does not exist.
- [ ] **Step 3: Implement.**
  - **The library:** `qrcodegen_encodeText` needs a NUL-terminated copy of the text, and two buffers of `qrcodegen_BUFFER_LEN_MAX` bytes each. Pass versions `qrcodegen_VERSION_MIN` to `qrcodegen_VERSION_MAX`, `qrcodegen_Mask_AUTO` and `boostEcl = true`.
  - **Nix:** add `qrcodegen` to `buildInputs` in `Nix/photobox.nix`. It ships a static library and `qrcodegen.pc`.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R CoreTests`. Expected: all pass. Also run `nix flake check --option cores 6 --max-jobs 1`, because the dependency is new.
- [ ] **Step 5: Commit** `feat(core): make QR codes and Wi-Fi join texts`.

---

### Task 2: Wi-Fi and phone download in the settings

**Files:**
- Modify: `Libs/Settings/Include/Pbox/Settings/Settings.hpp`, `Libs/Settings/Source/Validation.cpp`, `Libs/Settings/CMakeLists.txt` (link `Photobox::Net`), `Documentation/settings.md`
- Test: `Libs/Settings/Tests/Json.test.cpp`, `Libs/Settings/Tests/Validation.test.cpp`

**Interfaces:**
- Consumes: `parseHttpUrl()` from `Pbox/Net/Url.hpp` (plan 7).
- Produces (namespace `Pbox`):
  - `struct WifiSettings { std::string ssid; std::string password; bool operator==(const WifiSettings &) const = default; };`
  - `struct PhoneDownloadSettings { std::string address; int port{8080}; bool operator==(const PhoneDownloadSettings &) const = default; };`
  - `BoxSettings` gains `std::optional<WifiSettings> wifi{};` and `std::optional<PhoneDownloadSettings> phone_download{};` after `esphome`.

- [ ] **Step 1: Write the failing tests.**
  - `Json.test.cpp`:
    - `"Wi-Fi and phone download round-trip"`: `{"Photobox", "geheim123"}` and `{"http://192.168.4.1:8080", 8080}` read back equal.
    - `"plan 7 files have neither"`: both are empty.
  - `Validation.test.cpp`:
    - `"a Wi-Fi needs a name"`:
      - An empty `ssid` gives `wifi.ssid` with `"must not be empty"`.
      - 33 bytes give `"may be at most 32 bytes long"`.
    - `"a Wi-Fi password fits WPA"`:
      - `"kurz"` gives `wifi.password` with `"must be empty or 8 to 63 characters long"`.
      - `""` and an 8-character password give no problem.
    - `"the download address is plain http without a path"`:
      - `"https://box"` and `"box:8080"` give `phone_download.address` with `"must start with http://"`.
      - `"http://box/fotos"` gives `"must not have a path"`.
      - `"http://192.168.4.1:8080"` gives no problem.
    - `"the download port is a real port"`: `0` and `70000` give `phone_download.port` with `"must be between 1 and 65535"`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target Settings2Tests -j 4`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - The address check uses `parseHttpUrl` and then requires `not tls` and an empty `base_path`.
  - `Documentation/settings.md` gets a "Phone download" section after "ESPHome devices". It covers:
    - both fields, with an example;
    - what guests see, with and without Wi-Fi;
    - that `address` is what phones open, so it must be the box's address on the guests' network;
    - that the Wi-Fi password is shown to guests on purpose, in the join code.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R Settings2Tests`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(settings): describe the Wi-Fi and phone download`.

---

### Task 3: Shared pages in the core

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/PhotoShare.hpp`, `Libs/TestSupport/Include/Pbox/Testing/TestShare.hpp`, `Libs/TestSupport/Source/TestShare.cpp`
- Modify:
  - `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp`, `Libs/Core/Include/Pbox/Core/GuestState.hpp`, `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`;
  - `Libs/Storage/Source/EventStorage.cpp`, `Libs/TestSupport/Source/TestStorage.cpp`, `Libs/TestSupport/Include/Pbox/Testing/TestStorage.hpp`, `Libs/TestSupport/CMakeLists.txt`.
- Test: `Libs/Core/Tests/Photobox.test.cpp`, `Libs/Storage/Tests/EventStorage.test.cpp`

**Interfaces:**
- Produces (namespace `Pbox`):
  - In `PhotoStorage.hpp`:
    - `struct KeptPhoto { EncodedImage image; std::optional<std::string> file; };`
      - `file` is relative to the event folder, such as `"photos/2026-11-14_20-15-03_single_photo.jpg"`.
      - It is empty when the photo could not be written.
    - `KeepSender` now completes with `set_value_t(KeptPhoto)`.
  - `PhotoShare.hpp`:
    ```cpp
    /// A page guests open on their phone, and the link its QR code holds.
    struct SharePage
    {
        std::string id;
        std::string url;
        bool operator==(const SharePage &) const = default;
    };

    /// Hands guests their photos. Every call is fast and safe from any thread.
    class PhotoShare
    {
      public:
        // copy and move deleted, virtual destructor, as in Printer
        /// A new page with no files yet, under an unguessable link.
        virtual SharePage newPage() = 0;
        /// Adds a kept file, relative to the event folder, to the page.
        virtual void add(const std::string &page_id, std::string file) = 0;
        /// Must complete before the share is destroyed. No other call is allowed afterwards.
        virtual ShutdownSender shutdown() = 0;
    };
    ```
  - In `GuestState.hpp`:
    - `struct PhoneOffer { std::string download_url; std::string wifi_join; bool operator==(const PhoneOffer &) const = default; };`. `wifi_join` is empty without Wi-Fi.
    - `GuestState` gains `std::optional<PhoneOffer> phone{};` after `session`.
  - `PhotoboxDevices` gains `PhotoShare *share{nullptr};` after `storage`.
  - `PhotoboxConfig` gains `std::string wifi_join{};` after `buzzers`.
  - `Pbox::Testing::TestShare : PhotoShare`:
    - `pages()` gives the `SharePage`s made, and `files(id)` the files added to one.
    - Ids are `"page-1"`, `"page-2"` and so on, and urls are `"http://box/d/page-1/"`.
- **Rules:**
  - The session host makes its page on the first keep that returns a `file`, and adds every later file to the same page.
  - A keep without a file adds nothing.
  - `GuestState::phone` is set while the screen is `Presentation` of the running session and its page has a file. It is reset in every other state.
  - A session that ended keeps its page, but the box no longer shows it.
  - Sessions still get an `EncodedImage` back from `SessionContext::keep`, so `Libs/Sessions` does not change.

- [ ] **Step 1: Write the failing tests** in `Photobox.test.cpp`, using a `ProbeBox` with a `TestShare` and `wifi_join = "WIFI:T:nopass;S:Photobox;;"`:
  - `"a presented photo offers its download"`:
    - A single session runs to `Presentation`.
    - Then `state.phone == PhoneOffer{"http://box/d/page-1/", "WIFI:T:nopass;S:Photobox;;"}`.
    - `share.files("page-1")` holds the one file `TestStorage` reported.
  - `"a collage shares its shots and the collage on one page"`: a two-shot collage gives one page with three files, in the order kept.
  - `"no download without a written photo"`:
    - With `TestStorage` failing writes, `phone` stays empty and no page is made.
    - Without storage, or without a share, `phone` stays empty too.
  - `"the offer ends with the presentation"`: back to `Idle`, `phone` is empty. The next session gets `"page-2"`.
  - `"another session's start hides the offer"`: after another buzzer's press makes the presenting session make way, `phone` is empty.
  - In `EventStorage.test.cpp`, `"a kept photo reports its file"`:
    - `file == "photos/" + photoFileName(name)`.
    - On an unwritable folder, `file` is empty and the image still comes back.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target CoreTests StorageTests -j 4`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - **`EventStorage::write`** already returns the file. `keep` hands it on in `KeptPhoto`.
  - **`TestStorage`** reports `"photos/<session_id>_<part>.jpg"`, or nothing once `failWrites()` is set.
  - **The session host** awaits the keep. The task resumes on the core, so the host may update its page there without a lock.
  - **`Photobox::publish()`** fills `phone` from the running host.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R "CoreTests|StorageTests|SessionsTests"`. Expected: all pass, including every earlier storage test.
- [ ] **Step 5: Commit** `feat(core): share each session's photos on a page of its own`.

---

### Task 4: The download server

**Files:**
- Create:
  - `Libs/Devices/Download/CMakeLists.txt`;
  - `Libs/Devices/Download/Include/Pbox/Devices/Download/DownloadServer.hpp`;
  - `Libs/Devices/Download/Source/DownloadServer.cpp`;
  - `Libs/Devices/Download/Source/Pages.hpp`, `Libs/Devices/Download/Source/Pages.cpp`: the page table, its file and the HTML;
  - `Libs/Devices/Download/Source/Routes.hpp`, `Libs/Devices/Download/Source/Routes.cpp`: a request target to an answer, with no I/O.
- Modify: `Libs/Devices/CMakeLists.txt`
- Test: `Libs/Devices/Download/Tests/Pages.test.cpp`, `Libs/Devices/Download/Tests/Routes.test.cpp`, `Libs/Devices/Download/Tests/DownloadServer.test.cpp`, `Libs/Devices/Download/Tests/HttpClient.hpp`

**Interfaces:**
- Consumes: `PhotoShare`, `SharePage` and `ShutdownSender` (Task 3), and `Photobox::Net`'s `describeFailure()`.
- Produces (namespace `Pbox`):
  - Options:
    ```cpp
    /// What the page says to guests. The defaults are German, like the guest screens.
    struct DownloadTexts
    {
        std::string title{"Deine Fotos"};
        std::string save{"Speichern"};
        std::string not_found{"Diese Seite gibt es nicht. Scanne den Code an der Fotobox noch einmal."};
    };

    struct DownloadServerOptions
    {
        std::filesystem::path event_folder;
        /// What phones open, such as "http://192.168.4.1:8080", without a trailing "/".
        std::string address;
        unsigned short port{8080};
        std::size_t max_connections{16};
        std::chrono::milliseconds idle_timeout{15'000};
        DownloadTexts texts{};
    };
    ```
  - `class DownloadServer final : public PhotoShare`, with a pimpl:
    - Its constructor binds `0.0.0.0:<port>` and starts serving. It throws `std::system_error` when the port cannot be bound.
    - `unsigned short port() const noexcept` gives the bound port, so tests can pass `port = 0`.
    - The destructor terminates unless `shutdown()` completed, as in plan 7.
- **Internals the tests use** (namespace `Pbox::Download`):
  - `class Pages`:
    - `Pages(std::filesystem::path event_folder)` loads `downloads.txt`.
    - `bool add(const std::string &id, std::string file)` refuses unsafe names and appends a line.
    - `std::optional<std::vector<std::string>> files(const std::string &id) const` gives the files in page order.
  - `std::string pageHtml(const std::string &id, std::span<const std::string> files, const DownloadTexts &texts)`.
  - `bool isSafePhoto(std::string_view file)`.
  - `struct Answer { enum class Kind { Page, Photo, Redirect, NotFound, MethodNotAllowed } kind; std::string page_id; std::size_t photo{0}; bool save{false}; };`
  - `Answer route(http::verb method, std::string_view target)`. It only reads the path, and it never touches the disk.

- [ ] **Step 1: Write the failing tests.**
  - `Routes.test.cpp`:
    - `"page and photo routes"`:
      - `/d/<id>/` gives Page.
      - `/d/<id>` gives Redirect.
      - `/d/<id>/2.jpg` gives Photo 2.
      - `/d/<id>/2.jpg?save` gives Photo 2 with `save`.
    - `"everything else is not found"`: each of these gives NotFound:
      - `/`, `/d/`, `/d/<id>/0.jpg`, `/d/<id>/x.jpg`;
      - `/d/<id>/../<other>/1.jpg`, `/d/%2e%2e/1.jpg`;
      - `/photos/a.jpg`, `/d/<31 hex>/`, `/d/<id in capitals>/`.
    - `"only GET and HEAD"`: `POST /d/<id>/` gives MethodNotAllowed.
  - `Pages.test.cpp`:
    - `"files are listed newest first, then in order"`: adding `shot-1`, `shot-2` and `collage` lists `collage`, `shot-1`, `shot-2`.
    - `"pages survive a restart"`: a second `Pages` on the same folder lists the same files.
    - `"unsafe names are refused"`:
      - `photos/a.jpg.tmp`, `photos/../box.json`, `/etc/passwd`, `photos/sub/a.jpg` and `photos/a b.jpg` are refused;
      - `photos/2026-11-14_20-15-03_single_photo.jpg` is taken.
    - `"a broken line costs only itself"`: a `downloads.txt` holding a cut-off last line and a line with a bad id loads every good line.
    - `"the page escapes and links its photos"`:
      - `pageHtml` with the title `<b>` contains `&lt;b&gt;`;
      - it holds one `<img` per file, `src="/d/<id>/1.jpg"` and `href="/d/<id>/1.jpg?save"`;
      - it has no `<script`.
  - `DownloadServer.test.cpp`. Each test runs a server on port 0 in a `TempDir`, with real photo files, behind a rig that always shuts it down. `HttpClient.hpp` is a small blocking Beast client.
    - `"a guest gets the page and the photo"`:
      - The page is 200 with `text/html` and `no-store`.
      - The photo is 200 with `image/jpeg` and the exact file bytes.
      - `?save` adds `Content-Disposition: attachment; filename="<name>.jpg"`.
    - `"an unknown page and a deleted file look alike"`: both give 404, with the same body.
    - `"keep-alive serves the page and two photos on one connection"`.
    - `"a link works after a restart"`: shut down, start a new server on the same folder, and the page is still 200.
    - `"a stalled phone is dropped and others are served"`:
      - With `idle_timeout = 300ms`, one client sends half a request.
      - A second client gets its page meanwhile.
      - The first connection is closed within 2 s.
    - `"too many phones at once"`: with `max_connections = 2`, a third connection is closed while two stay open.
    - `"a body is refused"`: a GET with `Content-Length: 10` gives 413.
    - `"shutdown completes with connections open"`: two idle keep-alive clients are connected, and shutdown finishes within 1 s.
    - `"a taken port throws"`: a second server on the first one's port throws `std::system_error`.
    - `"newPage gives unguessable links"`:
      - 1000 ids are unique, 32 lowercase hex digits each.
      - `url == address + "/d/" + id + "/"`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target DownloadTests -j 4`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - **Threads and scope:**
    - The server owns an `exec::asio::asio_thread_pool{1}` and an `async_scope`.
    - The accept loop and each connection are `exec::task`s spawned into the scope.
    - `newPage()` makes the id at once. `add()` spawns the hop to the server thread into the scope, as plan 7's `EspHomeClient::post` does.
  - **Reading requests:** `http::request_parser<http::empty_body>` with `header_limit(8 * 1024)`. A body is refused with 413 before it is read.
  - **Timeouts:** `beast::tcp_stream::expires_after(idle_timeout)` before every read and every write.
  - **Sending photos:** `http::file_body`. A HEAD request gets the same headers without the body.
  - **The page:** `pageHtml` lists only files that still exist on the disk.
  - **Logging:**
    - Log one INFO line at start: "Phone download at <address>, listening on port <port>".
    - Log failures in short form with `describeFailure`.
    - Never log the page ids, because a log line must not be a way into a guest's photos.
- [ ] **Step 4: Run tests.**
  - Run `ctest --preset developer -R DownloadTests` and `ctest --preset tsan -R DownloadTests --repeat until-fail:3`. Expected: all pass, with no tsan reports.
- [ ] **Step 5: Commit** `feat(devices): serve each session's photos to phones`.

---

### Task 5: QR codes on the presentation screen

**Files:**
- Create:
  - `Libs/QtBridge/Include/Pbox/Ui/QrImageProvider.hpp`, `Libs/QtBridge/Source/QrImageProvider.cpp`;
  - `Libs/GuestUi/PhoneBlock.qml`, `Libs/GuestUi/Tests/tst_PhoneBlock.qml`;
  - `Apps/Photobox/PhoneDownload.hpp`, `Apps/Photobox/PhoneDownload.cpp`.
- Modify:
  - `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, `Libs/QtBridge/Source/GuestViewModel.cpp`, `Libs/QtBridge/CMakeLists.txt`;
  - `Libs/GuestUi/GuestWindow.qml`, `Libs/GuestUi/CMakeLists.txt`;
  - `Apps/Photobox/main.cpp`, `Apps/Photobox/CMakeLists.txt`, `Apps/Photobox/Tests/ExpectStartWithBrokenSettings.cmake`.
- Test: `Libs/QtBridge/Tests/GuestViewModel.test.cpp`, `Libs/QtBridge/Tests/QrImageProvider.test.cpp`

**Interfaces:**
- Consumes: `encodeQr`/`wifiJoinText` (Task 1), the settings (Task 2), `GuestState::phone` and `PhotoShare` (Task 3), and `DownloadServer` (Task 4).
- Produces:
  - `Pbox::Ui::QrImageProvider : QQuickImageProvider`:
    - It is registered as `"qr"`.
    - The image id is the text, encoded as base64url without padding (`QByteArray::toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)`).
    - It draws one pixel per module, with a light border of 4 modules on every side, as `QImage::Format_Grayscale8`.
    - A text that does not fit gives a null image.
  - `static QString QrImageProvider::source(const QString &text)` gives the matching `"image://qr/<id>"`.
  - `GuestViewModel` gains:
    - `Q_PROPERTY(bool phoneOffered …)`;
    - `Q_PROPERTY(QString wifiQrSource …)`, empty without Wi-Fi;
    - `Q_PROPERTY(QString downloadQrSource …)`;
    - `Q_PROPERTY(QString downloadUrl …)`.
    - Each has its own `…Changed` signal, emitted only on a change.
  - `PhoneBlock.qml`:
    - Properties `wifiSource`, `downloadSource` and `downloadUrl`.
    - With both codes: the heading `qsTr("Auf dein Handy")`, then "1" with `qsTr("WLAN verbinden")`, then "2" with `qsTr("Fotos öffnen")`.
    - With only the download: that code and its label, without a number.
    - The `downloadUrl` is shown small under its code, for phones that cannot scan.
    - Every `Image` has `smooth: false`, so the codes stay sharp.
  - In the app:
    - `struct PhoneDownload { std::unique_ptr<PhotoShare> share; std::string wifi_join; };`
    - `PhoneDownload makePhoneDownload(const BoxSettings &box, const std::filesystem::path &event_folder);`
      - It gives no share without `phone_download`, or when the server throws, with a logged reason.
      - It gives `wifi_join` only when `wifi` is set.

- [ ] **Step 1: Write the failing tests.**
  - `QrImageProvider.test.cpp`:
    - `"a code is drawn with its border"`: `"HELLO"` gives a 29×29 image. Pixel (0,0) is white, (4,4) is black (the finder's corner), and (11,11) is white.
    - `"the source round-trips the text"`: a source made from `"WIFI:T:WPA;S:a\;b;P:x;;"` draws the same image as `encodeQr` of that text.
  - `GuestViewModel.test.cpp`, `"the phone offer reaches QML"`:
    - A state with `phone = {"http://box/d/page-1/", "WIFI:T:nopass;S:Photobox;;"}` sets `phoneOffered`, both sources and `downloadUrl`, each signal once.
    - A state with an empty `wifi_join` leaves `wifiQrSource` empty.
    - Back to idle clears everything.
  - `tst_PhoneBlock.qml`:
    - `"two numbered codes with Wi-Fi"`: both images are visible and the labels "1" and "2" exist.
    - `"one plain code without Wi-Fi"`: one image, and no number label is visible.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target QtBridgeTests GuestUiTests -j 4`. Expected: compile errors, or the QML test reports that `PhoneBlock` is unknown.
- [ ] **Step 3: Implement.**
  - **`GuestWindow.qml`:**
    - The right column holds `PrintBlock` above `PhoneBlock`.
    - Each shows when it applies.
    - The photo takes two thirds of the width when either block shows.
  - **`main.cpp`:**
    1. `auto phone = makePhoneDownload(settings.box(), event_folder);`
    2. `prepared.config.wifi_join = std::move(phone.wifi_join);`
    3. Pass `.share = phone.share.get()` in `PhotoboxDevices`.
    4. Register `QrImageProvider`.
    5. Shut the share down after the box, together with the storage.
  - **App test mode `phone`:**
    - Add it to the CMake mode loop and to the `set_tests_properties` list.
    - box.json gets `"wifi": {"ssid": "Photobox", "password": "geheim123"}` and `"phone_download": {"address": "http://127.0.0.1:18473", "port": 18473}`.
    - Expected: the app starts and quits with exit code 0.
    - The output holds `Phone download at http://127.0.0.1:18473` and no `geheim123`.
- [ ] **Step 4: Run tests.**
  - Run `ctest --preset developer -j 6`. Expected: all pass.
  - Run the app once by hand with `--camera fake` and a phone_download address, finish a session, and open the shown link with `curl`. Expected: the page lists the photo.
- [ ] **Step 5: Commit** `feat(app): show phone download codes on the presentation screen`.

---

## Hand test (with the user)

1. Set up a hotspot (or join the box to a test Wi-Fi) and set `wifi` and `phone_download` in box.json.
2. Take a photo and a collage.
3. Scan code 1 with a phone. Expected: it joins the Wi-Fi.
4. Scan code 2. Expected: the page shows the result first, and "Speichern" saves it.
5. Restart the app and open the same link again. Expected: it still works.
