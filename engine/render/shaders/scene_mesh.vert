#version 450
// P4 D4: instanced scene mesh vertex — position+normal from the vertex buffer,
// per-instance model matrix (four column vec4s on the instance buffer),
// transformed by the per-frame camera view*projection (std140 mat4).
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 iModelCol0;
layout(location = 3) in vec4 iModelCol1;
layout(location = 4) in vec4 iModelCol2;
layout(location = 5) in vec4 iModelCol3;
layout(location = 0) out vec3 vNormal;
layout(set = 0, binding = 0) uniform Camera { mat4 view_proj; };
void main() {
    mat4 model = mat4(iModelCol0, iModelCol1, iModelCol2, iModelCol3);
    gl_Position = view_proj * model * vec4(aPos, 1.0);
    // P4 scope: the builder emits orthonormal-rotation, mostly-uniform-scale
    // matrices, so the upper-left 3x3 is an adequate normal transform
    // (no inverse-transpose/material system yet).
    vNormal = mat3(model) * aNormal;
}
