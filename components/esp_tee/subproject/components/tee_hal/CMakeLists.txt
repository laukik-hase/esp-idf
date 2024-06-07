idf_build_get_property(target IDF_TARGET)
idf_build_get_property(idf_path IDF_PATH)

set(srcs)

if(CONFIG_IDF_TARGET_ESP32S3)
    set(include_dirs  "${target}/include")
endif()

if(CONFIG_IDF_TARGET_ESP32C6)
    list(APPEND srcs "${idf_path}/components/hal/spi_flash_hal.c")
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${include_dirs}
                       PRIV_REQUIRES hal)
