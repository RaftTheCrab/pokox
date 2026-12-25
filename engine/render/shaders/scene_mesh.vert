#version 450
// P4 D4: instanced scene mesh vertex — position+normal+uv from the vertex
// buffer, per-instance model matrix (four column vec4s on the instance
// buffer), transformed by the per-frame camera view*projection (std140 mat4).
// R4: world position is forwarded for shadow-map projection in the fragment.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 iModelCol0;
layout(location = 3) in vec4 iModelCol1;
layout(location = 4) in vec4 iModelCol2;
layout(location = 5) in vec4 iModelCol3;
layout(location = 6) in vec2 aUV;
layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUV;
layout(location = 2) out vec3 vWorldPos;
layout(set = 0, binding = 0) uniform Camera { mat4 view_proj; };
void main() {
    mat4 model = mat4(iModelCol0, iModelCol1, iModelCol2, iModelCol3);
    const vec4 world = model * vec4(aPos, 1.0);
    gl_Position = view_proj * world;
    // R4: inverse-transpose of the upper-left 3x3 so non-uniform scale keeps
    // normals perpendicular to the surface. A singular model falls back to the
    // identity so the shader never divides by zero.
    mat3 basis = mat3(model);
    const float det = determinant(basis);
    mat3 normal_matrix = abs(det) > 1e-12 ? transpose(inverse(basis)) : mat3(1.0);
    vNormal = normal_matrix * aNormal;
    vUV = aUV;
    vWorldPos = world.xyz;
}
