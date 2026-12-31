#version 450

layout(set = 1, binding = 0) uniform Particle {
    vec4 place;
    vec4 color;
    vec4 screen;
};

layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 tint;

const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));

void main() {
    uv = corners[gl_VertexIndex];
    tint = color;
    vec2 ndc = (place.xy + uv * place.z) / screen.xy * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
}
