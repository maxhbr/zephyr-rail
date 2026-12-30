# IDEA: new rail hardware with a TMC5160-BOB V1.2 driver

Status: **idea, nothing implemented yet.** This file records what is decided,
what is known about the driver, and what still has to be decided before the
software side can start.

## Decisions so far

| Topic | Decision |
| --- | --- |
| Stepper driver | **TMC5160-BOB V1.2** (Analog Devices / Trinamic breakout board) |
| Motor | STEPPERONLINE E Series NEMA 17, 0.9° (**400 full steps per revolution**), 30 N·cm, rated current 1.5 A, body 42 × 38 mm. Open loop, no encoder (the TMC5160 counts its own steps) |
| Dev board (MCU) | **Undecided.** Candidates are collected below; the driver wiring is kept MCU-agnostic on purpose |
| Hardware split | **Two boards**: a *driver board* (TMC, motor supply, 5 V converter) and an *MCU board* (dev board + Bluetooth), joined by one cable carrying 5 V and data |
| Build style | Hand-soldered on dev boards / breakout boards first; custom PCBs may be ordered later |
| MCU board connector | **XIAO shields**: the MCU board is a XIAO on a shield PCB that carries the cable header; the TMC connection is defined once as a Zephyr shield (`tmc5160_rail`) and works for XIAO nRF54L15, XIAO BLE and XIAO ESP32S3 |

This replaces the current chain MCU → ULN2003A level shifter → integrated
closed-loop driver (`ENA`/`DIR`/`PUL`, see
[`electronics/sketch.mmd`](electronics/sketch.mmd)). The TMC5160 has its own
charge pump and gate drivers for external MOSFETs, so no level shifter sits
between the MCU and the driver chip any more.

## Hardware split: driver board and MCU board

```mermaid
flowchart LR
  PSU@{ shape: bolt, label: "motor supply\n24 V (today)" }
  subgraph DRV["Driver board"]
    BUCK["24 V → 5 V buck converter"]
    BOB["TMC5160-BOB V1.2"]
    STRAP["strap: SD_MODE=0, SPI_MODE=1"]
    STRAP -.-> BOB
  end
  subgraph MCU["MCU board"]
    DEV["dev board (TBD)"]
    BT["Bluetooth: PWA + Sony camera"]
    DEV --- BT
  end
  MOTOR[("400-step stepper")]
  PSU ==>|"+VM"| BOB
  PSU --> BUCK
  BUCK ==>|"5 V"| MCU
  DEV -->|"SPI, EN, DIAG0, 3V3"| BOB
  BOB ==> MOTOR
```

| | Driver board | MCU board |
| --- | --- | --- |
| Holds | TMC5160-BOB (2×11 pins, 2.54 mm grid) in two rows of pin sockets or soldered to the board, motor supply terminals, 24 V → 5 V converter, the mode solder option, motor connector | dev board, whatever the chosen board needs (antenna, USB, buttons) |
| Voltages | motor supply 9…36 V (BOB limit; 24 V today, 20 V was mentioned for the new one), 5 V, logic (`VCC_IO` 3.3 V or 5 V) | 5 V in, 3.3 V logic |
| Connectors | motor supply in, motor out, data/power cable to MCU board | data/power cable in, USB/console |
| Changes when … | … the motor or driver changes | … the dev board changes |

The split keeps the motor current and the supply switching on the driver board, so
the MCU board stays a low-voltage board that can be rebuilt around each dev board
candidate without touching the power side.

### Cable between the boards

One cable, 5 V plus data. Proposed pinout (2×7 header, 2.54 mm, IDC cable or
two rows of screw/pin headers for hand soldering). Pins are listed as header
rows; keep each signal's return path in the pair next to it.

| Pin | Signal | Direction | Notes |
| --- | --- | --- | --- |
| 1, 2 | `+5V` | driver → MCU | two pins for current and a stiffer supply |
| 3, 4 | `GND` | — | return for the 5 V supply |
| 5 | `SCK` | MCU → driver | series resistor (33…100 Ω) near the MCU |
| 6 | `GND` | — | next to the clock line |
| 7 | `SDI` (MOSI) | MCU → driver | series resistor as above |
| 8 | `SDO` (MISO) | driver → MCU | |
| 9 | `CSN` (chip select) | MCU → driver | |
| 10 | `GND` | — | logic return |
| 11 | `EN` (`DRV_ENN`) | MCU → driver | low = enabled; internal pull-up leaves the driver disabled until the MCU drives it |
| 12 | `DIAG0` | driver → MCU | interrupt on "position reached" / stall; optional |
| 13 | `+3V3` | MCU → driver | feeds `VCC_IO` on the driver board (see below) |
| 14 | `GND` | — | |

