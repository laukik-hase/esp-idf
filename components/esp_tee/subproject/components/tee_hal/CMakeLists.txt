idf_build_get_property(target IDF_TARGET)

set(srcs)

if(CONFIG_IDF_TARGET_ESP32S3)
    set(include_dirs  "${target}/include")
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${include_dirs}
                       PRIV_REQUIRES hal)
