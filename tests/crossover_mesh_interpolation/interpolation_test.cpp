#include <libultraship/libultra.h>

#include "combo/gameplay/MarioSkinFrameInterpolation.hpp"
#include "tests/test_require.h"

using Combo::CrossoverMeshInterpolation;

static const Vtx *
Resolve(const Vtx *source,
        std::span<const Fast::VertexInterpolationRange> ranges) {
  return static_cast<const Vtx *>(
      Fast::ResolveInterpolatedVertices(source, ranges));
}

static void TestPikachuBetweenTicks() {
  CrossoverMeshInterpolation interpolation;
  Vtx skin[2]{};
  Vtx pausePreview[2]{};
  int player;
  CrossoverMeshPose pose = {&player, 1, 2, 3, {0.0f, 0.0f, 0.0f}, 0};

  skin[0].n.n[0] = 127;
  skin[1].n.ob[0] = 30;
  interpolation.StartFrame();
  interpolation.Record(CROSSOVER_MESH_PIKACHU, pose, skin, 2);
  REQUIRE(interpolation.Interpolate(0.5f).empty());

  interpolation.StartFrame();
  ++pose.tick;
  // The skin buffers may be reused. The previous sample must already be copied.
  skin[0].n.ob[0] = 30;
  skin[0].n.n[0] = 0;
  skin[0].n.n[1] = 127;
  skin[0].n.a = 250;
  skin[0].n.tc[0] = 22;
  skin[1].n.ob[0] = 0;
  interpolation.Record(CROSSOVER_MESH_PIKACHU, pose, skin, 2);
  auto first = interpolation.Interpolate(1.0f / 3);
  REQUIRE(Resolve(&skin[0], first)->n.ob[0] == 10);
  REQUIRE(Resolve(&skin[1], first)->n.ob[0] == 20);
  REQUIRE(Resolve(pausePreview, first) == pausePreview);

  auto second = interpolation.Interpolate(2.0f / 3);
  REQUIRE(Resolve(&skin[0], second)->n.ob[0] == 20);
  REQUIRE(Resolve(&skin[0], second)->n.n[1] >
          Resolve(&skin[0], second)->n.n[0]);
  REQUIRE(Resolve(&skin[0], second)->n.a == 250 &&
          Resolve(&skin[0], second)->n.tc[0] == 22);
  REQUIRE(Resolve(skin, interpolation.Interpolate(1.0f)) == skin);
  REQUIRE(skin[0].n.ob[0] == 30 && skin[1].n.ob[0] == 0);

  interpolation.StartFrame();
  ++pose.tick;
  pose.origin[0] = 200.0f;
  interpolation.Record(CROSSOVER_MESH_PIKACHU, pose, skin, 2);
  REQUIRE(interpolation.Interpolate(0.5f).empty());
}

static void TestMarioTopologyChanges() {
  CrossoverMeshInterpolation interpolation;
  Vtx vertices[33]{};
  int player;
  CrossoverMeshPose pose = {&player, 1, 2, 3, {0.0f, 0.0f, 0.0f}, 42};

  interpolation.StartFrame();
  interpolation.Record(CROSSOVER_MESH_MARIO, pose, vertices, 33);
  interpolation.StartFrame();
  ++pose.tick;
  pose.origin[0] = 6.0f;
  vertices[30].v.ob[0] = 12;
  interpolation.Record(CROSSOVER_MESH_MARIO, pose, vertices, 33);
  REQUIRE(Resolve(&vertices[30], interpolation.Interpolate(0.5f))->v.ob[0] ==
          6);

  interpolation.StartFrame();
  ++pose.tick;
  pose.origin[0] = 12.0f;
  vertices[30].v.tc[0] = 500;
  vertices[30].v.ob[0] = 60;
  interpolation.Record(CROSSOVER_MESH_MARIO, pose, vertices, 33);
  auto changedAtlas = interpolation.Interpolate(0.5f);
  REQUIRE(Resolve(&vertices[30], changedAtlas)->v.ob[0] == 57);
  REQUIRE(Resolve(&vertices[30], changedAtlas)->v.tc[0] == 500);

  interpolation.StartFrame();
  ++pose.tick;
  pose.origin[0] = 18.0f;
  ++pose.geometryKey;
  vertices[0].v.ob[0] = 48;
  interpolation.Record(CROSSOVER_MESH_MARIO, pose, vertices, 30);
  auto changedCap = interpolation.Interpolate(0.5f);
  REQUIRE(Resolve(vertices, changedCap)->v.ob[0] == 45);
  REQUIRE(Resolve(&vertices[30], changedCap) == &vertices[30]);

  interpolation.StartFrame();
  ++pose.tick;
  ++pose.scene;
  interpolation.Record(CROSSOVER_MESH_MARIO, pose, vertices, 30);
  REQUIRE(interpolation.Interpolate(0.5f).empty());

  interpolation.StartFrame(); // No Mario draw when transforming back into Link.
  interpolation.StartFrame();
  pose.tick += 2;
  interpolation.Record(CROSSOVER_MESH_MARIO, pose, vertices, 30);
  REQUIRE(interpolation.Interpolate(0.5f).empty());
}

