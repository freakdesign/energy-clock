# Hardware and tested state

The source project records one Waveshare ESP32-S3-LCD-2.8C (non-touch), a
480×480 round ST7701S LCD, ESP32-S3 with 16 MB flash and 8 MB PSRAM. The exact
PCB revision has not been confirmed. The display firmware also uses the board's
TCA9554 I/O expander and QMI8658 accelerometer for mounting orientation.

Documented checks on that unit include USB framebuffer inspection, successful
firmware builds and guarded flashes, full flash backup/restore verification,
physical clock layout review, HTTPS live data with the laptop bridge stopped,
15-second stale data expiry, RESET and charger-only startup, and stable
quarter-turn orientation. A full host reboot, touch variant, battery operation,
OTA updates, magnet retention, and thermal qualification were not tested.

The original deployment used a private Powerwall collector, TLS identity,
network and household bindings. Those are deliberately excluded. Readers must
adapt a service for their own data source and configure their own endpoint,
server certificate, token, Wi-Fi credentials, and field mappings. Never copy
credentials or local endpoint details into a public profile.
