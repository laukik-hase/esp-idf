cmake_minimum_required(VERSION 3.16)

idf_build_get_property(esp_tee_build ESP_TEE_BUILD)

set(srcs)

if(esp_tee_build)
    list(APPEND srcs "dummy_service.c")
else()
    list(APPEND srcs "dummy_service_wrapper.c")
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS include
                       )
