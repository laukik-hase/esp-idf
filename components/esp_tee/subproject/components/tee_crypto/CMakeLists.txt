idf_build_get_property(idf_path IDF_PATH)

# Supported crypto module
set(srcs "src/esp_tee_crypto_aes.c"
         "src/esp_tee_crypto_hmac.c"
         "src/esp_tee_crypto_sha.c"
         "src/esp_tee_crypto_sha_dma.c"
         "src/esp_tee_crypto_shared_gdma.c"
         "src/esp_tee_crypto_random.c")

list(APPEND srcs "${idf_path}/components/hal/aes_hal.c"
                 "${idf_path}/components/hal/sha_hal.c")

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES main)
