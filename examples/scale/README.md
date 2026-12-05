# HX711 weigh scale with runtime calibration

An interactive scale: the example asks for two points over the serial console —
the empty platform and a known mass — feeds them to the `calibration` component
and then prints the mass of whatever stands on the platform.

## Wiring

| HX711 | ESP32 | Note |
| --- | --- | --- |
| VCC | 3V3 | the board works from 3.3 V |
| GND | GND | common ground |
| DT | `CONFIG_EXAMPLE_DOUT_GPIO` | data output |
| SCK | `CONFIG_EXAMPLE_PD_SCK_GPIO` | clock |

The load cell is wired to the board, the shield goes to ground. Pin numbers and
the mass of the calibration weight are set with `idf.py menuconfig` in
"Example configuration".

## Running

1. Flash the example and open the serial monitor.
2. Press Enter with nothing on the platform. The example averages
   `CONFIG_EXAMPLE_SAMPLES` conversions and remembers the raw value for 0 g.
3. Put the calibration weight on the platform, press Enter again.
4. The example prepares the two-point linear calibration and prints the mass
   about five times per second.

The raw values are usually negative and large, for example -69000 counts at
zero and -65000 counts at 100 g: the sign depends on how the cell is mounted,
and the `calibration` component works with any order and any sign of the raw
value.

## Why two points

A load cell is a spring with strain gauges: the raw count is proportional to the
mass, so two points describe it completely. Cheap platforms bend under load and
drift a little at the ends of the range; three or four points with
`CALIBRATION_PCHIP` handle that, at the cost of a calibration procedure that is
harder to repeat.

The calibration lives in RAM and is redone on every boot. A real scale stores
the two raw values in NVS and only repeats the procedure when the mechanics
change.

## Limitations

- Only ten or eighty samples per second come out of the chip, so the reading
  lags the platform by a fraction of a second.
- The zero point drifts with temperature; tare again after the scale warms up.
- The example does not filter the reading beyond the average of
  `CONFIG_EXAMPLE_SAMPLES` conversions.
