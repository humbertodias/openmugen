#version 450

// The base color, its texture's times its factor's, lit by one light from above, left and in front, unless unlit.
layout(location = 0) in vec3 turned;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec4 result;

layout(set = 2, binding = 0) uniform sampler2D base;

layout(set = 3, binding = 0) uniform Material {
    vec4 color;
    vec4 options;  // x: unlit, y: alpha cutoff (0: none), z: opaque
};

void main() {
    vec4 c = color * texture(base, uv);
    if (options.y > 0.0 && c.a < options.y) discard;
    if (options.z > 0.0) c.a = 1.0;
    float shade = 1.0;
    if (options.x == 0.0) {
        vec3 n = normalize(turned);
        shade = 0.45 + 0.55 * max(dot(n, normalize(vec3(-0.4, 0.7, 0.6))), 0.0);
    }
    result = vec4(c.rgb * shade * c.a, c.a);  // premultiplied
}
