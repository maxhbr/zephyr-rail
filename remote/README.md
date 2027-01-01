# Rail remote for the ESP32-S3-BOX-3

A standalone Zephyr application that turns an Espressif ESP32-S3-BOX-3 into a
Bluetooth remote control for the rail. It is an alternative to the PWA for a
desk setup: no phone, no browser, just the touchscreen.

It speaks the same protocol as the PWA (see `app/src/pwa_service.cpp`): it
connects to the rail's GATT service, sends ASCII commands such as
`rail go_nm 500` and parses the `ACK:`/`ERR:`/`STATE {json}` replies.

## Build and flash

From the repository root (inside `nix develop`, or prefixed with
`nix develop --command`):

```
just remote-build         # or: west-esp32s3_box3-build from the repository root
just remote-flash         # or: west-esp32s3_box3-build-and-flash from the repository root
```

The flash target uses the ESP32-S3-BOX-3's native USB (`usb_serial` JTAG) port.
Hold **BOOT** while pressing **RST** if the port does not show up.

## Try it on the host

`just remote-simulate` builds the same UI for Zephyr's `native_sim` board and
opens it in a 320x240 SDL window (2x zoom). The mouse acts as the touchscreen.
Bluetooth is replaced by a fake rail inside the simulator that answers with the
same `ACK:`/`ERR:`/`STATE` lines as the real one, moves at a fixed speed and
walks through a stack frame by frame, so the whole UI can be exercised without
hardware. Press **Connect** to "find" it.

The sim selects the fake rail with `CONFIG_REMOTE_RAIL_LINK_SIM=y` in
`remote/boards/native_sim.conf`; the UI itself is unchanged.

## Pairing

The rail only accepts commands over an encrypted link. The remote pairs on the
first connection (just works, LE Secure Connections only) and stores the bond
in settings. Later connections reuse the bond; if pairing fails, erase the
flash of the remote or delete the bond on the rail and retry.

## Using it

The top bar shows the connection state, whether the rail's camera remote is
connected, and the rail's current position. The **Connect** button scans for
devices named `ZephyrRail*`; the first one found is used.

- **Move**: jog by a step (1, 10, 50, 100 µm), go to a percentage of the
  bounds with the slider, go to the lower/upper bound, set the bounds to the
  current position.
- **Stack**: start a stack by step size (µm) or by number of shots, trigger a
  camera recording.
- **Setup**: wait times before/after each shot, speed preset, single shot.
- **STOP** always sends `rail stop`.

## Layout

```
remote/
  boards/esp32s3_box3/    out-of-tree board definition (see below)
  src/rail_link.h         the rail as the UI sees it (RailLink)
  src/rail_link_ble.cpp   RailLink over Bluetooth (ESP32-S3-BOX-3)
  src/rail_link_sim.cpp   RailLink backed by a fake rail (native_sim)
  src/rail_client.*       Bluetooth central: scan, pair, discover, commands
  src/rail_status.*       parser for the rail's status messages
  src/ui.*                LVGL user interface
  prj.conf                Kconfig configuration
```

### Why the board lives here

Zephyr v4.3.0, the version pinned in `flake.nix`, has no ESP32-S3-BOX-3 board
definition. `remote/boards/esp32s3_box3/` adds it as an out-of-tree board and
`remote/CMakeLists.txt` registers it through `BOARD_ROOT`. It uses the
ESP32-S3-WROOM-1-N16R8 (16 MB flash, 8 MB octal PSRAM) SoC definition, the
ILI9342C display over MIPI-DBI SPI and the GT911 touch controller over I2C.

When Zephyr gains an upstream `esp32s3_box3` board, delete this directory and
drop the `BOARD_ROOT` lines from `remote/CMakeLists.txt`.
