set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
cmake_minimum_required(VERSION 3.16)
project(moj-projekt CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)
find_package(Threads REQUIRED)
find_package(XCB REQUIRED)

include_directories(
    base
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

file(GLOB APP_SRC src/*.cpp)
add_executable(app ${APP_SRC})
target_link_libraries(app base Vulkan::Vulkan Threads::Threads ${XCB_LIBRARIES})

find_program(GLSLC glslc REQUIRED)
file(GLOB_RECURSE SHADER_SOURCES shaders/*.vert shaders/*.frag shaders/*.comp)
set(SPV_SHADERS)
foreach(SHADER ${SHADER_SOURCES})
    file(RELATIVE_PATH REL_PATH ${CMAKE_CURRENT_SOURCE_DIR} ${SHADER})
    set(SPV_PATH ${CMAKE_CURRENT_BINARY_DIR}/${REL_PATH}.spv)
    get_filename_component(SPV_DIR ${SPV_PATH} DIRECTORY)
    file(MAKE_DIRECTORY ${SPV_DIR})
    add_custom_command(
        OUTPUT ${SPV_PATH}
        DEPENDS ${SHADER}
        COMMAND ${GLSLC} ${SHADER} -o ${SPV_PATH}
    )
    list(APPEND SPV_SHADERS ${SPV_PATH})
endforeach()
add_custom_target(shaders ALL DEPENDS ${SPV_SHADERS})
add_dependencies(app shaders)
