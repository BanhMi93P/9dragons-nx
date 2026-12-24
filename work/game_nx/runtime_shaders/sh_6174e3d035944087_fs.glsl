// type: FRAGMENT
// hash: 6174e3d035944087
// len: 3511
#version 320 es

precision highp float;
precision highp int;
#define HLSLCC_ENABLE_UNIFORM_BUFFERS 1
#if HLSLCC_ENABLE_UNIFORM_BUFFERS
#define UNITY_UNIFORM
#else
#define UNITY_UNIFORM uniform
#endif
#define UNITY_SUPPORTS_UNIFORM_LOCATION 1
#if UNITY_SUPPORTS_UNIFORM_LOCATION
#define UNITY_LOCATION(x) layout(location = x)
#define UNITY_BINDING(x) layout(binding = x, std140)
#else
#define UNITY_LOCATION(x)
#define UNITY_BINDING(x) layout(std140)
#endif
uniform 	vec2 _GlobalMipBias;
#if HLSLCC_ENABLE_UNIFORM_BUFFERS
UNITY_BINDING(0) uniform UnityPerMaterial {
#endif
	UNITY_UNIFORM mediump vec4                baseColorFactor;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXbaseColorTexture_TexelSize;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXbaseColorTexture_ST;
	UNITY_UNIFORM vec2 Xhlslcc_UnusedXbaseColorTexture_Rotation;
	UNITY_UNIFORM float                baseColorTexture_texCoord;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXnormalTexture_TexelSize;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXnormalTexture_ST;
	UNITY_UNIFORM vec2 Xhlslcc_UnusedXnormalTexture_Rotation;
	UNITY_UNIFORM float Xhlslcc_UnusedXnormalTexture_scale;
	UNITY_UNIFORM float Xhlslcc_UnusedXocclusionTexture_strength;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXocclusionTexture_TexelSize;
	UNITY_UNIFORM float Xhlslcc_UnusedXroughnessFactor;
	UNITY_UNIFORM float Xhlslcc_UnusedXmetallicFactor;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXmetallicRoughnessTexture_TexelSize;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXemissiveFactor;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXemissiveTexture_TexelSize;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXemissiveTexture_ST;
	UNITY_UNIFORM vec2 Xhlslcc_UnusedXemissiveTexture_Rotation;
	UNITY_UNIFORM float Xhlslcc_UnusedXemissiveExposureWeight;
	UNITY_UNIFORM float                alphaCutoff;
	UNITY_UNIFORM float Xhlslcc_UnusedXtransmissionFactor;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXtransmissionTexture_TexelSize;
	UNITY_UNIFORM float Xhlslcc_UnusedXemissiveTexture_texCoord;
	UNITY_UNIFORM float Xhlslcc_UnusedXnormalTexture_texCoord;
	UNITY_UNIFORM float Xhlslcc_UnusedXocclusionTexture_texCoord;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXocclusionTexture_ST;
	UNITY_UNIFORM vec2 Xhlslcc_UnusedXocclusionTexture_Rotation;
	UNITY_UNIFORM float Xhlslcc_UnusedXmetallicRoughnessTexture_texCoord;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXmetallicRoughnessTexture_ST;
	UNITY_UNIFORM vec2 Xhlslcc_UnusedXmetallicRoughnessTexture_Rotation;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXunity_MipmapStreaming_DebugTex_ST;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXunity_MipmapStreaming_DebugTex_TexelSize;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXunity_MipmapStreaming_DebugTex_MipInfo;
	UNITY_UNIFORM vec4 Xhlslcc_UnusedXunity_MipmapStreaming_DebugTex_StreamInfo;
#if HLSLCC_ENABLE_UNIFORM_BUFFERS
};
#endif
UNITY_LOCATION(0) uniform mediump sampler2D baseColorTexture;
in highp  vec4 vs_INTERP0;
in highp  vec4 vs_INTERP1;
in highp  vec4 vs_INTERP2;
layout(location = 0) out mediump vec4 SV_TARGET0;
vec3 u_xlat0;
mediump float u_xlat16_0;
bool u_xlatb0;
float u_xlat1;
void main()
{
    u_xlatb0 = baseColorTexture_texCoord>=1.0;
    u_xlat1 = u_xlatb0 ? 1.0 : float(0.0);
    u_xlat0.xz = (bool(u_xlatb0)) ? vec2(0.0, 0.0) : vs_INTERP0.xy;
    u_xlat0.xy = vs_INTERP1.xy * vec2(u_xlat1) + u_xlat0.xz;
    u_xlat16_0 = texture(baseColorTexture, u_xlat0.xy, _GlobalMipBias.x).w;
    u_xlat0.x = u_xlat16_0 * baseColorFactor.w;
    u_xlat0.x = vs_INTERP2.w * u_xlat0.x + (-alphaCutoff);
    u_xlatb0 = u_xlat0.x<0.0;
    if(u_xlatb0){discard;}
    SV_TARGET0 = vec4(0.0, 0.0, 0.0, 0.0);
    return;
}