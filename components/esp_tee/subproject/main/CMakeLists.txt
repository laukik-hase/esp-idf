idf_build_get_property(target IDF_TARGET)
idf_build_get_property(arch IDF_TARGET_ARCH)

set(srcs)
set(include)

# Common core implementation for TEE
set(srcs "core/${target}/esp_tee_init.c"
         "core/${target}/esp_tee_int.c"
         "core/esp_secure_services.c"
         "core/esp_secure_service_table.c")

# SoC specific implementation for TEE
list(APPEND srcs "soc/${target}/esp_tee_secure_config.c")

if(CONFIG_IDF_TARGET_ESP32S3)
    list(APPEND srcs "soc/${target}/esp_tee_pms_int.c")
endif()

# Common module implementation for TEE

# Log module
list(APPEND srcs "common/esp_log.c")

# Custom heap module
list(APPEND srcs "common/heap/heap_tlsf.c"
                 "common/heap/multi_heap.c")

# Panic handler implementation for TEE
list(APPEND srcs "common/panic/esp_tee_panic.c")

if(CONFIG_IDF_TARGET_ARCH_XTENSA)
    list(APPEND srcs "common/panic/panic_helper_xtensa.c")
elseif(CONFIG_IDF_TARGET_ARCH_RISCV)
    list(APPEND srcs "common/panic/panic_helper_riscv.c")
endif()

# Sources and headers shared with IDF
list(APPEND srcs "$ENV{IDF_PATH}/components/hal/aes_hal.c"
                 "$ENV{IDF_PATH}/components/hal/sha_hal.c"
                 "$ENV{IDF_PATH}/components/soc/dport_access_common.c"
                 "$ENV{IDF_PATH}/components/esp_hw_support/esp_clk.c"
                 "$ENV{IDF_PATH}/components/efuse/src/esp_efuse_api.c"
                 "$ENV{IDF_PATH}/components/efuse/src/esp_efuse_utility.c")

# Supported crypto module
list(APPEND srcs "common/crypto/esp_tee_aes.c"
                 "common/crypto/esp_tee_aes_gdma_impl.c"
                 "common/crypto/esp_tee_hmac.c"
                 "common/crypto/esp_tee_sha.c"
                 "common/crypto/esp_tee_sha_dma.c"
                 "common/crypto/esp_tee_random.c")

# Secure timer module
list(APPEND srcs "common/timer/${target}/esp_tee_secure_timer.c")

# Helper source files for example and component tests
list(APPEND srcs "example/esp_tee_example.c")

set(include "include"
            "common"
            "soc/${target}/include"
            "$ENV{IDF_PATH}/components/efuse/private_include/."
            "$ENV{IDF_PATH}/components/efuse/${target}/private_include/.")

if(CONFIG_SECURE_TEE_TEST_MODE_ENABLE)
    list(APPEND srcs "test/esp_tee_test_app.c"
                     "test/esp_tee_test_efuse.c"
                     "test/esp_tee_test_interrupt.c"
                     "test/esp_tee_test_panic.c")
endif()

if(CONFIG_IDF_TARGET_ESP32C6)
    list(APPEND srcs "core/${target}/esp_tee_interrupt.c"
                     "core/${target}/esp_tee_secure_timer.c")
endif()

# Arch specific implementation for TEE
if(CONFIG_IDF_TARGET_ARCH_XTENSA)
    list(APPEND srcs "arch/${arch}/esp_tee_vectors.S"
                     "arch/${arch}/esp_tee_secure_entry.S"
                     "arch/${arch}/xtensa_intr_asm.S")
elseif(CONFIG_IDF_TARGET_ARCH_RISCV)
    list(APPEND srcs "arch/${arch}/esp_tee_vectors.S")
endif()

idf_component_register(SRCS "${srcs}"
                       INCLUDE_DIRS ${include})

set(EXTRA_LINK_FLAGS)

if(CONFIG_IDF_TARGET_ESP32S3)
    list(APPEND EXTRA_LINK_FLAGS "-u _world0_entry")
    list(APPEND EXTRA_LINK_FLAGS "-u _W0_NMIExceptionVector")
elseif(CONFIG_IDF_TARGET_ESP32C6)
    list(APPEND EXTRA_LINK_FLAGS "-u _vector_table")
endif()

list(APPEND EXTRA_LINK_FLAGS "-nostdlib")
target_link_libraries(${COMPONENT_LIB} INTERFACE "${EXTRA_LINK_FLAGS}")

set_source_files_properties("core/esp_secure_services.c" PROPERTIES COMPILE_FLAGS -Wno-deprecated)
include(${CMAKE_CURRENT_LIST_DIR}/ld/esp_tee_ld.cmake)
