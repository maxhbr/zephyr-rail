# TMC5160-BOB V1.2 reference material

Collected while planning the new rail hardware (see
[`../../IDEA_NEW-HARDWARE_TMC5160.md`](../../IDEA_NEW-HARDWARE_TMC5160.md)).
The TMC-API and TMC-EvalSystem files were downloaded on 2026-12-09 from the
official Analog Devices GitHub repositories; the two BOB PDFs are the vendor's
documents. Nothing here is a re-typed copy.

## Still missing: the chip datasheet

The TMC5160-BOB documents are here now (see below). Still missing is the
**TMC5160 (TMC5160A) chip datasheet**, because `www.analog.com` was not
reachable from the machine that collected the rest:

| Document | Where to get it | Why it matters |
| --- | --- | --- |
| TMC5160A datasheet (rev 1.17 or newer) | <https://www.analog.com/en/products/tmc5160.html> -> "Data Sheets" | Register bit layouts, the current-setting formula, SPI timing (max. `SCK` with the internal clock), velocity units |

Download it into this directory and delete this section once it is here.

## BOB facts (from `TMC5160-BOB_datasheet_rev1.10.pdf`, revision V1.10, 2021-02-01)

| Item | Value |
| --- | --- |
| Chip | TMC5160-TA |
| Supply `VS` (right pin 12) | 9…36 V, limited by the MOSFETs (AO4882) |
| Phase current | 2.8 A RMS continuous, 3.1 A peak |
| Sense resistors | 75 mΩ (V1.2; V1.1 had another value) |
| Logic supply `VCC_IO` (left pin 1) | 3.3 V or 5 V, wired by the user; chip's own `5V_OUT` on left pin 2 |
| Configuration | SPI (`CSN`, `SCK`, `SDI`, `SDO` = left pins 3…6); `SCK` "up to 6 MHz with external CLK" |
| Mode | Solder option: R2 = internal ramp generator over SPI (default), R1 = STEP/DIR (`STEP` = `REFL`, `DIR` = `REFR`) |
| Clock | `CLK16` (left pin 8) pulled to GND = internal clock; no crystal on the BOB |
| Other signals | `DRV_ENN` (left 9), `REFL`/`REFR` (left 10/11), `DIAG0` (right 19), `ENCA`/`ENCB`/`ENCN` (right 20…22) |
| Motor | `B2`/`B1`/`A2`/`A1` = right pins 14…17 |
| Board | 1.5" x 1.1", two rows of 11 pins on a 0.1" grid, optional 150 µF low-ESR capacitor on `VS` |

## What is here

| File | Source | License | Content |
| --- | --- | --- | --- |
| `TMC5160_HW_Abstraction.h` | [analogdevicesinc/TMC-API](https://github.com/analogdevicesinc/TMC-API/tree/master/tmc/ic/TMC5160) @ `a3e471ff5b85` | MIT (`TMC-API_LICENSE.txt`) | Complete register map with addresses, bit masks and shifts, as published by the chip vendor |
| `TMC5160.h`, `TMC5160.c` | same | MIT | Register read/write API, write-only register shadow cache |
| `TMC-API_TMC5160_README.md` | same | MIT | How the SPI/UART datagrams are built, CRC use for UART |
| `TMC-EvalSystem_TMC5160_eval.c` | [analogdevicesinc/TMC-EvalSystem](https://github.com/analogdevicesinc/TMC-EvalSystem/tree/master/boards) @ `2a416cf899df` | MIT | Vendor's own bring-up sequence for the TMC5160-EVAL (register preset, VM checks, SAP/GAP parameter mapping) |
| `registercall_hierarchy_flowchart_SPI.svg` | analogdevicesinc/TMC-API | MIT | Call flow of a SPI register access |
| `TMC5160-BOB_datasheet_rev1.10.pdf` | Analog Devices / Trinamic, product documentation | vendor document | Breakout board description: pin list, bill of materials, schematic, mode selection |
| `TMC5160_BOB_Layout_Data_V1.2.PDF` | Analog Devices / Trinamic, Altium print | vendor document | Schematic and PCB layout data of board revision 1.2 (sense resistors changed to 75 mΩ) |

Register addresses relevant to this project (from `TMC5160_HW_Abstraction.h`):

| Register | Address | Used for |
| --- | --- | --- |
| `GCONF` | `0x00` | Global config: `en_pwm_mode` (stealthChop), `shaft` (direction), `diag0_*` |
| `GSTAT` | `0x01` | Reset / driver error / SG2 flags (read to clear) |
| `IHOLD_IRUN` | `0x10` | Standby and run current (0…31 + bits 16/17), `IHOLDDELAY` |
| `RAMPMODE` | `0x20` | 0 = positioning, 1 = hold position, 2/3 = velocity (left/right), 8 = hold, 256 = relocate |
| `XACTUAL` / `XTARGET` | `0x21` / `0x2D` | Actual and target position (signed 32-bit, in µsteps) |
| `VSTART`, `A1`, `V1`, `AMAX`, `VMAX`, `DMAX`, `D1`, `VSTOP`, `TZEROWAIT` | `0x23`…`0x2C` | Ramp generator parameters |
| `RAMPSTAT` | `0x35` | `status_target_reached`, `status_stop_l/r`, `zero_velocity` |
| `SWMODE` | `0x34` | Endstop / reference switch handling, `soft_stop`, `sg_stop` |
| `CHOPCONF` | `0x6C` | µstep resolution, `MRES`/`microstep_res` interpolation, chopper mode, current range |
| `DRV_STATUS` | `0x6F` | StallGuard2 result, `standstill`, overtemperature / open load flags |
| `TPWMTHRS` | `0x13` | stealthChop ↔ spreadCycle velocity threshold |

## Note on Zephyr

The Zephyr tree in this repository (`v4.3.0`) ships drivers for the closely
related `adi,tmc50xx` and `adi,tmc51xx` controllers under
`zephyr/drivers/stepper/adi_tmc/`. The TMC5160 uses the same register layout
for motion control (`XACTUAL`, `XTARGET`, ramp registers at the same
addresses); see the idea document for the planned driver approach.
