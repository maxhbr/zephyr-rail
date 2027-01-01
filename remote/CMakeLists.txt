# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

set(BOARD esp32s3_box3/esp32s3/procpu)

# Out-of-tree board: the upstream Zephyr tree does not know the ESP32-S3-BOX-3,
# so point BOARD_ROOT at this app (remote/boards/esp32s3_box3).
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(zephyr_rail_remote)

zephyr_library_compile_options(-std=c++17)

FILE(GLOB app_sources src/*.cpp)
# The UI reaches the rail through RailLink; which implementation backs it
# is selected by Kconfig (Bluetooth central on the ESP32-S3-BOX-3, a fake
# rail in the simulator).
if(CONFIG_REMOTE_RAIL_LINK_SIM)
  list(FILTER app_sources EXCLUDE REGEX "src/rail_link_ble\\.cpp$")
  list(FILTER app_sources EXCLUDE REGEX "src/rail_client\\.cpp$")
else()
  list(FILTER app_sources EXCLUDE REGEX "src/rail_link_sim\\.cpp$")
endif()

target_sources(app PRIVATE ${app_sources})
