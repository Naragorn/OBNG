// The instanced counterparts of the one pass's vertex programs SM3000.vso (VS) and SM3002.vso (VSColour, with
// the vertex colour), SM3004.vso (VSShadow, with the projected shadow) and SM3006.vso (VSShadowColour, both) -
// Lighting30Shader's lighting pass (knowledge/draw-instancing.md, "The one pass"). The
// game's pixel programs stay: everything they read arrives in the same interpolators with the same meaning, in
// the leader's model space instead of each copy's own.
//
// Each copy's vertices are moved into the group leader's model space by the instance rows M = W_leader^-1 x
// W_copy (plugin/src/Lighting30InstancingLogic.h RelativeRows); after that it is the original program on the
// moved vertex: the clip position through the device's own c0..c3 (the leader's ModelViewProj, per eye as the
// stereo draw set it), the tangent frame through M's rotation and scale (the pixel programs normalise t3 - t5),
// the position for the per-pixel lights (t6), the fog from the clip position's length.
//
// Translated from the disassembly of the game's programs (shaderpackage004.sdp, vkd3d-compiler -x d3dbc -b
// d3d-asm): SM3000.vso 624 bytes FNV-1a CF8CC26C, SM3002.vso 636 bytes 667DDCED, SM3004.vso 904 bytes 3E9B6C0E,
// SM3006.vso 916 bytes 93D40FB3; constant tables ModelViewProj c0 x4, FogParam c15, FogColor c16, and for the
// shadow pair ShadowProj c21 x4, ShadowProjData c25, ShadowProjTransform c26.
//
// vs_2_0 like the originals, so that the game's ps_2_x programs pair with it: DXVK fetches a stream by instance
// whatever the vertex program's model (D3D9DeviceEx::SetStreamSourceFreq / BindInputLayout, no shader-model
// check - DeepWiki on doitsujin/dxvk, 2026-12-01). On native Direct3D 9 that needs vs_3_0; the route stays off
// there (it asks the device for DXVK's interop interface).
//
// Class C: the same math on the moved vertex; compared against the engine's uploads within a tolerance
// ([Route] DrawInstancing=1). Built with tools/build-shaders.sh into
// plugin/src/shaders/Lighting30InstancedBytecode.h.

float4 ModelViewProj0 : register(c0);  // the engine's own upload (the leader's)
float4 ModelViewProj1 : register(c1);
float4 ModelViewProj2 : register(c2);
float4 ModelViewProj3 : register(c3);
float4 FogParam : register(c15);  // x the fog's end, y its range, z the fog's share
float4 FogColor : register(c16);
// The projected shadow's (the leader's own upload): c21..c24 are the leader's world in the form
// Lighting30Shader::SetupTransformations 0x007FB6F0 writes - rows (R row | t) with R the rotation without the
// scale and t the absolute translation, last row (0, 0, 0, scale) - and c25, c26 the same for every copy.
float4 ShadowProj0 : register(c21);
float4 ShadowProj1 : register(c22);
float4 ShadowProj3 : register(c24);
float4 ShadowProjData : register(c25);
float4 ShadowProjTransform : register(c26);

struct VSIn {
	float4 position : POSITION0;
	float4 tangent : TANGENT0;
	float4 binormal : BINORMAL0;
	float4 normal : NORMAL0;
	float4 uv : TEXCOORD0;
	float4 color : COLOR0;
	// The instance stream: M's rows, row r acting on a column position (M v = (dot(m0, v), dot(m1, v), dot(m2, v))).
	float4 m0 : TEXCOORD5;
	float4 m1 : TEXCOORD6;
	float4 m2 : TEXCOORD7;
	float4 own : TEXCOORD4;  // the copy's absolute translation and scale (the shadow pair only)
};

struct VSOut {
	float4 position : POSITION;
	float4 diffuse : COLOR0;
	float4 uv : TEXCOORD0;
	float3 tangent : TEXCOORD3;
	float3 binormal : TEXCOORD4;
	float3 normal : TEXCOORD5;
	float3 model : TEXCOORD6;
	float4 fog : TEXCOORD7;
};

