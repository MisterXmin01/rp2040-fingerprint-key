# ESP-IDF 5.5 project for the ESP32-S3. See docs/BUILDING.md.
cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED ENV{PICO_SDK_PATH})
  message(FATAL_ERROR "Set PICO_SDK_PATH: both boards use the same TinyUSB, the one in the Pico SDK")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(fingerprint_key)
