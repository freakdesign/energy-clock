# Automatic mounting orientation

The display uses the board's QMI8658 accelerometer to select 0°, 90°, 180° or
270° rotation. A stable gravity direction must persist for one second. Flat or
diagonal placement, movement, acceleration and failed sensor reads retain the
current orientation. The gyroscope is disabled.

Calibration is stored per device in NVS namespace panel_orient. Fresh devices
start with a fixed orientation until calibrated. Missing sensor hardware does
not prevent the clock from running.

The firmware classifier accepts gravity magnitudes between 0.75 and 1.25 g,
requires one in-plane axis to reach 0.65 g, an in-plane axis difference of at
least 0.25 g and an out-of-plane magnitude no greater than 0.70 g. Samples are
read at about 10 Hz and gaps over 250 ms reset the settling interval.

Calibration commands are accepted over USB only, never through the network
snapshot. A regular firmware update preserves NVS; a full factory restore
erases calibration. Verify the upright reference on each board revision by
checking all four mounting orientations.

Over native USB serial, send one JSON object per line:

```json
{"type":"orient_status"}
```

The response reports `sensor`, `calibrated`, `degrees` and accelerometer values
`x_mg`, `y_mg`, `z_mg`. Hold the clock upright in the desired zero-degree
position, with one in-plane axis close to ±1000 mg. The raw quadrants are +Y = 0,
+X = 1, −Y = 2, −X = 3. Save that reference (replace `0` with the observed
quadrant):

```json
{"type":"orient_config","zero":0,"direction":1}
```

Wait for `orient_saved` with `ok: true`. Check all four quarter turns, allowing
one second of stable positioning each time. If rotation runs the wrong way,
repeat with the same zero and `direction: -1`. Calibration writes only the
board's orientation settings; avoid erasing all NVS to recalibrate, because
network settings also live there.

Sensor setup follows the QMI8658 register map and the
[QST QMI8658C datasheet](https://files.waveshare.com/wiki/common/QMI8658C_datasheet_rev_0.9.pdf).
This firmware probes both documented I2C addresses, uses ±4 g range, and
disables the gyroscope.
