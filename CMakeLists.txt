cmake_minimum_required(VERSION 3.13)

if (NOT DEFINED ENV{PICO_SDK_PATH})
    message(FATAL_ERROR "Set PICO_SDK_PATH to a Pico SDK checkout")
endif()

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(rp2350_kbd_drop C CXX ASM)

set(PICO_PLATFORM rp2350 CACHE STRING "Build for the RP2350")
set(PICO_BOARD pico2 CACHE STRING "Board definition; override for the actual RP2350 board")

pico_sdk_init()

add_executable(rp2350_kbd_drop
    src/main.c
    src/mode_manager.c
    src/flash_volume.c
    src/file_output.c
    src/keyboard.c
    src/usb_descriptors.c
    src/led_status.c
)

target_include_directories(rp2350_kbd_drop PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/include
)

# Retain the original 3 MiB layout unless the larger volume is requested.
option(KBD_FLASH_16M "Use the EF4018 board with 16 MiB flash" OFF)
set(KBD_VOLUME_MIB "3" CACHE STRING "FAT16 disk capacity in MiB")
set_property(CACHE KBD_VOLUME_MIB PROPERTY STRINGS 3 15)
if (NOT KBD_VOLUME_MIB MATCHES "^(3|15)$")
    message(FATAL_ERROR "KBD_VOLUME_MIB must be 3 or 15")
endif()
if (KBD_VOLUME_MIB STREQUAL "15" AND NOT KBD_FLASH_16M)
    message(FATAL_ERROR "A 15 MiB disk requires KBD_FLASH_16M=ON")
endif()
target_compile_definitions(rp2350_kbd_drop PRIVATE KBD_VOLUME_MIB=${KBD_VOLUME_MIB})
if (KBD_FLASH_16M)
    pico_override_flash_size(rp2350_kbd_drop 0x1000000)
    target_compile_definitions(rp2350_kbd_drop PRIVATE KBD_FLASH_16M=1)
endif()

target_link_libraries(rp2350_kbd_drop
    pico_stdlib
    hardware_flash
    hardware_sync
    tinyusb_device
    tinyusb_board
)

target_compile_features(rp2350_kbd_drop PRIVATE c_std_11)

pico_enable_stdio_usb(rp2350_kbd_drop 0)
pico_enable_stdio_uart(rp2350_kbd_drop 0)
# Keep the RP2350-E10 workaround below the mode record in both layouts.
if (PICO_RP2350_A2_SUPPORTED)
    set_property(TARGET rp2350_kbd_drop PROPERTY PICOTOOL_EXTRA_UF2_ARGS
                 "--abs-block" "0x100fef00")
endif()
pico_add_extra_outputs(rp2350_kbd_drop)

add_subdirectory(tests)
