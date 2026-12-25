#version 450
// R2/R4: scene mesh fragment — a uniform set of directional lights (up to 4)
// plus ambient, times a base-colour texture sampled with the PMES v3 UVs, with
// the first light's diffuse term shadowed by a directional shadow map. A 1x1
// white texture and a 1x1 white depth fallback are bound until set; the
// default light set is ambient 0.25 + one white light, so untextured scenes
// keep the legacy single-light output.
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUV;
layout(location = 2) in vec3 vWorldPos;
layout(location = 0) out vec4 out_color;
layout(std140, set = 0, binding = 1) uniform LightSet {
    vec4 ambient_and_count;
    vec4 light_dirs[4];
    vec4 light_colors[4];
};
layout(set = 0, binding = 2) uniform sampler2D BaseColorTex;
layout(set = 0, binding = 3) uniform sampler2D ShadowMap;
layout(std140, set = 0, binding = 4) uniform ShadowData {
    mat4 light_view_proj;
    vec4 shadow_params;  // x = enabled, y = 1 / map size, z = depth bias, w = unused
};
float shadow_visibility(vec3 normal) {
    if (shadow_params.x < 0.5) return 1.0;
    vec4 clip = light_view_proj * vec4(vWorldPos + normal * 0.05, 1.0);
    const vec3 proj = clip.xyz / clip.w;
    const vec2 uv = proj.xy * 0.5 + 0.5;
    if (proj.z <= 0.0 || proj.z >= 1.0 || uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
        return 1.0;
    const float bias = shadow_params.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float stored = texture(ShadowMap, uv + vec2(x, y) * shadow_params.y).r;
            sum += proj.z - bias <= stored ? 1.0 : 0.0;
        }
    }
    return sum / 9.0;
}
void main() {
    // Scale first to avoid overflow for very large normals; a zero normal
    // receives ambient only instead of invoking normalize(vec3(0)).
    const float scale = max(max(abs(vNormal.x), abs(vNormal.y)), abs(vNormal.z));
    const vec3 normal = scale > 0.0 ? normalize(vNormal / scale) : vec3(0.0);
    const float visibility = shadow_visibility(normal);
    vec3 lit = ambient_and_count.rgb;
    const int count = int(ambient_and_count.w + 0.5);
    for (int i = 0; i < 4; ++i) {
        if (i >= count) break;
        float diffuse = max(dot(normal, light_dirs[i].xyz), 0.0);
        if (i == 0) diffuse *= visibility;
        lit += light_colors[i].rgb * diffuse;
    }
    const vec3 albedo = texture(BaseColorTex, vUV).rgb;
    out_color = vec4(lit * albedo, 1.0);
}
