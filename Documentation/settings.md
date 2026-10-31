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
```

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

## event.json

| Field                     | Meaning                                                        |
|---------------------------|----------------------------------------------------------------|
| `name`                    | The event's name.                                              |
| `date`                    | The day, written `"2026-11-14"`, or `null`.                    |
| `countdown`               | Seconds before a photo, 0 to 60. 0 takes it at once.           |
| `preview_duration`        | Seconds the photo stays on screen, 1 to 3600.                  |
| `capture_timeout`         | Seconds the camera may take for a photo, 1 to 3600.            |
| `camera_recovery_timeout` | Seconds a session waits for a camera that went away, 1 to 3600. |
| `sessions`                | The buttons guests can press, see below.                       |
| `camera`                  | Camera values applied every time the camera connects, see below. |

Each session has an `id` that never changes, a `name` shown to guests and a
`color` written as `"#RRGGBB"`. Ids must be unique.

The camera values use these ids, whatever the camera calls them:
`focusmode`, `iso`, `aperture`, `shutterspeed` and `exposurecompensation`.
The value must be one the camera offers, for example `"400"` for `iso`.

Fields that are left out keep their default. Fields the box does not know are
reported as a mistake, so a typo never goes unnoticed.
