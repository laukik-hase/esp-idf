idf_component_register(SRC_DIRS "."
                       PRIV_REQUIRES cmock driver esp_tee mbedtls test_utils dummy_secure_service
                       WHOLE_ARCHIVE)
