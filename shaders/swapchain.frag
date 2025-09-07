#version 450

layout(set = 0, binding = 0) uniform sampler2D hdrImage;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

vec3 tonemapACES(vec3 x) {
    // Simple ACES approximation
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x*(a*x+b))/(x*(c*x+d)+e), 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(hdrImage, uv).rgb;
    vec3 ldr = tonemapACES(hdr);
    // gamma correction
    //ldr = pow(ldr, vec3(1.0/2.2));
    outColor = vec4(ldr, 1.0);
}
