idf_build_get_property(target IDF_TARGET)
idf_build_get_property(arch IDF_TARGET_ARCH)

set(srcs)
set(include)

# TODO: `esp_app_desc` containing the app info will be added for ESP32-C6 when OTA support is added
if(CONFIG_IDF_TARGET_ESP32S3)
    set(WITH_APP_IMAGE_INFO 1)
endif()

# Common core implementation for TEE
set(srcs "core/esp_tee_init.c"
         "core/esp_tee_int.c"
         "core/esp_secure_services.c"
         "core/esp_secure_service_table.c")

# Arch specific implementation for TEE
    list(APPEND srcs "arch/${arch}/esp_tee_vectors.S"
                     "arch/${arch}/esp_tee_secure_entry.S")

if(CONFIG_IDF_TARGET_ARCH_XTENSA)
    list(APPEND srcs "arch/${arch}/xtensa_intr_asm.S")
endif()

# SoC specific implementation for TEE
list(APPEND srcs "soc/${target}/esp_tee_secure_config.c")

if(CONFIG_IDF_TARGET_ESP32S3)
    list(APPEND srcs "soc/${target}/esp_tee_pms_int.c")
endif()

if(CONFIG_IDF_TARGET_ESP32C6)
    list(APPEND srcs "soc/${target}/esp_tee_access_control.c")
    list(APPEND srcs "soc/${target}/esp_tee_apm_config.c")
endif()

# Common module implementation for TEE

# Log module
list(APPEND srcs "common/esp_log.c")

# printf module
list(APPEND srcs "common/printf/printf.c")
list(APPEND include "common/printf")

# Panic handler implementation for TEE
list(APPEND srcs "common/panic/esp_tee_panic.c")

if(CONFIG_IDF_TARGET_ARCH_XTENSA)
    list(APPEND srcs "common/panic/panic_helper_xtensa.c")
elseif(CONFIG_IDF_TARGET_ARCH_RISCV)
    list(APPEND srcs "common/panic/panic_helper_riscv.c")
endif()

# Supported crypto module
list(APPEND srcs "common/crypto/esp_tee_crypto_aes.c"
                 "common/crypto/esp_tee_crypto_aes_gdma_impl.c"
                 "common/crypto/esp_tee_crypto_hmac.c"
                 "common/crypto/esp_tee_crypto_sha.c"
                 "common/crypto/esp_tee_crypto_sha_dma.c"
                 "common/crypto/esp_tee_crypto_random.c")

# Secure timer module
list(APPEND srcs "common/timer/esp_tee_secure_timer.c")

# Helper source files for example and component tests
list(APPEND srcs "example/esp_tee_example.c")

list(APPEND include "include"
                    "common")

# Sources and headers shared with IDF
list(APPEND srcs "$ENV{IDF_PATH}/components/hal/aes_hal.c"
                 "$ENV{IDF_PATH}/components/hal/sha_hal.c"
                 "$ENV{IDF_PATH}/components/soc/dport_access_common.c"
                 "$ENV{IDF_PATH}/components/esp_hw_support/esp_clk.c"
                 "$ENV{IDF_PATH}/components/efuse/src/esp_efuse_api.c"
                 "$ENV{IDF_PATH}/components/efuse/src/esp_efuse_utility.c")

list(APPEND include "$ENV{IDF_PATH}/components/efuse/private_include/."
                    "$ENV{IDF_PATH}/components/efuse/${target}/private_include/.")

if(CONFIG_IDF_TARGET_ESP32C6)
    list(APPEND srcs "$ENV{IDF_PATH}/components/hal/apm_hal.c")
endif()

if(CONFIG_SECURE_TEE_TEST_MODE_ENABLE)
    list(APPEND srcs "test/esp_tee_test_app.c"
                     "test/esp_tee_test_efuse.c"
                     "test/esp_tee_test_interrupt.c"
                     "test/esp_tee_test_panic.c")
endif()

# esp_app_desc_t configuration structure for TEE
if(WITH_APP_IMAGE_INFO)
    list(APPEND srcs "common/esp_app_desc_tee.c")
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${include})

target_compile_options(${COMPONENT_LIB} PRIVATE "-DPRINTF_DISABLE_SUPPORT_FLOAT=1"
                                                "-DPRINTF_DISABLE_SUPPORT_EXPONENTIAL=1"
                                                "-DPRINTF_DISABLE_SUPPORT_LONG_LONG=1"
                                                "-DPRINTF_DISABLE_SUPPORT_PTRDIFF_T=1")
set(EXTRA_LINK_FLAGS "-nostdlib")
list(APPEND EXTRA_LINK_FLAGS "-u sprintf_ -u snprintf_")
list(APPEND EXTRA_LINK_FLAGS "-Wl,--defsym=sprintf=sprintf_ -Wl,--defsym=snprintf=snprintf_")

target_link_libraries(${COMPONENT_LIB} INTERFACE "${EXTRA_LINK_FLAGS}")

set_source_files_properties("core/esp_secure_services.c" PROPERTIES COMPILE_FLAGS -Wno-deprecated)
include(${CMAKE_CURRENT_LIST_DIR}/ld/esp_tee_ld.cmake)

# esp_app_desc_t configuration structure for TEE: Linking symbol and trimming project version and name
if(WITH_APP_IMAGE_INFO)
    target_link_libraries(${COMPONENT_LIB} PRIVATE "-u esp_app_desc_tee_include_impl")

    # cut PROJECT_VER and PROJECT_NAME to required 32 characters.
    idf_build_get_property(project_ver PROJECT_VER)
    idf_build_get_property(project_name PROJECT_NAME)
    string(SUBSTRING "${project_ver}" 0 31 PROJECT_VER_CUT)
    string(SUBSTRING "${project_name}" 0 31 PROJECT_NAME_CUT)
    message(STATUS "App \"${PROJECT_NAME_CUT}\" version: ${PROJECT_VER_CUT}")

    set_source_files_properties(
        SOURCE "common/esp_app_desc_tee.c"
        PROPERTIES COMPILE_DEFINITIONS
        "PROJECT_VER=\"${PROJECT_VER_CUT}\"; PROJECT_NAME=\"${PROJECT_NAME_CUT}\"")
endif()
