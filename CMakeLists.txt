cmake_minimum_required(VERSION 3.20)
project(Ashwa VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(ASHWA_BUILD_TESTS "Build the unit tests" ON)

find_package(SDL2 REQUIRED)
find_package(glm REQUIRED)

# Vendored single-header libraries (cgltf, stb) compiled once, without our warning flags.
add_library(aw_third_party STATIC third_party/third_party.cpp)
target_include_directories(aw_third_party SYSTEM PUBLIC third_party third_party/khronos)

# Everything except main() goes in a library so the tests can link the game logic.
file(GLOB_RECURSE AW_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM AW_SOURCES ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(ashwa_lib STATIC ${AW_SOURCES})
target_include_directories(ashwa_lib PUBLIC src)
target_link_libraries(ashwa_lib PUBLIC aw_third_party SDL2::SDL2 glm::glm)
target_compile_definitions(ashwa_lib PUBLIC
    AW_SOURCE_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets"
    GLM_FORCE_RADIANS GLM_ENABLE_EXPERIMENTAL)

set(AW_WARNINGS)
if(MSVC)
    set(AW_WARNINGS /W4 /permissive-)
else()
    set(AW_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)
endif()
target_compile_options(ashwa_lib PRIVATE ${AW_WARNINGS})

add_executable(ashwa src/main.cpp)
target_link_libraries(ashwa PRIVATE ashwa_lib)
target_compile_options(ashwa PRIVATE ${AW_WARNINGS})

if(ASHWA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

install(TARGETS ashwa RUNTIME DESTINATION .)
install(DIRECTORY assets/models assets/shaders DESTINATION assets)
