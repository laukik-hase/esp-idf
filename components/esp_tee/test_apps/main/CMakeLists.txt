set(srcs "app_main.c")

list(APPEND srcs "esp_tee_secure_timer.c"
                 "test_esp_tee_aes.c"
                 "test_esp_tee_ctx_switch.c"
                 "test_esp_tee_hmac.c"
                 "test_esp_tee_interrupt.c"
                 "test_esp_tee_panic.c"
                 "test_esp_tee_partition.c")

idf_component_register(SRCS ${srcs}
                       PRIV_REQUIRES cmock driver esp_tee mbedtls test_utils dummy_secure_service spi_flash
                       WHOLE_ARCHIVE)
