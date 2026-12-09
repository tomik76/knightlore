set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
cmake_minimum_required(VERSION 3.16)
project(knightlore CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)
find_package(Threads REQUIRED)
find_package(XCB REQUIRED)

include_directories(
    base
    src
    external
    external/glm
    external/imgui
    external/ktx/include
    external/tinygltf
)

file(GLOB BASE_SRC base/*.cpp external/imgui/*.cpp)

set(KTX_SOURCES
    external/ktx/lib/texture.c
    external/ktx/lib/hashlist.c
    external/ktx/lib/checkheader.c
    external/ktx/lib/swap.c
    external/ktx/lib/memstream.c
    external/ktx/lib/filestream.c
    external/ktx/lib/vkloader.c
)

add_library(base STATIC ${BASE_SRC} ${KTX_SOURCES})
target_compile_definitions(base PUBLIC VK_USE_PLATFORM_XCB_KHR)
target_link_libraries(base PUBLIC xcb Vulkan::Vulkan Threads::Threads ${XCB_LIBRARIES})

file(GLOB APP_SRC src/*.cpp main.cpp)
list(FILTER APP_SRC EXCLUDE REGEX "triangle\\.cpp$")
add_executable(app ${APP_SRC})
target_link_libraries(app base Vulkan::Vulkan Threads::Threads ${XCB_LIBRARIES})

find_program(GLSLC glslc REQUIRED)
file(GLOB_RECURSE SHADER_SOURCES ${CMAKE_SOURCE_DIR}/shaders/*.vert ${CMAKE_SOURCE_DIR}/shaders/*.frag ${CMAKE_SOURCE_DIR}/shaders/*.comp)
set(SPV_SHADERS "")
foreach(SHADER ${SHADER_SOURCES})
  file(RELATIVE_PATH REL ${CMAKE_SOURCE_DIR}/shaders ${SHADER})
  set(OUT ${CMAKE_BINARY_DIR}/shaders/${REL}.spv)
  get_filename_component(OUT_DIR ${OUT} DIRECTORY)
  add_custom_command(
    OUTPUT ${OUT}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${OUT_DIR}
    COMMAND ${GLSLC} --target-env=vulkan1.3 ${SHADER} -o ${OUT}
    DEPENDS ${SHADER})
  list(APPEND SPV_SHADERS ${OUT})
endforeach()
add_custom_target(shaders ALL DEPENDS ${SPV_SHADERS})
add_dependencies(app shaders)

add_custom_command(TARGET app POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets)

target_compile_definitions(base PUBLIC VK_EXAMPLE_ASSETS_DIR="./assets/" VK_EXAMPLE_SHADERS_DIR="./shaders/")