static void TestWolfLinkFormSwitch() {
  CrossoverMeshInterpolation interpolation;
  Vtx skin{};
  int player;
  CrossoverMeshPose pose = {&player, 1, 2, 3, {0.0f, 0.0f, 0.0f}, 0};

  interpolation.StartFrame();
  interpolation.Record(CROSSOVER_MESH_PIKACHU, pose, &skin, 1);
  interpolation.StartFrame();
  ++pose.tick;
  skin.n.ob[2] = 80;
  skin.n.n[0] = 127;
  interpolation.Record(CROSSOVER_MESH_WOLF_LINK, pose, &skin, 1);
  REQUIRE(interpolation.Interpolate(0.5f).empty());

  interpolation.StartFrame();
  ++pose.tick;
  skin.n.ob[2] = 100;
  skin.n.n[0] = 0;
  skin.n.n[1] = 127;
  interpolation.Record(CROSSOVER_MESH_WOLF_LINK, pose, &skin, 1);
  const Vtx *mid = Resolve(&skin, interpolation.Interpolate(0.5f));
  REQUIRE(mid->n.ob[2] == 90);
  REQUIRE(mid->n.n[0] == 90 && mid->n.n[1] == 90);
  REQUIRE(Resolve(&skin, interpolation.Interpolate(1.0f)) == &skin);

  interpolation.StartFrame();
  ++pose.tick;
  ++pose.room;
  interpolation.Record(CROSSOVER_MESH_WOLF_LINK, pose, &skin, 1);
  REQUIRE(interpolation.Interpolate(0.5f).empty());
}

static void TestBanjoColoredVerticesAndGeometryChanges() {
  CrossoverMeshInterpolation interpolation;
  Vtx vertices[3]{};
  int player;
  CrossoverMeshPose pose = {&player, 1, 2, 3, {0.0f, 0.0f, 0.0f}, 0};

  interpolation.StartFrame();
  vertices[2].v.ob[0] = 10;
  vertices[2].v.cn[0] = 32;
  interpolation.Record(CROSSOVER_MESH_BANJO, pose, vertices, 3);

  interpolation.StartFrame();
  ++pose.tick;
  vertices[2].v.ob[0] = 30;
  vertices[2].v.cn[0] = 244;
  vertices[2].v.cn[1] = 169;
  vertices[2].v.cn[2] = 63;
  vertices[2].v.cn[3] = 255;
  const Vtx current = vertices[2];
  interpolation.Record(CROSSOVER_MESH_BANJO, pose, vertices, 3);
  const Vtx *mid = Resolve(&vertices[2], interpolation.Interpolate(0.5f));
  REQUIRE(mid->v.ob[0] == 20);
  for (int i = 0; i < 4; ++i) {
    REQUIRE(mid->v.cn[i] == current.v.cn[i]);
  }
  REQUIRE(Resolve(&vertices[2], interpolation.Interpolate(1.0f)) ==
          &vertices[2]);

  interpolation.StartFrame();
  ++pose.tick;
  ++pose.geometryKey; // Closed eyes can use different triangles.
  interpolation.Record(CROSSOVER_MESH_BANJO, pose, vertices, 3);
  REQUIRE(interpolation.Interpolate(0.5f).empty());
}

