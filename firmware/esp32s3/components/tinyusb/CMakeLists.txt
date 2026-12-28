# TinyUSB from the Pico SDK, so that both boards run the same USB code.
set(T $ENV{PICO_SDK_PATH}/lib/tinyusb/src)
idf_component_register(
  SRCS ${T}/tusb.c ${T}/common/tusb_fifo.c ${T}/device/usbd.c ${T}/device/usbd_control.c
       ${T}/class/hid/hid_device.c ${T}/class/msc/msc_device.c
       ${T}/portable/synopsys/dwc2/dcd_dwc2.c ${T}/portable/synopsys/dwc2/dwc2_common.c
  INCLUDE_DIRS ${T} ../../..
  REQUIRES freertos soc esp_hw_support)
target_compile_definitions(${COMPONENT_LIB} PUBLIC
  CFG_TUSB_MCU=OPT_MCU_ESP32S3 CFG_TUSB_OS=OPT_OS_FREERTOS CFG_TUSB_OS_INC_PATH=freertos/)
