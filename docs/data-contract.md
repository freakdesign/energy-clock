# Data contract and source adaptation

The display is a consumer, not an energy collector. A host-side adapter should
read the owner's preferred source and expose only the readings needed by the
display over HTTPS.

## Neutral energy response

examples/energy-response.json shows the recommended source-neutral response:

| Field | Meaning |
| --- | --- |
| schema | Integer contract version, currently 1. |
| available | false when required source readings are stale or unavailable. |
| updated_at | UTC timestamp for the data sample. |
| charge_percent | Battery state of charge, 0–100. |
| home_kw | Household load in kW, nonnegative. |
| battery_kw | Negative while charging; positive while discharging. |
| grid_connected | true, false, or null when unknown. |
| solar_kw | Optional nonnegative solar generation in kW. |

The sample values are illustrative. Do not publish household telemetry or
identifying source names.

## Current firmware snapshot

The current ESP32 firmware expects a compatibility snapshot envelope rather
than the neutral response directly:

- type: snapshot
- device: must match the profile's device identifier
- profile: SHA-256 hash generated from the exact profile file
- mode: LIVE or DEMO
- nonce: 32 hexadecimal characters
- values: strings keyed by the profile's logical source names
- actions: empty array

For clock-energy, values include:

- energy.battery: percent string such as 80%, or --
- energy.home: power string such as 1.2kW
- energy.power: signed power string such as -2.4kW
- energy.grid: on, off, or --
- energy.solar: optional power string such as 3.6kW

Power strings must use `kW`, with no space between the number and suffix
(for example `1.2kW`). Convert watts to kW in your adapter. Values are bounded
to 99.9 kW in magnitude; home and solar readings must be nonnegative. Missing
or malformed required readings reject the snapshot. The UI drops live data when
no valid snapshot arrives for 15 seconds and shows OFFLINE/unknown states; it
does not turn missing data into zero or GRID OFF.

Expiry is measured from receipt of an accepted snapshot. The firmware does
not inspect `updated_at` or detect a server repeatedly returning old readings.
The adapter must check sample age and send `--` for unavailable metrics rather
than republishing stale values as live data. The nonce is envelope metadata,
not replay protection.

## What to adapt

1. Implement a host collector for your inverter, meter, Home Assistant
   installation, or other local data source.
2. Convert source units to kW and confirm the source's battery sign convention.
3. Map fields to the profile's logical names and build the snapshot envelope.
4. Serve it from a stable local HTTPS endpoint using a certificate the device
   can verify.
5. Provision Wi-Fi, endpoint, token, and CA certificate using your own
   reviewed process. These are not part of this repository.
6. Test unavailable data, stale timestamps, unknown grid state and network
   loss before relying on the display.

Do not copy a private IP address, household entity ID, API key, certificate,
token, source payload, or real household reading into a public adapter sample.
