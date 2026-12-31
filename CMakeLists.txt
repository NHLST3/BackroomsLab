cmake_minimum_required(VERSION 3.16)

project(BackroomsLab LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- GLFW (vendored source) -------------------------------------------------
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glfw)

# ---- GLAD (vendored generated loader) --------------------------------------
add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC third_party/glad/include)

find_package(OpenGL REQUIRED)

add_executable(BackroomsLab
    src/main.cpp
    src/World.cpp
    src/Procedural.cpp
    src/Renderer.cpp
    src/Capture.cpp
)

target_include_directories(BackroomsLab PRIVATE
    src
    third_party/glm
    third_party/glad/include
)

target_link_libraries(BackroomsLab PRIVATE glfw glad OpenGL::GL)

target_compile_definitions(BackroomsLab PRIVATE
    GLFW_INCLUDE_NONE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(BackroomsLab PRIVATE /W3 /utf-8)
endif()

# Shaders are loaded from disk at runtime, so copy them next to the executable.
add_custom_command(TARGET BackroomsLab POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/shaders
        $<TARGET_FILE_DIR:BackroomsLab>/shaders
    COMMENT "Copying GLSL shaders next to the executable"
)
