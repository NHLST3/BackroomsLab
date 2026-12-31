#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

// One wall piece in world space. Only the XZ footprint of the piece is used
// for collision; y0/y1 are used for rendering.
struct WallSeg
{
    float x0 = 0.0f;
    float x1 = 0.0f;
    float z0 = 0.0f;
    float z1 = 0.0f;
    float y0 = 0.0f;
    float y1 = 0.0f;
};

enum class FixtureKind : int
{
    Stable = 0,
    SlowFlicker = 1,
    Dying = 2,
    Dead = 3
};

struct Fixture
{
    int cell = 0;
    glm::vec3 pos{0.0f};
    FixtureKind kind = FixtureKind::Stable;
    float phase = 0.0f;
    bool alongX = true;
};

struct CellData
{
    uint8_t openMask = 0;
    int level = 0;
};

// The whole level is generated from code:
//  * randomized DFS maze on a grid (guarantees connectivity)
//  * extra connections that create loops and branches
//  * two growing elevation regions -> ramps and plateaus
//  * axis aligned wall boxes used for both rendering and collision
class World
{
public:
    inline static constexpr int DIR_N = 0; // -Z
    inline static constexpr int DIR_E = 1; // +X
    inline static constexpr int DIR_S = 2; // +Z
    inline static constexpr int DIR_W = 3; // -X
    inline static constexpr int DX[4] = {0, 1, 0, -1};
    inline static constexpr int DZ[4] = {-1, 0, 1, 0};

    int W = 7;
    int H = 7;

    float pitch = 4.0f;          // cell center spacing
    float corridor = 2.4f;       // tile-space corridor width before wall thickness
    float wallThickness = 0.25f;
    float ceilingHeight = 2.85f;
    float levelStep = 0.52f;
    float eyeHeight = 1.62f;

    std::vector<CellData> cells;
    std::vector<WallSeg> walls;
    std::vector<Fixture> fixtures;

    int startCell = 0;
    int doorCell = 0;
    int doorDir = 0;
    glm::vec2 doorFace{0.0f};
    glm::vec3 exitSignPos{0.0f};
    glm::vec3 exitLightPos{0.0f};

    int openEdgeCount = 0;
    int rampEdgeCount = 0;
    int branchCells = 0;
    int deadEnds = 0;
    int turnCells = 0;

    uint64_t seed = 0;

    void generate(uint64_t newSeed, int width = 7, int height = 7);

    int cellIndex(int i, int j) const { return j * W + i; }
    bool inBounds(int i, int j) const { return i >= 0 && j >= 0 && i < W && j < H; }
    const CellData& cell(int i, int j) const { return cells[cellIndex(i, j)]; }
    bool isOpen(int i, int j, int dir) const
    {
        return (cell(i, j).openMask & (1u << dir)) != 0;
    }
    bool isOpenIdx(int idx, int dir) const
    {
        return (cells[idx].openMask & (1u << dir)) != 0;
    }
    int openDegree(int idx) const;
    std::vector<int> openDirs(int idx) const;

    glm::vec2 cellCenter(int idx) const
    {
        return glm::vec2((idx % W) * pitch, (idx / W) * pitch);
    }
    glm::vec2 cellCenter(int i, int j) const
    {
        return glm::vec2(i * pitch, j * pitch);
    }
    float cellFloor(int idx) const { return cells[idx].level * levelStep; }

    float floorAt(float x, float z) const;
    float ceilingAt(float x, float z) const;

    void resolveCollision(glm::vec2& position, float radius) const;

    glm::vec3 startCameraPosition() const;
    float startYaw() const;

    // stats helper used by the screenshot planner
    int straightRun(int cellIdx, int dir) const;
};