Points to settle for the cable:

- **Logic level reference.** The TMC's inputs and outputs follow `VCC_IO`.
  On the BOB, `VCC_IO` is a free header pin (left pin 1) that the user wires
  to 3.3 V or 5 V, so send the MCU board's 3.3 V over the cable (pin 13) to
  it; the SPI levels then match the MCU without a level shifter. Do not feed
  5 V into `VCC_IO` when the MCU is 3.3 V.
- **Mode and clock stay on the driver board.** The SPI-vs-STEP/DIR choice is
  the R1/R2 solder option; the internal clock is chosen by the `CLK16`-to-GND
  solder option. Neither goes over the cable. (The chip's `SD_MODE` and
  `SPI_MODE` pins are not on the BOB header; they are fixed on the board.)
- **Keep motor current out of the cable.** Motor current returns from the BOB
  to the supply terminals on the driver board. The `GND` wires in the cable
  carry only the MCU supply and logic return.
- **Cable length.** SPI at 4 MHz over a short flat cable (≤ 20 cm) with one
  `GND` next to the clock line works; if the cable has to be longer, slow the
  SPI clock or use UART mode (single wire, `SW_SEL` strap, up to 500 kbaud).
- **Supply current.** Size the converter for the chosen dev board plus margin
  (0.5…1 A is typical for small dev boards with Bluetooth); the TMC logic
  itself is supplied on the driver board.

### Hand-soldered first version

- Driver board: perforated board or a bare prototyping PCB; the BOB's 2×11
  header rows on the 2.54 mm grid fit a standard prototyping board directly;
  use two rows of pin sockets or solder the header pins. Screw terminals for
  supply and motor; buck converter as a ready-made module (e.g. LM2596 or
  MP1584 type) or a small buck IC circuit. Add the optional 150 µF low-ESR
  electrolytic capacitor close to the BOB's `VS` and `GND` (right pins 12/13)
  as the BOB datasheet recommends; the BOB already carries the 100 nF…10 µF
  decoupling on board.
- MCU board: the dev board on header pins, a mating 2×7 header for the
  cable, and a 3.3 V pin from the dev board's regulator to pin 13.
- Same connector and pinout on both, so the later custom PCBs can keep the
  cable unchanged.

## Wiring the XIAO to the driver board

The MCU board is a XIAO plugged into a shield PCB (hand-soldered perfboard
with two rows of pin sockets on the XIAO 7+7 pin, 2.54 mm layout). The
shield only routes pins: it carries the 2x7 cable header from the table
above, nothing else is needed on it for the first version.

### XIAO pin assignment

Pins follow the Zephyr `seeed,xiao-gpio` connector numbering (`D0`…`D10`)
and its `xiao_spi` alias, so the same assignment is valid for the XIAO
nRF54L15, the XIAO BLE and the XIAO ESP32S3 (the SPI controller behind
`xiao_spi` differs per board, the header pins do not).

| XIAO pin | Signal to driver board | BOB pin | Notes |
| --- | --- | --- | --- |
| `5V` | `+5V` in (from the driver board) | — | powers the XIAO over the cable |
| `GND` | `GND` | left 2, 7; right 13, 18 | common ground for both boards |
| `3V3` | `+3V3` out | left 1 (`VCC_IO`) | sets the logic level of the TMC to 3.3 V |
| `D8` | `SCK` | left 4 | Zephyr `xiao_spi` SCK |
| `D9` | `SDO` | left 6 | Zephyr `xiao_spi` MISO |
| `D10` | `SDI` | left 5 | Zephyr `xiao_spi` MOSI |
| `D3` | `CSN` | left 3 | chip select, active low |
| `D4` | `DRV_ENN` | left 9 | low = driver enabled |
| `D5` | `DIAG0` | right 19 | interrupt "position reached" / stall; optional, leave open until used |
| `D0`, `D1` | not connected | — | keep free for the UART console and future use |

