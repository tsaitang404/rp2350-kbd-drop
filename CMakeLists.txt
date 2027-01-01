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
    src/flash_volume.c
    src/file_output.c
    src/typing_config.c
    src/keyboard.c
    src/usb_descriptors.c
    src/led_status.c
)

option(KBD_AUTO_SWITCH "Alternate storage and timed keyboard output on USB power cycles" OFF)
if (KBD_AUTO_SWITCH)
    target_sources(rp2350_kbd_drop PRIVATE src/auto_mode.c)
    target_compile_definitions(rp2350_kbd_drop PRIVATE KBD_AUTO_SWITCH=1)
else()
    target_sources(rp2350_kbd_drop PRIVATE src/mode_manager.c)
endif()

set(KBD_WS2812_PIN "" CACHE STRING "GPIO of a single WS2812 status LED (blank for monochrome)")
if (NOT KBD_WS2812_PIN STREQUAL "")
    if (NOT KBD_WS2812_PIN MATCHES "^([0-9]|[12][0-9])$")
        message(FATAL_ERROR "KBD_WS2812_PIN must be a GPIO number from 0 to 29")
    endif()
    target_compile_definitions(rp2350_kbd_drop PRIVATE KBD_WS2812_PIN=${KBD_WS2812_PIN})
    target_sources(rp2350_kbd_drop PRIVATE src/led_rgb.c)
    pico_generate_pio_header(rp2350_kbd_drop ${CMAKE_CURRENT_LIST_DIR}/src/led_rgb.pio)
    target_link_libraries(rp2350_kbd_drop hardware_pio hardware_clocks)
endif()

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
