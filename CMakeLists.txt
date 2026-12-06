cmake_minimum_required(VERSION 3.15)
project(paydex-lut-editor)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -----------------------
# Dependencies
# -----------------------

# If you're using vcpkg, tell CMake to use it like this:
# cmake .. -DCMAKE_TOOLCHAIN_FILE=<path-to-vcpkg>/scripts/buildsystems/vcpkg.cmake

find_package(OpenEXR REQUIRED)
find_package(SDL2 REQUIRED)
find_package(OpenGL REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(cpr CONFIG REQUIRED)

# ImGui doesn’t usually come with CMake config, so we’ll add it manually
# Assume ImGui sources are in external/imgui/
add_library(imgui
    external/imgui/imgui.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp
    external/imgui/backends/imgui_impl_sdl2.cpp
    external/imgui/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC external/imgui external/imgui/backends)
target_link_libraries(imgui PUBLIC SDL2::SDL2 OpenGL::GL)

# JSON (nlohmann/json) is header-only
find_package(nlohmann_json REQUIRED)

# -----------------------
# Project sources
# -----------------------
set(SOURCES
    src/main.cpp
    src/LutEditor.cpp
    src/WindowConfig.cpp
    src/ExrLoader.cpp
    src/ExrWriter.cpp
    src/DdsWriter.cpp
    src/DdsReader.cpp
    src/WicImageCodec.cpp
    src/FileDialog.cpp
    src/Logger.cpp
    src/UpdateChecker.cpp
)

# Add Windows resource file for icon
if(WIN32)
    list(APPEND SOURCES src/app.rc)
endif()

add_executable(paydex-lut-editor ${SOURCES})

target_include_directories(paydex-lut-editor PRIVATE src include)

target_link_libraries(paydex-lut-editor PRIVATE
    imgui
    OpenEXR::OpenEXR
    SDL2::SDL2main
    SDL2::SDL2
    OpenGL::GL
    nlohmann_json::nlohmann_json
    cpr::cpr
)

# On Windows, set the subsystem to Windows to prevent console window from appearing
if(WIN32)
    target_link_libraries(paydex-lut-editor PRIVATE windowscodecs ole32)

    set_target_properties(paydex-lut-editor PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
    
    # Set the application icon
    set_target_properties(paydex-lut-editor PROPERTIES
        VS_DPI_AWARE "PerMonitor"
    )
    
    # Create a resource file for the icon
    configure_file(${CMAKE_SOURCE_DIR}/paydex.ico ${CMAKE_BINARY_DIR}/paydex.ico COPYONLY)
endif()

add_custom_command(
    TARGET paydex-lut-editor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E remove $<TARGET_FILE:imgui>
    COMMENT "Deleting intermediate imgui.lib"
)