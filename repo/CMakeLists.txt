# Builds the plugins the official repository offers. Needs only the SDK (ABI
# repo), no GMM sources:  cmake -S repo -B build -DGMM_UIBASE_DIR=<abi>/uibase
cmake_minimum_required(VERSION 3.22)
project(gmm-official-plugins LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT EXISTS "${GMM_UIBASE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Set GMM_UIBASE_DIR to the uibase folder of the ABI repo")
endif()
add_subdirectory("${GMM_UIBASE_DIR}" uibase)

find_package(ZLIB REQUIRED)
find_package(lz4 CONFIG QUIET)
if(NOT TARGET lz4::lz4)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LZ4 REQUIRED IMPORTED_TARGET liblz4)
    add_library(lz4::lz4 ALIAS PkgConfig::LZ4)
endif()

set(_src ${CMAKE_CURRENT_SOURCE_DIR}/../src)
add_library(gamebryo STATIC
    ${_src}/shared/Gamebryo/GamebryoSaveReader.cpp
    ${_src}/shared/Gamebryo/GamebryoSaveGame.cpp
    ${_src}/shared/Gamebryo/Fallout4SaveGame.cpp)
target_include_directories(gamebryo PUBLIC ${_src}/shared/Gamebryo)
target_link_libraries(gamebryo PUBLIC ZLIB::ZLIB lz4::lz4)

gmm_add_plugin(Fallout4 ${_src}/plugins/GameSupport/Fallout4/v3/Fallout4.cpp)
target_link_libraries(Fallout4 PRIVATE gamebryo)
