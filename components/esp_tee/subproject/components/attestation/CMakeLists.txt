idf_build_get_property(esp_tee_build ESP_TEE_BUILD)

set(srcs "esp_attestation.c"
         "esp_attestation_utils.c")
set(include_dirs "include")
set(priv_include_dirs "private_include")
set(priv_requires bootloader_support esp_app_format json_generator mbedtls)

if(esp_tee_build)
    list(APPEND priv_requires esp_tee spi_flash secure_enclave tee_flash_mgr)
else()
    list(APPEND priv_requires app_update esp_partition spi_flash)
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${include_dirs}
                       PRIV_INCLUDE_DIRS ${priv_include_dirs}
                       PRIV_REQUIRES ${priv_requires})
