# Energy Clock

A clock and home-energy glance display for the **Waveshare ESP32-S3-LCD-2.8C**
480×480 round LCD. The face shows time, date, grid state, home load, battery
charge, battery power and optional solar output. It is read-only and does not
control an inverter or battery.

This standalone source release comes from a tested personal build. It does not
include a collector for Tesla, Home Assistant or any particular inverter.
You supply a small read-only HTTPS service for your own data source.

- Matching [Printables enclosure](https://www.printables.com/model/1850819-waveshare-esp32-s3-lcd-28c-circular-magnetic-case)
- [Waveshare ESP32-S3-LCD-2.8C documentation](https://docs.waveshare.com/ESP32-S3-LCD-2.8C)
- [Data contract and adaptation notes](docs/data-contract.md)
- [Hardware and tested limitations](hardware/README.md)
- [Licence and third-party permissions](docs/licensing.md)

## What is included

- ESP-IDF firmware and native 112 px clock glyphs for the round display.
- The energy face, stale/offline behavior and gravity-based quarter-turn
  mounting orientation.
- A compile-time profile example and its profile compiler.
- Neutral energy and firmware snapshot JSON examples.
- Apache-2.0 licence, Waveshare permission record, Montserrat's OFL notice and
  the pinned LVGL dependency declaration.

No household network addresses, credentials, TLS identity, personal device
serials, deployment configuration, build output, photos or Waveshare CAD files
are included. The enclosure is linked above instead of copied here.

## Requirements

- Waveshare ESP32-S3-LCD-2.8C (the non-touch version documented by this build).
- USB-C data cable and a stable 5 V USB power source.
- ESP-IDF 5.5.5 with ESP32-S3 support. The component manifest accepts
  >=5.5,<6.0 and pins LVGL 9.6.0~1.
- Python 3 for profile generation.

The source firmware was physically checked on the board recorded in
[hardware/README.md](hardware/README.md). Other board revisions and the Touch
variant need their own validation.

## Build

Install and activate [ESP-IDF 5.5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/get-started/index.html)
with its ESP32-S3 toolchain, then run from the repository root:

```sh
idf.py -C firmware set-target esp32s3
idf.py -C firmware build
```

The build automatically generates its profile header, including after
`set-target` or a clean build. The example profile contains no network settings.
For your own profile:

```sh
mkdir -p local
cp firmware/energy-profile.example.json local/energy-profile.json
# Edit local/energy-profile.json, then select it with an absolute path:
idf.py -C firmware -D ENERGY_CLOCK_PROFILE="$PWD/local/energy-profile.json" build
```

`local/` is gitignored. Changing the selected profile causes CMake to regenerate
the header. To return to the public example:

```sh
idf.py -C firmware -D ENERGY_CLOCK_PROFILE="$PWD/firmware/energy-profile.example.json" build
```

The profile hash covers the exact file bytes; your adapter must use that same
hash in every snapshot. Keep the four metric sources in this order: charge
percentage, home kW, battery kW, grid state. Negative battery power means
charging; positive means discharging. `--` means unknown. The battery row
displays the opposite sign, so positive on screen means power entering the
battery.

To flash, connect the matching board and run:

```sh
idf.py -C firmware -p /dev/your-serial-port flash monitor
```

Flashing writes to the connected ESP32. Make your own full recovery backup
first and confirm the serial port belongs to the target board. This release
does not include the source project's identity-guarded recovery wrapper.

The clock uses UTC by default. To show local time, replace `UTC0` in
`firmware/main/panel.c` with your POSIX timezone rule before building.

## Connect your energy source

`examples/energy-response.json` documents a source-neutral REST contract.
The firmware consumes the snapshot envelope in `examples/snapshot-response.json`;
a host adapter must map your source readings into that envelope and provide the
logical fields selected by your profile. See [docs/data-contract.md](docs/data-contract.md)
for units, TLS and stale-data rules.

Network provisioning is not packaged as a public setup utility in this release.
Before using live data, configure your own service endpoint, CA certificate,
token and Wi-Fi credentials using a reviewed provisioning path. These are not
part of this repository.

For a display check without live data, send a newline-terminated
`{"type":"preview","scene":"day"}` over the board's native USB serial port.
The `night`, `unknown` and `offline` scenes are also available and expire after
60 seconds; `live` exits preview immediately. A fresh unprovisioned board shows
`TIME SYNC` until network time is available. USB calibration commands are in
[docs/orientation.md](docs/orientation.md).

The firmware expires snapshots 15 seconds after receipt. Your adapter is
responsible for detecting stale source readings; see the data contract.

## Tested behavior

The source project documents successful ESP-IDF builds, verified full-flash
backup and restore, USB framebuffer inspection, physical layout review, live
HTTPS readings, stale data expiry after 15 seconds, RESET and charger-only
startup, and stable quarter-turn orientation. These checks were performed on
one board; see [hardware/README.md](hardware/README.md) for what remains
untested.

## Release checks

```sh
python3 -m unittest discover -s tests -v
cc -std=c11 -Wall -Wextra -Werror tests/test_orientation.c -lm -o /tmp/test-orientation
/tmp/test-orientation
```

GitHub Actions also builds the public profile with ESP-IDF 5.5.5. See
[docs/release.md](docs/release.md) for release validation and limitations.
Host checks do not replace a physical board test.

## Licence and credits

Original project code and documentation are licensed under
[Apache-2.0](LICENSE). Waveshare permitted redistribution of the adapted ST7701
startup sequence as source and compiled firmware under the request for this
Apache-2.0 project. No additional attribution conditions were stated; Waveshare
is credited in [NOTICE](NOTICE) and beside the adapted sequence.

The generated Montserrat subset remains under the SIL OFL 1.1, with its notice
included. LVGL and ESP-IDF retain their own terms. See
[docs/licensing.md](docs/licensing.md) for the permission record and distribution
requirements. This is an independent community project.

The matching Printables enclosure is linked above rather than bundled here.
Its physical fit was checked on the source build; magnetic retention and fridge
sliding resistance were not verified in that test record.
