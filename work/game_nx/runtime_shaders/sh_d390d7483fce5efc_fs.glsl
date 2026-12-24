// type: FRAGMENT
// hash: d390d7483fce5efc
// len: 794
#version 320 es

precision highp float;
precision highp int;
#define UNITY_SUPPORTS_UNIFORM_LOCATION 1
#if UNITY_SUPPORTS_UNIFORM_LOCATION
#define UNITY_LOCATION(x) layout(location = x)
#define UNITY_BINDING(x) layout(binding = x, std140)
#else
#define UNITY_LOCATION(x)
#define UNITY_BINDING(x) layout(std140)
#endif
UNITY_LOCATION(0) uniform highp sampler2D _CameraDepthAttachment;
layout(location = 0) out highp float SV_Target0;
float u_xlat0;
uvec4 u_xlatu0;
void main()
{
vec4 hlslcc_FragCoord = vec4(gl_FragCoord.xyz, 1.0/gl_FragCoord.w);
    u_xlatu0.xy =  uvec2(ivec2(hlslcc_FragCoord.xy));
    u_xlatu0.z = uint(uint(0u));
    u_xlatu0.w = uint(uint(0u));
    u_xlat0 = texelFetch(_CameraDepthAttachment, ivec2(u_xlatu0.xy), int(u_xlatu0.w)).x;
    SV_Target0 = u_xlat0;
    return;
}