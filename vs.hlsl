// COMPILER INPUT HLSL BEGIN
struct VS_OUTPUT
{
    float4 dx_Position : SV_Position;
    float4 gl_Position : TEXCOORD8;
    float4 gl_ClipDistance0 : SV_ClipDistance0;
    float4 gl_ClipDistance1 : SV_ClipDistance1;
    float4 v0 : TEXCOORD0;
    float4 v1 : TEXCOORD1;
    nointerpolation float4 v2 : TEXCOORD2;
    nointerpolation float4 v3 : TEXCOORD3;
    nointerpolation float4 v4 : TEXCOORD4;
    nointerpolation float4 v5 : TEXCOORD5;
    nointerpolation float4 v6 : TEXCOORD6;
    nointerpolation float4 v7 : TEXCOORD7;
};
#pragma warning( disable: 3081 3556 3557 3571 )
bool bool_ctor_uint(uint x0)
{
    return bool(x0);
}
float float_ctor(float x0)
{
    return float(x0);
}
float float_ctor_float4(float4 x0)
{
    return float(x0.x);
}
float float_ctor_int(int x0)
{
    return float(x0);
}
float2 vec2_ctor(float2 x0)
{
    return float2(x0);
}
float2 vec2_ctor_int2(int2 x0)
{
    return float2(x0);
}
float3 vec3_ctor(float3 x0)
{
    return float3(x0);
}
float4 vec4_ctor_float4(float4 x0)
{
    return float4(x0);
}
float4 vec4_ctor_int4(int4 x0)
{
    return float4(x0);
}
int int_ctor_uint(uint x0)
{
    return int(x0);
}
int4 ivec4_ctor_float4(float4 x0)
{
    return int4(x0);
}
int4 ivec4_ctor_int4(int4 x0)
{
    return int4(x0);
}
uint uint_ctor(bool x0)
{
    return uint(x0);
}
uint4 uvec4_ctor(bool4 x0)
{
    return uint4(x0);
}
uint4 uvec4_ctor_uint4(uint4 x0)
{
    return uint4(x0);
}
// Uniforms
uniform uint _uuwp_zero : register(c0);
uniform uint4 _uvsconst0[4] : register(c1);
static const uint _uvssamp0 = 0;
static const uint _uvssamp1 = 1;
static const uint _uvssamp2 = 2;
uniform Texture2D<float4> textures2D[3] : register(t0);
uniform SamplerState samplers2D[3] : register(s0);
// Uniform Blocks
cbuffer VirglBlock : register(b2)
{
    float4 _uclipp[8];
    uint _ustipple_pattern[32];
    float pad_0;
    float pad_1;
    float pad_2;
    float _uwinsys_adjust_y;
    float _ualpha_ref_val;
    bool _uclip_plane_enabled;
    int _udrawid_base;
    float _upoint_size;
};
#ifdef ANGLE_ENABLE_LOOP_FLATTEN
#define LOOP [loop]
#define FLATTEN [flatten]
#else
#define LOOP
#define FLATTEN
#endif
// Attributes
static float4 _uin_0 = {0, 0, 0, 0};
static float4 _uin_1 = {0, 0, 0, 0};
static float4 _uin_2 = {0, 0, 0, 0};
static float4 _uin_3 = {0, 0, 0, 0};
static float4 _uin_4 = {0, 0, 0, 0};
static float4 _uin_5 = {0, 0, 0, 0};
static float4 _uin_6 = {0, 0, 0, 0};
static float4 _uin_7 = {0, 0, 0, 0};
static float4 gl_Position = float4(0, 0, 0, 0);
static float gl_ClipDistance[8] = {0, 0, 0, 0, 0, 0, 0, 0};
// Varyings
static linear float4 _uvso_g0 = {0, 0, 0, 0};
static linear float4 _uvso_g1 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g2 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g3 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g4 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g5 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g6 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g7 = {0, 0, 0, 0};
cbuffer DriverConstants : register(b1)
{
    float2 dx_ViewScale  : packoffset(c1);
    float clipControlOrigin : packoffset(c1.z);
    float clipControlZeroToOne : packoffset(c1.w);
    struct SamplerMetadata
    {
        int baseLevel;
        int wrapModes;
        int2 padding;
        int4 intBorderColor;
    };
    SamplerMetadata samplerMetadata[3] : packoffset(c3);
    uint clipDistancesEnabled : packoffset(c2.y);
};
int2 gl_texture2DSize(uint samplerIndex, int lod)
{
    int baseLevel = 0;
    uint width; uint height; uint numberOfLevels;
    textures2D[samplerIndex].GetDimensions(baseLevel, width, height, numberOfLevels);
    width = max(width >> lod, 1);
    height = max(height >> lod, 1);
    return int2(width, height);
}
float4 mix_emu(float4 x, float4 y, bool4 a)
{
    return float4(a[0] ? y[0] : x[0], a[1] ? y[1] : x[1], a[2] ? y[2] : x[2], a[3] ? y[3] : x[3]);
}
static float4 _ttemp0_3035 = {0, 0, 0, 0};
static float4 _ttemp1_3036 = {0, 0, 0, 0};
static float4 _ttemp2_3037 = {0, 0, 0, 0};
static float4 _ttemp3_3038 = {0, 0, 0, 0};
static float4 _ttemp4_3039 = {0, 0, 0, 0};
static float4 _ttemp5_3040 = {0, 0, 0, 0};
static float4 _ttemp6_3041 = {0, 0, 0, 0};
static float4 _ttemp7_3042 = {0, 0, 0, 0};
static float4 _ttemp8_3043 = {0, 0, 0, 0};
static float4 _ttemp9_3044 = {0, 0, 0, 0};
static float4 _ttemp10_3045 = {0, 0, 0, 0};
static float4 _ttemp11_3046 = {0, 0, 0, 0};
static float4 _ttemp12_3047 = {0, 0, 0, 0};
static float4 _ttemp13_3048 = {0, 0, 0, 0};
static float4 _ttemp14_3049 = {0, 0, 0, 0};
static float4 _ttemp15_3050 = {0, 0, 0, 0};
static float4 _ttemp16_3051 = {0, 0, 0, 0};
static float4 _ttemp17_3052 = {0, 0, 0, 0};
static float4 _ttemp18_3053 = {0, 0, 0, 0};
static float4 _ttemp19_3054 = {0, 0, 0, 0};
static float4 _ttemp20_3055 = {0, 0, 0, 0};
static float4 _ttemp21_3056 = {0, 0, 0, 0};
static float4 _ttemp22_3057 = {0, 0, 0, 0};
static float4 _ttemp23_3058 = {0, 0, 0, 0};
static float4 _ttemp24_3059 = {0, 0, 0, 0};
static float4 _ttemp25_3060 = {0, 0, 0, 0};
static float4 _ttemp26_3061 = {0, 0, 0, 0};
static float4 _ttemp27_3062 = {0, 0, 0, 0};
static float4 _ttemp28_3063 = {0, 0, 0, 0};
static float4 _ttemp29_3064 = {0, 0, 0, 0};
static float4 _ttemp30_3065 = {0, 0, 0, 0};
static float4 _ttemp31_3066 = {0, 0, 0, 0};
static float4 _ttemp32_3067 = {0, 0, 0, 0};
static float4 _ttemp33_3068 = {0, 0, 0, 0};
static float4 _ttemp34_3069 = {0, 0, 0, 0};
static float4 _ttemp35_3070 = {0, 0, 0, 0};
static float4 _ttemp36_3071 = {0, 0, 0, 0};
static float4 _ttemp37_3072 = {0, 0, 0, 0};
static float4 _ttemp38_3073 = {0, 0, 0, 0};
static float4 _ttemp39_3074 = {0, 0, 0, 0};
static float4 _ttemp40_3075 = {0, 0, 0, 0};
static float4 _ttemp41_3076 = {0, 0, 0, 0};
static float4 _ttemp42_3077 = {0, 0, 0, 0};
static float4 _ttemp43_3078 = {0, 0, 0, 0};
static float4 _ttemp44_3079 = {0, 0, 0, 0};
static float4 _ttemp45_3080 = {0, 0, 0, 0};
static float4 _ttemp46_3081 = {0, 0, 0, 0};
static float4 _ttemp47_3082 = {0, 0, 0, 0};
static float4 _ttemp48_3083 = {0, 0, 0, 0};
static float4 _ttemp49_3084 = {0, 0, 0, 0};
static float4 _ttemp50_3085 = {0, 0, 0, 0};
static float4 _ttemp51_3086 = {0, 0, 0, 0};
static float4 _ttemp52_3087 = {0, 0, 0, 0};
static float4 _ttemp53_3088 = {0, 0, 0, 0};
static float4 _ttemp54_3089 = {0, 0, 0, 0};
static float4 _ttemp55_3090 = {0, 0, 0, 0};
static float4 _ttemp56_3091 = {0, 0, 0, 0};
static float4 _ttemp57_3092 = {0, 0, 0, 0};
static float4 _ttemp58_3093 = {0, 0, 0, 0};
static float4 _ttemp59_3094 = {0, 0, 0, 0};
static float4 _ttemp60_3095 = {0, 0, 0, 0};
static float4 _ttemp61_3096 = {0, 0, 0, 0};
static float4 _ttemp62_3097 = {0, 0, 0, 0};
static float4 _ttemp63_3098 = {0, 0, 0, 0};
static float4 _ttemp64_3099 = {0, 0, 0, 0};
static float4 _ttemp65_3100 = {0, 0, 0, 0};
static float4 _ttemp66_3101 = {0, 0, 0, 0};
static float4 _ttemp67_3102 = {0, 0, 0, 0};
static float4 _ttemp68_3103 = {0, 0, 0, 0};
static float4 _ttemp69_3104 = {0, 0, 0, 0};
float f_uwp_float_uint(in uint _tx_3003)
{
return asfloat((_tx_3003 ^ _uuwp_zero));
}
float2 f_uwp_float_int2(in int2 _tx_3009)
{
return asfloat((_tx_3009 ^ int_ctor_uint(_uuwp_zero)));
}
float4 f_uwp_float_uint4(in uint4 _tx_3015)
{
return asfloat((_tx_3015 ^ _uuwp_zero));
}
float4 f_uwp_float_int4(in int4 _tx_3017)
{
return asfloat((_tx_3017 ^ int_ctor_uint(_uuwp_zero)));
}
struct VS_INPUT
{
    float4 _uin_0 : TEXCOORD0;
    float4 _uin_1 : TEXCOORD1;
    float4 _uin_2 : TEXCOORD2;
    float4 _uin_3 : TEXCOORD3;
    float4 _uin_4 : TEXCOORD4;
    float4 _uin_5 : TEXCOORD5;
    float4 _uin_6 : TEXCOORD6;
    float4 _uin_7 : TEXCOORD7;
};
void initAttributes(VS_INPUT input)
{
    _uin_0 = input._uin_0;
    _uin_1 = input._uin_1;
    _uin_2 = input._uin_2;
    _uin_3 = input._uin_3;
    _uin_4 = input._uin_4;
    _uin_5 = input._uin_5;
    _uin_6 = input._uin_6;
    _uin_7 = input._uin_7;
}
VS_OUTPUT generateOutput(VS_INPUT input)
{
    VS_OUTPUT output;
    output.gl_Position = gl_Position;
    output.gl_ClipDistance0 = (clipDistancesEnabled & int4(1, 2, 4, 8)) ? (float4)gl_ClipDistance : 0;
    output.gl_ClipDistance1 = (clipDistancesEnabled & int4(16, 32, 64, 128)) ? ((float4[2])gl_ClipDistance)[1] : 0;
    output.dx_Position.x = gl_Position.x;
    output.dx_Position.y = clipControlOrigin * gl_Position.y;
    if (clipControlZeroToOne)
    {
        output.dx_Position.z = gl_Position.z;
    } else {
        output.dx_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
    }
    output.dx_Position.w = gl_Position.w;
    output.v0 = _uvso_g0;
    output.v1 = _uvso_g1;
    output.v2 = _uvso_g2;
    output.v3 = _uvso_g3;
    output.v4 = _uvso_g4;
    output.v5 = _uvso_g5;
    output.v6 = _uvso_g6;
    output.v7 = _uvso_g7;
    return output;
}
VS_OUTPUT main(VS_INPUT input){
    initAttributes(input);
(_ttemp8_3043 = lerp(vec4_ctor_float4(_uin_1), vec4_ctor_float4(_uin_1.zwxy), vec4_ctor_float4(_uin_7.xyxy)));
(_ttemp9_3044.xy = vec2_ctor((vec4_ctor_float4(_ttemp8_3043).xyxx * f_uwp_float_uint4(uint4(3212836864, 3212836864, 3212836864, 3212836864))).xy));
(_ttemp10_3045.xy = lerp(vec4_ctor_float4(vec4_ctor_float4(_ttemp8_3043).xyyy), vec4_ctor_float4(vec4_ctor_float4(_ttemp8_3043).zwyy), vec4_ctor_float4(_uin_0.xyyy)).xy);
(_ttemp11_3046.xy = vec2_ctor(max(vec4_ctor_float4(_ttemp10_3045).xyyy, _uin_2.xyyy).xy));
(_ttemp12_3047.xy = vec2_ctor(min(vec4_ctor_float4(_ttemp11_3046).xyyy, _uin_2.zwyy).xy));
(_ttemp13_3048.xy = vec2_ctor((vec4_ctor_float4(_ttemp12_3047).xyxx + vec4_ctor_float4(_ttemp9_3044).xyxx).xy));
(_ttemp14_3049.xy = vec2_ctor((vec4_ctor_float4(_ttemp8_3043).zwxx + vec4_ctor_float4(_ttemp9_3044).xyxx).xy));
(_ttemp15_3050.xy = vec2_ctor((vec4_ctor_float4(_ttemp13_3048).xyyy / vec4_ctor_float4(_ttemp14_3049).xyyy).xy));
(_ttemp16_3051.xyz = vec3_ctor(f_uwp_float_int4(ivec4_ctor_float4(_uin_3.wyzw)).xyz));
(_ttemp17_3052 = vec4_ctor_float4(f_uwp_float_uint4((uvec4_ctor((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).zzyy)) == uint4(1, 3, 0, 1))) * uint4(4294967295, 4294967295, 4294967295, 4294967295)))));
(_ttemp18_3053.x = float_ctor(f_uwp_float_uint4((asuint(vec4_ctor_float4(_ttemp17_3052).xxxx) | asuint(vec4_ctor_float4(_ttemp17_3052).yxxx))).x));
(_ttemp19_3054.x = float_ctor(f_uwp_float_uint4((uint4(1, 1, 1, 1) << asuint(vec4_ctor_float4(_ttemp16_3051).xxxx))).x));
(_ttemp20_3055.x = float_ctor(f_uwp_float_uint4((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp19_3054).xxxx)) + uint4(4294967295, 4294967295, 4294967295, 4294967295))).x));
(_ttemp21_3056.x = float_ctor_int(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp20_3055).xxxx)).x));
(_ttemp22_3057.x = mix_emu(f_uwp_float_uint4(uint4(1199570688, 1199570688, 1199570688, 1199570688)), vec4_ctor_float4(_ttemp21_3056).xxxx, (asuint(vec4_ctor_float4(_ttemp18_3053).xxxx) != uint4(0, 0, 0, 0))).x);
(_ttemp23_3058.x = float_ctor(f_uwp_float_uint((uint_ctor((int4(8, 8, 8, 8) < ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp16_3051).xxxx))).x) * 4294967295))));
(_ttemp24_3059.x = mix_emu(f_uwp_float_uint4(uint4(1132396544, 1132396544, 1132396544, 1132396544)), vec4_ctor_float4(_ttemp22_3057).xxxx, (asuint(vec4_ctor_float4(_ttemp23_3058).xxxx) != uint4(0, 0, 0, 0))).x);
(_ttemp25_3060.x = float_ctor(vec4_ctor_float4(_ttemp17_3052).w));
(_ttemp26_3061.x = float_ctor(vec4_ctor_float4(_ttemp17_3052).z));
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp26_3061).xxxx).x))
{
(_ttemp27_3062.x = float_ctor(f_uwp_float_uint4((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).xxxx)) + uint4(4294967288, 4294967288, 4294967288, 4294967288))).x));
(_ttemp28_3063 = vec4_ctor_float4(f_uwp_float_uint4((uint4(16, 128, 235, 240) << asuint(vec4_ctor_float4(_ttemp27_3062).xxxx)))));
(_ttemp29_3064 = vec4_ctor_int4(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp28_3063)))));
(_ttemp7_3042 = vec4_ctor_float4((vec4_ctor_float4(_ttemp29_3064) / vec4_ctor_float4(_ttemp24_3059).xxxx)));
(_ttemp4_3039.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1065353216, 1065353216, 1065353216, 1065353216)).xyz));
(_ttemp5_3040.xyz = vec3_ctor(f_uwp_float_uint4(uint4(0, 3190829854, 1063440613, 1063440613)).xyz));
(_ttemp6_3041.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1060336828, 3199652321, 0, 0)).xyz));
}
else
{
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp25_3060).xxxx).x))
{
(_ttemp30_3065.x = float_ctor(f_uwp_float_uint4((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).xxxx)) + uint4(4294967288, 4294967288, 4294967288, 4294967288))).x));
(_ttemp31_3066.x = float_ctor(f_uwp_float_uint4((uint4(128, 128, 128, 128) << asuint(vec4_ctor_float4(_ttemp30_3065).xxxx))).x));
(_ttemp32_3067.x = float_ctor_int(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp31_3066).xxxx)).x));
(_ttemp3_3038.y = float_ctor((vec4_ctor_float4(_ttemp32_3067).xxxx / vec4_ctor_float4(_ttemp24_3059).xxxx).y));
(_ttemp3_3038.zw = vec2_ctor((vec4_ctor_float4(_ttemp21_3056).xxxx / vec4_ctor_float4(_ttemp24_3059).xxxx).zw));
(_ttemp3_3038.x = float_ctor(f_uwp_float_uint4(uint4(0, 0, 0, 0)).x));
(_ttemp7_3042 = vec4_ctor_float4(vec4_ctor_float4(_ttemp3_3038)));
(_ttemp4_3039.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1065353216, 1065353216, 1065353216, 1065353216)).xyz));
(_ttemp5_3040.xyz = vec3_ctor(f_uwp_float_uint4(uint4(0, 3190829854, 1063440613, 1063440613)).xyz));
(_ttemp6_3041.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1060336828, 3199652321, 0, 0)).xyz));
}
else
{
(_ttemp33_3068 = vec4_ctor_float4(f_uwp_float_uint4((uvec4_ctor((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).yyyy)) == uint4(2, 3, 4, 5))) * uint4(4294967295, 4294967295, 4294967295, 4294967295)))));
(_ttemp34_3069.x = float_ctor(vec4_ctor_float4(_ttemp33_3068).y));
(_ttemp35_3070.x = float_ctor(vec4_ctor_float4(_ttemp33_3068).z));
(_ttemp36_3071.x = float_ctor(vec4_ctor_float4(_ttemp33_3068).x));
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp36_3071).xxxx).x))
{
(_ttemp37_3072.x = float_ctor(f_uwp_float_uint4((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).xxxx)) + uint4(4294967288, 4294967288, 4294967288, 4294967288))).x));
(_ttemp38_3073 = vec4_ctor_float4(f_uwp_float_uint4((uint4(16, 128, 235, 240) << asuint(vec4_ctor_float4(_ttemp37_3072).xxxx)))));
(_ttemp39_3074 = vec4_ctor_int4(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp38_3073)))));
(_ttemp7_3042 = vec4_ctor_float4((vec4_ctor_float4(_ttemp39_3074) / vec4_ctor_float4(_ttemp24_3059).xxxx)));
(_ttemp4_3039.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1065353216, 1065353216, 1065353216, 1065353216)).xyz));
(_ttemp5_3040.xyz = vec3_ctor(f_uwp_float_uint4(uint4(0, 3183464656, 1064141901, 1064141901)).xyz));
(_ttemp6_3041.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1061786380, 3194989933, 0, 0)).xyz));
}
else
{
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp34_3069).xxxx).x))
{
(_ttemp40_3075.x = float_ctor(f_uwp_float_uint4((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).xxxx)) + uint4(4294967288, 4294967288, 4294967288, 4294967288))).x));
(_ttemp41_3076.x = float_ctor(f_uwp_float_uint4((uint4(128, 128, 128, 128) << asuint(vec4_ctor_float4(_ttemp40_3075).xxxx))).x));
(_ttemp42_3077.x = float_ctor_int(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp41_3076).xxxx)).x));
(_ttemp2_3037.y = float_ctor((vec4_ctor_float4(_ttemp42_3077).xxxx / vec4_ctor_float4(_ttemp24_3059).xxxx).y));
(_ttemp2_3037.zw = vec2_ctor((vec4_ctor_float4(_ttemp21_3056).xxxx / vec4_ctor_float4(_ttemp24_3059).xxxx).zw));
(_ttemp2_3037.x = float_ctor(f_uwp_float_uint4(uint4(0, 0, 0, 0)).x));
(_ttemp7_3042 = vec4_ctor_float4(vec4_ctor_float4(_ttemp2_3037)));
(_ttemp4_3039.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1065353216, 1065353216, 1065353216, 1065353216)).xyz));
(_ttemp5_3040.xyz = vec3_ctor(f_uwp_float_uint4(uint4(0, 3183464656, 1064141901, 1064141901)).xyz));
(_ttemp6_3041.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1061786380, 3194989933, 0, 0)).xyz));
}
else
{
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp35_3070).xxxx).x))
{
(_ttemp43_3078.x = float_ctor(f_uwp_float_uint4((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).xxxx)) + uint4(4294967288, 4294967288, 4294967288, 4294967288))).x));
(_ttemp44_3079 = vec4_ctor_float4(f_uwp_float_uint4((uint4(16, 128, 235, 240) << asuint(vec4_ctor_float4(_ttemp43_3078).xxxx)))));
(_ttemp45_3080 = vec4_ctor_int4(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp44_3079)))));
(_ttemp7_3042 = vec4_ctor_float4((vec4_ctor_float4(_ttemp45_3080) / vec4_ctor_float4(_ttemp24_3059).xxxx)));
(_ttemp4_3039.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1065353216, 1065353216, 1065353216, 1065353216)).xyz));
(_ttemp5_3040.xyz = vec3_ctor(f_uwp_float_uint4(uint4(0, 3181937259, 1064358327, 1064358327)).xyz));
(_ttemp6_3041.xyz = vec3_ctor(f_uwp_float_uint4(uint4(1060945841, 3197256870, 0, 0)).xyz));
}
else
{
(_ttemp46_3081.x = float_ctor(f_uwp_float_uint4((uvec4_ctor_uint4(asuint(vec4_ctor_float4(_ttemp16_3051).xxxx)) + uint4(4294967288, 4294967288, 4294967288, 4294967288))).x));
(_ttemp47_3082.x = float_ctor(f_uwp_float_uint4((uint4(128, 128, 128, 128) << asuint(vec4_ctor_float4(_ttemp46_3081).xxxx))).x));
(_ttemp48_3083.x = float_ctor_int(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp47_3082).xxxx)).x));
(_ttemp0_3035.y = float_ctor((vec4_ctor_float4(_ttemp48_3083).xxxx / vec4_ctor_float4(_ttemp24_3059).xxxx).y));
(_ttemp49_3084.x = float_ctor((vec4_ctor_float4(_ttemp21_3056).xxxx / vec4_ctor_float4(_ttemp24_3059).xxxx).x));
(_ttemp1_3036.x = float_ctor(f_uwp_float_uint4(uint4(0, 0, 0, 0)).x));
(_ttemp1_3036.y = float_ctor(vec4_ctor_float4(_ttemp49_3084).x));
(_ttemp0_3035.x = float_ctor(f_uwp_float_uint4(uint4(0, 0, 0, 0)).x));
(_ttemp0_3035.z = float_ctor(vec4_ctor_float4(_ttemp49_3084).x));
(_ttemp7_3042 = mix_emu(vec4_ctor_float4(_ttemp1_3036).xxyy, vec4_ctor_float4(_ttemp0_3035).xyzz, (asuint(vec4_ctor_float4(_ttemp33_3068).wwww) != uint4(0, 0, 0, 0))));
(_ttemp6_3041.xyz = mix_emu(f_uwp_float_uint4(uint4(1065353216, 0, 0, 1065353216)), f_uwp_float_uint4(uint4(1060945841, 3197256870, 0, 1060945841)), (asuint(vec4_ctor_float4(_ttemp33_3068).wwwx) != uint4(0, 0, 0, 0))).xyz);
(_ttemp5_3040.xyz = mix_emu(f_uwp_float_uint4(uint4(0, 0, 1065353216, 0)), f_uwp_float_uint4(uint4(0, 3181937259, 1064358327, 0)), (asuint(vec4_ctor_float4(_ttemp33_3068).wwwx) != uint4(0, 0, 0, 0))).xyz);
(_ttemp4_3039.xyz = mix_emu(f_uwp_float_uint4(uint4(0, 1065353216, 0, 0)), f_uwp_float_uint4(uint4(1065353216, 1065353216, 1065353216, 1065353216)), (asuint(vec4_ctor_float4(_ttemp33_3068).wwwx) != uint4(0, 0, 0, 0))).xyz);
}
}
}
}
}
(_ttemp50_3085.xy = vec2_ctor((vec4_ctor_float4(_ttemp7_3042).xyxx * f_uwp_float_uint4(uint4(3212836864, 3212836864, 3212836864, 3212836864))).xy));
(_ttemp51_3086.xy = vec2_ctor((vec4_ctor_float4(_ttemp7_3042).zwxx + vec4_ctor_float4(_ttemp50_3085).xyxx).xy));
(_ttemp52_3087.x = float_ctor_float4((1.0 / vec4_ctor_float4(_ttemp51_3086).xxxx)));
(_ttemp52_3087.y = float_ctor_float4((1.0 / vec4_ctor_float4(_ttemp51_3086).yyyy)));
(_uvso_g5.yzw = vec3_ctor((vec4_ctor_float4(_ttemp4_3039).xxyz * vec4_ctor_float4(_ttemp52_3087).xxxx).yzw));
(_uvso_g6.xyz = vec3_ctor((vec4_ctor_float4(_ttemp5_3040).xyzx * vec4_ctor_float4(_ttemp52_3087).yyyy).xyz));
(_ttemp53_3088.xyz = vec3_ctor((vec4_ctor_float4(_ttemp6_3041).xyzz * vec4_ctor_float4(_ttemp52_3087).yyyx).xyz));
(_ttemp69_3104 = vec4_ctor_float4(f_uwp_float_uint4(uint4(3212836864, 1, 3, 0))));
(_ttemp54_3089.xy = f_uwp_float_int2(gl_texture2DSize(_uvssamp0, int_ctor_uint(asuint(vec4_ctor_float4(_ttemp69_3104).wwww).x))).xy);
(_ttemp55_3090.xy = vec2_ctor_int2(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp54_3089).xyyy)).xy));
(_ttemp56_3091.xy = lerp(vec4_ctor_float4(_uin_4.xyyy), vec4_ctor_float4(_uin_4.zwyy), vec4_ctor_float4(vec4_ctor_float4(_ttemp15_3050).xyyy)).xy);
(_ttemp57_3092 = vec4_ctor_float4((_uin_4 + f_uwp_float_uint4(uint4(1056964608, 1056964608, 3204448256, 3204448256)))));
(_uvso_g0.xy = vec2_ctor((vec4_ctor_float4(_ttemp56_3091).xyxx / vec4_ctor_float4(_ttemp55_3090).xyxx).xy));
(_uvso_g2 = vec4_ctor_float4((vec4_ctor_float4(_ttemp57_3092) / vec4_ctor_float4(_ttemp55_3090).xyxy)));
(_ttemp69_3104 = vec4_ctor_float4(f_uwp_float_uint4(uint4(3212836864, 1, 3, 0))));
(_ttemp58_3093.xy = f_uwp_float_int2(gl_texture2DSize(_uvssamp1, int_ctor_uint(asuint(vec4_ctor_float4(_ttemp69_3104).wwww).x))).xy);
(_ttemp59_3094.xy = vec2_ctor_int2(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp58_3093).xyyy)).xy));
(_ttemp60_3095.xy = lerp(vec4_ctor_float4(_uin_5.xyyy), vec4_ctor_float4(_uin_5.zwyy), vec4_ctor_float4(vec4_ctor_float4(_ttemp15_3050).xyyy)).xy);
(_ttemp61_3096 = vec4_ctor_float4((_uin_5 + f_uwp_float_uint4(uint4(1056964608, 1056964608, 3204448256, 3204448256)))));
(_uvso_g0.zw = vec2_ctor((vec4_ctor_float4(_ttemp60_3095).xxxy / vec4_ctor_float4(_ttemp59_3094).xxxy).zw));
(_uvso_g3 = vec4_ctor_float4((vec4_ctor_float4(_ttemp61_3096) / vec4_ctor_float4(_ttemp59_3094).xyxy)));
(_ttemp69_3104 = vec4_ctor_float4(f_uwp_float_uint4(uint4(3212836864, 1, 3, 0))));
(_ttemp62_3097.xy = f_uwp_float_int2(gl_texture2DSize(_uvssamp2, int_ctor_uint(asuint(vec4_ctor_float4(_ttemp69_3104).wwww).x))).xy);
(_ttemp63_3098.xy = vec2_ctor_int2(ivec4_ctor_int4(asint(vec4_ctor_float4(_ttemp62_3097).xyyy)).xy));
(_ttemp64_3099.xy = lerp(vec4_ctor_float4(_uin_6.xyyy), vec4_ctor_float4(_uin_6.zwyy), vec4_ctor_float4(vec4_ctor_float4(_ttemp15_3050).xyyy)).xy);
(_ttemp65_3100 = vec4_ctor_float4((_uin_6 + f_uwp_float_uint4(uint4(1056964608, 1056964608, 3204448256, 3204448256)))));
(_uvso_g1.xy = vec2_ctor((vec4_ctor_float4(_ttemp64_3099).xyyy / vec4_ctor_float4(_ttemp63_3098).xyyy).xy));
(_uvso_g4 = vec4_ctor_float4((vec4_ctor_float4(_ttemp65_3100) / vec4_ctor_float4(_ttemp63_3098).xyxy)));
(_ttemp66_3101 = vec4_ctor_float4((f_uwp_float_uint4(_uvsconst0[0]) * vec4_ctor_float4(_ttemp12_3047).xxxx)));
(_ttemp67_3102 = vec4_ctor_float4((f_uwp_float_uint4(_uvsconst0[1]) * vec4_ctor_float4(_ttemp12_3047).yyyy)));
(_ttemp68_3103 = vec4_ctor_float4((vec4_ctor_float4(_ttemp66_3101) + f_uwp_float_uint4(_uvsconst0[3]))));
(gl_Position = vec4_ctor_float4((vec4_ctor_float4(_ttemp68_3103) + vec4_ctor_float4(_ttemp67_3102))));
(_uvso_g5.x = float_ctor(vec4_ctor_float4(_ttemp16_3051).z));
(_uvso_g6.w = float_ctor(vec4_ctor_float4(_ttemp53_3088).x));
(_uvso_g7.xy = vec2_ctor(vec4_ctor_float4(_ttemp53_3088).yz));
(_uvso_g7.z = float_ctor(vec4_ctor_float4(_ttemp7_3042).x));
(_uvso_g7.w = float_ctor(vec4_ctor_float4(_ttemp7_3042).y));
if (_uclip_plane_enabled)
{
(gl_ClipDistance[0] = dot(gl_Position, _uclipp[0]));
(gl_ClipDistance[1] = dot(gl_Position, _uclipp[1]));
(gl_ClipDistance[2] = dot(gl_Position, _uclipp[2]));
(gl_ClipDistance[3] = dot(gl_Position, _uclipp[3]));
(gl_ClipDistance[4] = dot(gl_Position, _uclipp[4]));
(gl_ClipDistance[5] = dot(gl_Position, _uclipp[5]));
(gl_ClipDistance[6] = dot(gl_Position, _uclipp[6]));
(gl_ClipDistance[7] = dot(gl_Position, _uclipp[7]));
}
(gl_Position.y = (gl_Position.y * _uwinsys_adjust_y));
return generateOutput(input);
}