static void TestRender96JointInterpolation() {
  Combo::MarioSkinFrameInterpolation interpolation;
  constexpr size_t jointCount = MARIO_SKIN_JOINT_COUNT;
  Mtx first[jointCount + 1]{}, second[jointCount + 1]{};
  float matrices[jointCount + 1][4][4]{};
  int player;
  CrossoverMeshPose pose = {&player, 1, 2, 3, {10.f, 0.f, 0.f}, 0};
  std::unordered_map<Mtx *, MtxF> replacements;

  const auto setFacing = [&matrices](float cosine, float originX) {
    for (auto &matrix : matrices) {
      matrix[0][0] = cosine;
      matrix[1][1] = 1.f;
      matrix[2][2] = cosine;
      matrix[3][0] = originX + 16.f * cosine;
      matrix[3][3] = 1.f;
    }
  };
  setFacing(1.f, 10.f);
  interpolation.StartFrame();
  interpolation.Record(pose, first, matrices, 0.f, 1.f, 9);
  interpolation.AppendMatrices(0.5f, replacements);
  REQUIRE(replacements.empty());

  interpolation.StartFrame();
  ++pose.tick;
  pose.origin[0] = 20.f;
  setFacing(-1.f, 20.f);
  interpolation.Record(pose, second, matrices, 0.f, -1.f, 9);
  // Another draw must not replace the in-world player's reserved addresses.
  interpolation.Record(pose, first, matrices, 0.f, -1.f, 9);
  interpolation.AppendMatrices(0.5f, replacements);
  REQUIRE(replacements.size() == jointCount + 1);
  REQUIRE(!replacements.contains(first));
  for (size_t joint = 0; joint <= jointCount; ++joint) {
    const auto &matrix = replacements.at(second + joint).mf;
    REQUIRE(std::abs(matrix[0][0]) < 0.0001f);
    REQUIRE(std::abs(matrix[0][2] + 1.f) < 0.0001f);
    REQUIRE(std::abs(matrix[3][0] - 15.f) < 0.0001f);
    REQUIRE(std::abs(matrix[3][2] + 16.f) < 0.0001f);
  }
  replacements.clear();
  interpolation.AppendMatrices(1.f, replacements);
  REQUIRE(replacements.empty());

  interpolation.StartFrame();
  ++pose.tick;
  interpolation.Record(pose, first, matrices, 0.f, -1.f, 12);
  interpolation.AppendMatrices(0.5f, replacements);
  REQUIRE(replacements.size() == jointCount && !replacements.contains(first + jointCount));
  replacements.clear();

  interpolation.StartFrame();
  ++pose.tick;
  ++pose.room;
  interpolation.Record(pose, second, matrices, 0.f, -1.f, 0);
  interpolation.AppendMatrices(0.5f, replacements);
  REQUIRE(replacements.empty());

  interpolation.StartFrame();
  interpolation.StartFrame();
  pose.tick += 2;
  interpolation.Record(pose, first, matrices, 0.f, -1.f, 0);
  interpolation.AppendMatrices(0.5f, replacements);
  REQUIRE(replacements.empty());

  interpolation.StartFrame();
  ++pose.tick;
  pose.origin[0] += 100.f;
  interpolation.Record(pose, second, matrices, 0.f, -1.f, 0);
  interpolation.AppendMatrices(0.5f, replacements);
  REQUIRE(replacements.empty());
}

int main() {
  TestPikachuBetweenTicks();
  TestMarioTopologyChanges();
  TestWolfLinkFormSwitch();
  TestBanjoColoredVerticesAndGeometryChanges();
  TestRender96JointInterpolation();
  std::puts("PASS Pikachu, stock Mario, Render96, Wolf Link and Banjo interpolation, "
            "native endpoints and pose discontinuities");
}
