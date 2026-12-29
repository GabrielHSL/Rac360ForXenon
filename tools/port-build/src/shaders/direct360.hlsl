// D3.4b: reference HLSL for d3d9_gl fixed shader contract (XDK/D3D9 lane).
// Constants follow d3d9_gl.cpp apply_uniforms() packing.

float2 pixel_offset : register(c0);
float4x4 world_matrix : register(c4);
float4 use_matrix : register(c8); // x = enabled

float4 p1 : register(c1); // textured,tcc,tfx,tex_alpha_scale
float4 p2 : register(c2); // fog_enable,alpha_test,alpha_ref,alpha_keep_failing
float4 fog_colour : register(c3);

sampler2D tex0 : register(s0);

struct VSIn {
    float3 pos : POSITION0;
    float3 uv  : TEXCOORD0;
    float4 col : COLOR0;
    float  fog : TEXCOORD1;
};
struct VSOut {
    float4 pos : POSITION;
    float3 uv  : TEXCOORD0;
    float4 col : COLOR0;
    float  fog : TEXCOORD1;
};

VSOut vs_main(VSIn i) {
    VSOut o;
    float4 p = float4(i.pos.xyz, 1.0);
    if (use_matrix.x > 0.5) p = mul(p, world_matrix);
    p.xy += pixel_offset.xy;
    o.pos = p;
    o.uv = i.uv;
    o.col = i.col;
    o.fog = i.fog;
    return o;
}

float4 ps_main(VSOut i) : COLOR {
    float4 c = i.col;
    if (p1.x > 0.5) {
        float4 t = tex2D(tex0, i.uv.xy);
        // tfx: 0 modulate, 1 decal, 2/3 highlight (approx)
        if (p1.z < 0.5) { c.rgb *= t.rgb; c.a = (p1.y > 0.5) ? (c.a * t.a) : c.a; }
        else if (p1.z < 1.5) { c = t; }
        else { c.rgb = c.rgb * t.rgb + t.a; c.a = c.a; }
        c.a *= p1.w;
    }
    if (p2.x > 0.5) { c.rgb = lerp(c.rgb, fog_colour.rgb, saturate(i.fog)); }
    // alpha test minimal (method simplified; full method mapping TODO D3.5)
    if (p2.y > 0.5) {
        bool pass = (c.a >= p2.z);
        if (!pass && p2.w > 0.5) discard;
    }
    return c;
}
