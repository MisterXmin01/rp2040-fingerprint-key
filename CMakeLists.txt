cmake_minimum_required(VERSION 3.13...3.31)
set(PICO_BOARD waveshare_rp2040_zero CACHE STRING "Board")
include(pico_sdk_import.cmake)
project(fingerprint_key C CXX ASM)
set(CMAKE_C_STANDARD 11)
if(PICO_SDK_VERSION_STRING VERSION_LESS "2.2.0")
  message(FATAL_ERROR "Pico SDK 2.2.0 or newer is required")
endif()
pico_sdk_init()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${GEN})
# The desktop app is built on Windows by desktop/build.ps1. Without it, the setup
# drive only holds the setup page.
set(FK_APP "${CMAKE_CURRENT_LIST_DIR}/desktop/build/FPKEYAPP.EXE" CACHE FILEPATH "Desktop app to put on the setup drive")
if(EXISTS "${FK_APP}")
  set(APP_FILE "${FK_APP}")
else()
  message(WARNING "No desktop app at ${FK_APP}: the setup drive will not offer it")
endif()
add_custom_command(
  OUTPUT ${GEN}/disk_image.h
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/tools/make_disk.py
          ${CMAKE_CURRENT_LIST_DIR}/web/config.html ${GEN} ${APP_FILE}
  DEPENDS web/config.html tools/make_disk.py ${APP_FILE}
  COMMENT "Packing the setup page")
add_custom_target(disk DEPENDS ${GEN}/disk_image.h)

set(TLS ${PICO_SDK_PATH}/lib/mbedtls)
add_executable(fingerprint_key
  firmware/main.c firmware/button.c firmware/led.c firmware/entropy.c firmware/store.c
  firmware/sensor_port.c firmware/usb.c firmware/typer.c
  core/crypto.c core/vault.c core/utf8.c core/keymap.c core/zw111.c core/proto.c core/session.c
  ${TLS}/library/chacha20.c ${TLS}/library/poly1305.c ${TLS}/library/chachapoly.c
  ${TLS}/library/hkdf.c ${TLS}/library/md.c ${TLS}/library/sha256.c
  ${TLS}/library/hmac_drbg.c ${TLS}/library/platform_util.c ${TLS}/library/constant_time.c)
add_dependencies(fingerprint_key disk)
pico_generate_pio_header(fingerprint_key ${CMAKE_CURRENT_LIST_DIR}/firmware/ws2812.pio)
target_include_directories(fingerprint_key PRIVATE core firmware ${GEN} ${TLS}/include)
target_compile_definitions(fingerprint_key PRIVATE
  MBEDTLS_CONFIG_FILE="${CMAKE_CURRENT_LIST_DIR}/firmware/mbedtls_config.h")
set_source_files_properties(
  firmware/main.c firmware/button.c firmware/led.c firmware/entropy.c firmware/store.c
  firmware/sensor_port.c firmware/usb.c firmware/typer.c
  core/crypto.c core/vault.c core/utf8.c core/keymap.c core/zw111.c core/proto.c core/session.c
  PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
target_link_libraries(fingerprint_key pico_stdlib pico_unique_id pico_rand tinyusb_device
  hardware_pio hardware_flash hardware_uart hardware_watchdog)
pico_enable_stdio_uart(fingerprint_key 0)
pico_enable_stdio_usb(fingerprint_key 0)
pico_add_extra_outputs(fingerprint_key)
