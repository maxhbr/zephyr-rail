# IDEA: alternatives to the TMC5160-BOB as the rail driver

Status: **idea, nothing implemented yet.** Companion to
[`IDEA_NEW-HARDWARE_TMC5160.md`](IDEA_NEW-HARDWARE_TMC5160.md), which fixes the
rest of the new hardware (two boards, 400-step stepper, MCU board). This file
only asks: **which driver board moves the motor?**

## What the driver has to do

Known from the TMC5160 idea and the current firmware (`lib/stepper_with_target`,
`app/src/StateMachine.cpp`):

| Requirement | Value | Source |
| --- | --- | --- |
| Motor | STEPPERONLINE E Series NEMA 17, 0.9°, 400 full steps per revolution, 30 N·cm, rated 1.5 A, 42 × 38 mm (see TMC5160 idea) | decision |
| Rail pitch | 2 mm per revolution (HiWin KK5002P) | `README.md` |
| Travel speed | 5, 10, 15 rpm (set by the state machine; PWA can send other rpm values) | `StepperWithTarget::set_speed()` |
| Position feedback | position is tracked by the MCU today (pulse count), no encoder | current firmware |
| Motor supply | 24 V today (20 V was mentioned for the new design, to be confirmed) | decision pending |
| Control interface | step/dir pulses, or a bus (SPI/UART) for config and motion control | depends on driver |

Resulting step rates for a 400-step motor:

| Speed | Full steps/s (1/1) | 1/16 | 1/32 | 1/256 |
| --- | --- | --- | --- | --- |
| 5 rpm | 33 | 533 | 1 067 | 8 533 |
| 10 rpm | 67 | 1 067 | 2 133 | 17 067 |
| 15 rpm | 100 | 1 600 | 3 200 | 25 600 |

Zephyr's step/dir drivers generate pulses either from a work item (software;
good to a few kHz) or from a hardware counter (`CONFIG_STEP_DIR_STEPPER_COUNTER_TIMING`,
default on; good to tens of kHz, needs a free timer). All three shortlisted
MCU boards (XIAO nRF54L15, XIAO BLE, nRF54L15 DK) list `counter` support.
Resolution per rail travel: at 1/16 a 400-step motor gives 6 400 µsteps per
revolution, i.e. about 0.3 µm of rail travel per µstep, far below what the
stack needs.

## Driver boards in the census

| Driver board | Owned | Type | Zephyr support in the pinned tree (`v4.3.0`) |
| --- | --- | --- | --- |
| **TMC5160-BOB** (census: "TMC5160TA stepper motor driver module (BOB)") | 2 | step/dir or SPI/UART, motion controller, external MOSFETs, up to 20 A | `adi,tmc51xx` driver covers the register set (see TMC5160 idea) |
| **TMC2209 (WANGCL, "V2.0 MKS"-style module)** | 1 | step/dir, UART for config, silent stepper driver (stealthChop); on Watterott's TMC2209 carrier: motor supply 5.5…28 V, 1.7 A RMS max (chip limit is higher with better cooling; check the module's sense resistors) | `adi,tmc2209` driver: step/dir + `MS1`/`MS2` pins, **no UART** config |
| **TB6612FNG** (iHaospace) | 1 | dual H-bridge for DC motors, 1.2 A per channel continuous (3 A peak), motor supply 2.5…13.5 V, **15 V absolute max** | `zephyr,h-bridge-stepper` driver (4 GPIO per stepper, full/half step) |
| DRV8825 module (generic) | 6 | step/dir stepper driver; on Pololu's module: 8.2…45 V, about 1.5 A per coil without a heatsink (more with cooling), six microstep resolutions down to 1/32 | step/dir; works with the `simple-stepper`/`step_dir` driver, no Zephyr binding of its own |
| DM320T (OMC/Stepperonline digital driver) | 1 | step/dir digital driver with opto-isolated inputs; voltage, current and microstep ranges are from memory (vendor page not reachable from here), confirm on the module's label or datasheet | step/dir; the opto inputs may need 5 V-level signals or a series resistor |
| A4988-style sockets on the CNC shields | 3 shields | carriers for A4988/DRV8825 modules | same as the module plugged in |

## Does each one work?

### TMC2209 — yes, with limits

- **Voltage:** 5.5…28 V on Watterott's carrier (the chip itself is rated
  4.75…29 V). 24 V is inside the range but close to the top; a 20 V supply
  gives more margin.
- **Current:** 1.7 A RMS on Watterott's carrier (chip limit 2 A RMS with
  good cooling). Without a heatsink stay near 1.2…1.5 A. The 400-step motor's
  rated current has to be below that (check the motor datasheet).