The `D0`…`D10` names are the ones printed on the XIAO module itself; the
SPI role of `D8`/`D9`/`D10` is fixed by the Zephyr board files of all three
XIAO boards (`xiao_spi`), so the shield works unchanged on each. The pins
used here do not overlap with the step/dir pins (`D3`/`D4`/`D5`) of the old
`gpio_stepper_rail` shield, which is replaced by this one.

Unconnected on the BOB: `CLK16` (left 8) is tied to `GND` on the driver
board for the internal clock; `REFL`/`REFR` (left 10/11), `ENCA`/`ENCB`/
`ENCN` (right 20…22) and `DIAG0` stay free unless an endstop is added. The
chip's `5V_OUT` is not on the BOB header (the internal regulator only feeds
the onboard LED), so there is nothing to miswire there.

### Driver board side

| BOB header | Connect to |
| --- | --- |
| left 1 `VCC_IO` | `+3V3` from the cable |
| left 2, 7 `GND`; right 13, 18 `GND` | `GND` from the cable and from the supply |
| left 3 `CSN`, 4 `SCK`, 5 `SDI`, 6 `SDO` | SPI signals from the cable |
| left 8 `CLK16` | `GND` (solder option on the BOB, internal clock) |
| left 9 `DRV_ENN` | `EN` from the cable |
| left 10, 11 `REFL`, `REFR` | leave open (no endstop in the first version) |
| right 12 `VS` | motor supply (24 V) plus, with the 150 µF low-ESR capacitor to `GND` next to it |
| right 13, 18 `GND` | motor supply minus |
| right 14/15 `B2`/`B1` | motor coil B |
| right 16/17 `A2`/`A1` | motor coil A |
| right 19 `DIAG0` | `DIAG0` from the cable (optional) |
| right 20…22 `ENCA`, `ENCB`, `ENCN` | leave open (no encoder) |

### First power-up checklist

1. Continuity from XIAO `GND` to BOB `GND`, XIAO `3V3` to BOB `VCC_IO`
   (left 1), and no short between `+3V3` and `GND`.
2. Mode solder option in the SPI position (R2 fitted, R1 not fitted).
3. Motor coils connected before power-up (the driver must not run into an
   open coil), motor supply at 24 V, current limit of the supply set if it
   has one.
4. Power the driver board first without the XIAO: the blue LED on the BOB
   lights, the chip stays cold. Then plug in the cable and start the
   firmware.

### Zephyr shield

The connection is described once as a shield so that the firmware does not
hardcode pin numbers:

```
app/boards/shields/tmc5160_rail/
  shield.yml              name, vendor, supported features (gpio, spi)
  Kconfig.shield          config SHIELD_TMC5160_RAIL
  Kconfig.defconfig       enable CONFIG_SPI and CONFIG_STEPPER_ADI_TMC51XX
  tmc5160_rail.overlay    the stepper node below
```

`tmc5160_rail.overlay` (sketch; the binding follows the driver option chosen
in the "Driver approach" section):

```
/ {
    tmc5160: stepper_motor@0 {
        compatible = "adi,tmc51xx";
        status = "okay";
        spi-max-frequency = <DT_FREQ_M(4)>;
        reg = <0>;
        diag0-gpios = <&xiao_d 5 GPIO_ACTIVE_HIGH>;
        clock-frequency = <12000000>;   /* internal clock: confirm from the chip datasheet */
        micro-step-res = <256>;
        en-gpios = <&xiao_d 4 GPIO_ACTIVE_LOW>;
        /* ramp generator and current settings from the decisions above */
    };
};

&xiao_spi {
    status = "okay";
    cs-gpios = <&xiao_d 3 GPIO_ACTIVE_LOW>;
    tmc5160: stepper_motor@0 { };
};
```

Build with the shield, e.g.
`west build -b xiao_nrf54l15_nrf54l15_cpuapp --shield tmc5160_rail app`.
The `en-gpios`, `diag0-gpios` and the `cs-gpios` of the `xiao_spi` node
replace the step/dir pins of the `gpio_stepper_rail` shield; the
`StepperWithTarget` node name stays `stepper_motor`, so `app/src/main.cpp`
finds the device as before.


- Bipolar stepper driver **and** motion controller in one chip (external
  MOSFETs for the two H-bridges are on the BOB).
- Control interface, chosen on the BOB by a **solder option** (0 Ω resistor
  R1 or R2, not a jumper):
  - R2 fitted (default): **SPI** register access; the chip's own ramp
    generator and position counter do the motion control.
  - R1 fitted instead: **STEP/DIR** interface (`STEP` = `REFL`, `DIR` = `REFR`)
    for an external motion controller; the chip still needs SPI once to set
    current and µstep resolution.
  The BOB exposes only SPI (no UART), so SPI mode is the natural choice and
  Option B in the driver section needs the R1 solder option.
