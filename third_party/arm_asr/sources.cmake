# Arm Accuracy Super Resolution (FSR 2 for phones) on Vulkan
set(ASR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(ASR_USER ${ASR}/../../src/gpu/upscale_vulkan.cpp ABSOLUTE)          # as a GLOB names it
set(ASR_SOURCES ${ASR}/src/components/fsr2/ffxm_fsr2.cpp ${ASR}/src/backends/vk/ffxm_vk.cpp ${ASR}/src/backends/vk/ffxm_hash.cpp ${ASR}/src/backends/shared/ffxm_shader_blobs.cpp
    ${ASR}/src/backends/shared/blob_accessors/ffxm_fsr2_shaderblobs.cpp ${ASR}/src/shared/ffxm_assert.cpp ${ASR}/src/shared/ffxm_object_management.cpp)
set_source_files_properties(${ASR_SOURCES} ${ASR_USER} PROPERTIES COMPILE_DEFINITIONS FFXM_FSR
    INCLUDE_DIRECTORIES "${ASR};${ASR}/include;${ASR}/include/host;${ASR}/include/gpu;${ASR}/src/components;${ASR}/src/backends/shared;${ASR}/src/backends/vk;${ASR}/src/backends/shared/blob_accessors/prebuilt_shaders")
if(MSVC)
    set_source_files_properties(${ASR_SOURCES} PROPERTIES COMPILE_OPTIONS "/W0;/Zc:strictStrings-")
else()
    set_source_files_properties(${ASR_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
endif()
