#include "ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe.h"
#include "ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9.h"
#include "ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928.h"
#include "ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca.h"
#include "ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847.h"
#include "ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b.h"
#include "ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943.h"
#include "ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd.h"

typedef union ffxm_fsr2_accumulate_pass_fs_16bit_PermutationKey {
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
} ffxm_fsr2_accumulate_pass_fs_16bit_PermutationKey;

typedef struct ffxm_fsr2_accumulate_pass_fs_16bit_PermutationInfo {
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
} ffxm_fsr2_accumulate_pass_fs_16bit_PermutationInfo;

static const uint32_t g_ffxm_fsr2_accumulate_pass_fs_16bit_IndirectionTable[] = {
    71,
    35,
    47,
    11,
    59,
    23,
    47,
    11,
    71,
    35,
    47,
    11,
    59,
    23,
    47,
    11,
    68,
    32,
    44,
    10,
    58,
    19,
    44,
    10,
    68,
    32,
    44,
    10,
    58,
    19,
    44,
    10,
    70,
    31,
    45,
    6,
    55,
    22,
    45,
    6,
    70,
    31,
    45,
    6,
    55,
    22,
    45,
    6,
    63,
    26,
    41,
    4,
    51,
    15,
    41,
    4,
    63,
    26,
    41,
    4,
    51,
    15,
    41,
    4,
    67,
    29,
    40,
    0,
    53,
    17,
    40,
    0,
    67,
    29,
    40,
    0,
    53,
    17,
    40,
    0,
    61,
    27,
    36,
    3,
    48,
    13,
    36,
    3,
    61,
    27,
    36,
    3,
    48,
    13,
    36,
    3,
    67,
    29,
    40,
    0,
    53,
    17,
    40,
    0,
    67,
    29,
    40,
    0,
    53,
    17,
    40,
    0,
    61,
    27,
    36,
    3,
    48,
    13,
    36,
    3,
    61,
    27,
    36,
    3,
    48,
    13,
    36,
    3,
    66,
    34,
    46,
    7,
    57,
    21,
    46,
    7,
    66,
    34,
    46,
    7,
    57,
    21,
    46,
    7,
    65,
    28,
    39,
    5,
    56,
    16,
    39,
    5,
    65,
    28,
    39,
    5,
    56,
    16,
    39,
    5,
    69,
    33,
    42,
    8,
    52,
    20,
    42,
    8,
    69,
    33,
    42,
    8,
    52,
    20,
    42,
    8,
    62,
    25,
    38,
    9,
    50,
    14,
    38,
    9,
    62,
    25,
    38,
    9,
    50,
    14,
    38,
    9,
    64,
    30,
    43,
    1,
    54,
    18,
    43,
    1,
    64,
    30,
    43,
    1,
    54,
    18,
    43,
    1,
    60,
    24,
    37,
    2,
    49,
    12,
    37,
    2,
    60,
    24,
    37,
    2,
    49,
    12,
    37,
    2,
    64,
    30,
    43,
    1,
    54,
    18,
    43,
    1,
    64,
    30,
    43,
    1,
    54,
    18,
    43,
    1,
    60,
    24,
    37,
    2,
    49,
    12,
    37,
    2,
    60,
    24,
    37,
    2,
    49,
    12,
    37,
    2,
};

static const ffxm_fsr2_accumulate_pass_fs_16bit_PermutationInfo g_ffxm_fsr2_accumulate_pass_fs_16bit_PermutationInfo[] = {
{ g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_CBVResourceSpaces, 8, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_SamplerResourceSpaces, 0, 0, 0, 0, 0, 4, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_d1a2f8f2948acb5175a70d74998b6dbe_TextureRTResourceSpaces, },
    {},
    {},
    { g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_CBVResourceSpaces, 8, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_SamplerResourceSpaces, 0, 0, 0, 0, 0, 3, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c891896670a2c842051317b8c2f31bd9_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_CBVResourceSpaces, 8, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_SamplerResourceSpaces, 0, 0, 0, 0, 0, 3, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_f7939e3bbe69036e70bd290b9a2a3928_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_CBVResourceSpaces, 5, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_SamplerResourceSpaces, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_c1b54e57823a336d54cd8e61f7a8c4ca_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_CBVResourceSpaces, 8, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_SamplerResourceSpaces, 0, 0, 0, 0, 0, 4, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4337c7e6dea0d430feecb0573a72b847_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_CBVResourceSpaces, 5, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_SamplerResourceSpaces, 0, 0, 0, 0, 0, 3, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_4f7973bcd38dd7a40235c8737fa5590b_TextureRTResourceSpaces, },
    {},
    {},
    { g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_CBVResourceSpaces, 8, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_SamplerResourceSpaces, 0, 0, 0, 0, 0, 3, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_eed8d52290fb2e760cd07f2ccc757943_TextureRTResourceSpaces, },
    { g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_size, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_data, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_CBVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_CBVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_CBVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_CBVResourceSpaces, 8, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureSRVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureSRVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureSRVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureSRVResourceSpaces, 1, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureUAVResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureUAVResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureUAVResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureUAVResourceSpaces, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_SamplerResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_SamplerResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_SamplerResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_SamplerResourceSpaces, 0, 0, 0, 0, 0, 4, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureRTResourceNames, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureRTResourceBindings, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureRTResourceCounts, g_ffxm_fsr2_accumulate_pass_fs_16bit_96b7724977794914e02821da9e3f34dd_TextureRTResourceSpaces, },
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
    {},
    {},
    {},
    {},
    {},
    {},
    {},
    {},
};

