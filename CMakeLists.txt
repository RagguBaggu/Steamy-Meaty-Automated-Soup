cmake_minimum_required(VERSION 3.21)
project(SMASPort CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(OpenGL REQUIRED)

add_executable(SMASPort
    Source/Platform/main.cpp
    Source/Core/Bus.cpp
    Source/Core/Input.cpp
    Source/Core/PPU.cpp
    Source/Core/HDMA.cpp
)

target_include_directories(SMASPort PRIVATE
    Source
)

target_link_libraries(SMASPort PRIVATE
    $<IF:$<TARGET_EXISTS:SDL3::SDL3main>,SDL3::SDL3main,>
    SDL3::SDL3
    imgui::imgui
    OpenGL::GL
)

if(WIN32)
    add_custom_command(TARGET SMASPort POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:SMASPort>
    )
endif()