struct VSOutShadow {
	float4 position : POSITION;
	float4 diffuse : COLOR0;
	float4 uv : TEXCOORD0;
	float4 shadow : TEXCOORD1;
	float3 tangent : TEXCOORD3;
	float3 binormal : TEXCOORD4;
	float3 normal : TEXCOORD5;
	float3 model : TEXCOORD6;
	float4 fog : TEXCOORD7;
};

float3 Turn(VSIn v, float3 d) {
	return float3(dot(v.m0.xyz, d), dot(v.m1.xyz, d), dot(v.m2.xyz, d));
}

VSOut Body(VSIn v) {
	VSOut o;
	const float4 p = float4(v.position.xyz, 1.0f);
	const float4 moved = float4(dot(v.m0, p), dot(v.m1, p), dot(v.m2, p), 1.0f);
	// dp4 r0.xyz / oPos.w with c0..c3 on v0 in the original.
	const float4 clip = float4(dot(ModelViewProj0, moved), dot(ModelViewProj1, moved), dot(ModelViewProj2, moved), dot(ModelViewProj3, moved));
	o.position = clip;
	// r0.w = clamp((c15.x - |r0.xyz|) * rcp(c15.y), 0, 1); oT7.w = (1 - r0.w) * c15.z; oT7.xyz = c16.
	const float seen = min(max((FogParam.x - length(clip.xyz)) * (1.0f / FogParam.y), 0.0f), 1.0f);
	o.fog = float4(FogColor.xyz, (1.0f - seen) * FogParam.z);
	o.uv = float4(v.uv.xy, 0.0f, 0.0f);
	o.tangent = Turn(v, v.tangent.xyz);
	o.binormal = Turn(v, v.binormal.xyz);
	o.normal = Turn(v, v.normal.xyz);
	o.model = moved.xyz;
	o.diffuse = float4(1.0f, 1.0f, 1.0f, 1.0f);  // mov oD0, c4.y
	return o;
}

VSOut VS(VSIn v) {
	return Body(v);
}

VSOut VSColour(VSIn v) {
	VSOut o = Body(v);
	o.diffuse = v.color;  // mov oD0, v5
	return o;
}

// The projected shadow's oT1 for the copy: the original takes x = dot(c21, v), y = dot(c22, v) and s = dot(c24, v)
// with the copy's own world rows. Here the leader's rows give the absolute world position of the moved vertex,
// W v = s_l (R_l (M v)) + t_l, and the copy's own form follows from it: R_c v + t_c = (W v - t_c) / s_c + t_c.
float4 Shadow(VSIn v) {
	const float3 moved = float3(dot(v.m0, float4(v.position.xyz, 1.0f)), dot(v.m1, float4(v.position.xyz, 1.0f)), dot(v.m2, float4(v.position.xyz, 1.0f)));
	const float leaderScale = ShadowProj3.w;
	const float2 world = leaderScale * float2(dot(ShadowProj0.xyz, moved), dot(ShadowProj1.xyz, moved)) + float2(ShadowProj0.w, ShadowProj1.w);
	const float scale = v.own.w;
	const float2 r0 = (world - v.own.xy) / scale + v.own.xy;
	// r1.y = s c26.w; r1.xy = s c26.xy + r0.xy; oT1.xy = r1.xy / r1.y; oT1.z = (r0.x - c25.x) / c25.w;
	// oT1.w = 1 - (r0.y - c25.y) / c25.w.
	const float2 r1 = scale * ShadowProjTransform.xy + r0;
	const float inv = 1.0f / ShadowProjData.w;
	return float4(r1 * (1.0f / (scale * ShadowProjTransform.w)), (r0.x - ShadowProjData.x) * inv, 1.0f - (r0.y - ShadowProjData.y) * inv);
}

VSOutShadow WithShadow(VSOut b, VSIn v) {
	VSOutShadow o;
	o.position = b.position;
	o.diffuse = b.diffuse;
	o.uv = b.uv;
	o.shadow = Shadow(v);
	o.tangent = b.tangent;
	o.binormal = b.binormal;
	o.normal = b.normal;
	o.model = b.model;
	o.fog = b.fog;
	return o;
}

VSOutShadow VSShadow(VSIn v) {
	return WithShadow(Body(v), v);
}

VSOutShadow VSShadowColour(VSIn v) {
	return WithShadow(VSColour(v), v);
}
