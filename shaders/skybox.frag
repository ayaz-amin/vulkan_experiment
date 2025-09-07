#version 450

layout(location=0) in vec3 tex_coords;

layout(binding=0) uniform samplerCube skybox_sampler;

layout(location=0) out vec4 fragColor;

void main()
{
    fragColor = texture(skybox_sampler, tex_coords);
}
