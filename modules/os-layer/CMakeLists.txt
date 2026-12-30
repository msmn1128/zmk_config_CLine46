if(CONFIG_RGBLED_WIDGET_SHOW_LAYER_COLORS)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/os_layer.c)
  zephyr_ld_options(-Wl,--wrap=zmk_ble_prof_select)
endif()
