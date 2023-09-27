set(srcs "app_main.c")

list(APPEND srcs "esp_tee_secure_timer.c"
                 "test_esp_tee_ctx_switch.c"
                 "test_esp_tee_aes.c"
                 "test_esp_tee_hmac.c"
                 "test_esp_tee_interrupt.c"
                 "test_esp_tee_panic.c")

#TODO: IDF-8501 mbedtls test case failing with esp32c6.
if(CONFIG_IDF_TARGET_ESP32S3)
    list(APPEND srcs "test_esp_tee_ota.c"
                     "test_esp_tee_aes.c")
endif()

idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES bootloader_support cmock driver dummy_secure_service
                                     esp_tee mbedtls spi_flash test_utils tee_ota_ops
                       WHOLE_ARCHIVE)
