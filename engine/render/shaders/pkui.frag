#version 450

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vColor;
layout(location = 2) flat in uint vMode;

layout(set = 0, binding = 1) uniform sampler2D u_atlas;

layout(location = 0) out vec4 out_color;

float median3(float r, float g, float b) {
    return max(min(r, g), min(max(r, g), b));
}

void main() {
    if (vMode == 0u) {
        // Solid / bevel quad.
        out_color = vColor;
    } else if (vMode == 1u) {
        // Multi-channel SDF glyph (AST-05 PokoFont).
        vec3 msdf = texture(u_atlas, vUv).rgb;
        float sd = median3(msdf.r, msdf.g, msdf.b);
        float px_dist = (sd - 0.5) * 4.0;
        float alpha = clamp(px_dist + 0.5, 0.0, 1.0);
        out_color = vec4(vColor.rgb, vColor.a * alpha);
    } else {
        // Textured UI sprite / image.
        out_color = texture(u_atlas, vUv) * vColor;
    }
}
