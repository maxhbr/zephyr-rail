# IDEA: a buzzer on the MCU board

Status: **idea, nothing built and no firmware support yet.** Companion to
[`IDEA_NEW-HARDWARE_TMC5160.md`](IDEA_NEW-HARDWARE_TMC5160.md), which describes
the XIAO and its wiring to the driver board.

An active buzzer gives feedback without looking at the PWA, for example when a
stack is finished or the stepper driver reports a fault.

## Pin

The buzzer uses **`D0`** (`P0.02` on the XIAO BLE). An active buzzer has its own
oscillator and only has to be switched on and off, so any free GPIO works.

| XIAO pin | Use with the TMC5160 rail |
| --- | --- |
| `D0` | **buzzer** |
| `D1`, `D2` | free, e.g. for endstops |
| `D3`, `D4` | `CSN`, `DRV_ENN` |
| `D5` | wired to `DIAG0`, not used by the firmware |
| `D6`, `D7` | free, UART (TX, RX), e.g. for a link to another MCU |
| `D8`, `D9`, `D10` | SPI |

The console runs over USB and needs none of these pins.

## Circuit for a bare buzzer

The buzzer can draw more current than a GPIO of the nRF52840 should supply, so
an NPN transistor switches its ground side.

```
 5V ─────┬────────────┐
         │            │
     buzzer (+)   diode, stripe end
     buzzer (−)   diode, other end
         │            │
         ├────────────┘
         │
         C
 D0 ─[2.2k]─┬─ B   NPN
            │  E
         [10k] │
            │  │
 GND ───────┴──┴─────
```

| Part | Value | Purpose |
| --- | --- | --- |
| Buzzer | active, 5 V | |
| Transistor | BC547, BC337, 2N3904 or 2N2222 | switches the buzzer |
| Base resistor | 2.2 kΩ | limits the current from `D0` to about 1.2 mA |
| Pull-down | 10 kΩ, base to `GND` | keeps the buzzer silent while the XIAO boots |
| Diode | 1N4148 or 1N4007 | absorbs the voltage spike if the buzzer contains a coil |

The stripe of the diode points to `5V`. The other way round it shorts the 5 V
supply as soon as the transistor switches on.

### Transistor pins

TO-92 package, flat side towards you, legs down, from left to right:

| Type | Pins | Source |
| --- | --- | --- |
| BC547 | C – B – E | onsemi datasheet |
| P2N2222A | C – B – E | onsemi datasheet |
| 2N3904 | E – B – C | onsemi datasheet |
| BC337 | C – B – E | not checked |
| PN2222A | E – B – C | not checked |

The names P2N2222A and PN2222A are easy to mix up, but the pins are reversed.
Check the datasheet of the actual part. In the diode mode of a multimeter, the
base is the pin that shows 0.6 to 0.7 V to both others with the red probe on it.

## Using a buzzer module instead

The hardware census lists 3 KY-012 modules and 11 other active buzzer modules.

- Without a transistor on the module (assumed for the KY-012, to be checked):
  use the circuit above.
- With a transistor on the module: connect its signal pin directly to `D0`. If
  it sounds while the signal is low, supply it with 3.3 V. With 5 V it may not
  switch off completely.

## USB and the 5 V supply

The `5V` pin of the XIAO is `VBUS`, so it is connected to the USB supply. If the
driver board also feeds it, plugging in USB connects both supplies.

Put a Schottky diode (e.g. 1N5819) into the 5 V wire from the driver board, with
the stripe towards the XIAO. Until then, disconnect that wire before using USB.
This applies to the TMC5160 wiring in general, also without a buzzer.

## Test before connecting `D0`

1. Hold the buzzer directly to 5 V. A steady tone means that it is active. A
   single click means that it is passive, which does not work with this circuit.
2. Build the circuit with the motor supply and USB disconnected. Leave the end
   of the 2.2 kΩ resistor for `D0` open.
3. Switch on the power. The buzzer has to be silent.
4. Touch the open end to `3V3`. The buzzer has to sound.
5. Switch off the power and connect the open end to `D0`.

## Firmware

Not implemented. A possible approach:

- Describe the buzzer as a GPIO in the devicetree, `<&xiao_d 0 GPIO_ACTIVE_HIGH>`,
  and make it optional, so that builds without a buzzer do not change.
- Switch it off again with a timer or delayed work, so that a beep does not block
  the state machine.

## Open questions

- [ ] When should it beep: stack finished, driver fault, lost camera connection?
- [ ] Should the PWA be able to mute it?
- [ ] Bare buzzer or one of the modules?
- [ ] How much current does the chosen buzzer draw?
