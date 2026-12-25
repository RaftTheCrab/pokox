#version 450

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aColor;
layout(location = 3) in uint aMode;

layout(std140, set = 0, binding = 0) uniform PkuiFrameUniforms {
    vec2 scale;
    vec2 translate;
} u_frame;

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vColor;
layout(location = 2) flat out uint vMode;

void main() {
    // Logical UI pixel space (origin top-left) -> Vulkan clip space.
    gl_Position = vec4(aPos * u_frame.scale + u_frame.translate, 0.0, 1.0);
    vUv = aUv;
    vColor = aColor;
    vMode = aMode;
}