- **Microstepping:** 1/8 by default, 1/2 to 1/64 via the `MS1`/`MS2` pins
  (module-dependent), 1/2…1/256 via UART. Zephyr's `adi,tmc2209` driver only drives `MS1`/`MS2`
  and step/dir; it has no UART configuration, so the current setting and
  stealthChop tuning are whatever the module's trimpot and strap give.
  Higher resolutions and current control would need a UART extension to the
  driver (the chip's UART is a single wire with 1 kΩ resistors).
- **Step rate:** fine. At 1/8 or 1/16 and 15 rpm the MCU must emit 800…1 600
  steps/s, which the hardware-timed step/dir driver handles easily. 1/256
  from the MCU would need 25 600 steps/s: too fast for software toggling,
  marginal even with the counter timer; the chip interpolates between
  microsteps anyway, so 1/16 is enough.
- **No motion controller:** ramps, position keeping and "target reached" stay
  in the firmware as today. Stall detection (StallGuard) exists in the chip
  but needs UART.
- **Verdict:** works with the existing step/dir firmware and the existing
  `simple-stepper`-style driver; least software work of all options. Only
  one module owned, and it is a different chip than the one the firmware's
  `adi,tmc` plan targets.

### TB6612FNG — no, not on 20…24 V

- **Voltage is the killer:** motor supply 2.5…13.5 V, 15 V absolute max. The
  rail runs on 20…24 V. It would need its own lower motor supply (e.g. 12 V)
  and a 12 V-capable motor; then the motor loses torque at speed.
- **Current:** 1.2 A continuous per channel, 3 A peak; stepper coils are
  driven continuously, so 1.2 A is the real limit. Fine for a small NEMA 17,
  not for a 400-step motor at rated current.
- **Microstepping:** the Zephyr `zephyr,h-bridge-stepper` driver does full
  and half step only (lookup table). Half step on a 400-step motor is 800
  steps/rev, about 2.5 µm of rail travel per step. Coarse, noisy, and the
  motor runs hotter because full current goes through the coils at every
  step.
- **Verdict:** a brushed-DC motor part. Keep it for other projects.

### DRV8825 (6 owned) — yes, as the plain step/dir workhorse

- **Voltage:** 8.2…45 V, so 24 V is comfortable.
- **Current:** 1.5 A per coil continuous, 2.2 A with a heatsink and airflow.
  Many modules ship with the current sense resistor set for about 1.5…2 A.
- **Microstepping:** 1/32 max via `M0`/`M1`/`M2` pins; at 15 rpm and 1/32
  that is 3 200 steps/s, within reach of the hardware-timed step/dir driver.
- **Zephyr:** there is no `ti,drv88xx`-style binding for the DRV8825 module
  (the in-tree `ti,drv84xx` binding is for TI's own SPI stepper controllers,
  not this module). It behaves exactly like the current `simple-stepper`
  driver: step, dir, enable (active low on `nEN`), three microstep pins. The
  existing `simple-stepper` driver plus three more GPIO for `M0`/`M1`/`M2`
  is all it needs.
- **Downsides:** audible noise at standstill and low speed (no
  stealthChop), no current reduction at standstill unless `nEN` is used,
  and 1/32 limits smoothness during the stack.
- **Verdict:** best "boring but reliable" choice. Six in stock.

### DM320T — yes, with the right signals

- **Voltage/current:** 20…50 V supply, 0.3…2.2 A RMS, a "real" industrial
  driver. Good match for 24 V and a 400-step NEMA 17.
- **Inputs:** opto-isolated step/dir/enable inputs, commonly driven from 5 V
  through built-in or series resistors. With a 3.3 V MCU, check that the
  module's input threshold is met or add a transistor/level shifter.
  (The census lists TXS0108E level shifters ×3 — but those are for buses,
  not for driving opto inputs; a transistor or a 74HCT125 is the right tool.)
- **Microstepping:** DIP switches, typically 1/1 to 1/32 or 1/64 depending
  on the model. Step rate is fine.
- **Verdict:** sturdy and tolerant, but check the input threshold first.
  One owned.

### TMC5160-BOB — reference (see the other idea)

Still the most capable option: on-chip motion controller, position readback,
StallGuard2, stealthChop, up to 20 A with external MOSFETs. Cost: the
firmware must move from pulse counting to the motion-controller model and the
Zephyr driver needs a TMC5160 addition. Two owned.

## Other alternatives (not in the census)

| Option | Comment |
| --- | --- |
| **TMC2209 via UART (like the SilentStepStick)** | Same chip, single-wire UART for current, microstepping up to 1/256, stealthChop, StallGuard. Would need a UART extension in the Zephyr `adi,tmc2209` driver. |
| **TMC5160 in STEP/DIR mode** | Use the BOB in `SD_MODE = 1` with the existing step/dir firmware; still needs SPI once at boot to set current and µstep resolution. This is the bring-up path in the TMC5160 idea. |
| **TMC2130 / TMC5160 silent step sticks** | Same family; the SPI step sticks are covered by the same driver work as the TMC5160. |
| **A4988** | older 8…35 V, 1 A (2 A peak); like DRV8825 but louder and hotter; no reason to prefer it. |
| **Closed-loop stepper with integrated driver (current iCL42-06)** | the current hardware; keep it as the reference setup until the new hardware moves the rail. |

## Comparison

Numbers for TMC2209 and TMC5160 are from Watterott's SilentStepStick
comparison table (their carriers, not the modules in the census); DRV8825
numbers are from Pololu's DRV8825 carrier page; TB6612FNG numbers are from
SparkFun's hookup guide. The DM320T figures could not be checked (the vendor
page was not reachable). The modules in the census are clones or other
carriers, so their sense resistors and cooling may differ. The TMC2209 and
TMC5160 chip datasheets could not be downloaded here (see
`docs/TMC5160-BOB_V1.2/README.md`).

