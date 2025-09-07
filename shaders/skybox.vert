#version 450

layout(location=0) in vec3 position;

layout(push_constant) uniform constants
{
    mat4 projection;
} pc;

layout(location=0) out vec3 out_coords;

void main()
{
    vec4 pos = pc.projection * vec4(position, 1.0);
    out_coords = position;
    gl_Position = vec4(pos.x, pos.y, 0, pos.w);
}
