set(srcs "esp_tee_flash.c"
         "esp_tee_image.c")
set(include_dirs  "include")

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${include_dirs}
                       PRIV_REQUIRES esp_tee tee_hal
                       REQUIRES bootloader_support)