| | TMC5160-BOB | TMC2209 | DRV8825 | DM320T | TB6612FNG |
| --- | --- | --- | --- | --- | --- |
| On 20/24 V | yes (10…35 V on Watterott's carrier, more on the BOB) | yes (≤ 28 V carrier, ≤ 29 V chip) | yes (≤ 45 V) | yes (20…50 V) | **no (≤ 15 V)** |
| Continuous current | 3 A RMS on Watterott's carrier; more on the BOB with external MOSFETs | 1.7 A RMS carrier, less without cooling | ~1.5 A per coil (more with cooling) | 0.3…2.2 A RMS (module setting) | 1.2 A per channel |
| Max µstep resolution | 1/256 | 1/64 by pins, 1/256 by UART | 1/32 | 1/32 or 1/64 (model; check) | half step |
| Quiet at low speed (stealthChop) | yes | yes (default on the module) | no | no (but often quieter than DRV8825 at speed) | no |
| Motion controller (ramps, position) | yes | no | no | no | no |
| Stall detection | StallGuard2 | only via UART | no | no | no |
| Zephyr work | add `adi,tmc5160` to the `tmc51xx` driver | none (step/dir), UART config optional | none (step/dir, 3 extra GPIO for `M0..M2`) | none (step/dir) | none, but unsuitable |
| Owned | 2 | 1 | 6 | 1 | 1 |
| Verdict | best features, most software work | least software work, single unit | safe default | sturdy, check inputs | unsuitable on 24 V |

## Recommendation

1. **Bring-up and first movement:** **DRV8825** (six in stock, 45 V rating,
   1/32 µstepping, same step/dir wiring as today). It gets the rail moving on
   the new two-board setup with the current firmware, before any TMC5160
   software exists.
2. **Final driver:** **TMC5160-BOB** for the motion controller features. If
   the TMC5160 software turns out to be too much work, the **TMC2209** is
   the step/dir fallback with the least work, but it is a single module and
   the current setting is fixed by the trimpot.
   Both are step/dir-compatible, so the driver board can carry either one
   and the MCU cable does not change (step/dir needs `STEP`, `DIR`, `EN`
   and three microstep pins instead of SPI).

3. **Not:** the TB6612FNG (voltage). The DM320T is a fallback if a DRV8825
   module fails.

## What stays the same for all step/dir drivers

- The firmware keeps counting steps: `StepperWithTarget` and the state
  machine do not change. Only `pulses_per_rev` must become a devicetree
  property (`full-steps-per-rev = <400>`, times the driver's microstep
  setting).
- `set_speed_rpm()` already converts rpm into a step interval, so speeds
  stay at 5/10/15 rpm.
- Enable polarity: DRV8825 `nEN` and TMC2209 `EN` are **active low**; the
  DM320T enable input (if wired) is opto-isolated. Check the overlay.

## Open questions

- Motor current: the chosen motor is rated 1.5 A. That is right at the
  limit of the TMC2209 carrier (1.7 A RMS) and the DRV8825 without a
  heatsink (about 1.5 A per coil), so run both a little below rated current
  and watch the temperature; the TMC5160-BOB has margin. The 400-step motor
  gives its 30 N·cm at rated current; the rail needs much less.
- Wiring: if the motor is the 8-wire version, connect the coils in series
  (1.5 A, both coils) before connecting it to any of these drivers.
- Are 1/32 steps (DRV8825) smooth enough for the stack, or do we need
  1/256 and therefore a TMC driver?
- Should the driver board have a socket so TMC5160-BOB, TMC22xx and
  DRV8825/TMC2209 modules can be swapped in the same footprint? A
  StepStick-style socket (12 + 13 pins, 0.6 in) plus a separate 2×8 header
  footprint for the BOB works for both.
- Supply voltage: 24 V or 20 V? Affects TMC2209 margin (29 V max) and the
  TB6612 (irrelevant, excluded) and the DM320T minimum (20 V).
- Is the PWA's step-size math (`Stack.h`) affected by 400 steps/rev and
  the chosen microstep resolution? Yes: `expected_step_size` and the stack
  planner assume today's 200-step/1-256 resolution; revisit.

## References

- [`IDEA_NEW-HARDWARE_TMC5160.md`](IDEA_NEW-HARDWARE_TMC5160.md): two-board
  split, cable, TMC5160 driver plan, MCU candidates.
- Zephyr drivers in the pinned tree: `zephyr/drivers/stepper/adi_tmc/tmc22xx.c`
  (`adi,tmc2209`), `zephyr/drivers/stepper/h_bridge_stepper.c`
  (`zephyr,h-bridge-stepper`), `zephyr/drivers/stepper/step_dir/`
  (pulse generation, hardware counter timing).
- [`docs/TMC5160-BOB_V1.2/`](docs/TMC5160-BOB_V1.2/README.md) for the
  TMC5160 register map.
