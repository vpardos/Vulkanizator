cmake_minimum_required(VERSION 3.24)

project(Vulkanizator
    VERSION 0.1.0
    DESCRIPTION "Lightweight Qt 6 Windows manager for DXVK, DXVK-gplasync, VKD3D-Proton, and Zink"
    LANGUAGES CXX
)

option(VULKANIZATOR_BUILD_TESTS "Build unit tests (requires Qt6::Test)" ON)
option(VULKANIZATOR_BUILD_DOCS "Enable Doxygen documentation target when available" ON)
option(VULKANIZATOR_STATIC_BUILD "Link Qt and MinGW runtime libraries statically for a standalone executable" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network)

if(VULKANIZATOR_BUILD_TESTS)
    find_package(Qt6 COMPONENTS Test)
    if(NOT Qt6Test_FOUND)
        message(STATUS "Qt6::Test not found; disabling unit tests.")
        set(VULKANIZATOR_BUILD_TESTS OFF)
    endif()
endif()

# Shared compiler warning helper
function(vkiz_apply_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# Core static library (UI-independent, unit-testable)
add_library(vulkanizator_core STATIC
    src/core/Types.h
    src/core/Types.cpp
    src/core/SteamVdfParser.h
    src/core/SteamVdfParser.cpp
    src/core/PeInspector.h
    src/core/PeInspector.cpp
    src/core/AntiCheatDetector.h
    src/core/AntiCheatDetector.cpp
    src/core/CompatibilityDatabase.h
    src/core/CompatibilityDatabase.cpp
    src/core/ArchiveExtractor.h
    src/core/ArchiveExtractor.cpp
    src/core/SettingsStore.h
    src/core/SettingsStore.cpp
    src/core/ReleaseManager.h
    src/core/ReleaseManager.cpp
    src/core/GameDetector.h
    src/core/GameDetector.cpp
    src/core/LayerInstaller.h
    src/core/LayerInstaller.cpp
    src/core/VulkanDiagnostics.h
    src/core/VulkanDiagnostics.cpp
    src/core/LayerLogInspector.h
    src/core/LayerLogInspector.cpp
    src/core/AppUpdateChecker.h
    src/core/AppUpdateChecker.cpp
    resources/resources.qrc
)

target_include_directories(vulkanizator_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(vulkanizator_core PUBLIC
    Qt6::Core
    Qt6::Network
)

target_compile_definitions(vulkanizator_core PUBLIC
    VULKANIZATOR_VERSION="${PROJECT_VERSION}"
    VULKANIZATOR_REPO_URL="https://github.com/vpardos/Vulkanizator"
    VULKANIZATOR_RELEASES_API_URL="https://api.github.com/repos/vpardos/Vulkanizator/releases/latest"
    VULKANIZATOR_DEFAULT_DB_URL="https://raw.githubusercontent.com/vpardos/Vulkanizator/main/data/compatibility_db.json"
)

vkiz_apply_warnings(vulkanizator_core)

# Desktop GUI executable
qt_add_executable(vulkanizator
    src/main.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/GameDetailsPanel.h
    src/ui/GameDetailsPanel.cpp
    src/ui/InstallLayerDialog.h
    src/ui/InstallLayerDialog.cpp
    src/ui/ReleaseManagerDialog.h
    src/ui/ReleaseManagerDialog.cpp
    src/ui/SettingsDialog.h
    src/ui/SettingsDialog.cpp
)

if(WIN32)
    target_sources(vulkanizator PRIVATE resources/vulkanizator.rc)
    set_target_properties(vulkanizator PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_link_libraries(vulkanizator PRIVATE
    vulkanizator_core
    Qt6::Widgets
)

if(VULKANIZATOR_STATIC_BUILD)
    if(MINGW)
        target_link_options(vulkanizator PRIVATE
            -static-libgcc
            -static-libstdc++
            -Wl,-Bstatic,--whole-archive -lwinpthread -Wl,--no-whole-archive,-Bdynamic
        )
    endif()
    if(TARGET Qt6::QWindowsIntegrationPlugin)
        qt_import_plugins(vulkanizator INCLUDE Qt6::QWindowsIntegrationPlugin)
    endif()
    if(TARGET Qt6::QSchannelBackendPlugin)
        qt_import_plugins(vulkanizator INCLUDE Qt6::QSchannelBackendPlugin)
    endif()
endif()

vkiz_apply_warnings(vulkanizator)

# Copy data directory alongside binary for easy inspection / override
add_custom_command(TARGET vulkanizator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/data
        $<TARGET_FILE_DIR:vulkanizator>/data
    COMMENT "Copying compatibility database and anti-cheat signatures to output directory"
)

# Install rules
install(TARGETS vulkanizator
    RUNTIME DESTINATION bin
)
install(DIRECTORY data/
    DESTINATION bin/data
)

# Unit tests
if(VULKANIZATOR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Optional Doxygen API docs
if(VULKANIZATOR_BUILD_DOCS)
    find_package(Doxygen QUIET)
    if(DOXYGEN_FOUND)
        set(DOXYGEN_PROJECT_NAME "Vulkanizator")
        set(DOXYGEN_PROJECT_NUMBER "${PROJECT_VERSION}")
        set(DOXYGEN_GENERATE_HTML YES)
        set(DOXYGEN_GENERATE_LATEX NO)
        set(DOXYGEN_EXTRACT_ALL NO)
        set(DOXYGEN_WARN_IF_UNDOCUMENTED YES)
        doxygen_add_docs(docs
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            COMMENT "Generating API documentation with Doxygen"
        )
    endif()
endif()
