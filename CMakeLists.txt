cmake_minimum_required(VERSION 3.16)
project(y-lib-sdl3 C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(FetchContent)
# SDL 3.4.22, pinned, built as a static library inside liby-sdl.so
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.22.tar.gz
    URL_HASH SHA256=57f2e10625fcc9190e3393d1c28dc9162e86c72414c50fff679d3e3c3519c349)
FetchContent_MakeAvailable(SDL3)

# y-- source tree to compile against; yenv passes its installed toolchain
set(YLANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../y---lang" CACHE PATH "y-- source directory")
set(YLIB_KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../y-lib-kit" CACHE PATH "folder of ymmlib.hpp")
file(GLOB SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src_gen/*.cpp)
add_library(y-sdl SHARED module.cpp ${SOURCES})
if(APPLE)
    target_link_options(y-sdl PRIVATE -undefined dynamic_lookup)
endif()
target_include_directories(y-sdl PRIVATE ${YLANG_DIR}/include ${YLANG_DIR}/include/ylang ${YLANG_DIR}/src ${YLIB_KIT_DIR})
target_link_libraries(y-sdl PRIVATE SDL3::SDL3-static)
