set(ROOT ${CMAKE_CURRENT_LIST_DIR}/../../..)
idf_component_register(
  SRCS port.c flash.c noise.c button.c led.c sensor_port.c bt.c
       ${ROOT}/firmware/main.c ${ROOT}/firmware/entropy.c ${ROOT}/firmware/store.c
       ${ROOT}/firmware/usb.c ${ROOT}/firmware/typer.c
       ${ROOT}/core/crypto.c ${ROOT}/core/vault.c ${ROOT}/core/utf8.c ${ROOT}/core/keymap.c
       ${ROOT}/core/zw111.c ${ROOT}/core/proto.c ${ROOT}/core/session.c
  INCLUDE_DIRS . ${ROOT}/firmware ${ROOT}/core
  PRIV_REQUIRES tinyusb usb bt mbedtls esp_partition bootloader_support spi_flash
                esp_driver_uart esp_driver_gpio esp_driver_rmt esp_timer efuse)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

# The setup drive, the same as on the RP2040. See the CMakeLists.txt in the root folder.
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(FK_APP "${ROOT}/desktop/build/FPKEYAPP.EXE" CACHE FILEPATH "Desktop app to put on the setup drive")
if(EXISTS "${FK_APP}")
  set(APP_FILE "${FK_APP}")
elseif(NOT CMAKE_BUILD_EARLY_EXPANSION)
  message(WARNING "No desktop app at ${FK_APP}: the setup drive will not offer it")
endif()
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
  file(MAKE_DIRECTORY ${GEN})
  add_custom_command(
    OUTPUT ${GEN}/disk_image.h
    COMMAND ${PYTHON} ${ROOT}/tools/make_disk.py ${ROOT}/web/config.html ${GEN} ${APP_FILE}
    DEPENDS ${ROOT}/web/config.html ${ROOT}/tools/make_disk.py ${APP_FILE}
    COMMENT "Packing the setup page")
  add_custom_target(disk DEPENDS ${GEN}/disk_image.h)
  add_dependencies(${COMPONENT_LIB} disk)
  target_include_directories(${COMPONENT_LIB} PRIVATE ${GEN})
endif()
