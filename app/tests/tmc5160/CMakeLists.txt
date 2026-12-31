# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

set(STEPPER_LIB ${CMAKE_CURRENT_SOURCE_DIR}/../../../lib/stepper_with_target)
list(APPEND DTS_ROOT ${STEPPER_LIB})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(tmc5160_test)

# Part of the app instead of the static library, for the link order on native_sim
target_sources(app PRIVATE
    src/main.cpp
    src/tmc5160_emul.c
    ${STEPPER_LIB}/src/StepperWithTarget.cpp
    ${STEPPER_LIB}/drivers/stepper/tmc5160.c
)
target_include_directories(app PRIVATE ${STEPPER_LIB}/include)
