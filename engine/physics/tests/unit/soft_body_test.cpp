// ENG-65: visual soft-body mass-spring lattice and cloth grid (Verlet, <=256 nodes).
#include "poko/physics/soft_body.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "poko/foundation/fixed_vec.hpp"

#if !POKO_SOFT_BODY
// The declarations above are compiled out with the feature flag; the test
// target can still be built (e.g. by hand or in a flag matrix) and must link.
int main() {
  std::printf("soft_body_test: skipped (POKO_SOFT_BODY=0)\n");
  return 0;
}
#else

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using namespace poko::physics;
using namespace poko::math;

bool same_bits(Vec3f a, Vec3f b) {
  return std::memcmp(&a, &b, sizeof(Vec3f)) == 0;
}
}  // namespace

int main() {
  constexpr float dt = 1.0f / 60.0f;

  {  // Node cap enforcement (256 max).
    static_assert(kMaxSoftBodyNodes == 256);
    CHECK(!SoftBody::create_lattice(Vec3f::zero(), 5, 5, 11, 0.5f).has_value());
    auto ok = SoftBody::create_lattice(Vec3f::zero(), 4, 4, 4, 0.5f);
    CHECK(ok.has_value());
    CHECK(ok->node_count() == 64);

    SoftBody cap;
    for (std::size_t i = 0; i < kMaxSoftBodyNodes; ++i) {
      CHECK(cap.add_node(Vec3f{static_cast<float>(i), 0.0f, 0.0f}));
    }
    CHECK(!cap.add_node(Vec3f::zero()));
    CHECK(cap.node_count() == kMaxSoftBodyNodes);
  }

  {  // A cantilever pinned at one end sags under gravity without exploding.
    // create_lattice grows y with the y index, so the last layer along y is
    // the top. A row along x is pinned only at its x == 0 end; the free tip
    // must droop. (A lattice hanging directly below its pin line is already
    // at the bottom of its swing, so it swings in z instead of sagging in y.)
    auto sb = SoftBody::create_lattice(Vec3f{0.0f, 4.0f, 0.0f}, 6, 1, 1, 0.5f);
    CHECK(sb.has_value());
    CHECK(sb->node_count() == 6);
    sb->pin_node(0, true);
    const Vec3f pinned = sb->nodes()[0].position;
    const float y_tip_init = sb->nodes()[5].position.y;
    for (int i = 0; i < 60; ++i) {
      sb->step(dt);
      sb->collide_plane_y(0.0f);
    }
    CHECK(length(sb->nodes()[0].position - pinned) < 1e-6f);
    CHECK(sb->nodes()[5].position.y < y_tip_init - 0.1f);
    CHECK(sb->nodes()[5].position.y >= 0.0f);
  }

  {  // A hanging cube pinned at the ends of an x-edge of its top y == 2
    // layer (z == 0) keeps its shape and swings instead of stretching apart.
    auto sb = SoftBody::create_lattice(Vec3f{0.0f, 4.0f, 0.0f}, 3, 3, 2, 0.5f);
    CHECK(sb.has_value());
    // Top layer is y == 2: indices 6, 7, 8 at z == 0 and 15, 16, 17 at z == 1.
    sb->pin_node(6, true);
    sb->pin_node(8, true);
    const Vec3f pin_a = sb->nodes()[6].position;
    const Vec3f pin_b = sb->nodes()[8].position;
    const float y_bottom_init = sb->nodes()[0].position.y;
    for (int i = 0; i < 60; ++i) {
      sb->step(dt);
      sb->collide_plane_y(0.0f);
    }
    CHECK(length(sb->nodes()[6].position - pin_a) < 1e-6f);
    CHECK(length(sb->nodes()[8].position - pin_b) < 1e-6f);
    // The pinned line is a hinge: the cube swings sideways, its lowest node
    // stays within reach of the pivot instead of being left behind.
    CHECK(sb->nodes()[0].position.y > y_bottom_init - 0.6f);
    CHECK(sb->nodes()[0].position.y < 4.6f);
  }

  {  // Sphere collision pushes soft-body nodes outside the sphere.
    auto sb = SoftBody::create_lattice(Vec3f{-0.5f, 1.5f, -0.5f}, 3, 2, 3, 0.5f);
    CHECK(sb.has_value());
    const Vec3f center{0.0f, 0.5f, 0.0f};
    const float radius = 0.8f;
    for (int i = 0; i < 90; ++i) {
      sb->step(dt);
      sb->collide_sphere(center, radius);
    }
    for (const auto& n : sb->nodes()) {
      CHECK(length(n.position - center) >= radius - 1e-3f);
    }
  }

  {  // ClothGrid: <=256 cap, top row pinned, wind from sim_time moves cloth.
    CHECK(!ClothGrid::create(Vec3f::zero(), 17, 16, 0.25f).has_value());
    auto cloth = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 8, 8, 0.25f);
    CHECK(cloth.has_value());
    CHECK(cloth->body().node_count() == 64);

    const Vec3f top0 = cloth->body().nodes()[0].position;
    const float z_bottom_init = cloth->body().nodes()[63].position.z;
    for (int i = 0; i < 90; ++i) {
      const float sim_time = static_cast<float>(i) * dt;
      cloth->step(dt, sim_time, Vec3f{0.0f, 0.0f, 1.0f}, 12.0f);
    }
    CHECK(length(cloth->body().nodes()[0].position - top0) < 1e-6f);
    CHECK(cloth->body().nodes()[63].position.z > z_bottom_init + 0.2f);
  }

  {  // ENG-25 acceptance "Determinism preserved": identical inputs replay to
    // bit-identical state, pinned nodes never move, and wind is a pure
    // function of the passed sim time. Visual path is f32 Vec3f only, so a
    // soft-body vertex cannot be assigned to a deterministic sim field.
    static_assert(std::is_same_v<decltype(SoftBodyNode{}.position), Vec3f>);
    static_assert(!std::is_assignable_v<FixedVec3&, Vec3f>);
    static_assert(!std::is_convertible_v<Vec3f, FixedVec3>);

    auto lattice_run = [](SoftBody& sb) {
      for (int i = 0; i < 120; ++i) {
        sb.apply_acceleration(6, Vec3f{0.3f, 0.0f, -0.2f});
        sb.step(dt);
        sb.collide_plane_y(0.0f);
      }
    };
    auto sb_a = SoftBody::create_lattice(Vec3f{0.0f, 4.0f, 0.0f}, 3, 3, 2, 0.5f);
    auto sb_b = SoftBody::create_lattice(Vec3f{0.0f, 4.0f, 0.0f}, 3, 3, 2, 0.5f);
    CHECK(sb_a.has_value() && sb_b.has_value());
    sb_a->pin_node(0, true);
    sb_b->pin_node(0, true);
    const Vec3f pin_init = sb_a->nodes()[0].position;
    lattice_run(*sb_a);
    lattice_run(*sb_b);
    CHECK(sb_a->node_count() == sb_b->node_count());
    for (std::size_t i = 0; i < sb_a->node_count(); ++i) {
      CHECK(same_bits(sb_a->nodes()[i].position, sb_b->nodes()[i].position));
      CHECK(same_bits(sb_a->nodes()[i].prev_position,
                      sb_b->nodes()[i].prev_position));  // velocity bits
    }
    CHECK(same_bits(sb_a->nodes()[0].position, pin_init));
    CHECK(same_bits(sb_a->nodes()[0].position, sb_a->nodes()[0].prev_position));

    auto cloth_run = [](ClothGrid& c, float wind, float time_offset) {
      for (int i = 0; i < 90; ++i) {
        c.step(dt, static_cast<float>(i) * dt + time_offset,
               Vec3f{0.0f, 0.0f, 1.0f}, wind);
      }
    };
    auto cloth_a = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 8, 8, 0.25f);
    auto cloth_b = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 8, 8, 0.25f);
    CHECK(cloth_a.has_value() && cloth_b.has_value());
    const Vec3f cloth_pin = cloth_a->body().nodes()[0].position;
    cloth_run(*cloth_a, 12.0f, 0.0f);
    cloth_run(*cloth_b, 12.0f, 0.0f);
    for (std::size_t i = 0; i < cloth_a->body().node_count(); ++i) {
      CHECK(same_bits(cloth_a->body().nodes()[i].position,
                      cloth_b->body().nodes()[i].position));
    }
    CHECK(same_bits(cloth_a->body().nodes()[0].position, cloth_pin));
    CHECK(cloth_a->body().nodes()[63].position.z > 0.2f);

    // With wind off, sim time has no influence at all: time enters only
    // through the wind gust.
    auto cloth_c = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 8, 8, 0.25f);
    auto cloth_d = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 8, 8, 0.25f);
    CHECK(cloth_c.has_value() && cloth_d.has_value());
    cloth_run(*cloth_c, 0.0f, 0.0f);
    cloth_run(*cloth_d, 0.0f, 0.75f);
    for (std::size_t i = 0; i < cloth_c->body().node_count(); ++i) {
      CHECK(same_bits(cloth_c->body().nodes()[i].position,
                      cloth_d->body().nodes()[i].position));
    }

    // Wind on: a different sim time is a different gust, so the step differs.
    auto cloth_e = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 8, 8, 0.25f);
    auto cloth_f = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 8, 8, 0.25f);
    CHECK(cloth_e.has_value() && cloth_f.has_value());
    cloth_e->step(dt, 0.0f, Vec3f{0.0f, 0.0f, 1.0f}, 12.0f);
    cloth_f->step(dt, 0.75f, Vec3f{0.0f, 0.0f, 1.0f}, 12.0f);
    CHECK(!same_bits(cloth_e->body().nodes()[63].position,
                     cloth_f->body().nodes()[63].position));
  }

  {  // Invalid construction inputs are rejected, including an axis product
    // that would overflow u64 and wrap back under the cap.
    CHECK(!SoftBody::create_lattice(Vec3f::zero(), 0, 2, 2, 0.5f).has_value());
    CHECK(!SoftBody::create_lattice(Vec3f::zero(), 2, 2, 2, 0.0f).has_value());
    CHECK(!SoftBody::create_lattice(Vec3f::zero(), 2, 2, 2, -0.5f).has_value());
    CHECK(!SoftBody::create_lattice(Vec3f::zero(), 2, 2, 2, std::nanf(""))
               .has_value());
    CHECK(!SoftBody::create_lattice(Vec3f{std::nanf(""), 0.0f, 0.0f}, 2, 2, 2,
                                    0.5f)
               .has_value());
    CHECK(!SoftBody::create_lattice(Vec3f::zero(), 1u << 22, 1u << 21,
                                    1u << 21, 0.5f)
               .has_value());
    CHECK(!SoftBody::create_lattice(Vec3f{0.0f, 1.0f, 0.0f}, 2, 2, 2,
                                    std::nanf(""))
               .has_value());
    CHECK(!ClothGrid::create(Vec3f::zero(), 0, 4, 0.25f).has_value());
    CHECK(!ClothGrid::create(Vec3f::zero(), 4, 4, 0.0f).has_value());
    CHECK(!ClothGrid::create(Vec3f::zero(), 4, 4, std::nanf("")).has_value());
  }

  {  // pin/unpin preserves a custom inverse mass; bad nodes are rejected.
    SoftBody sb;
    CHECK(!sb.add_node(Vec3f::zero(), -1.0f));
    CHECK(!sb.add_node(Vec3f::zero(), std::nanf("")));
    CHECK(!sb.add_node(Vec3f{std::nanf(""), 0.0f, 0.0f}, 1.0f));
    CHECK(!sb.add_node(Vec3f{0.0f, 0.0f, INFINITY}, 1.0f));
    CHECK(sb.node_count() == 0);
    CHECK(sb.add_node(Vec3f{0.0f, 2.0f, 0.0f}, 0.25f));
    CHECK(sb.add_node(Vec3f{0.5f, 2.0f, 0.0f}, 1.0f));
    CHECK(sb.add_spring(0, 1, 0.8f));
    sb.pin_node(0, true);
    CHECK(sb.nodes()[0].inv_mass == 0.0f);
    sb.pin_node(0, false);
    CHECK(sb.nodes()[0].inv_mass == 0.25f);
    sb.pin_node(200, true);  // out of range: no-op
    sb.apply_acceleration(200, Vec3f{1.0f, 0.0f, 0.0f});
    CHECK(sb.node_count() == 2);
  }

  {  // Non-positive dt changes nothing and does not accumulate wind.
    auto sb = SoftBody::create_lattice(Vec3f{0.0f, 2.0f, 0.0f}, 2, 2, 2, 0.5f);
    CHECK(sb.has_value());
    const Vec3f before = sb->nodes()[7].position;
    sb->step(0.0f);
    sb->step(-dt);
    sb->step(std::nanf(""));
    CHECK(same_bits(sb->nodes()[7].position, before));
    CHECK(same_bits(sb->nodes()[7].acceleration, Vec3f::zero()));

    auto cloth = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 3, 3, 0.25f);
    CHECK(cloth.has_value());
    const Vec3f cbefore = cloth->body().nodes()[8].position;
    cloth->step(0.0f, 0.0f, Vec3f{0.0f, 0.0f, 1.0f}, 12.0f);
    cloth->step(-dt, 0.0f, Vec3f{0.0f, 0.0f, 1.0f}, 12.0f);
    CHECK(same_bits(cloth->body().nodes()[8].position, cbefore));
    CHECK(same_bits(cloth->body().nodes()[8].acceleration, Vec3f::zero()));
  }

  {  // Zero-length wind direction with non-zero strength stays finite.
    auto cloth = ClothGrid::create(Vec3f{0.0f, 2.0f, 0.0f}, 4, 4, 0.25f);
    CHECK(cloth.has_value());
    for (int i = 0; i < 30; ++i) {
      cloth->step(dt, static_cast<float>(i) * dt, Vec3f::zero(), 12.0f);
    }
    for (const auto& n : cloth->body().nodes()) {
      CHECK(std::isfinite(n.position.x));
      CHECK(std::isfinite(n.position.y));
      CHECK(std::isfinite(n.position.z));
    }
  }

  {  // Cloth top row starts pinned and can be unpinned again.
    auto cloth = ClothGrid::create(Vec3f{0.0f, 3.0f, 0.0f}, 4, 4, 0.25f);
    CHECK(cloth.has_value());
    CHECK(cloth->body().nodes()[0].inv_mass == 0.0f);
    cloth->pin_node(99, 99, true);  // out of bounds: no-op
    cloth->pin_node(0, 0, false);
    CHECK(cloth->body().nodes()[0].inv_mass > 0.0f);
    const Vec3f p0 = cloth->body().nodes()[0].position;
    for (int i = 0; i < 30; ++i) {
      cloth->step(dt, 0.0f, Vec3f::zero(), 0.0f);
    }
    CHECK(length(cloth->body().nodes()[0].position - p0) > 1e-4f);
  }

  {  // Time-corrected Verlet: a jittered dt must not pump energy in.
    // Exact free fall from rest: y = 20 - 5 t^2. Plain Verlet over the same
    // alternating 1/120, 1/60 sequence ends near y = -2.3 (error ~2.3).
    SoftBody sb;
    CHECK(sb.add_node(Vec3f{0.0f, 20.0f, 0.0f}));
    sb.set_gravity(Vec3f{0.0f, -10.0f, 0.0f});
    sb.set_damping(1.0f);
    const float dts[2] = {1.0f / 120.0f, 1.0f / 60.0f};
    float t = 0.0f;
    for (int i = 0; i < 160; ++i) {
      sb.step(dts[i % 2]);
      t += dts[i % 2];
    }
    const float exact = 20.0f - 5.0f * t * t;
    CHECK(std::abs(sb.nodes()[0].position.y - exact) < 0.5f);
  }

  if (failures != 0) return 1;
  std::printf("soft_body_test: all checks passed\n");
  return 0;
}

#endif  // POKO_SOFT_BODY
