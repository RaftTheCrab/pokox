// ENG-24 / G15 (spec 11 "Graphics tiers", spec 22 "Device and queues"):
// feature flags for the 12 AA and 20 AAA-partial graphics features. A
// disabled feature renders through its A-tier path, so a missing capability
// falls back cleanly instead of failing: A-tier always ships.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace poko::render {

enum class Tier : std::uint8_t { a, aa, aaa };

[[nodiscard]] inline std::string_view name(Tier tier) {
  switch (tier) {
    case Tier::a: return "a";
    case Tier::aa: return "aa";
    case Tier::aaa: return "aaa";
  }
  return "unknown";
}

// Device capabilities queried at init (spec 22). Anything false simply
// disables the features that need it.
struct DeviceCaps {
  bool ray_tracing = false;       // RT shadows, RT AO, SSGI
  bool mesh_shaders = false;      // mesh shaders, virtualized geometry
  bool bindless = false;          // GPU-driven indirect draw
  bool compute = false;           // SSGI, compute particles, occlusion culling
  bool subgroups = false;         // FSR-style upscale
  bool timestamp_queries = false; // profiling only, never gates rendering
};

enum class Feature : std::uint8_t {
  // AA tier (12, feature-detected).
  clustered_lighting,
  taa,
  ssr,
  pcss_soft_shadows,
  ibl_probes,
  motion_blur,
  depth_of_field,
  volumetric_fog,
  terrain_splatting,
  wind_vegetation,
  gpu_occlusion_culling,
  planar_reflections,
  // AAA partial (20 curated).
  rt_shadows,
  rt_ao,
  ssgi,
  virtual_shadow_maps,
  mesh_shaders,
  virtualized_geometry,
  screen_space_sss,
  strand_hair,
  fft_water,
  volumetric_clouds,
  atmospheric_sky,
  fsr_upscale,
  compute_particles,
  gpu_driven_draw,
  bokeh_dof,
  parallax_probes,
  baked_light_probes,
  auto_exposure,
  tessellation,
  multi_layer_materials,
};

inline constexpr std::size_t kFeatureCount = 32;
inline constexpr std::size_t kAaFeatureCount = 12;
inline constexpr std::size_t kAaaFeatureCount = 20;
inline constexpr std::size_t kATierFeatureCount = 20;

struct FeatureInfo {
  Feature feature;
  Tier tier;
  bool needs_ray_tracing;
  bool needs_mesh_shaders;
  bool needs_bindless;
  bool needs_compute;
  bool needs_subgroups;
};

inline constexpr std::array<FeatureInfo, kFeatureCount> kFeatures{{
    {Feature::clustered_lighting, Tier::aa, false, false, false, true, false},
    {Feature::taa, Tier::aa, false, false, false, false, false},
    {Feature::ssr, Tier::aa, false, false, false, false, false},
    {Feature::pcss_soft_shadows, Tier::aa, false, false, false, false, false},
    {Feature::ibl_probes, Tier::aa, false, false, false, false, false},
    {Feature::motion_blur, Tier::aa, false, false, false, false, false},
    {Feature::depth_of_field, Tier::aa, false, false, false, false, false},
    {Feature::volumetric_fog, Tier::aa, false, false, false, false, false},
    {Feature::terrain_splatting, Tier::aa, false, false, false, false, false},
    {Feature::wind_vegetation, Tier::aa, false, false, false, false, false},
    {Feature::gpu_occlusion_culling, Tier::aa, false, false, false, true, false},
    {Feature::planar_reflections, Tier::aa, false, false, false, false, false},
    {Feature::rt_shadows, Tier::aaa, true, false, false, false, false},
    {Feature::rt_ao, Tier::aaa, true, false, false, false, false},
    {Feature::ssgi, Tier::aaa, true, false, false, true, false},
    {Feature::virtual_shadow_maps, Tier::aaa, false, true, false, false, false},
    {Feature::mesh_shaders, Tier::aaa, false, true, false, false, false},
    {Feature::virtualized_geometry, Tier::aaa, false, true, false, true, false},
    {Feature::screen_space_sss, Tier::aaa, false, false, false, false, false},
    {Feature::strand_hair, Tier::aaa, false, false, false, false, false},
    {Feature::fft_water, Tier::aaa, false, false, false, false, false},
    {Feature::volumetric_clouds, Tier::aaa, false, false, false, false, false},
    {Feature::atmospheric_sky, Tier::aaa, false, false, false, false, false},
    {Feature::fsr_upscale, Tier::aaa, false, false, false, false, true},
    {Feature::compute_particles, Tier::aaa, false, false, false, true, false},
    {Feature::gpu_driven_draw, Tier::aaa, false, false, true, true, false},
    {Feature::bokeh_dof, Tier::aaa, false, false, false, false, false},
    {Feature::parallax_probes, Tier::aaa, false, false, false, false, false},
    {Feature::baked_light_probes, Tier::aaa, false, false, false, false, false},
    {Feature::auto_exposure, Tier::aaa, false, false, false, false, false},
    {Feature::tessellation, Tier::aaa, false, false, false, false, false},
    {Feature::multi_layer_materials, Tier::aaa, false, false, false, false, false},
}};