- Motion controller features: sixPoint ramp generator (`AMAX`, `VMAX`, `VSTART`,
    `VSTOP`, …), `XACTUAL`/`XTARGET` position handling, reference/endstop switch
    inputs `REFL`/`REFR`, StallGuard2 sensorless load detection, stealthChop
    (quiet, current PWM) and spreadCycle (high torque) chopper modes.
- SPI: 40-bit frames (`1 write bit | 7 address bits | 32 data bits`), SPI mode
  0. The chip returns a status byte with every transfer. The BOB datasheet
  lists `SCK` as "up to 6 MHz with external CLK", i.e. less on the internal
  clock. Zephyr's `adi,tmc51xx` binding example uses 8 MHz, so cap the bus at
  4 MHz until the chip datasheet has been checked (not in `docs/` yet).
- The BOB itself (`TMC5160-BOB_datasheet_rev1.10.pdf` in `docs/`): supply
  **9…36 V** (limited by the MOSFETs, not by the chip), **2.8 A RMS / 3.1 A
  peak** per phase, 75 mΩ sense resistors (V1.2), two rows of 11 pins on a
  0.1" (2.54 mm) grid, 1.5" × 1.1" board, an optional 150 µF low-ESR
  capacitor on `+VM`, and a blue LED.
- Clock: the chip's internal clock is selected by pulling `CLK16` (left
  header pin 8) to GND. The BOB has no crystal; the layout data shows a solder
  option for this. With the internal clock the SPI rate and the velocity
  unit scale differ from the external-clock case.
- Vendor reference material is collected in
  [`docs/TMC5160-BOB_V1.2/`](docs/TMC5160-BOB_V1.2/README.md). The datasheet
  itself and the BOB schematic still have to be downloaded by hand (that host
  was unreachable while collecting the rest); see the README there.

## Why this changes the software, not only the wiring

Today the firmware treats the driver as a **pulse generator**: the local
`simple-stepper` driver (`lib/stepper_with_target/drivers/stepper/`) toggles
`STEP`/`DIR`, counts the pulses itself, and `StepperWithTarget` runs a 20 µs
timer to chase the target position.

With the chip in motion-controller mode the division of work changes:

| Concern | Today (`simple-stepper`) | With TMC5160 (SPI mode) |
| --- | --- | --- |
| Ramp / acceleration | none (start/stop at full speed) | chip's ramp generator, configured once |
| Position tracking | MCU counts pulses in RAM | chip (`XACTUAL`), MCU reads it back |
| Going to a target | MCU emits N pulses | MCU writes `XTARGET`, chip moves |
| "Target reached" event | MCU knows when the last pulse was sent | `RAMPSTAT.status_target_reached`, or `DIAG0` interrupt |
| Microstepping | how fast the MCU can toggle `STEP` | `CHOPCONF` register (up to 1/256), no MCU load |
| Stall / lost steps | not detectable | StallGuard2, `LOST_STEPS` counter |
| Rail velocity limit | `set_speed_rpm()` scales the pulse timer | `VMAX` register |

Effects on the existing code:

1. `StepperWithTarget::step_towards_target()` stops being a per-pulse loop.
   It keeps its role for the state machine (`is_moving`, "position reached"),
   but the 20 µs `k_timer` in `start_stepper()` can go or be slowed down
   drastically.
2. `pulses_per_rev` is wrong for the new motor: `app/src/main.cpp`
   hardcodes `200 * micro_step_res`. The new motor has **400** full steps per
   revolution. Make this a devicetree property (`full-steps-per-rev = <400>`)
   and read it at init; `pitch_per_rev_nm` (rail pitch, 2 mm for the KK5002P)
   stays as it is.
3. Speed: `set_speed_rpm()` currently derives a pulse period. With the
   motion controller it has to convert rpm into the chip's velocity unit,
   which depends on the clock the chip runs at (`fCLK` on the BOB: internal
   oscillator or external clock; the BOB's fitted clock has to be confirmed
   from its schematic) and on the µstep resolution. Put that conversion in
   the driver, not in `StepperWithTarget`.
