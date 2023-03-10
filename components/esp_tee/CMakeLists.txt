idf_build_get_property(esp_tee_build ESP_TEE_BUILD)
# headers & sources here are compiled into the app, not the esp_tee binary
# (see subproject/ for the esp_tee binary build files)

if(esp_tee_build)
    # TEE build currently only uses the shared headers.
    idf_component_register(INCLUDE_DIRS include)
else()
    if(CONFIG_SECURE_ENABLE_TEE)
        if(NOT CMAKE_BUILD_EARLY_EXPANSION)
            add_dependencies(esp_tee partition_table_bin)
            add_dependencies(flash esp_tee)
            # Add custom flash target for TEE binary
            set(partition tee)
            partition_table_get_partition_info(offset "--partition-name ${partition}" "offset")
            esptool_py_flash_target_image(flash "${partition}" "${offset}" "${TEE_BUILD_DIR}/esp_tee.bin")
        endif()

            set(srcs "src/esp_tee.c"
                     "src/esp_tee_l2h_switch.S"
                     "src/esp_tee_config.c"
                     "src/esp_tee_nmi_handler.S")
    endif()

    idf_component_register(INCLUDE_DIRS include SRCS "${srcs}" PRIV_REQUIRES esp_system)

    if(CONFIG_SECURE_ENABLE_TEE)
        # make sure the version of _xt_nmi in nmi_app_handler.S is always linked
        target_link_libraries(${COMPONENT_LIB} INTERFACE "-u nmi_app_handler_impl")
    endif()
endif()
