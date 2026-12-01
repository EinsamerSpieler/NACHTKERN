# SPDX-License-Identifier: MPL-2.0
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$")
  message(FATAL_ERROR "The pinned Filament SDK is for Linux x86-64")
endif()
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  message(FATAL_ERROR "The pinned Filament SDK requires Clang with libc++")
endif()

set(NK_FILAMENT_ROOT "${PROJECT_SOURCE_DIR}/.deps/filament-v1.81.0" CACHE PATH "Filament v1.81.0 SDK")
set(NK_BLUEVK_INCLUDE "${PROJECT_SOURCE_DIR}/.deps/filament-bluevk-v1.81.0/include" CACHE PATH
    "BlueVK and Vulkan headers from the Filament v1.81.0 source")
set(NK_FILAMENT_IMPORT_INCLUDE "${PROJECT_SOURCE_DIR}/.deps/filament-import-v1.81.0" CACHE PATH "Filament import headers")
set(NK_LIBCXX_ROOT "" CACHE PATH "Optional libc++ prefix with include/c++/v1 and lib")
if(NOT NK_LIBCXX_ROOT AND EXISTS "${PROJECT_SOURCE_DIR}/.deps/libcxx/usr/include/c++/v1/__config")
  set(NK_LIBCXX_ROOT "${PROJECT_SOURCE_DIR}/.deps/libcxx/usr")
endif()

target_link_options(nk_options INTERFACE -stdlib=libc++)
if(NK_LIBCXX_ROOT)
  target_compile_options(nk_options INTERFACE -nostdinc++)
  target_include_directories(nk_options SYSTEM INTERFACE "${NK_LIBCXX_ROOT}/include/c++/v1")
  target_link_directories(nk_options INTERFACE "${NK_LIBCXX_ROOT}/lib")
else()
  target_compile_options(nk_options INTERFACE -stdlib=libc++)
endif()

if(NOT EXISTS "${NK_FILAMENT_ROOT}/bin/matc" OR NOT EXISTS "${NK_BLUEVK_INCLUDE}/bluevk/BlueVK.h"
    OR NOT EXISTS "${NK_FILAMENT_IMPORT_INCLUDE}/cgltf.h")
  message(FATAL_ERROR "Pinned Filament dependencies are missing. Run bash tools/fetch-filament.sh")
endif()
find_package(SDL3 3.4.20 EXACT CONFIG REQUIRED)
find_package(PNG 1.6 REQUIRED)
find_package(X11 REQUIRED)
find_package(Threads REQUIRED)

add_library(nk_filament INTERFACE)
target_include_directories(nk_filament SYSTEM INTERFACE
  "${NK_FILAMENT_ROOT}/include" "${NK_BLUEVK_INCLUDE}")
set(filament_archives)
foreach(library filament backend filabridge filaflat utils geometry smol-v bluevk bluegl shaders
                perfetto zstd webgpu_dawn abseil gltfio_core uberarchive uberzlib stb dracodec
                meshoptimizer ktxreader basis_transcoder image)
  set(archive "${NK_FILAMENT_ROOT}/lib/x86_64/lib${library}.a")
  if(NOT EXISTS "${archive}")
    message(FATAL_ERROR "Missing Filament archive ${archive}")
  endif()
  list(APPEND filament_archives "${archive}")
endforeach()
target_link_libraries(nk_filament INTERFACE
  "$<LINK_GROUP:RESCAN,${filament_archives}>" X11::X11 Threads::Threads "${CMAKE_DL_LIBS}")

set(material "${CMAKE_CURRENT_BINARY_DIR}/triangle_material.inc")
add_custom_command(OUTPUT "${material}"
  COMMAND "${NK_FILAMENT_ROOT}/bin/matc" -p desktop -a vulkan -f header -o "${material}"
          "${PROJECT_SOURCE_DIR}/engine/render/src/triangle.mat"
  DEPENDS "${PROJECT_SOURCE_DIR}/engine/render/src/triangle.mat" "${NK_FILAMENT_ROOT}/bin/matc"
  VERBATIM)

add_library(nk_platform STATIC engine/platform/src/window.cpp)
target_include_directories(nk_platform PUBLIC engine/platform/include)
target_link_libraries(nk_platform PRIVATE nk_options SDL3::SDL3)

add_library(nk_asset STATIC engine/asset/src/asset_manager.cpp)
target_include_directories(nk_asset PUBLIC engine/asset/src)
target_include_directories(nk_asset SYSTEM PRIVATE "${NK_FILAMENT_IMPORT_INCLUDE}")
target_compile_options(nk_asset PRIVATE -fno-rtti)
target_link_libraries(nk_asset PRIVATE nk_world nk_options nk_filament nk_json)

add_library(nk_render STATIC engine/render/src/session.cpp "${material}")
target_include_directories(nk_render PUBLIC engine/render/include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_options(nk_render PRIVATE -fno-rtti)
target_link_libraries(nk_render PUBLIC nk_world PRIVATE nk_options nk_asset nk_json nk_platform nk_filament PNG::PNG SDL3::SDL3)

add_executable(nk-render apps/nk-render/main.cpp)
target_link_libraries(nk-render PRIVATE nk_options nk_render)
