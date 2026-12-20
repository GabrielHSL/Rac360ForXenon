#version 410 core
// The vk_gl test's fragment stage: the bound texture, tinted. The uniforms are GL's plain ones:
// vk_gl moves the sampler to a descriptor binding and the tint into its push constants.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
uniform sampler2D u_texture;
uniform vec4 tint;

void main()
{
    o_color = texture(u_texture, v_uv) * tint;
}
