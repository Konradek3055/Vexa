#include "ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592.h"
#include "ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb.h"
#include "ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829.h"

typedef union ffxm_fsr2_depth_clip_pass_fs_16bit_PermutationKey {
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
} ffxm_fsr2_depth_clip_pass_fs_16bit_PermutationKey;

typedef struct ffxm_fsr2_depth_clip_pass_fs_16bit_PermutationInfo {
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
} ffxm_fsr2_depth_clip_pass_fs_16bit_PermutationInfo;

static const uint32_t g_ffxm_fsr2_depth_clip_pass_fs_16bit_IndirectionTable[] = {
    22,
    22,
    11,
    11,
    16,
    16,
    4,
    4,
    19,
    19,
    7,
    7,
    14,
    14,
    5,
    5,
    22,
    22,
    11,
    11,
    16,
    16,
    4,
    4,
    19,
    19,
    7,
    7,
    14,
    14,
    5,
    5,
    22,
    22,
    11,
    11,
    16,
    16,
    4,
    4,
    19,
    19,
    7,
    7,
    14,
    14,
    5,
    5,
    22,
    22,
    11,
    11,
    16,
    16,
    4,
    4,
    19,
    19,
    7,
    7,
    14,
    14,
    5,
    5,
    23,
    23,
    10,
    10,
    17,
    17,
    3,
    3,
    20,
    20,
    8,
    8,
    13,
    13,
    2,
    2,
    23,
    23,
    10,
    10,
    17,
    17,
    3,
    3,
    20,
    20,
    8,
    8,
    13,
    13,
    2,
    2,
    23,
    23,
    10,
    10,
    17,
    17,
    3,
    3,
    20,
    20,
    8,
    8,
    13,
    13,
    2,
    2,
    23,
    23,
    10,
    10,
    17,
    17,
    3,
    3,
    20,
    20,
    8,
    8,
    13,
    13,
    2,
    2,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
    21,
    21,
    9,
    9,
    15,
    15,
    1,
    1,
    18,
    18,
    6,
    6,
    12,
    12,
    0,
    0,
};

static const ffxm_fsr2_depth_clip_pass_fs_16bit_PermutationInfo g_ffxm_fsr2_depth_clip_pass_fs_16bit_PermutationInfo[] = {
    {},
    {},
    {},
    {},
    {},
    {},
    { g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_size, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_data, 1, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_CBVResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_CBVResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_CBVResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_CBVResourceSpaces, 4, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureSRVResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureSRVResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureSRVResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureSRVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_SamplerResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_SamplerResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_SamplerResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_SamplerResourceSpaces, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureRTResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureRTResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureRTResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_fb482d1c41d9a6f77e56b73ef0895592_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_size, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_data, 1, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_CBVResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_CBVResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_CBVResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_CBVResourceSpaces, 9, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureSRVResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureSRVResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureSRVResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureSRVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_SamplerResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_SamplerResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_SamplerResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_SamplerResourceSpaces, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureRTResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureRTResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureRTResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_53e144afd2d5dbc708d68b618587cefb_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_size, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_data, 1, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_CBVResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_CBVResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_CBVResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_CBVResourceSpaces, 9, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureSRVResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureSRVResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureSRVResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureSRVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_SamplerResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_SamplerResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_SamplerResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_SamplerResourceSpaces, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureRTResourceNames, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureRTResourceBindings, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureRTResourceCounts, g_ffxm_fsr2_depth_clip_pass_fs_16bit_1422720861b2aed9bb111c79c08a9829_TextureRTResourceSpaces, },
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

