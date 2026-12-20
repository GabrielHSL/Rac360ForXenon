#version 450
// The GPU present's vertex stage (vk_present.cpp, ADR-013): a quad over clip space, its texture
// coordinates from the top left of the picture (Vulkan's y down). The viewport places it on the
// display, so the picture keeps its shape with black sides.
layout(location = 0) in vec4 a_position;
layout(location = 1) in vec2 a_uv;
layout(location = 0) out vec2 v_uv;

void main()
{
    gl_Position = a_position;
    v_uv = a_uv;
}
