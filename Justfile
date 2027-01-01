# The firmware recipes need the west commands from `nix develop`.
#
# Naming: <rail>-<board>-<action>
#   icl42    the rail with the iCL42-06 stepper, wired to step/dir/enable
#   tmc5160  the rail with the TMC5160-BOB, wired to SPI

# List the available recipes
default:
    @just --list --unsorted

# --- TMC5160 rail -------------------------------------------------------------

# Build for the XIAO BLE
[group('TMC5160 rail')]
[working-directory('app')]
tmc5160-xiao-ble-build:
    west-xiao_ble-tmc5160-build

# Build and copy to the XIAO BLE, double-tap reset to mount it
[group('TMC5160 rail')]
[working-directory('app')]
tmc5160-xiao-ble-flash:
    ./flash-xiao-ble.sh tmc5160

alias tmc5160-xiao-bel-flash := tmc5160-xiao-ble-flash

# --- iCL42 rail ---------------------------------------------------------------

# Build for the XIAO BLE
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-ble-build:
    west-xiao_ble-build

# Build and copy to the XIAO BLE, double-tap reset to mount it
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-ble-flash:
    ./flash-xiao-ble.sh

# Build for the XIAO nRF54L15
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-nrf54l15-build:
    west-xiao_nrf54l15_nrf54l15_cpuapp-build

# Build and flash the XIAO nRF54L15
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-nrf54l15-flash:
    west-xiao_nrf54l15_nrf54l15_cpuapp-build-and-flash

# Build for the XIAO ESP32S3
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-esp32s3-build:
    west-xiao_esp32s3_esp32s3_procpu-build

# Build and flash the XIAO ESP32S3
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-esp32s3-flash:
    west-xiao_esp32s3_esp32s3_procpu-build-and-flash

# Build for the XIAO ESP32C6
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-esp32c6-build:
    west-xiao_esp32c6_esp32c6_hpcore-build

# Build and flash the XIAO ESP32C6
[group('iCL42 rail')]
[working-directory('app')]
icl42-xiao-esp32c6-flash:
    west-xiao_esp32c6_esp32c6_hpcore-build-and-flash

# Build for the nRF54L15 DK
[group('iCL42 rail')]
[working-directory('app')]
icl42-nrf54l15dk-build:
    west-nrf54l15dk_nrf54l15_cpuapp-build

# Build and flash the nRF54L15 DK
[group('iCL42 rail')]
[working-directory('app')]
icl42-nrf54l15dk-flash:
    west-nrf54l15dk_nrf54l15_cpuapp-build-and-flash

# Build for the Raytac AN7002Q
[group('iCL42 rail')]
[working-directory('app')]
icl42-raytac-build:
    west-raytac_an7002q_db_nrf5340_cpuapp-build

# Build and flash the Raytac AN7002Q
[group('iCL42 rail')]
[working-directory('app')]
icl42-raytac-flash:
    west-raytac_an7002q_db_nrf5340_cpuapp-build-and-flash

# --- Rail remote (ESP32-S3-BOX-3) --------------------------------------------

# Build the rail remote, see remote/README.md
[group('rail remote')]
remote-build:
    west-esp32s3_box3-build

# Build and flash the rail remote over USB
[group('rail remote')]
remote-flash:
    west-esp32s3_box3-build-and-flash

# Run the rail remote UI on the host in an SDL window, against a fake rail, stop it with Ctrl-C
[group('rail remote')]
remote-simulate:
    west-esp32s3_box3-simulate-and-run

# --- Firmware in general ------------------------------------------------------

# Build the firmware for all rails and boards
[group('firmware')]
build-all: tmc5160-xiao-ble-build icl42-xiao-ble-build icl42-xiao-nrf54l15-build icl42-xiao-esp32s3-build icl42-xiao-esp32c6-build icl42-nrf54l15dk-build icl42-raytac-build native-sim-build

# Delete all firmware builds, needed if CMake fails after an update of the flake inputs
[group('firmware')]
clean:
    rm -rf app/builds

# Build the simulation, without hardware and Bluetooth
[group('firmware')]
[working-directory('app')]
native-sim-build:
    west-native_sim-build

# Build and run the simulation, stop it with Ctrl-C
[group('firmware')]
[working-directory('app')]
native-sim-run:
    west-native_sim-build-and-run

# Test the TMC5160 driver against an emulated chip
[group('firmware')]
[working-directory('app')]
test:
    west build --pristine=auto --build-dir builds/test-tmc5160 -b native_sim/native/64 tests/tmc5160
    ./builds/test-tmc5160/zephyr/zephyr.exe

# Show the serial output of an ESP32 board
[group('firmware')]
[working-directory('app')]
esp32-monitor:
    west-espressif-monitor

# --- Project ------------------------------------------------------------------

# Fetch Zephyr and its modules, needed after cloning and after changing pins
[group('project')]
init:
    nix run .#init

# Format and lint all files
[group('project')]
fmt:
    nix fmt

# Run the checks of the flake
[group('project')]
check:
    nix flake check

# Serve the PWA on http://localhost:8000
[group('project')]
web:
    python3 -m http.server 8000 --directory app/web_interface

# Show the slides on http://localhost:3030
[group('project')]
slides:
    nix run .#slidev

# Render the mermaid diagrams to svg
[group('project')]
diagrams:
    nix run .#entr-mermaid -- electronics/sketch.mmd --once
    nix run .#entr-mermaid -- app/mermaid.StateMachine.mmd --once

# Build the 3D printed parts, the arguments are passed to 3d-print.scad/build.sh
[group('project')]
[working-directory('3d-print.scad')]
scad *args:
    nix run ..#scad-build -- {{ args }}
