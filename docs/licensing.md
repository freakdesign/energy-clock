# Licence and permissions

Original Energy Clock code, profile tooling, documentation and examples are
licensed under [Apache-2.0](../LICENSE), copyright 2026 Jason (Freakdesign),
except for the separately licensed font described below. Copyright in
third-party work remains with its respective authors.

## Waveshare startup sequence

`firmware/main/st7701_init.h` adapts the ST7701 initialization sequence from
Waveshare's non-touch ESP32-S3-LCD-2.8C
[demo archive](https://files.waveshare.com/wiki/ESP32-S3-LCD-2.8C/ESP32-S3-LCD-2.8C-Demo.zip).
The archive contains the sequence in
`Arduino/examples/LVGL_Arduino/Display_ST7701.cpp` and
`ESP-IDF/ESP32-S3-LCD-2.8C-Test/main/LCD_Driver/ST7701S.c`.
Energy Clock represents the commands, data bytes and delays as a compact table
and executes it using its own panel driver.

The project owner requested permission to redistribute this adapted sequence
as source and in compiled firmware in a public GitHub repository under
Apache-2.0, explicitly excluding other demo files and assets, and asked what
attribution or notices were required. Waveshare's Bolin replied:

> Yes, you may use and redistribute the adapted initialization sequence as described.

The owner supplied the request and reply for release review on 2 December
2026. That is the review date; no correspondence date was supplied. This record
is based on that owner-supplied transcript, rather than independent mailbox
verification. No additional attribution wording or notices were specified in
the reply. Waveshare is credited here, in [NOTICE](../NOTICE), and beside the
adapted table.

This permission is scoped to the adapted initialization sequence as described
in the request. It does not establish a blanket licence for Waveshare's full
demo archive, CAD, artwork, photographs or other assets. Those files are not
redistributed here. The enclosure is linked from the README and has its own
listing and terms.

## Montserrat

`firmware/main/energy_clock_112.c` is a generated subset of Montserrat Medium,
copyright 2011 The Montserrat Project Authors. It remains under the SIL Open
Font License 1.1, not Apache-2.0. The full copyright and licence are retained in
[`firmware/main/Montserrat-OFL.txt`](../firmware/main/Montserrat-OFL.txt).
See [clock-font.md](clock-font.md) for source and generation details.

## Build dependencies and redistribution

LVGL 9.6.0~1 is fetched by ESP-IDF's component manager and is MIT licensed;
its licence is retained at `firmware/managed_components/lvgl__lvgl/LICENCE.txt`
after a build. ESP-IDF 5.5.5 is primarily Apache-2.0 and includes components
under other licences. It is installed separately rather than vendored here.
See the upstream [LVGL licence](https://github.com/lvgl/lvgl/blob/v9.6.0/LICENCE.txt)
and [ESP-IDF copyright guidance](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/COPYRIGHT.html).

Source releases include `LICENSE`, `NOTICE`, this permission record and the
Montserrat OFL notice. When distributing compiled firmware, include these
notices plus the applicable licence and notice files for the linked LVGL,
ESP-IDF and third-party components from the versions used in that build.
The initial release distributes source only; it does not offer a ready-to-flash
binary or a household-specific configuration.
