#include "World.h"

#include <cmath>
#include <iostream>
#include <queue>
#include <random>
#include <vector>

static bool inFloorRegion(const World& w, float x, float z)
{
    int i = static_cast<int>(std::lround(x / w.pitch));
    int j = static_cast<int>(std::lround(z / w.pitch));
    if (i < 0 || j < 0 || i >= w.W || j >= w.H)
        return false;
    float lx = x - i * w.pitch;
    float lz = z - j * w.pitch;
    float hc = w.corridor * 0.5f;
    if (std::fabs(lx) <= hc && std::fabs(lz) <= hc)
        return true;
    if (std::fabs(lz) <= hc)
    {
        if (lx > hc && i + 1 < w.W)
            return w.isOpen(i, j, World::DIR_E);
        if (lx < -hc && i - 1 >= 0)
            return w.isOpen(i - 1, j, World::DIR_E);
    }
    if (std::fabs(lx) <= hc)
    {
        if (lz > hc && j + 1 < w.H)
            return w.isOpen(i, j, World::DIR_S);
        if (lz < -hc && j - 1 >= 0)
            return w.isOpen(i, j - 1, World::DIR_S);
    }
    return false;
}

static bool wallOverlap(const World& w, const glm::vec2& p, float radius)
{
    const float r = radius - 1e-3f;
    for (const WallSeg& s : w.walls)
    {
        float cx = std::clamp(p.x, s.x0, s.x1);
        float cz = std::clamp(p.y, s.z0, s.z1);
        float dx = p.x - cx;
        float dz = p.y - cz;
        if (dx * dx + dz * dz < r * r)
            return true;
    }
    return false;
}

int main()
{
    int statBad = 0;
    int walkBad = 0;
    int minCorridors = 1000000, minRamps = 1000000, minBranches = 1000000, minTurns = 1000000, minDeadEnds = 1000000;
    for (uint64_t seed = 1; seed <= 3000; ++seed)
    {
        World w;
        w.generate(seed, 7, 7);
        minCorridors = std::min(minCorridors, w.openEdgeCount);
        minRamps = std::min(minRamps, w.rampEdgeCount);
        minBranches = std::min(minBranches, w.branchCells);
        minTurns = std::min(minTurns, w.turnCells);
        minDeadEnds = std::min(minDeadEnds, w.deadEnds);

        bool ok = w.openEdgeCount >= 6 && w.rampEdgeCount >= 1 && w.branchCells >= 1 && w.turnCells >= 1;
        // Connected?
        std::vector<int> vis(w.W * w.H, 0);
        std::queue<int> q;
        q.push(w.startCell);
        vis[w.startCell] = 1;
        int reached = 0;
        while (!q.empty())
        {
            int c = q.front();
            q.pop();
            ++reached;
            int ci = c % w.W, cj = c / w.W;
            for (int d = 0; d < 4; ++d)
            {
                if (!w.isOpenIdx(c, d))
                    continue;
                int ni = ci + World::DX[d], nj = cj + World::DZ[d];
                if (ni < 0 || nj < 0 || ni >= w.W || nj >= w.H)
                    continue;
                int nb = w.cellIndex(ni, nj);
                if (!vis[nb])
                {
                    vis[nb] = 1;
                    q.push(nb);
                }
            }
        }
        if (reached != w.W * w.H)
            ok = false;
        int flatEdges = 0;
        int ramps = 0;
        for (int j = 0; j < w.H; ++j)
        {
            for (int i = 0; i < w.W; ++i)
            {
                int a = w.cellIndex(i, j);
                if (w.cells[a].level < 0 || w.cells[a].level > 2)
                    ok = false;
                for (int d : {World::DIR_E, World::DIR_S})
                {
                    int ni = i + World::DX[d], nj = j + World::DZ[d];
                    if (ni >= w.W || nj >= w.H || !w.isOpen(i, j, d))
                        continue;
                    int b = w.cellIndex(ni, nj);
                    int diff = std::abs(w.cells[a].level - w.cells[b].level);
                    if (diff > 1)
                        ok = false;
                    if (diff == 0)
                        ++flatEdges;
                    else
                        ++ramps;
                }
            }
        }
        if (flatEdges < 1 || ramps != w.rampEdgeCount)
            ok = false;
        // Collision random walk (only on a subset to keep runtime low).
        if (seed <= 300)
        {
            std::mt19937_64 rng(seed * 7919ull);
            std::uniform_real_distribution<float> ang(0.0f, 6.2831853f);
            glm::vec2 p = w.cellCenter(w.startCell);
            for (int step = 0; step < 1500; ++step)
            {
                float a = ang(rng);
                p += glm::vec2(std::cos(a), std::sin(a)) * 0.03f;
                w.resolveCollision(p, 0.28f);
                if (!inFloorRegion(w, p.x, p.y) || wallOverlap(w, p, 0.28f))
                {
                    ++walkBad;
                    std::cout << "walk bad seed " << seed << " step " << step << " pos " << p.x
                              << "," << p.y << " floorRegion " << inFloorRegion(w, p.x, p.y)
                              << " wallOverlap " << wallOverlap(w, p, 0.28f) << "\n";
                    break;
                }
                float h = w.floorAt(p.x, p.y);
                if (h < -0.001f || h > 2.0f * w.levelStep + 0.001f)
                {
                    ++walkBad;
                    std::cout << "height bad seed " << seed << " step " << step << " pos "
                              << p.x << "," << p.y << " h " << h << "\n";
                    break;
                }
            }
        }
        if (!ok)
        {
            ++statBad;
            if (statBad <= 5)
                std::cout << "bad seed " << seed << " corridors " << w.openEdgeCount
                          << " ramps " << w.rampEdgeCount << " branches " << w.branchCells
                          << " turns " << w.turnCells << " deadEnds " << w.deadEnds << "\n";
        }
    }
    std::cout << "seeds tested: 3000, stat failures: " << statBad << ", walk failures: " << walkBad
              << "\nmin corridors=" << minCorridors << " min ramps=" << minRamps
              << " min branches=" << minBranches << " min turns=" << minTurns
              << " min deadEnds=" << minDeadEnds << "\n";
    return (statBad == 0 && walkBad == 0) ? 0 : 1;
}
