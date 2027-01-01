#version 450

// A glTF model's vertex: clip places it on the screen, turn turns its normal as the model is turned.
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texcoord;

layout(set = 1, binding = 0) uniform Place {
    mat4 clip;
    mat4 turn;
};

layout(location = 0) out vec3 turned;
layout(location = 1) out vec2 uv;

void main() {
    gl_Position = clip * vec4(position, 1.0);
    turned = mat3(turn) * normal;
    uv = texcoord;
}
