idf_component_register(SRCS "matrix_display_service.c" "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES spiffs)

spiffs_create_partition_image(spiffs ../spiffs_data FLASH_IN_PROJECT)