[[nodiscard]] inline FeatureInfo const* info(Feature feature) {
  for (FeatureInfo const& entry : kFeatures) {
    if (entry.feature == feature) return &entry;
  }
  return nullptr;
}

[[nodiscard]] inline std::string_view name(Feature feature) {
  switch (feature) {
    case Feature::clustered_lighting: return "clustered_lighting";
    case Feature::taa: return "taa";
    case Feature::ssr: return "ssr";
    case Feature::pcss_soft_shadows: return "pcss_soft_shadows";
    case Feature::ibl_probes: return "ibl_probes";
    case Feature::motion_blur: return "motion_blur";
    case Feature::depth_of_field: return "depth_of_field";
    case Feature::volumetric_fog: return "volumetric_fog";
    case Feature::terrain_splatting: return "terrain_splatting";
    case Feature::wind_vegetation: return "wind_vegetation";
    case Feature::gpu_occlusion_culling: return "gpu_occlusion_culling";
    case Feature::planar_reflections: return "planar_reflections";
    case Feature::rt_shadows: return "rt_shadows";
    case Feature::rt_ao: return "rt_ao";
    case Feature::ssgi: return "ssgi";
    case Feature::virtual_shadow_maps: return "virtual_shadow_maps";
    case Feature::mesh_shaders: return "mesh_shaders";
    case Feature::virtualized_geometry: return "virtualized_geometry";
    case Feature::screen_space_sss: return "screen_space_sss";
    case Feature::strand_hair: return "strand_hair";
    case Feature::fft_water: return "fft_water";
    case Feature::volumetric_clouds: return "volumetric_clouds";
    case Feature::atmospheric_sky: return "atmospheric_sky";
    case Feature::fsr_upscale: return "fsr_upscale";
    case Feature::compute_particles: return "compute_particles";
    case Feature::gpu_driven_draw: return "gpu_driven_draw";
    case Feature::bokeh_dof: return "bokeh_dof";
    case Feature::parallax_probes: return "parallax_probes";
    case Feature::baked_light_probes: return "baked_light_probes";
    case Feature::auto_exposure: return "auto_exposure";
    case Feature::tessellation: return "tessellation";
    case Feature::multi_layer_materials: return "multi_layer_materials";
  }
  return "unknown";
}

// The A-tier path a disabled feature falls back to (spec 11 "A tier"). Every
// feature resolves to a shipped A-tier path, so disabling never removes
// rendering, it only costs quality.
struct Fallback {
  Feature feature;
  std::string_view a_tier_path;
};

inline constexpr std::array<Fallback, kFeatureCount> kFallbacks{{
    {Feature::clustered_lighting, "forward_lights"},
    {Feature::taa, "no_temporal_aa"},
    {Feature::ssr, "no_reflections"},
    {Feature::pcss_soft_shadows, "cascaded_shadow_maps"},
    {Feature::ibl_probes, "directional_ambient"},
    {Feature::motion_blur, "no_motion_blur"},
    {Feature::depth_of_field, "no_dof"},
    {Feature::volumetric_fog, "height_fog"},
    {Feature::terrain_splatting, "single_terrain_layer"},
    {Feature::wind_vegetation, "static_vegetation"},
    {Feature::gpu_occlusion_culling, "frustum_culling"},
    {Feature::planar_reflections, "no_reflections"},
    {Feature::rt_shadows, "cascaded_shadow_maps"},
    {Feature::rt_ao, "ssao"},
    {Feature::ssgi, "no_gi"},
    {Feature::virtual_shadow_maps, "cascaded_shadow_maps"},
    {Feature::mesh_shaders, "vertex_pipeline"},
    {Feature::virtualized_geometry, "lod_geometry"},
    {Feature::screen_space_sss, "no_sss"},
    {Feature::strand_hair, "card_hair"},
    {Feature::fft_water, "normal_map_water"},
    {Feature::volumetric_clouds, "skybox_clouds"},
    {Feature::atmospheric_sky, "gradient_sky"},
    {Feature::fsr_upscale, "native_resolution"},
    {Feature::compute_particles, "sprite_particles"},
    {Feature::gpu_driven_draw, "cpu_batched_draw"},
    {Feature::bokeh_dof, "no_dof"},
    {Feature::parallax_probes, "static_cubemap"},
    {Feature::baked_light_probes, "directional_ambient"},
    {Feature::auto_exposure, "fixed_exposure"},
    {Feature::tessellation, "lod_geometry"},
    {Feature::multi_layer_materials, "single_material"},
}};

