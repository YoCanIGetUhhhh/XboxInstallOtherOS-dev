// COMPILER INPUT HLSL BEGIN
struct PS_INPUT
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
float2 vec2_ctor(float2 x0)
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
uint uint_ctor(bool x0)
{
    return uint(x0);
}
uint2 uvec2_ctor(bool2 x0)
{
    return uint2(x0);
}
uint4 uvec4_ctor_uint4(uint4 x0)
{
    return uint4(x0);
}
// Uniforms
uniform uint _uuwp_zero : register(c0);
static const uint _ufssamp0 = 0;
static const uint _ufssamp1 = 1;
static const uint _ufssamp2 = 2;
uniform Texture2D<float4> textures2D[3] : register(t0);
uniform SamplerState samplers2D[3] : register(s0);
#ifdef ANGLE_ENABLE_LOOP_FLATTEN
#define LOOP [loop]
#define FLATTEN [flatten]
#else
#define LOOP
#define FLATTEN
#endif
// Varyings
static linear float4 _uvso_g0 = {0, 0, 0, 0};
static linear float4 _uvso_g1 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g2 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g3 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g4 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g5 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g6 = {0, 0, 0, 0};
static nointerpolation float4 _uvso_g7 = {0, 0, 0, 0};
static float4 out_fsout_c0 = {0, 0, 0, 0};
cbuffer DriverConstants : register(b1)
{
    uint dx_Misc : packoffset(c2.w);
    struct SamplerMetadata
    {
        int baseLevel;
        int wrapModes;
        int2 padding;
        int4 intBorderColor;
    };
    SamplerMetadata samplerMetadata[3] : packoffset(c4);
};
float4 gl_texture2D(uint samplerIndex, float2 t)
{
    return textures2D[samplerIndex].Sample(samplers2D[samplerIndex], float2(t.x, t.y));
}
static float4 _ttemp0_3027 = {0, 0, 0, 0};
static float4 _ttemp1_3028 = {0, 0, 0, 0};
static float4 _ttemp2_3029 = {0, 0, 0, 0};
static float4 _ttemp3_3030 = {0, 0, 0, 0};
static float4 _ttemp4_3031 = {0, 0, 0, 0};
static float4 _ttemp5_3032 = {0, 0, 0, 0};
static float4 _ttemp6_3033 = {0, 0, 0, 0};
static float4 _ttemp7_3034 = {0, 0, 0, 0};
static float4 _ttemp8_3035 = {0, 0, 0, 0};
static float4 _ttemp9_3036 = {0, 0, 0, 0};
static float4 _ttemp10_3037 = {0, 0, 0, 0};
static float4 _ttemp11_3038 = {0, 0, 0, 0};
static float4 _ttemp12_3039 = {0, 0, 0, 0};
static float4 _ttemp13_3040 = {0, 0, 0, 0};
static float4 _ttemp14_3041 = {0, 0, 0, 0};
static float4 _ttemp15_3042 = {0, 0, 0, 0};
static float4 _ttemp16_3043 = {0, 0, 0, 0};
static float4 _ttemp17_3044 = {0, 0, 0, 0};
static float4 _ttemp18_3045 = {0, 0, 0, 0};
static float4 _ttemp19_3046 = {0, 0, 0, 0};
static float4 _ttemp20_3047 = {0, 0, 0, 0};
static float4 _ttemp21_3048 = {0, 0, 0, 0};
static float4 _ttemp22_3049 = {0, 0, 0, 0};
static float4 _ttemp23_3050 = {0, 0, 0, 0};
static float4 _ttemp24_3051 = {0, 0, 0, 0};
static float4 _ttemp25_3052 = {0, 0, 0, 0};
static float4 _ttemp26_3053 = {0, 0, 0, 0};
static float4 _ttemp27_3054 = {0, 0, 0, 0};
static float4 _ttemp28_3055 = {0, 0, 0, 0};
static float4 _ttemp29_3056 = {0, 0, 0, 0};
static float4 _ttemp30_3057 = {0, 0, 0, 0};
static float4 _ttemp31_3058 = {0, 0, 0, 0};
float f_uwp_float_uint(in uint _tx_3003)
{
return asfloat((_tx_3003 ^ _uuwp_zero));
}
float2 f_uwp_float_uint2(in uint2 _tx_3007)
{
return asfloat((_tx_3007 ^ _uuwp_zero));
}
float4 f_uwp_float_uint4(in uint4 _tx_3015)
{
return asfloat((_tx_3015 ^ _uuwp_zero));
}
struct PS_OUTPUT
{
    float4 out_fsout_c0 : SV_TARGET0;
};
PS_OUTPUT generateOutput()
{
    PS_OUTPUT output;
    output.out_fsout_c0 = out_fsout_c0;
    return output;
}
PS_OUTPUT main(PS_INPUT input){
    _uvso_g0 = input.v0;
    _uvso_g1 = input.v1;
    _uvso_g2 = input.v2;
    _uvso_g3 = input.v3;
    _uvso_g4 = input.v4;
    _uvso_g5 = input.v5;
    _uvso_g6 = input.v6;
    _uvso_g7 = input.v7;
(_ttemp4_3031.xy = vec2_ctor(f_uwp_float_uint2((uvec2_ctor((uvec4_ctor_uint4(asuint(_uvso_g5.xxzw)) == uint4(4, 5, 4, 4)).xy) * uint2(4294967295, 4294967295)))));
(_ttemp5_3032.x = float_ctor(vec4_ctor_float4(_ttemp4_3031).y));
(_ttemp6_3033.x = float_ctor(vec4_ctor_float4(_ttemp4_3031).x));
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp6_3033).xxxx).x))
{
(_ttemp7_3034.xy = vec2_ctor(max(_uvso_g0.xyyy, _uvso_g2.xyyy).xy));
(_ttemp8_3035.xy = vec2_ctor(min(vec4_ctor_float4(_ttemp7_3034).xyyy, _uvso_g2.zwyy).xy));
(_ttemp9_3036 = vec4_ctor_float4(gl_texture2D(_ufssamp0, vec4_ctor_float4(_ttemp8_3035).xy)));
(_ttemp10_3037.xy = vec2_ctor(max(_uvso_g0.zwyy, _uvso_g3.xyyy).xy));
(_ttemp11_3038.xy = vec2_ctor(min(vec4_ctor_float4(_ttemp10_3037).xyyy, _uvso_g3.zwyy).xy));
(_ttemp12_3039 = vec4_ctor_float4(gl_texture2D(_ufssamp1, vec4_ctor_float4(_ttemp11_3038).xy)));
(_ttemp13_3040.xy = vec2_ctor(max(_uvso_g1.xyyy, _uvso_g4.xyyy).xy));
(_ttemp14_3041.xy = vec2_ctor(min(vec4_ctor_float4(_ttemp13_3040).xyyy, _uvso_g4.zwyy).xy));
(_ttemp15_3042 = vec4_ctor_float4(gl_texture2D(_ufssamp2, vec4_ctor_float4(_ttemp14_3041).xy)));
(_ttemp2_3029.x = float_ctor(vec4_ctor_float4(_ttemp9_3036).x));
(_ttemp2_3029.y = float_ctor(vec4_ctor_float4(_ttemp12_3039).x));
(_ttemp2_3029.z = float_ctor(vec4_ctor_float4(_ttemp15_3042).x));
(_ttemp3_3030.xyz = vec3_ctor(vec4_ctor_float4(_ttemp2_3029).xyz));
}
else
{
(_ttemp16_3043.x = float_ctor(f_uwp_float_uint((uint_ctor((uint4(3, 3, 3, 3) >= uvec4_ctor_uint4(asuint(_uvso_g5.xxxx))).x) * 4294967295))));
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp16_3043).xxxx).x))
{
(_ttemp17_3044.xy = vec2_ctor(max(_uvso_g0.xyyy, _uvso_g2.xyyy).xy));
(_ttemp18_3045.xy = vec2_ctor(min(vec4_ctor_float4(_ttemp17_3044).xyyy, _uvso_g2.zwyy).xy));
(_ttemp19_3046 = vec4_ctor_float4(gl_texture2D(_ufssamp0, vec4_ctor_float4(_ttemp18_3045).xy)));
(_ttemp20_3047.xy = vec2_ctor(max(_uvso_g0.zwyy, _uvso_g3.xyyy).xy));
(_ttemp21_3048.xy = vec2_ctor(min(vec4_ctor_float4(_ttemp20_3047).xyyy, _uvso_g3.zwyy).xy));
(_ttemp22_3049 = vec4_ctor_float4(gl_texture2D(_ufssamp1, vec4_ctor_float4(_ttemp21_3048).xy)));
(_ttemp1_3028.x = float_ctor(vec4_ctor_float4(_ttemp19_3046).x));
(_ttemp1_3028.yz = vec2_ctor(vec4_ctor_float4(_ttemp22_3049).xy));
(_ttemp3_3030.xyz = vec3_ctor(vec4_ctor_float4(_ttemp1_3028).xyz));
}
else
{
if (bool_ctor_uint(asuint(vec4_ctor_float4(_ttemp5_3032).xxxx).x))
{
(_ttemp23_3050.xy = vec2_ctor(max(_uvso_g0.xyyy, _uvso_g2.xyyy).xy));
(_ttemp24_3051.xy = vec2_ctor(min(vec4_ctor_float4(_ttemp23_3050).xyyy, _uvso_g2.zwyy).xy));
(_ttemp25_3052 = vec4_ctor_float4(gl_texture2D(_ufssamp0, vec4_ctor_float4(_ttemp24_3051).xy)));
(_ttemp3_3030.xyz = vec3_ctor(vec4_ctor_float4(_ttemp25_3052).yzx));
}
else
{
(_ttemp3_3030.xyz = vec3_ctor(f_uwp_float_uint4(uint4(0, 0, 0, 0)).xyz));
}
}
}
(_ttemp26_3053.xy = vec2_ctor((_uvso_g7.zwxx * f_uwp_float_uint4(uint4(3212836864, 3212836864, 3212836864, 3212836864))).xy));
(_ttemp27_3054.xyz = vec3_ctor((vec4_ctor_float4(_ttemp3_3030).xyzx + vec4_ctor_float4(_ttemp26_3053).xyyx).xyz));
(_ttemp28_3055.xyz = vec3_ctor((_uvso_g5.yzwz * vec4_ctor_float4(_ttemp27_3054).xxxx).xyz));
(_ttemp29_3056.xyz = vec3_ctor((_uvso_g6.xyzz * vec4_ctor_float4(_ttemp27_3054).yyyx).xyz));
(_ttemp30_3057.xyz = vec3_ctor((vec4_ctor_float4(_ttemp28_3055).xyzz + vec4_ctor_float4(_ttemp29_3056).xyzz).xyz));
(_ttemp0_3027.x = float_ctor(_uvso_g6.w));
(_ttemp0_3027.yz = vec2_ctor(_uvso_g7.xy));
(_ttemp31_3058.xyz = vec3_ctor((vec4_ctor_float4(_ttemp0_3027).xyzz * vec4_ctor_float4(_ttemp27_3054).zzzx).xyz));
(out_fsout_c0.xyz = vec3_ctor((vec4_ctor_float4(_ttemp30_3057).xyzx + vec4_ctor_float4(_ttemp31_3058).xyzx).xyz));
(out_fsout_c0.w = float_ctor(f_uwp_float_uint4(uint4(1065353216, 1065353216, 1065353216, 1065353216)).w));
return generateOutput();
}
