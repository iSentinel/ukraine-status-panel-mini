# USP Mini installer for SDC2 clocks (from the CAW Clock installer, MIT).
# The build needs two values in the environment:
#   USP_INSTALLER_VERSION  the USP Mini release to install, for example 0.6.0
#   USP_INSTALLER_SHA256   SHA-256 of usp-mini-<version>-sdc2.bin, which this
#                          image downloads and checks
# USP_INSTALLER_URL, for test builds only, downloads from another address.
# tools/build_sdc2_installer.py sets them from the release folder.
if(NOT DEFINED ENV{USP_INSTALLER_VERSION} OR NOT DEFINED ENV{USP_INSTALLER_SHA256})
  message(FATAL_ERROR "set USP_INSTALLER_VERSION and USP_INSTALLER_SHA256")
endif()
idf_component_register(
  SRCS "installer.cpp" "port/TFT_eSPI.cpp"
  INCLUDE_DIRS "." "port"
  REQUIRES esp_http_client esp-tls mbedtls esp_wifi esp_netif esp_event nvs_flash esp_http_server
           app_update spi_flash esp_partition esp_driver_ledc esp_driver_gpio esp_driver_spi esp_timer
           bootloader_support esp_app_format esp_rom)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
  "USP_INSTALLER_VERSION=\"$ENV{USP_INSTALLER_VERSION}\""
  "USP_INSTALLER_SHA256=\"$ENV{USP_INSTALLER_SHA256}\"")
if(DEFINED ENV{USP_INSTALLER_URL})
  target_compile_definitions(${COMPONENT_LIB} PRIVATE "USP_INSTALLER_URL=\"$ENV{USP_INSTALLER_URL}\"")
endif()
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
