# ComboShip: the optional Vulkan renderer backend (src/fast/backends/gfx_vulkan.cpp), Windows and Linux.
#
# Everything comes from source, so no Vulkan SDK is needed to build or run:
#   - Vulkan-Headers: the API headers.
#   - volk: loads the Vulkan functions at run time (through SDL), so nothing links against the loader
#     and the game still starts on a machine without Vulkan (the backend just isn't offered).
#   - VulkanMemoryAllocator: sub-allocates memory (thousands of game textures would pass drivers' allocation limit).
#   - glslang: compiles the generated combiner shaders (GLSL) to SPIR-V at run time.
#
# Included from the top-level CMakeLists after common.cmake (which makes the ImGui target).

option(LUS_VULKAN "Build the Vulkan renderer backend" ON)

set(LUS_VULKAN_ENABLED OFF)
if(LUS_VULKAN AND (CMAKE_SYSTEM_NAME STREQUAL "Windows" OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    set(LUS_VULKAN_ENABLED ON)
endif()

if(LUS_VULKAN_ENABLED)
    set(LUS_VULKAN_SDK_TAG vulkan-sdk-1.4.313.0)

    # Header-only / single-file deps: populated, not added as subprojects (SOURCE_SUBDIR points nowhere).
    FetchContent_Declare(
        VulkanHeaders
        GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
        GIT_TAG ${LUS_VULKAN_SDK_TAG}
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR lus-not-a-subproject
    )
    FetchContent_Declare(
        volk
        GIT_REPOSITORY https://github.com/zeux/volk.git
        GIT_TAG ${LUS_VULKAN_SDK_TAG}
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR lus-not-a-subproject
    )
    FetchContent_Declare(
        VulkanMemoryAllocator
        GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
        GIT_TAG v3.3.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR lus-not-a-subproject
    )
    FetchContent_MakeAvailable(VulkanHeaders volk VulkanMemoryAllocator)

    # glslang, built as static PIC libraries (linked into the shared libultraship). Only the GLSL front end and
    # the SPIR-V back end are needed: no optimizer (SPIRV-Tools), HLSL, tools or tests.
    set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
    set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
    set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
    set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)
    set(LUS_SAVED_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
    set(LUS_SAVED_PIC ${CMAKE_POSITION_INDEPENDENT_CODE})
    set(BUILD_SHARED_LIBS OFF)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    FetchContent_Declare(
        glslang
        GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
        GIT_TAG ${LUS_VULKAN_SDK_TAG}
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(glslang)
    set(BUILD_SHARED_LIBS ${LUS_SAVED_BUILD_SHARED_LIBS})
    set(CMAKE_POSITION_INDEPENDENT_CODE ${LUS_SAVED_PIC})

    set(LUS_VULKAN_INCLUDES
        ${vulkanheaders_SOURCE_DIR}/include
        ${volk_SOURCE_DIR}
        ${vulkanmemoryallocator_SOURCE_DIR}/include
    )
    set(LUS_VULKAN_SOURCES ${volk_SOURCE_DIR}/volk.c)
    set(LUS_VULKAN_LIBS glslang glslang-default-resource-limits)

    # ImGui's Vulkan backend, loading its functions through volk (no prototypes).
    target_sources(ImGui PRIVATE ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
    target_include_directories(ImGui PUBLIC ${LUS_VULKAN_INCLUDES})
    target_compile_definitions(ImGui PUBLIC VK_NO_PROTOTYPES IMGUI_IMPL_VULKAN_NO_PROTOTYPES)
endif()
