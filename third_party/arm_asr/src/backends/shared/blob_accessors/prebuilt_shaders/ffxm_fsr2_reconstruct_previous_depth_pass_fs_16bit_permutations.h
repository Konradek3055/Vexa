#include "ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a.h"
#include "ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a.h"

typedef union ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_PermutationKey {
    struct {
        uint32_t FFXM_FSR2_OPTION_HDR_COLOR_INPUT : 1;
        uint32_t FFXM_FSR2_OPTION_LOW_RESOLUTION_MOTION_VECTORS : 1;
        uint32_t FFXM_FSR2_OPTION_JITTERED_MOTION_VECTORS : 1;
        uint32_t FFXM_FSR2_OPTION_INVERTED_DEPTH : 1;
        uint32_t FFXM_FSR2_OPTION_APPLY_SHARPENING : 1;
        uint32_t FFXM_FSR2_OPTION_SHADER_OPT_BALANCED : 1;
        uint32_t FFXM_FSR2_OPTION_SHADER_OPT_PERFORMANCE : 1;
        uint32_t FFXM_FSR2_OPTION_SHADER_OPT_ULTRA_PERFORMANCE : 1;
    };
    uint32_t index;
} ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_PermutationKey;

typedef struct ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_PermutationInfo {
    const uint32_t       blobSize;
    const unsigned char* blobData;


    const uint32_t  numConstantBuffers;
    const char**    constantBufferNames;
    const uint32_t* constantBufferBindings;
    const uint32_t* constantBufferCounts;
    const uint32_t* constantBufferSpaces;

    const uint32_t  numSRVTextures;
    const char**    srvTextureNames;
    const uint32_t* srvTextureBindings;
    const uint32_t* srvTextureCounts;
    const uint32_t* srvTextureSpaces;

    const uint32_t  numUAVTextures;
    const char**    uavTextureNames;
    const uint32_t* uavTextureBindings;
    const uint32_t* uavTextureCounts;
    const uint32_t* uavTextureSpaces;

    const uint32_t  numSRVBuffers;
    const char**    srvBufferNames;
    const uint32_t* srvBufferBindings;
    const uint32_t* srvBufferCounts;
    const uint32_t* srvBufferSpaces;

    const uint32_t  numUAVBuffers;
    const char**    uavBufferNames;
    const uint32_t* uavBufferBindings;
    const uint32_t* uavBufferCounts;
    const uint32_t* uavBufferSpaces;

    const uint32_t  numSamplers;
    const char**    samplerNames;
    const uint32_t* samplerBindings;
    const uint32_t* samplerCounts;
    const uint32_t* samplerSpaces;

    const uint32_t  numRTAccelerationStructures;
    const char**    rtAccelerationStructureNames;
    const uint32_t* rtAccelerationStructureBindings;
    const uint32_t* rtAccelerationStructureCounts;
    const uint32_t* rtAccelerationStructureSpaces;

    const uint32_t  numRTTextures;
    const char**    rtTextureNames;
    const uint32_t* rtTextureBindings;
    const uint32_t* rtTextureCounts;
    const uint32_t* rtTextureSpaces;
} ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_PermutationInfo;

static const uint32_t g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_IndirectionTable[] = {
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    31,
    15,
    23,
    6,
    27,
    10,
    19,
    3,
    29,
    13,
    21,
    4,
    25,
    8,
    17,
    2,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
    30,
    14,
    22,
    7,
    26,
    11,
    18,
    0,
    28,
    12,
    20,
    5,
    24,
    9,
    16,
    1,
};

static const ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_PermutationInfo g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_PermutationInfo[] = {
    {},
    {},
    {},
    {},
    { g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_size, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_data, 1, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_CBVResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_CBVResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_CBVResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_CBVResourceSpaces, 4, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureSRVResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureSRVResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureSRVResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureUAVResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureUAVResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureUAVResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureRTResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureRTResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureRTResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_f98c07141aae6811b1cbcd995a36aa9a_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_size, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_data, 1, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_CBVResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_CBVResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_CBVResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_CBVResourceSpaces, 3, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureSRVResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureSRVResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureSRVResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureUAVResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureUAVResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureUAVResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureRTResourceNames, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureRTResourceBindings, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureRTResourceCounts, g_ffxm_fsr2_reconstruct_previous_depth_pass_fs_16bit_115666c7c0e51aa9a5bcec564b1f359a_TextureRTResourceSpaces, },
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
};