4. Position after a stall or power cycle: the chip's `XACTUAL` is as good as
   the steps it actually executed. A lost-step counter (`LOST_STEPS`) and a
   homing routine (see open questions) become valuable.

## Driver approach in Zephyr

The pinned Zephyr tree (`v4.3.0`) already has drivers for sibling chips in
`zephyr/drivers/stepper/adi_tmc/`:

| Compatible | File | Bus | Notes |
| --- | --- | --- | --- |
| `adi,tmc50xx` | `tmc50xx.c` | SPI | TMC5040/5060/5072, up to 3 external drivers |
| `adi,tmc51xx` | `tmc51xx/tmc51xx.c` | SPI or UART | TMC5130/5131/5160 family: **on-chip** MOSFET drivers |

The `tmc51xx` driver implements the Zephyr `stepper` API (`move_to`,
`move_by`, `run`, `stop`, `get_actual_position`, `set_reference_position`,
`is_moving`, event callback) with ramp parameters (`vmax`, `amax`, `ihold`,
`irun`, …) and StallGuard settings from the devicetree, and either a `DIAG0`
interrupt or polling of `RAMPSTAT`. The TMC5160's register map is the same
layout (`GCONF 0x00`, `IHOLD_IRUN 0x10`, `RAMPMODE 0x20`, `XACTUAL 0x21`,
`VMAX 0x27`, `XTARGET 0x2D`, `RAMPSTAT 0x35`, `CHOPCONF 0x6C`,
`DRV_STATUS 0x6F`). Every register address the Zephyr driver uses
(`TMC51XX_*` in `zephyr/drivers/stepper/adi_tmc/common/include/adi_tmc_reg.h`)
is identical to the TMC5160 address in the vendor header
`docs/TMC5160-BOB_V1.2/TMC5160_HW_Abstraction.h`, so the register access code
can be shared as is.

### Options

**Option A — extend the upstream `adi,tmc51xx` driver (preferred).**
The TMC5160 is the member of the TMC51xx family with integrated gate drivers.
Start by adding a `adi,tmc5160` compatible next to `tmc51xx` (first as a copy
under `lib/`, like the existing local `simple-stepper` driver; upstream it
later) and only touch what differs:

- chip defaults written at init (`GCONF`, `CHOPCONF`: chopper mode, µstep
  resolution, current range; `GLOBAL_SCALER`, `DRV_CONF`),
- the current setting (run/hold current in `IHOLD_IRUN` plus the BOB's sense
  resistor value),
- velocity/speed unit conversion from the chip clock.

Everything else (bus abstraction in `adi_tmc/bus/`, ramp generator code,
`RAMPSTAT` handling, StallGuard polling) is reused. Also check the SPI
clock: the upstream binding example runs the bus at 8 MHz, which is above the
TMC5160's limit (see above).

**Option B — STEP/DIR mode with the existing `simple-stepper` driver.**
Keep the BOB in `SD_MODE = 1`, keep pulsing `STEP`/`DIR` from the MCU, and
only use SPI once at boot to set current and µstep resolution. The current
firmware keeps working almost unchanged (apart from the 400 steps/rev fix).
This gives up the ramp generator, position readback and StallGuard, and keeps
the 20 µs timer load on the MCU. Useful as a **bring-up step**: it proves
wiring, power and motor before any new driver exists.

**Option C — minimal local SPI driver.**
A small Zephyr `stepper` driver in `lib/stepper_with_target/drivers/stepper/`
that speaks the 40-bit SPI frames and implements `move_to`/`move_by`/`run`/
`stop`/`get_actual_position` with `XTARGET`/`XACTUAL` only. Choose this if
the upstream code turns out too heavy for the chosen MCU or if the register
differences are larger than expected.

**Recommendation:** bring up with **B** (zero driver work, validates the
hardware), then implement **A**. Keep **C** as the fallback.

### Decisions to take

- [ ] **Control mode:** SPI (`SD_MODE = 0`) as the final mode; STEP/DIR only
      for bring-up. Default above: yes.
- [x] **Clock:** the BOB has no crystal; `CLK16` to GND selects the chip's
      internal oscillator. Use it unless the velocity resolution turns out
      too coarse; the exact `clock-frequency` value for the devicetree comes
      from the chip datasheet (internal clock tolerance) and the Zephyr
      driver's `clock-frequency` property.
- [ ] **Chopper mode:** stealthChop (quiet, limited torque at high speed) vs
      spreadCycle (torque) vs automatic switching at `TPWMTHRS`. For a macro
      rail, quiet motion at low speed favours stealthChop; verify torque.
