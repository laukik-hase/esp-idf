cmake_minimum_required(VERSION 3.16)

# TEE-system related sources
set(srcs "esp_log.c"
         "esp_tee_init.c"
         "esp_tee_int.c"
         "esp_tee_pms_int.c"
         "esp_tee_secure_config.c"
         "esp_tee_secure_entry.S"
         "esp_tee_vector.S"
         "xtensa_intr_asm.S")

# Custom heap implementation for TEE
list(APPEND srcs "heap/heap_tlsf.c"
                 "heap/multi_heap.c")

# Panic handler implementation for TEE
list(APPEND srcs "panic/esp_tee_panic.c")

if(CONFIG_IDF_TARGET_ARCH_XTENSA)
    list(APPEND srcs "panic/panic_helper_xtensa.c")
elseif(CONFIG_IDF_TARGET_ARCH_RISCV)
    list(APPEND srcs "panic/panic_helper_riscv.c")
endif()

# Supported crypto peripherals with TEE
list(APPEND srcs "esp_tee_aes.c"
                 "esp_tee_aes_gdma_impl.c"
                 "esp_tee_hmac.c"
                 "esp_tee_sha.c"
                 "esp_tee_sha_dma.c"
                 "esp_tee_random.c")

# TEE Secure service call management
list(APPEND srcs "esp_secure_service_table.c"
                 "esp_secure_services.c")

# Helper source files for example and component tests
list(APPEND srcs "esp_tee_example.c"
                 "esp_tee_secure_timer.c")

if(CONFIG_SECURE_TEE_TEST_MODE_ENABLE)
    list(APPEND srcs "test/esp_tee_test_app.c"
                     "test/esp_tee_test_efuse.c"
                     "test/esp_tee_test_interrupt.c"
                     "test/esp_tee_test_panic.c")
endif()

list(APPEND srcs "$ENV{IDF_PATH}/components/hal/aes_hal.c"
                 "$ENV{IDF_PATH}/components/hal/sha_hal.c"
                 "$ENV{IDF_PATH}/components/soc/dport_access_common.c"
                 "$ENV{IDF_PATH}/components/esp_hw_support/esp_clk.c"
                 "$ENV{IDF_PATH}/components/efuse/src/esp_efuse_api.c"
                 "$ENV{IDF_PATH}/components/efuse/src/esp_efuse_utility.c")

set(include "include"
            "$ENV{IDF_PATH}/components/efuse/private_include/."
            "$ENV{IDF_PATH}/components/efuse/esp32s3/private_include/.")

idf_component_register(SRCS "${srcs}"
                       INCLUDE_DIRS ${include})

set(EXTRA_LINK_FLAGS "-u sec_srv_rcv")
list(APPEND EXTRA_LINK_FLAGS "-u _world0_entry")
list(APPEND EXTRA_LINK_FLAGS "-u _W0_NMIExceptionVector")
list(APPEND EXTRA_LINK_FLAGS "-u esp_aes_crypt_cbc")
list(APPEND EXTRA_LINK_FLAGS "-nostdlib")
target_link_libraries(${COMPONENT_LIB} INTERFACE "${EXTRA_LINK_FLAGS}")

set_source_files_properties("esp_secure_services.c"
    PROPERTIES COMPILE_FLAGS
    -Wno-deprecated
)

include(${CMAKE_CURRENT_LIST_DIR}/ld/esp_tee_ld.cmake)