[[nodiscard]] inline std::string_view fallback_path(Feature feature) {
  for (Fallback const& entry : kFallbacks) {
    if (entry.feature == feature) return entry.a_tier_path;
  }
  return "a_tier";
}

// Resolves which features actually run. The requested tier is the user's
// setting; the effective tier is the highest one the device can carry, and
// a feature inside the requested tier still needs its own capabilities.
class FeatureFlags {
 public:
  FeatureFlags(DeviceCaps caps, Tier requested = Tier::aaa)
      : caps_(caps), requested_(requested) {
    toggled_.fill(true);
  }

  [[nodiscard]] DeviceCaps caps() const { return caps_; }
  [[nodiscard]] Tier requested() const { return requested_; }

  [[nodiscard]] bool supported(FeatureInfo const& entry) const {
    if (entry.needs_ray_tracing && !caps_.ray_tracing) return false;
    if (entry.needs_mesh_shaders && !caps_.mesh_shaders) return false;
    if (entry.needs_bindless && !caps_.bindless) return false;
    if (entry.needs_compute && !caps_.compute) return false;
    if (entry.needs_subgroups && !caps_.subgroups) return false;
    return true;
  }

  // A tier is carried only when every feature it introduces is supported, so
  // the engine never half-claims a tier (spec 22: fall back cleanly to A).
  [[nodiscard]] bool tier_carried(Tier tier) const {
    for (FeatureInfo const& entry : kFeatures) {
      if (entry.tier != tier) continue;
      if (!supported(entry)) return false;
    }
    return true;
  }

  [[nodiscard]] Tier effective_tier() const {
    Tier effective = Tier::a;
    if (requested_ != Tier::a && tier_carried(Tier::aa)) effective = Tier::aa;
    if (effective == Tier::aa && requested_ == Tier::aaa && tier_carried(Tier::aaa)) {
      effective = Tier::aaa;
    }
    return effective;
  }

  [[nodiscard]] bool enabled(Feature feature) const {
    FeatureInfo const* entry = info(feature);
    if (entry == nullptr) return false;
    const Tier effective = effective_tier();
    if (entry->tier == Tier::aa && effective == Tier::a) return false;
    if (entry->tier == Tier::aaa && effective != Tier::aaa) return false;
    return supported(*entry);
  }

  // Why a feature is off, for the settings UI and telemetry. Empty when on.
  [[nodiscard]] std::string_view disabled_reason(Feature feature) const {
    FeatureInfo const* entry = info(feature);
    if (entry == nullptr) return "unknown_feature";
    if (enabled(feature)) return {};
    if (!supported(*entry)) {
      if (entry->needs_ray_tracing) return "no_ray_tracing";
      if (entry->needs_mesh_shaders) return "no_mesh_shaders";
      if (entry->needs_bindless) return "no_bindless";
      if (entry->needs_compute) return "no_compute";
      if (entry->needs_subgroups) return "no_subgroups";
      return "no_capability";
    }
    return "tier_setting";
  }

  // The 20+ toggle surface: flips a feature off/on inside the effective tier.
  // Turning on a feature the device cannot run is refused.
  bool set(Feature feature, bool on) {
    FeatureInfo const* entry = info(feature);
    if (entry == nullptr) return false;
    const Tier effective = effective_tier();
    if (entry->tier == Tier::aa && effective == Tier::a) return false;
    if (entry->tier == Tier::aaa && effective != Tier::aaa) return false;
    if (on && !supported(*entry)) return false;
    toggled_[static_cast<std::size_t>(feature)] = on;
    return true;
  }

  [[nodiscard]] bool toggled(Feature feature) const {
    return toggled_[static_cast<std::size_t>(feature)];
  }

  // What the renderer should bind this frame.
  [[nodiscard]] bool runs(Feature feature) const {
    return enabled(feature) && toggled(feature);
  }

  [[nodiscard]] std::string_view path(Feature feature) const {
    return runs(feature) ? std::string_view{"advanced"} : fallback_path(feature);
  }

  [[nodiscard]] std::size_t enabled_count() const {
    std::size_t count = 0;
    for (FeatureInfo const& entry : kFeatures) count += enabled(entry.feature) ? 1 : 0;
    return count;
  }

 private:
  DeviceCaps caps_;
  Tier requested_;
  std::array<bool, kFeatureCount> toggled_{};
};

}  // namespace poko::render