- [x] **Current:** the motor is rated 1.5 A; the BOB's sense resistors are
      75 mΩ (V1.2) and the board is rated 2.8 A RMS, so 1.5 A is well inside
      its range. Set `IRUN` to 1.5 A or a little less (the motor reaches its
      30 N·cm at rated current; the rail needs far less) and `IHOLD` to a
      fraction of that so the motor stays cool during a stack. The register
      values come from the current formula with `IRUN` = 1/32…32/31 of the
      full-scale current in the chip datasheet (not in `docs/` yet).
- [ ] **Wiring:** the E Series motor comes in 4-wire and 8-wire versions. An
      8-wire motor must be connected in series or parallel first (series:
      lower current, more inductance; parallel: 1.5 A per coil would need
      3 A from the driver, above what the BOB should give without extra
      cooling). Check which version was ordered and its wire colours.
- [ ] **Microstep resolution:** 1/256 for positioning fine; the PWA's
      step-size math (`Stack.h`, `expected_step_size`) must be revisited
      because pulses per revolution grow 2× (motor) × resolution.
- [ ] **`DIAG0` to a MCU GPIO** for interrupt-driven "target reached", or
      polling `RAMPSTAT` only (saves one pin; costs up to one poll interval
      of latency).
- [ ] **`REFL`/`REFR` endstop inputs:** wire limit switches to the chip
      directly (hardware stop) or to the MCU?
- [ ] **Cable pinout and connector** as proposed above; confirm `VCC_IO` wiring
      from the BOB schematic (3.3 V from the MCU board vs. fixed 5 V).
- [ ] **5 V converter:** module vs. own circuit; current rating once the dev
      board is chosen.
- [ ] **Motor supply voltage:** 24 V as today, or 20 V?

## Dev board (MCU) candidates

Source: the hardware census at <https://maxhbr.github.io/my-hardware-census/>
(`census.json`, 89 boards). Filtered here for what the design needs: Bluetooth
with **both** roles (peripheral for the PWA, central for the Sony camera),
SPI for the TMC, a 5 V supply input, UART console, and a board definition in
the pinned Zephyr tree (`v4.3.0`).

### Requirements the new design places on the MCU

| Need | Why |
| --- | --- |
| 1 × SPI (or UART) | register access to the TMC5160 |
| 3 GPIO (`EN`, `DIAG0`, optional `SD_MODE`/`CLK16`) | enable, events, mode strap |
| Bluetooth (peripheral for the PWA, central for the Sony camera) | unchanged from today |
| UART console | logs and shell |
| 5 V supply input | the board is powered from the driver board over the cable |
| 3.3 V output (a few mA) | feeds `VCC_IO` of the TMC over the cable, so logic levels match |
| No 5 V on its GPIO | if the TMC runs at 3.3 V logic, the MCU must not be a 5 V-only board |
| Zephyr board support for the `adi_tmc` stepper drivers | the driver selects on `DT_HAS_ADI_TMC51XX_ENABLED`; the board needs SPI and GPIO |

### Shortlist

All boards below exist in the pinned Zephyr tree, expose SPI pins and have
a Bluetooth-capable SoC (the Zephyr `supported` lists are incomplete, so
`spi` missing there is noted in the row). "Proven" means this repository
already builds and flashes the firmware on that board (see `AGENTS.md`),
including the dual-role Bluetooth link to the camera.

