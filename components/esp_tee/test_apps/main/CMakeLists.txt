set(srcs "app_main.c")

if(CONFIG_IDF_TARGET_ESP32S3)
    list(APPEND srcs "esp_tee_secure_timer.c"
                     "test_esp_tee_aes.c"
                     "test_esp_tee_ctx_switch.c"
                     "test_esp_tee_hmac.c"
                     "test_esp_tee_interrupt.c"
                     "test_esp_tee_panic.c")
elseif(CONFIG_IDF_TARGET_ESP32C6)
    list(APPEND srcs "esp_tee_secure_timer.c"
                     "test_esp_tee_ctx_switch.c"
                     "test_esp_tee_interrupt.c")
endif()

idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES cmock driver esp_tee mbedtls test_utils dummy_secure_service
                       WHOLE_ARCHIVE)
