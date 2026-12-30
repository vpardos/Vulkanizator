function(vkiz_add_test test_name source_file)
    qt_add_executable(${test_name} ${source_file})
    target_link_libraries(${test_name} PRIVATE
        vulkanizator_core
        Qt6::Test
    )
    if(VULKANIZATOR_STATIC_BUILD AND TARGET Qt6::QSchannelBackendPlugin)
        qt_import_plugins(${test_name} INCLUDE Qt6::QSchannelBackendPlugin)
    endif()
    target_compile_definitions(${test_name} PRIVATE
        VULKANIZATOR_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
    )
    vkiz_apply_warnings(${test_name})
    add_test(NAME ${test_name} COMMAND ${test_name})
endfunction()

vkiz_add_test(test_steam_vdf_parser test_steam_vdf_parser.cpp)
vkiz_add_test(test_pe_inspector test_pe_inspector.cpp)
vkiz_add_test(test_anticheat_detector test_anticheat_detector.cpp)
vkiz_add_test(test_compatibility_db test_compatibility_db.cpp)
vkiz_add_test(test_layer_installer test_layer_installer.cpp)
vkiz_add_test(test_vulkan_diagnostics test_vulkan_diagnostics.cpp)
vkiz_add_test(test_log_inspector test_log_inspector.cpp)
vkiz_add_test(test_app_update_checker test_app_update_checker.cpp)
vkiz_add_test(test_dxvk_config test_dxvk_config.cpp)
vkiz_add_test(test_game_detector test_game_detector.cpp)
