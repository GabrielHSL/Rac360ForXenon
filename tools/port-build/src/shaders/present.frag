#version 450
// The GPU present's fragment stage (vk_present.cpp, ADR-013): the replay's picture, one texel of
// it per fragment (the sampler filters as the display scales it).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_picture;

void main()
{
    o_color = texture(u_picture, v_uv);
}
