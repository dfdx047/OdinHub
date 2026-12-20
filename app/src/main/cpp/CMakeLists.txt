cmake_minimum_required(VERSION 3.22.1)
project("odinvulkanlayer" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Vulkan shader compiler (glslc) from Android NDK
set(GLSLC_PATH "${ANDROID_NDK}/shader-tools/${ANDROID_NDK_HOST_SYSTEM_NAME}/glslc")
set(SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(SPV_DIR ${CMAKE_CURRENT_BINARY_DIR}/spv)
file(MAKE_DIRECTORY ${SPV_DIR})

# Compile FSR1 RCAS compute shader and embed as a C++ header (self-contained in any process)
add_custom_command(
    OUTPUT ${SPV_DIR}/fsr_rcas.spv
    COMMAND ${GLSLC_PATH} --target-env=vulkan1.3 -O ${SHADER_DIR}/fsr_rcas.comp -o ${SPV_DIR}/fsr_rcas.spv
    DEPENDS ${SHADER_DIR}/fsr_rcas.comp
    COMMENT "Compiling FSR1 RCAS compute shader to SPIR-V"
)

add_custom_command(
    OUTPUT ${SPV_DIR}/fsr_rcas_spv.h
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/spv_to_header.py
            ${SPV_DIR}/fsr_rcas.spv ${SPV_DIR}/fsr_rcas_spv.h kFsrRcasSpv
    DEPENDS ${SPV_DIR}/fsr_rcas.spv ${CMAKE_CURRENT_SOURCE_DIR}/tools/spv_to_header.py
    COMMENT "Embedding FSR1 RCAS SPIR-V into C++ header"
)

add_custom_target(OdinEmbeddedShaders DEPENDS ${SPV_DIR}/fsr_rcas_spv.h)

# Vendor ZeroFG v1.3 (Apache-2.0, prebuilt SPIR-V headers, direct RGBA8 support)
set(ZEROFG_PREBUILT_SHADERS ON CACHE STRING "" FORCE)
set(ZEROFG_DF_DIRECT_RGBA8 ON CACHE BOOL "" FORCE)
set(ZEROFG_VULKAN_HEADERS_DIR
    "${ANDROID_NDK}/toolchains/llvm/prebuilt/${ANDROID_NDK_HOST_SYSTEM_NAME}/sysroot/usr/include"
    CACHE PATH "" FORCE)
add_subdirectory(third_party/zerofg)

# Shared core library (RCAS compute pass + Vulkan interception engine)
add_library(odin_gfx_core STATIC
    odin_rcas_pass.cpp
    odin_vulkan_core.cpp
)
add_dependencies(odin_gfx_core OdinEmbeddedShaders)
target_include_directories(odin_gfx_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${SPV_DIR})
target_link_libraries(odin_gfx_core PUBLIC zerofg::zerofg log)

# 1) JNI bridge + real on-GPU Vulkan self-test + NPU hardware probe (loaded by OdinHub app)
add_library(OdinVulkanLayer SHARED
    OdinVulkanLayer.cpp
    odin_graphics_selftest.cpp
)
add_dependencies(OdinVulkanLayer OdinEmbeddedShaders)
target_include_directories(OdinVulkanLayer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${SPV_DIR})
target_link_libraries(OdinVulkanLayer PRIVATE odin_gfx_core android log vulkan)

# 2) Standard Vulkan Layer (VK_LAYER_ODIN_graphics) for gpu_debug_layers & Wine/Winlator implicit_layer.d
add_library(VkLayer_odinhub SHARED
    odin_vk_layer_entry.cpp
)
target_link_libraries(VkLayer_odinhub PRIVATE odin_gfx_core log)

# 3) Adrenotools Custom Driver ICD Wrapper (wraps vulkan.adreno.so / Turnip for emulators on Android 15)
add_library(vulkan_odinhub SHARED
    odin_icd_wrapper.cpp
)
target_link_libraries(vulkan_odinhub PRIVATE odin_gfx_core log dl)