| Board | Owned | SoC | Zephyr name | Form factor / connector | Proven here | Verdict |
| --- | --- | --- | --- | --- | --- | --- |
| Seeed XIAO nRF54L15 (Sense) | 7 | nRF54L15 | `xiao_nrf54l15_nrf54l15_cpuapp` | XIAO 14-pin header: 5 V in, 3.3 V out, 11 GPIO (vendor datasheet) | yes | **Top pick**: most modern Nordic SoC, plenty of stock, small; the `xiao_spi` pins (D8/D9/D10) are free |
| Seeed XIAO BLE (Sense) | 17 | nRF52840 | `xiao_ble` | XIAO 14-pin | yes (first board of this firmware) | Strong fallback; large stock; same connector, same shield |
| Nordic nRF54L15 DK | 2 | nRF54L15 | `nrf54l15dk_nrf54l15_cpuapp` | DK with Arduino R3 headers and Nordic expansion header | yes | Best for bring-up: debug probe on board, many free pins, buttons and LEDs; too bulky for the final rail |
| Raytac AN7002Q-DB-5340 | 3 | nRF5340 (+ nRF7002 Wi-Fi) | `raytac_an7002q_db_nrf5340_cpuapp` | module on a header board, **but the headers do not align with the 2.54 mm hole grid**, so it cannot be plugged into a prototyping board; UART console needs a USB-TTL adapter; no on-board debug probe | yes | Works as a firmware test bed, but not for the hand-soldered MCU board; only usable with loose jumper wires. SoC older than the nRF54L15; the Zephyr `supported` list omits `spi` |
| Raytac AN54LQ-DB-15 | 1 | nRF54L15 | `raytac_an54lq_db_15_nrf54l15_cpuapp` | nRF54L15 module on a 2.54 mm header board: 4 LEDs, 4 buttons, UART and SPI on the header; UART console needs a USB-TTL adapter; no on-board debug probe (use the DK's debug out) | no (new in the census) | Same SoC as the top pick, with every module pin on a header; a good second bring-up board and a way to test the nRF54L15 firmware without the XIAO adapter circuitry |
| Seeed XIAO ESP32S3 (Sense) | 2 | ESP32-S3 | `xiao_esp32s3_esp32s3_procpu` | XIAO 14-pin | yes | Works; needs more care with stack and heap sizes on ESP32 |
| Seeed XIAO ESP32-C6 | 3 | ESP32-C6 | `xiao_esp32c6_esp32c6_hpcore` | XIAO 14-pin | yes | Same as the ESP32-S3 |

Boards from the census that **could** work but are weaker choices:

| Board | Owned | Why not (yet) |
| --- | --- | --- |
| nice!nano v2 (nRF52840) | 17 | Pro Micro footprint with LiPo charger; Zephyr board `promicro_nrf52840` exists. Same SoC as XIAO BLE, but the Pro Micro header exposes fewer GPIO than a XIAO and power wiring is oriented to batteries (confirm pin use from the vendor pinout) |
| Adafruit Feather nRF52840 Express | 1 | Feather headers with SPI, good Zephyr support; larger than needed; one unit only |
| Arduino Nano 33 BLE Sense | 1 | Arduino Nano header; GPIO is not 5 V tolerant and the board is normally fed via USB or `VIN`; confirm the power pins from the vendor datasheet |
| MinewSemi ME54BE01 (nRF54L15) | 1 | Same SoC as the top pick, no Zephyr board definition in the tree |
| MinewSemi MS88EX2 (nRF52840) | 1 | No Zephyr board definition in the tree |
| Nordic nRF52840 Dongle | 3 | No external pins led out; only useful as a Bluetooth sniffer |
| Raytac MDBT50Q-CX-40 Dongle (nRF52840) | 3 | Same: a USB dongle, no pins for the driver |
| nRF7002 DK (nRF5340 + Wi-Fi) | 1 | Zephyr `supported` list for this board omits `spi` and `ble` (the nRF5340 can do both, as the Raytac board shows); Wi-Fi not needed; large DK |
| XIAO MG24 Sense (Silabs EFR32MG24) | 1 | `supported` lacks `spi` and `ble` in the pinned tree; one unit only |
| WeAct STM32WB55 Core | 1 | Zephyr supports Bluetooth on the STM32WB family through a driver that talks to the radio coprocessor (`st,stm32wb-rf`, driver `ipm_stm32wb.c`), and the board definition has SPI1 on PA4/PA5/PB4/PB5, 2.54 mm headers and a 5 V input pin. What holds it back: (1) the radio coprocessor ships with ST's "Full Stack" firmware, which must be replaced by the HCI-layer binary with STM32CubeProgrammer and a debug probe before Bluetooth works; (2) the board's `supported` list omits `ble` and no Bluetooth sample in the pinned tree is set up for it; (3) one unit only. Worth trying if the nRF54L15 boards are not wanted, but it is a porting project, not a proven path |
| ESP32-C3 boards (SuperMini ×4, Stamp C3 ×2, DevKitM-1, Wemos C3 Mini ×8) | 15 | Zephyr has an ESP32-C3 Bluetooth controller port and the NimBLE central role, so they *could* work; but none is proven in this repo and the `supported` lists omit `ble`. The SuperMini/Stamp form factors also expose only a few GPIO |
| B-U585I-IOT02A Discovery (STM32U585 + STM32WB0 module) | 1 | Has BLE through the onboard WB0 module (`zephyr,bt-hci-uart` in the board dts); `supported` omits `ble`; large DK |
| NUCLEO-H745ZI-Q, STM32H747I-DISCO, NUCLEO-F767ZI | 1 each | No Bluetooth radio on the MCU; the H745/H747 boards would need the X-NUCLEO-IDB05AI or similar |
| ESP32-S3 DevKitC-1, ESP-WROVER-KIT, M5Stack CoreS3/AtomS3 | 1 each | Work like the XIAO ESP32-S3 but bigger; no advantage |
| Seeed Wio Terminal (SAMD51 + RTL8720DN) | 2 | Zephyr has a `wio_terminal` board (SPI, UART, Raspberry-Pi-style 40-pin header), but its Bluetooth comes from a separate Realtek RTL8720DN chip, and Zephyr has no driver or HCI binding for that chip: the board's device tree only sets up the SPI and UART lines to it. So it has **no Bluetooth in Zephyr**. It could only work as the MCU with a separate Bluetooth module, which is more work than using an nRF54L15 board. Useful otherwise: 40-pin header on a 2.54 mm grid, buttons and a display for a future control panel |

Excluded: 8-bit AVRs (Uno, Nano, Mega, Leonardo, Pro Micro, Digispark),
ESP8266 boards (no BLE), ESP32-S2 boards (no BLE), RP2040/RP2350 (no
Bluetooth), Teensy 4.x (no BLE), SBCs (Raspberry Pi, NanoPi, ODROID,
Luckfox), Wi-Fi-only or proprietary boards (W801, Flipper WiFi board).

### Recommendation

Use the **nRF54L15 DK** for bring-up of the driver board (debug probe,
free pins, no soldering on a tiny module), then move to the **XIAO
nRF54L15** for the hand-soldered MCU board. Keep the **XIAO BLE** as the
fallback with the same connector and the same shield; seven and seventeen
units are in stock respectively. The **Raytac AN54LQ-DB-15** is the same
SoC with every module pin on a 2.54 mm header; use it as a second board for
testing the nRF54L15 firmware next to the XIAO, and note that neither
Raytac board has a debug probe (borrow the DK's). The **Raytac
AN7002Q-DB-5340** (three in stock) stays a firmware test bed, but its
headers do not line up with the 2.54 mm hole grid, so it does not fit the
hand-soldered prototyping board. Define the TMC connection once as a shield
(`app/boards/shields/tmc5160_rail`, uses `xiao_spi` = D8/D9/D10 plus D3/D4
for `EN`/`DIAG0`), so the same overlay serves both XIAO boards and the DK
(with its Arduino-header mapping).

- [x] **MCU board connector:** XIAO shields (see "Wiring the XIAO to the
      driver board").

## Open questions

- Homing: the chip can stop on `REFL`/`REFR` in hardware (`SWMODE`, `RAMPSTAT`
  .`status_stop_l/r`) and `RAMPMODE = 256` relocates `XACTUAL` without
  motion. Is a limit switch wanted, or is StallGuard2-based homing enough?
- `Stack.h` keeps `stepps_of_stack = malloc(4000 ints)`; with 400 steps/rev
  and finer µsteps the per-image travel in µsteps changes; check that the
  stack planner's limits still hold.
- The existing closed-loop motor (`iCL42-06`) has its own driver; the TMC5160
  setup uses a plain stepper, so the 24 V → motor path and the current
  setting have to be redone. The BOB's `VS` input is limited to **9…36 V**
  by its MOSFETs, which covers 24 V (and 20 V) with margin.
- Power sequencing: the TMC5160 datasheet asks for `VCC`/`VCC_IO` before or
  with `+VM`; the MCU must not hold SPI lines into an unpowered chip.

## References

- [`docs/TMC5160-BOB_V1.2/README.md`](docs/TMC5160-BOB_V1.2/README.md): vendor
  register header, TMC-API, eval-board init sequence (MIT), list of what is
  still missing (datasheet, BOB schematic).
- Zephyr `adi,tmc51xx` binding:
  `zephyr/dts/bindings/stepper/adi/adi,tmc51xx-spi.yaml` and
  `zephyr/drivers/stepper/adi_tmc/tmc51xx/tmc51xx.c`.
- Current stepper glue code: `lib/stepper_with_target/`, `app/src/main.cpp`.
