#version 450

layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 tint;
layout(location = 0) out vec4 result;

void main() {
    float glow = max(0.0, 1.0 - length(uv));
    vec3 color = tint.rgb * glow * glow + vec3(pow(glow, 6.0));
    result = vec4(color * tint.a, 1.0);
}
