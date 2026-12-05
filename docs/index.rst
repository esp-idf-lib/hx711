hx711: driver for the HX711 24-bit ADC
======================================

The HX711 is the chip on the cheap load-cell boards. It is not a
general-purpose ADC with a register interface: it streams one 24-bit two's
complement word over two wires, and the number of clock pulses after the word
selects the channel and gain of the next conversion.

Wiring
------

=========  =========  ===================================================
HX711      ESP32      Note
=========  =========  ===================================================
VCC        3V3        2.7-5.5 V, the board works from 3.3 V
GND        GND        common ground
DT         GPIO       data output, low when a conversion is ready
SCK        GPIO       clock, also used for power-down
=========  =========  ===================================================

The load cell goes to ``E+``, ``E-``, ``A+`` and ``A-`` on the board, the
shield to ground. A 1 kg cell produces a few millivolts at full load, the board
amplifies it by 128 and the result is a 24-bit count, not grams.

Reading
-------

``hx711_wait()`` polls the data-ready line, ``hx711_read_data()`` clocks the
word out, ``hx711_read_average()`` waits for every sample and returns the mean.
The value is signed, -8388608 ... 8388607.

The read takes about 50 us and runs inside a critical section. The protocol has
no start bit: a lost clock edge shifts every following bit, so the sequence can
not be interrupted. ``hx711_read_data()`` returns ``ESP_ERR_INVALID_STATE``
when the chip is still converting instead of returning shifted garbage.

Gain and channels
-----------------

``hx711_set_gain()`` clocks out the pending conversion and sends 25, 26 or 27
pulses in total; the chip remembers the channel and gain for the next
conversion:

============================  =======  ====  ======
Value                         Channel  Gain  Pulses
============================  =======  ====  ======
``HX711_GAIN_A_128``          A        128   25
``HX711_GAIN_B_32``           B        32    26
``HX711_GAIN_A_64``           A        64    27
============================  =======  ====  ======

The sample that ``hx711_set_gain()`` reads is discarded, so changing the
channel costs one conversion.

Power
-----

The chip powers down when the clock line stays high for more than 60 us.
``hx711_power_down(dev, true)`` does that, power-up releases the line and
blocks for 400 ms — the settle time the datasheet asks for before the first
conversion is valid. ``hx711_init()`` powers the chip up and therefore blocks
for about half a second.

From counts to grams
--------------------

Tare and scale factor live in the application:

.. code-block:: c

    int32_t zero, raw;
    hx711_read_average(&dev, 10, &zero);
    hx711_read_average(&dev, 10, &raw);
    float scale = (float)(raw - zero) / known_grams;

The zero point drifts with temperature and with the mechanical setup, and the
chip has no calibration registers.

Sample rate
-----------

The board runs at 10 samples per second by default and at 80 samples per second
with ``RATE`` tied high. Cheap boards often carry a 12 MHz crystal instead of
11.0592 MHz, which shifts both numbers by about 8 percent. A conversion period
is about 100 ms (12.5 ms at the fast rate) plus the read time.

Limitations
-----------

- Only bit-banging over GPIO is implemented, the two wires are the whole
  interface of the chip.
- The driver is not thread safe, the descriptor has no mutex.
- The chip has no identification register: ``hx711_init()`` can only tell that
  a conversion arrived, not which chip answered.

 .. doxygenfile:: hx711.h
