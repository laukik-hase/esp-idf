set(srcs "esp_tee_flash.c")

set(include_dirs  "include")

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${include_dirs}
                       PRIV_REQUIRES bootloader_support esp_rom esp_tee hal soc tee_hal)
