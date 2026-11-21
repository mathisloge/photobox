# Settings folder

The box keeps everything it needs in one folder. By default this is the
application data folder of the user running the box. `--data <folder>` picks
another one, for example a USB stick.

```
<folder>/
  box.json              settings that belong to the hardware
  events/
    <event id>/
      event.json        settings of one occasion
      templates/        the event's collage templates
      fonts/            the event's fonts
      photos/           every photo and collage of the event
      uploads.txt       copies still waiting for a storage target
      downloads.txt     every phone download page and its photos
```

The event folder is the only copy of the photos, because the box removes each
photo from the camera once it has it. If a photo cannot be saved, for example
because the disk is full or the USB stick is gone, guests still see and print
it, and the admin's status page shows a red row until a save works again. Check
that page during an event.

The files can be edited by hand while the box is stopped. The box does not
watch them while it runs. A file that has a mistake is never overwritten on
its own. The box runs on default settings for that part, writes the problem to
the log with its line or field, and keeps the file until it is fixed or saved
from the admin menu.

## box.json

| Field            | Meaning                                                  |
|------------------|----------------------------------------------------------|
| `current_event`  | The folder name of the event guests see.                 |
| `developer_mode` | `true` runs the fake camera, so the box works without one. `--camera` overrides it. |
| `printer`        | The printer for prints, see [Printer](#printer). Left out or `null`, no session offers prints. |
| `storage`        | Where photos are copied besides the event folder, see [Storage](#storage). |
| `esphome`        | The buzzers and the camera's light ring, see [ESPHome devices](#esphome-devices). |
| `wifi`           | The Wi-Fi guests join to reach the box, see [Phone download](#phone-download). |
| `phone_download` | Where guests open their photos on their phone, see [Phone download](#phone-download). |
| `admin_pin`      | The digits that open the admin menu, 4 to 8 of them, see [Admin menu](#admin-menu). Empty opens it without asking. |
| `keep_photos_on_camera` | `true` leaves every photo on the camera's memory card too, as a second copy. Cameras without a card ignore it. Default `false`. |

### Printer

The printer is set up once with CUPS's own tools. box.json only names it:

```json
"printer": {"destination": "Canon_SELPHY_CP1500",
            "options": {"media": "4x6.Borderless"}}
```

| Field         | Meaning                                                            |
|---------------|--------------------------------------------------------------------|
| `destination` | A CUPS queue name, as `lpstat -e` lists it. An address such as `"ipp://drucker.local/ipp/print"` prints to a network printer that CUPS does not know. |
| `options`     | CUPS options sent with every print. `lpoptions -p <name> -l` lists what the printer offers, such as paper sizes. |

A printer that is off, out of paper or unreachable never stops the box, and
the problem goes to the log. While a session of the event prints, guests are
also asked on screen to tell the staff when the printer has no paper or
another problem. The storage strip works the same way, when the disk is almost
full or photos are no longer saved. Behind a CUPS queue, CUPS keeps the
prints until the printer is ready. An `ipp://` address has nothing in
between, so prints sent while that printer is off are lost. Set up a CUPS
queue for a printer that may be switched off during the event.

What guests see after a photo or collage depends on the session's `print`:

- **`"off"`:** the result only, until the next round.
- **`"on_request"`:** a print block next to the result. Each tap adds a
  copy, up to `max_copies`. The copies print once nobody adds another for
  `print_confirm_delay` seconds, or at once when the maximum is reached.
- **`"always"`:** the same block, starting with one copy already counted, so
  one copy prints unless guests add more.

Copies that were counted always print, even when the next guest starts a
new session right away. A single photo prints the camera's own picture. A
collage prints the finished collage.

### Storage

Every photo and collage is saved in the `photos` folder of its event before
guests see it. That folder is the one that counts. The targets in `storage`
get a copy in the background:

```json
"storage": [{"id": "cloud",
             "webdav": {"url": "https://cloud.example.org/remote.php/dav/files/anna/Photobox",
                        "user": "anna",
                        "password": "xxxxx-xxxxx-xxxxx-xxxxx-xxxxx"}}]
```

| Field             | Meaning                                                          |
|-------------------|------------------------------------------------------------------|
| `id`              | A short name using a–z, 0–9, `-` and `_`. Keep it while uploads are waiting. |
| `webdav.url`      | The full address of a WebDAV folder. For Nextcloud it is `https://<server>/remote.php/dav/files/<user>/<folder>`. |
| `webdav.user`     | The user name.                                                   |
| `webdav.password` | The password. For Nextcloud, create an app password under Settings → Security → Devices & sessions instead of using your own. |

The folder in the address must exist. The box creates one folder per event in
it. The password is stored as plain text in box.json, which is why an app
password that can be revoked on its own is the better choice.

Uploads that fail wait in `uploads.txt` in the event folder and are tried
again, first after 10 seconds and then less often, up to every 10 minutes.
They survive a restart. A target that is offline never holds up guests or the
other targets. Uploads for a target that is missing from box.json, for
example after a typo, stay in `uploads.txt` and go out once it is back.

What is saved, and where:

- **Names:** each photo is named after its session's start time, the session
  and the part, such as `2026-11-14_20-15-03_single_photo.jpg`. A collage saves
  each photo as `…_shot-1.jpg`, `…_shot-2.jpg` and so on, and the finished
  collage as `…_collage.jpg`.
- **On the target:** every event gets its own folder, named after the event's
  folder, such as `mein-event`.
- **https:** the box trusts the certificates of the system. A NAS with a
  self-signed certificate can only be reached over `http` for now.

### ESPHome devices

Buzzers and the light ring around the camera run ESPHome. The box reaches
each one over its own web server:

```json
"esphome": [{"id": "button-1", "kind": "buzzer", "url": "http://photobox-trigger-1.local"},
            {"id": "ring", "kind": "camera_light", "url": "http://photobox-camera.local"}]
```

| Field  | Meaning                                                             |
|--------|---------------------------------------------------------------------|
| `id`   | A short name using a–z, 0–9, `-` and `_`. Sessions name their buzzers by it. |
| `kind` | `"buzzer"` for a button with its light, flashed from `EspHome/photobox-trigger-c3.yaml` or `EspHome/photobox-trigger-c6.yaml`, depending on the board. `"camera_light"` for the ring around the lens, flashed from `EspHome/photobox-camera.yaml`. |
| `url`  | The device's address, `http://` followed by its name or IP address. |

A session lists the buzzers that start it in `triggers`, for example
`"triggers": ["button-1"]` in event.json. A buzzer starts at most one session.
A buzzer that no session lists stays dark, and its presses do nothing.
A buzzer that is offline never stops the box. It reconnects on its own.

The devices need the YAML from this repository flashed with ESPHome 2026.1.3
or newer. Older firmware sends presses, but its lights do not follow the
box, because it names its entities the old way.

What guests see on a buzzer's light:

- **Twinkling:** pressing it starts its session.
- **Rainbow:** its session is taking photos. In a collage that waits for
  the next press, pressing it takes the next photo.
- **Slow pulse:** pressing it adds a copy to the print.
- **Off:** pressing it does nothing right now, for example while another
  session takes photos or after the copies were sent.

The ring around the lens is off between photos. A dot runs around it during
the countdown, and it pulses fast while the camera takes the photo, so guests
look at the lens until the photo is done.

### Phone download

Guests can take their photo or collage home on their phone. The box serves
each session's photos on a page of its own, under a link nobody can guess:

```json
"wifi": {"ssid": "Photobox", "password": "geheim123"},
"phone_download": {"address": "http://192.168.4.1:8080", "port": 8080}
```

| Field                    | Meaning                                                      |
|--------------------------|--------------------------------------------------------------|
| `wifi.ssid`              | The network's name, at most 32 bytes.                        |
| `wifi.password`          | Empty for an open network, or 8 to 63 printable ASCII characters for WPA. |
| `phone_download.address` | What phones open: `http://`, then the box's IPv4 address or name, and `:<port>` unless it is 80. No path and no trailing `/`. |
| `phone_download.port`    | Where the box listens, 1 to 65535. It differs from the address's port only when a router forwards it. The box runs as a normal user, so a port below 1024, such as 80, needs a router that forwards it. |

`address` must be the box's address on the network the guests are on. The box
cannot tell which of its networks that is, so it never guesses. Many phones
cannot look up `.local` names, so a fixed IPv4 address is the safe choice.

The box does not create the Wi-Fi. Set up the hotspot or router yourself and
enter the same name and password here. Anyone who joins can reach every device
on that network, the buzzers and the light ring too, so use a network meant
for the box and never a private one.

What guests see next to the finished photo:

- With both set up, two numbered codes: **1** joins the Wi-Fi and **2** opens
  the session's page.
- Without `wifi`, the page's code alone, for a box on the venue's own Wi-Fi.
- Without `phone_download`, no codes at all.

`downloads.txt` in the event folder holds the key of every page. Deleting it
breaks every link guests took home, so keep it with the photos.

The result stays on screen for at least `download_duration` seconds while
its codes show, because guests need time to join and scan, unless the next
guests start a session first.

Codes only show for a session that kept a photo. Without storage, or when the
photo could not be written, there is nothing to download.

The Wi-Fi password is shown to guests on purpose, inside the join code, so
anyone who photographs the screen can join. The join code works for open, WPA
and WPA2 networks, and for WPA2/WPA3 transition networks. From the code,
phones may not join a network that only allows WPA3, so let the hotspot allow
WPA2 as well.

### Admin menu

The admin menu edits these settings while the box runs. Hold the top-left
corner of the guest screen for 3 seconds, or press Ctrl+Shift+A, and type the
PIN. Five wrong PINs lock it for 30 seconds.

A fresh box has no PIN, so the menu opens at once and asks for one. Set it
before guests arrive.

box.json is readable only by the user running the box, because it holds the
storage and Wi-Fi passwords. A box.json that could not be read is kept until
the admin menu replaces it on purpose, so a hand edit is never lost by
accident.

## event.json

| Field                     | Meaning                                                        |
|---------------------------|----------------------------------------------------------------|
| `name`                    | The event's name.                                              |
| `date`                    | The day, written `"2026-11-14"`, or `null`.                    |
| `countdown`               | Seconds before a photo, 0 to 60. 0 takes it at once.           |
| `preview_duration`        | Seconds the finished photo or collage stays on screen, 1 to 3600. Each added copy starts it over. |
| `download_duration`       | Seconds the result stays at least while its download codes show, 1 to 3600. Guests need time to join the Wi-Fi and scan. |
| `capture_timeout`         | Seconds the camera may take for a photo, 1 to 3600. Default 15. A new event copies the current event's values, so a box that already has events keeps its old value, such as 10, until it is raised on the event page. Use 15 for a camera set to RAW+JPEG. |
| `camera_recovery_timeout` | Seconds a session waits for a camera that went away, 1 to 3600. |
| `shot_preview_duration`   | Seconds each collage photo stays big before the next one, 1 to 3600. |
| `next_shot_timeout`       | Seconds a manual collage waits for the next press before it ends, 1 to 3600. |
| `print_confirm_delay`     | Seconds after the last added copy before the copies print, 1 to 60. Keep it below `preview_duration`, or the screen moves on before the countdown ends. The copies still print. |
| `theme`                   | The look: `paper`, `ink` and `accent` written as `"#RRGGBB"`, and `title_font`, a font for the event's name relative to the event folder. |
| `sessions`                | The buttons guests can press, see below.                       |
| `camera`                  | Camera values applied every time the camera connects, see below. |

Each session has an `id` that never changes, a `name` shown to guests and a
`color` written as `"#RRGGBB"`. Ids must be unique. `triggers` lists the ids
of the buzzers that start the session, see [ESPHome devices](#esphome-devices).

`print` says whether the finished photo or collage can be printed:
`"off"`, `"on_request"` (the default) or `"always"`. `max_copies` caps the
copies guests can ask for in one session, 1 to 10, and defaults to 3.

A session takes a single photo unless it has a `collage`:

```json
{"id": "duo", "name": "Collage", "color": "#00897B",
 "collage": {"template_file": "templates/wedding.svg",
             "slots": ["photo1", "photo2"],
             "capture": "manual"}}
```

| Field           | Meaning                                                              |
|-----------------|----------------------------------------------------------------------|
| `template_file` | The template, relative to the event folder, for example `templates/wedding.svg`. |
| `slots`         | The photo slots to fill, in the order the photos are taken.          |
| `capture`       | `"automatic"` counts down to each photo on its own. `"manual"` waits for a tap on the screen. |

A collage whose template is missing, or lacks one of its slots, is left out
and named in the log. The other sessions keep working.

## Collage templates

Templates are drawn in Inkscape.

- **Photo slots:** each photo slot is an image. Place any image, then give it
  an id in Object Properties, for example `photo1`. The photo fills the slot
  and is cropped in the middle, so it is never stretched. Anything drawn above
  a slot, such as a frame, stays on top of the photo.
- **Print size:** the page size sets the print size, at 300 dots per inch. A
  15 × 10 cm page prints at 1772 × 1181 pixels. Larger pages are capped at
  4000 pixels on the longer side.
- **Embedded images:** embed every image, including the slot placeholders and
  any logo. A linked image is looked up next to the running box, not next to
  the template, so the box reports it and leaves the collage out.
- **Small placeholders:** the box decodes every image in the template each
  time it renders, so a small placeholder keeps that fast.
- **Text and fonts:** text in a template uses the font its `font-family` names.
  Every font in the event's `fonts/` folder is available under the family name
  inside the font file, which is the name Inkscape shows. Add one with the
  font button on the admin's collage page, or copy it there while the box is
  stopped. A file that is no font is named in the log and left out. Text whose
  font is not there may be missing from the collage, so check the preview.
  Turning text into paths in Inkscape avoids fonts altogether. A font stays
  known until the box restarts, also after switching events, so a template that
  looks right after a switch may still lack a font in its own event. A new
  event brings along the fonts of the event it was copied from.

The camera values use these ids, whatever the camera calls them:
`focusmode`, `iso`, `aperture`, `shutterspeed` and `exposurecompensation`.
The value must be one the camera offers, for example `"400"` for `iso`.

Fields that are left out keep their default. Fields the box does not know are
reported as a mistake, so a typo never goes unnoticed.
