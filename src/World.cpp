#include "World.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <queue>
#include <random>

namespace
{
float cellFloorValue(const std::vector<CellData>& cells, int idx, float step)
{
    return cells[idx].level * step;
}
} // namespace

int World::openDegree(int idx) const
{
    int deg = 0;
    for (int d = 0; d < 4; ++d)
    {
        if (cells[idx].openMask & (1u << d))
            ++deg;
    }
    return deg;
}

std::vector<int> World::openDirs(int idx) const
{
    std::vector<int> dirs;
    for (int d = 0; d < 4; ++d)
    {
        if (cells[idx].openMask & (1u << d))
            dirs.push_back(d);
    }
    return dirs;
}

int World::straightRun(int cellIdx, int dir) const
{
    int i = cellIdx % W;
    int j = cellIdx / W;
    int run = 0;
    while (i >= 0 && j >= 0 && i < W && j < H && isOpen(i, j, dir))
    {
        i += DX[dir];
        j += DZ[dir];
        ++run;
    }
    return run;
}

void World::generate(uint64_t newSeed, int width, int height)
{
    W = std::max(4, width);
    H = std::max(4, height);
    seed = newSeed;

    std::mt19937_64 rng(newSeed);
    auto randInt = [&](int n) -> int { return static_cast<int>(rng() % static_cast<uint64_t>(n)); };

    cells.assign(static_cast<size_t>(W) * H, CellData{});
    walls.clear();
    fixtures.clear();

    const int total = W * H;

    // ------------------------------------------------------------------
    // 1. Randomized depth-first maze. A spanning tree of all cells means
    //    every cell is reachable from every other cell.
    // ------------------------------------------------------------------
    std::vector<uint8_t> visited(static_cast<size_t>(W) * H, 0);
    std::vector<int> stack;
    int first = randInt(W * H);
    visited[first] = 1;
    stack.push_back(first);
    while (!stack.empty())
    {
        int cur = stack.back();
        int ci = cur % W;
        int cj = cur / W;
        int candidates[4];
        int nc = 0;
        for (int d = 0; d < 4; ++d)
        {
            int ni = ci + DX[d];
            int nj = cj + DZ[d];
            if (inBounds(ni, nj) && !visited[cellIndex(ni, nj)])
                candidates[nc++] = d;
        }
        if (nc == 0)
        {
            stack.pop_back();
            continue;
        }
        int d = candidates[randInt(nc)];
        int ni = ci + DX[d];
        int nj = cj + DZ[d];
        int nb = cellIndex(ni, nj);
        cells[cur].openMask |= static_cast<uint8_t>(1u << d);
        cells[nb].openMask |= static_cast<uint8_t>(1u << ((d + 2) % 4));
        visited[nb] = 1;
        stack.push_back(nb);
    }

    // ------------------------------------------------------------------
    // 2. Additional openings ("loops"). These create branches and make the
    //    layout less tree-like; a few dead ends remain in every layout.
    // ------------------------------------------------------------------
    for (int j = 0; j < H; ++j)
    {
        for (int i = 0; i < W; ++i)
        {
            for (int d : {DIR_E, DIR_S})
            {
                int ni = i + DX[d];
                int nj = j + DZ[d];
                if (!inBounds(ni, nj))
                    continue;
                int a = cellIndex(i, j);
                int b = cellIndex(ni, nj);
                if (cells[a].openMask & (1u << d))
                    continue;
                if (randInt(100) < 11)
                {
                    cells[a].openMask |= static_cast<uint8_t>(1u << d);
                    cells[b].openMask |= static_cast<uint8_t>(1u << ((d + 2) % 4));
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // 2b. Guarantee at least one branch cell (degree >= 3). The randomized
    //     DFS usually produces branches by itself, but this makes it certain.
    // ------------------------------------------------------------------
    {
        bool hasBranch = false;
        for (int i = 0; i < total; ++i)
        {
            if (openDegree(i) >= 3)
            {
                hasBranch = true;
                break;
            }
        }
        if (!hasBranch)
        {
            bool done = false;
            for (int pass = 0; pass < 2 && !done; ++pass)
            {
                for (int j = 0; j < H && !done; ++j)
                {
                    for (int i = 0; i < W && !done; ++i)
                    {
                        int a = cellIndex(i, j);
                        int degA = openDegree(a);
                        if (pass == 0 && degA != 2)
                            continue;
                        if (pass == 1 && degA < 2)
                            continue;
                        for (int d = 0; d < 4; ++d)
                        {
                            if (cells[a].openMask & (1u << d))
                                continue;
                            int ni = i + DX[d];
                            int nj = j + DZ[d];
                            if (!inBounds(ni, nj))
                                continue;
                            int b = cellIndex(ni, nj);
                            if (cells[b].openMask & (1u << ((d + 2) % 4)))
                                continue;
                            cells[a].openMask |= static_cast<uint8_t>(1u << d);
                            cells[b].openMask |= static_cast<uint8_t>(1u << ((d + 2) % 4));
                            done = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // 3. Elevation. Grow a connected region over the open corridors and
    //    raise it; then grow a smaller region inside it and raise it again.
    //    Every boundary edge of a region becomes a ramp because the floor
    //    height is continuous across corridor connectors.
    // ------------------------------------------------------------------
    auto growRegion = [&](int source, int target, const std::vector<uint8_t>* allowed) {
        std::vector<uint8_t> in(static_cast<size_t>(total), 0);
        std::vector<int> region;
        region.reserve(static_cast<size_t>(target));
        in[source] = 1;
        region.push_back(source);
        for (size_t qi = 0; qi < region.size() && static_cast<int>(region.size()) < target; ++qi)
        {
            int cur = region[qi];
            int ci = cur % W;
            int cj = cur / W;
            int order[4] = {0, 1, 2, 3};
            std::shuffle(order, order + 4, rng);
            for (int d : order)
            {
                if (!(cells[cur].openMask & (1u << d)))
                    continue;
                int ni = ci + DX[d];
                int nj = cj + DZ[d];
                if (!inBounds(ni, nj))
                    continue;
                int nb = cellIndex(ni, nj);
                if (in[nb])
                    continue;
                if (allowed && !(*allowed)[nb])
                    continue;
                in[nb] = 1;
                region.push_back(nb);
                if (static_cast<int>(region.size()) >= target)
                    break;
            }
        }
        return std::make_pair(region, in);
    };

    int firstRegionTarget = std::max(2, static_cast<int>(total * 0.38f));
    firstRegionTarget = std::min(firstRegionTarget, total - 1);
    auto region1 = growRegion(randInt(total), firstRegionTarget, nullptr);
    for (int c : region1.first)
        cells[c].level = 1;

    // Keep the second region strictly inside the first one so that the
    // largest possible height difference on an open edge is one level after
    // the relaxation pass below.
    if (!region1.first.empty())
    {
        int secondTarget = std::max(1, static_cast<int>(region1.first.size() * 0.4f));
        int source2 = region1.first[randInt(static_cast<int>(region1.first.size()))];
        auto region2 = growRegion(source2, secondTarget, &region1.second);
        for (int c : region2.first)
            cells[c].level = 2;
    }

    // Relax any edge with a height jump larger than one level. This keeps
    // every transition at a constant, walkable slope.
    for (int pass = 0; pass < 8; ++pass)
    {
        bool changed = false;
        for (int j = 0; j < H; ++j)
        {
            for (int i = 0; i < W; ++i)
            {
                int a = cellIndex(i, j);
                for (int d : {DIR_E, DIR_S})
                {
                    int ni = i + DX[d];
                    int nj = j + DZ[d];
                    if (!inBounds(ni, nj) || !(cells[a].openMask & (1u << d)))
                        continue;
                    int b = cellIndex(ni, nj);
                    if (cells[a].level - cells[b].level > 1)
                    {
                        cells[a].level = cells[b].level + 1;
                        changed = true;
                    }
                    else if (cells[b].level - cells[a].level > 1)
                    {
                        cells[b].level = cells[a].level + 1;
                        changed = true;
                    }
                }
            }
        }
        if (!changed)
            break;
    }

    // ------------------------------------------------------------------
    // 4. Statistics (also used in the report).
    // ------------------------------------------------------------------
    openEdgeCount = 0;
    rampEdgeCount = 0;
    branchCells = 0;
    deadEnds = 0;
    turnCells = 0;
    for (int j = 0; j < H; ++j)
    {
        for (int i = 0; i < W; ++i)
        {
            int idx = cellIndex(i, j);
            int deg = openDegree(idx);
            if (deg >= 3)
                ++branchCells;
            if (deg == 1)
                ++deadEnds;
            bool ns = (cells[idx].openMask & (1u << DIR_N)) && (cells[idx].openMask & (1u << DIR_S));
            bool ew = (cells[idx].openMask & (1u << DIR_E)) && (cells[idx].openMask & (1u << DIR_W));
            if (deg >= 2 && !ns && !ew)
                ++turnCells;
        }
    }
    for (int j = 0; j < H; ++j)
    {
        for (int i = 0; i < W; ++i)
        {
            int a = cellIndex(i, j);
            for (int d : {DIR_E, DIR_S})
            {
                int ni = i + DX[d];
                int nj = j + DZ[d];
                if (!inBounds(ni, nj) || !(cells[a].openMask & (1u << d)))
                    continue;
                int b = cellIndex(ni, nj);
                ++openEdgeCount;
                if (cells[a].level != cells[b].level)
                    ++rampEdgeCount;
            }
        }
    }

    // ------------------------------------------------------------------
    // 5. Start cell and the red door at a dead end.
    // ------------------------------------------------------------------
    startCell = 0;
    {
        std::vector<int> good;
        for (int i = 0; i < total; ++i)
        {
            if (openDegree(i) >= 2)
                good.push_back(i);
        }
        // Prefer a start cell that looks down a corridor of at least two
        // segments, so the first frame shows the space rather than a wall.
        std::vector<int> longView;
        for (int i : good)
        {
            for (int d : openDirs(i))
            {
                if (straightRun(i, d) >= 2)
                {
                    longView.push_back(i);
                    break;
                }
            }
        }
        if (!longView.empty())
            good = longView;
        if (good.empty())
        {
            for (int i = 0; i < total; ++i)
            {
                if (openDegree(i) >= 1)
                    good.push_back(i);
            }
        }
        startCell = good[randInt(static_cast<int>(good.size()))];
    }

    {
        std::vector<int> candidates;
        for (int i = 0; i < total; ++i)
        {
            if (i != startCell && openDegree(i) == 1)
                candidates.push_back(i);
        }
        if (candidates.empty())
        {
            for (int i = 0; i < total; ++i)
            {
                if (i != startCell && openDegree(i) >= 1 && openDegree(i) < 4)
                    candidates.push_back(i);
            }
        }
        doorCell = candidates.empty() ? startCell : candidates[randInt(static_cast<int>(candidates.size()))];
        doorDir = DIR_S;
        if (openDegree(doorCell) == 1)
        {
            int openDir = openDirs(doorCell)[0];
            doorDir = (openDir + 2) % 4;
        }
        else
        {
            // Pick any closed side, preferring a side that is not the
            // corridor the camera will look through.
            for (int d = 0; d < 4; ++d)
            {
                if (!(cells[doorCell].openMask & (1u << d)))
                {
                    doorDir = d;
                    break;
                }
            }
        }

        int di = doorCell % W;
        int dj = doorCell / W;
        glm::vec2 c(di * pitch, dj * pitch);
        glm::vec2 out(static_cast<float>(DX[doorDir]), static_cast<float>(DZ[doorDir]));
        glm::vec2 in = -out;
        float faceDist = corridor * 0.5f - wallThickness * 0.5f;
        float floorY = cellFloor(doorCell);

        doorFace = c + out * faceDist + in * 0.04f;
        exitSignPos = glm::vec3(doorFace.x + in.x * 0.06f, floorY + 2.30f, doorFace.y + in.y * 0.06f);
        exitLightPos = glm::vec3(doorFace.x + in.x * 0.45f, floorY + 2.15f, doorFace.y + in.y * 0.45f);
    }

    // ------------------------------------------------------------------
    // 6. Fluorescent fixtures.
    //    The first two are guaranteed stable -> at least two clearly
    //    sourced point lights in every generated layout.
    // ------------------------------------------------------------------
    int fixtureTarget = std::min(12, std::max(6, static_cast<int>(total * 0.24f)));
    std::vector<int> fixtureCells;
    fixtureCells.push_back(startCell);
    {
        std::vector<int> rest;
        for (int i = 0; i < total; ++i)
        {
            if (i != startCell && i != doorCell)
                rest.push_back(i);
        }
        std::shuffle(rest.begin(), rest.end(), rng);
        for (int c : rest)
        {
            if (static_cast<int>(fixtureCells.size()) >= fixtureTarget)
                break;
            fixtureCells.push_back(c);
        }
    }

    fixtures.clear();
    fixtures.reserve(fixtureCells.size());
    for (size_t n = 0; n < fixtureCells.size(); ++n)
    {
        Fixture f;
        f.cell = fixtureCells[n];
        int ci = f.cell % W;
        int cj = f.cell / W;
        float ceiling = cellFloor(f.cell) + ceilingHeight;
        f.pos = glm::vec3(ci * pitch, ceiling - 0.16f, cj * pitch);

        bool hasEW = cells[f.cell].openMask & ((1u << DIR_E) | (1u << DIR_W));
        bool hasNS = cells[f.cell].openMask & ((1u << DIR_N) | (1u << DIR_S));
        if (hasEW && hasNS)
            f.alongX = randInt(2) == 0;
        else if (hasEW)
            f.alongX = true;
        else if (hasNS)
            f.alongX = false;
        else
            f.alongX = randInt(2) == 0;

        if (n == 0 || n == 1)
            f.kind = FixtureKind::Stable;
        else if (n == 2)
            f.kind = FixtureKind::SlowFlicker;
        else if (n == 3)
            f.kind = FixtureKind::Dying;
        else if (n == 4)
            f.kind = FixtureKind::Dead;
        else
        {
            int r = randInt(100);
            if (r < 62)
                f.kind = FixtureKind::Stable;
            else if (r < 84)
                f.kind = FixtureKind::SlowFlicker;
            else if (r < 94)
                f.kind = FixtureKind::Dying;
            else
                f.kind = FixtureKind::Dead;
        }
        f.phase = static_cast<float>(randInt(628)) * 0.01f;
        fixtures.push_back(f);
    }

    // ------------------------------------------------------------------
    // 7. Geometry + collision boxes.
    // ------------------------------------------------------------------
    walls.clear();
    const float hc = corridor * 0.5f;
    const float T = wallThickness;
    auto addWall = [&](float x0, float x1, float z0, float z1, float y0, float y1) {
        WallSeg s;
        s.x0 = x0;
        s.x1 = x1;
        s.z0 = z0;
        s.z1 = z1;
        s.y0 = y0;
        s.y1 = y1;
        walls.push_back(s);
    };

    for (int j = 0; j < H; ++j)
    {
        for (int i = 0; i < W; ++i)
        {
            int idx = cellIndex(i, j);
            float y0 = cells[idx].level * levelStep;
            float y1 = y0 + ceilingHeight;

            // Closed sides of the cell. Cells with an open side get their
            // walls from the connector side walls instead.
            for (int d = 0; d < 4; ++d)
            {
                int ni = i + DX[d];
                int nj = j + DZ[d];
                bool neighborOpen = inBounds(ni, nj) && (cells[idx].openMask & (1u << d));
                if (neighborOpen)
                    continue;
                if (d == DIR_N || d == DIR_S)
                {
                    float zc = j * pitch + (d == DIR_N ? -hc : hc);
                    addWall(i * pitch - hc - T * 0.5f, i * pitch + hc + T * 0.5f,
                            zc - T * 0.5f, zc + T * 0.5f, y0, y1);
                }
                else
                {
                    float xc = i * pitch + (d == DIR_W ? -hc : hc);
                    addWall(xc - T * 0.5f, xc + T * 0.5f,
                            j * pitch - hc - T * 0.5f, j * pitch + hc + T * 0.5f, y0, y1);
                }
            }

            // Side walls of the corridor connectors that go east / south.
            if (cells[idx].openMask & (1u << DIR_E))
            {
                int b = cellIndex(i + 1, j);
                float wallY0 = std::min(cellFloorValue(cells, idx, levelStep), cellFloorValue(cells, b, levelStep));
                float wallY1 = std::max(cellFloorValue(cells, idx, levelStep), cellFloorValue(cells, b, levelStep)) + ceilingHeight;
                float x0 = i * pitch + hc - T * 0.5f;
                float x1 = (i + 1) * pitch - hc + T * 0.5f;
                for (int sgn : {-1, 1})
                {
                    float zc = j * pitch + sgn * hc;
                    addWall(x0, x1, zc - T * 0.5f, zc + T * 0.5f, wallY0, wallY1);
                }
            }
            if (cells[idx].openMask & (1u << DIR_S))
            {
                int b = cellIndex(i, j + 1);
                float wallY0 = std::min(cellFloorValue(cells, idx, levelStep), cellFloorValue(cells, b, levelStep));
                float wallY1 = std::max(cellFloorValue(cells, idx, levelStep), cellFloorValue(cells, b, levelStep)) + ceilingHeight;
                float z0 = j * pitch + hc - T * 0.5f;
                float z1 = (j + 1) * pitch - hc + T * 0.5f;
                for (int sgn : {-1, 1})
                {
                    float xc = i * pitch + sgn * hc;
                    addWall(xc - T * 0.5f, xc + T * 0.5f, z0, z1, wallY0, wallY1);
                }
            }
        }
    }
}

float World::floorAt(float x, float z) const
{
    int i = static_cast<int>(std::lround(x / pitch));
    int j = static_cast<int>(std::lround(z / pitch));
    if (i < 0 || j < 0 || i >= W || j >= H)
        return 0.0f;

    float lx = x - i * pitch;
    float lz = z - j * pitch;
    float hc = corridor * 0.5f;
    auto levelY = [&](int a, int b) {
        return cellIndex(a, b) >= 0 && cellIndex(a, b) < static_cast<int>(cells.size())
                   ? cells[cellIndex(a, b)].level * levelStep
                   : 0.0f;
    };

    if (std::fabs(lx) <= hc && std::fabs(lz) <= hc)
        return cells[cellIndex(i, j)].level * levelStep;

    float run = std::max(pitch - corridor, 0.001f);
    if (std::fabs(lz) <= hc)
    {
        if (lx > hc && i + 1 < W)
        {
            float t = (lx - hc) / run;
            return glm::mix(levelY(i, j), levelY(i + 1, j), t);
        }
        if (lx < -hc && i - 1 >= 0)
        {
            float t = (lx + pitch - hc) / run;
            return glm::mix(levelY(i - 1, j), levelY(i, j), t);
        }
    }
    if (std::fabs(lx) <= hc)
    {
        if (lz > hc && j + 1 < H)
        {
            float t = (lz - hc) / run;
            return glm::mix(levelY(i, j), levelY(i, j + 1), t);
        }
        if (lz < -hc && j - 1 >= 0)
        {
            float t = (lz + pitch - hc) / run;
            return glm::mix(levelY(i, j - 1), levelY(i, j), t);
        }
    }
    // Outside the walkable region (should not be reachable because of the
    // collision walls); fall back to the nearest cell floor.
    return cells[cellIndex(i, j)].level * levelStep;
}

float World::ceilingAt(float x, float z) const
{
    return floorAt(x, z) + ceilingHeight;
}

void World::resolveCollision(glm::vec2& position, float radius) const
{
    for (int iter = 0; iter < 3; ++iter)
    {
        for (const WallSeg& w : walls)
        {
            if (position.x < w.x0 - radius || position.x > w.x1 + radius ||
                position.y < w.z0 - radius || position.y > w.z1 + radius)
                continue;

            float cx = std::clamp(position.x, w.x0, w.x1);
            float cz = std::clamp(position.y, w.z0, w.z1);
            float dx = position.x - cx;
            float dz = position.y - cz;
            float d2 = dx * dx + dz * dz;
            if (d2 >= radius * radius)
                continue;

            if (d2 > 1e-10f)
            {
                float d = std::sqrt(d2);
                float push = radius - d;
                position.x += dx / d * push;
                position.y += dz / d * push;
            }
            else
            {
                float left = position.x - w.x0;
                float right = w.x1 - position.x;
                float back = position.y - w.z0;
                float front = w.z1 - position.y;
                float m = std::min(std::min(left, right), std::min(back, front));
                if (m == left)
                    position.x = w.x0 - radius;
                else if (m == right)
                    position.x = w.x1 + radius;
                else if (m == back)
                    position.y = w.z0 - radius;
                else
                    position.y = w.z1 + radius;
            }
        }
    }
}

glm::vec3 World::startCameraPosition() const
{
    glm::vec2 c = cellCenter(startCell);
    return glm::vec3(c.x, cellFloor(startCell) + eyeHeight, c.y);
}

float World::startYaw() const
{
    std::vector<int> dirs = openDirs(startCell);
    if (dirs.empty())
        return 0.0f;
    int best = dirs[0];
    int bestRun = -1;
    for (int d : dirs)
    {
        int run = straightRun(startCell, d);
        if (run > bestRun)
        {
            bestRun = run;
            best = d;
        }
    }
    return glm::degrees(std::atan2(static_cast<float>(DZ[best]), static_cast<float>(DX[best])));
}
