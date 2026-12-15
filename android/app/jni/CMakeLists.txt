# Native build for Android: SDL2 (from source) + the game as libmain.so, which
# SDLActivity loads. Shares every source file with the desktop build.
cmake_minimum_required(VERSION 3.22)
project(ashwa_android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../..)

include(FetchContent)
FetchContent_Declare(SDL2
    URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz)
FetchContent_Declare(glm
    URL https://github.com/g-truc/glm/archive/refs/tags/1.0.1.tar.gz)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL2)
FetchContent_GetProperties(glm)
if(NOT glm_POPULATED)
    FetchContent_Populate(glm)
endif()

add_library(aw_third_party STATIC ${ROOT}/third_party/third_party.cpp)
target_include_directories(aw_third_party PUBLIC ${ROOT}/third_party)

file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS ${ROOT}/src/*.cpp)
add_library(main SHARED ${GAME_SOURCES} libcxx_compat.cpp)
target_include_directories(main PRIVATE ${ROOT}/src ${glm_SOURCE_DIR})
target_compile_definitions(main PRIVATE GLM_FORCE_RADIANS GLM_ENABLE_EXPERIMENTAL AW_SOURCE_ASSET_DIR="")
# NDK r26's libc++ ships <format> behind the experimental flag.
target_compile_options(main PRIVATE -O2 -Wall -Wextra -fexperimental-library)
target_link_libraries(main PRIVATE SDL2::SDL2 aw_third_party GLESv3 log android)
