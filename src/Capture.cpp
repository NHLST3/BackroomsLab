#include "Capture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>

namespace Capture
{
namespace
{
glm::vec3 eyeAt(const World& w, int cell)
{
    glm::vec2 c = w.cellCenter(cell);
    return glm::vec3(c.x, w.cellFloor(cell) + w.eyeHeight, c.y);
}

float yawTo(const glm::vec2& from, const glm::vec2& to)
{
    glm::vec2 d = to - from;
    return glm::degrees(std::atan2(d.y, d.x));
}

float yawAlong(int dir)
{
    return glm::degrees(std::atan2(static_cast<float>(World::DZ[dir]),
                                   static_cast<float>(World::DX[dir])));
}

int bestOpenDir(const World& w, int cell)
{
    int best = -1;
    int bestRun = -1;
    for (int d : w.openDirs(cell))
    {
        int run = w.straightRun(cell, d);
        if (run > bestRun)
        {
            bestRun = run;
            best = d;
        }
    }
    return best;
}

bool hasActiveFixture(const World& w, int cell)
{
    for (const Fixture& f : w.fixtures)
    {
        if (f.cell == cell && f.kind != FixtureKind::Dead)
            return true;
    }
    return false;
}

int cellDistance(const World& w, int a, int b)
{
    int ax = a % w.W, az = a / w.W;
    int bx = b % w.W, bz = b / w.W;
    return std::abs(ax - bx) + std::abs(az - bz);
}
} // namespace

std::vector<View> plan(const World& w)
{
    std::vector<View> views;
    auto add = [&](const char* name, const glm::vec3& eye, float yaw, float pitch, float time,
                   const char* note) {
        View v;
        v.name = name;
        v.eye = eye;
        v.yaw = yaw;
        v.pitch = pitch;
        v.time = time;
        v.note = note;
        views.push_back(v);
    };

    // 01 - Starting corridor, looking along the longest open direction.
    add("01_start_corridor", eyeAt(w, w.startCell), w.startYaw(), -2.0f, 1.7f,
        "Start cell: longest corridor, stable fluorescent light and HUD.");

    // Collect all ramp edges (open edges whose two cells have different floors).
    struct RampEdge
    {
        int a;
        int b;
    };
    std::vector<RampEdge> ramps;
    for (int j = 0; j < w.H; ++j)
    {
        for (int i = 0; i < w.W; ++i)
        {
            int a = w.cellIndex(i, j);
            if (w.isOpen(i, j, World::DIR_E) && i + 1 < w.W)
            {
                int b = w.cellIndex(i + 1, j);
                if (w.cells[a].level != w.cells[b].level)
                    ramps.push_back({a, b});
            }
            if (w.isOpen(i, j, World::DIR_S) && j + 1 < w.H)
            {
                int b = w.cellIndex(i, j + 1);
                if (w.cells[a].level != w.cells[b].level)
                    ramps.push_back({a, b});
            }
        }
    }
    std::sort(ramps.begin(), ramps.end(), [&](const RampEdge& x, const RampEdge& y) {
        int sx = (hasActiveFixture(w, x.a) ? 1 : 0) + (hasActiveFixture(w, x.b) ? 1 : 0);
        int sy = (hasActiveFixture(w, y.a) ? 1 : 0) + (hasActiveFixture(w, y.b) ? 1 : 0);
        if (sx != sy)
            return sx > sy;
        return cellDistance(w, x.a, w.startCell) + cellDistance(w, x.b, w.startCell) <
               cellDistance(w, y.a, w.startCell) + cellDistance(w, y.b, w.startCell);
    });

    auto rampView = [&](const RampEdge& e, bool lookDown, const char* name, float time, const char* note) {
        bool aHigh = w.cells[e.a].level > w.cells[e.b].level;
        int high = aHigh ? e.a : e.b;
        int low = aHigh ? e.b : e.a;
        int from = lookDown ? high : low;
        int to = lookDown ? low : high;
        glm::vec2 cf = w.cellCenter(from);
        glm::vec2 ct = w.cellCenter(to);
        glm::vec2 dir = ct - cf;
        float dirLen = glm::length(dir);
        if (dirLen > 0.001f)
            dir /= dirLen;
        // Stand close to the connector (but still on the flat cell floor) so
        // the ramp fills more of the frame.
        glm::vec2 eyeXZ = cf + dir * 0.82f;
        float eyeY = w.floorAt(eyeXZ.x, eyeXZ.y) + w.eyeHeight;
        add(name, glm::vec3(eyeXZ.x, eyeY, eyeXZ.y), yawTo(eyeXZ, ct),
            lookDown ? -12.0f : 12.0f, time, note);
    };

    if (!ramps.empty())
    {
        rampView(ramps[0], true, "02_ramp_down", 2.3f,
                 "Slope: looking down from the higher plateau at a ramp connector.");
        rampView(ramps.size() > 1 ? ramps[1] : ramps[0], false, "03_ramp_up", 2.9f,
                 "Slope: looking up from the lower floor towards the raised plateau.");
    }

    // Junction / branch: prefer a cell of degree >= 3 next to a stable light.
    auto stableFixtureAt = [&](int cell) {
        for (const Fixture& f : w.fixtures)
        {
            if (f.cell == cell && f.kind == FixtureKind::Stable)
                return true;
        }
        return false;
    };
    auto stableNeighborDir = [&](int cell) {
        int bestDir = -1;
        int bestRun = -1;
        for (int d : w.openDirs(cell))
        {
            int nx = cell % w.W + World::DX[d];
            int nz = cell / w.W + World::DZ[d];
            if (nx < 0 || nz < 0 || nx >= w.W || nz >= w.H)
                continue;
            if (!stableFixtureAt(w.cellIndex(nx, nz)))
                continue;
            int run = w.straightRun(cell, d);
            if (run > bestRun)
            {
                bestRun = run;
                bestDir = d;
            }
        }
        return bestDir;
    };
    int junction = -1;
    int junctionScore = -10000;
    for (int idx = 0; idx < w.W * w.H; ++idx)
    {
        int deg = w.openDegree(idx);
        if (deg < 2)
            continue;
        int score = deg * 10 + (stableFixtureAt(idx) ? 12 : 0) +
                    (stableNeighborDir(idx) >= 0 ? 8 : 0) - (idx == w.startCell ? 5 : 0) -
                    (idx == w.doorCell ? 6 : 0);
        if (score > junctionScore)
        {
            junctionScore = score;
            junction = idx;
        }
    }
    if (junction >= 0)
    {
        float yaw;
        int lightDir = stableNeighborDir(junction);
        std::vector<int> dirs = w.openDirs(junction);
        int bestA = -1, bestB = -1, bestRun = -1;
        if (lightDir >= 0)
        {
            // Diagonal between the lit branch and the best perpendicular
            // branch: hits the convex corner that reveals both openings.
            for (int d : dirs)
            {
                if (World::DX[d] * World::DX[lightDir] + World::DZ[d] * World::DZ[lightDir] != 0)
                    continue;
                int run = w.straightRun(junction, d);
                if (run > bestRun)
                {
                    bestRun = run;
                    bestA = lightDir;
                    bestB = d;
                }
            }
            if (bestA < 0)
                bestA = lightDir;
        }
        else
        {
            for (size_t a = 0; a < dirs.size(); ++a)
            {
                for (size_t b = a + 1; b < dirs.size(); ++b)
                {
                    if (World::DX[dirs[a]] * World::DX[dirs[b]] + World::DZ[dirs[a]] * World::DZ[dirs[b]] != 0)
                        continue;
                    int run = w.straightRun(junction, dirs[a]) + w.straightRun(junction, dirs[b]);
                    if (run > bestRun)
                    {
                        bestRun = run;
                        bestA = dirs[a];
                        bestB = dirs[b];
                    }
                }
            }
        }
        if (bestB >= 0)
        {
            yaw = glm::degrees(std::atan2(static_cast<float>(World::DZ[bestA] + World::DZ[bestB]),
                                          static_cast<float>(World::DX[bestA] + World::DX[bestB])));
        }
        else if (bestA >= 0)
        {
            yaw = yawAlong(bestA);
        }
        else
        {
            yaw = yawAlong(bestOpenDir(w, junction));
        }
        add("04_junction_branch", eyeAt(w, junction), yaw, -3.0f, 3.3f,
            "Junction: a branching intersection, looking along the branch towards a stable light.");
    }

    // Darkest cell: farthest from any working light.
    {
        int darkCell = -1;
        float bestMin = -1.0f;
        for (int idx = 0; idx < w.W * w.H; ++idx)
        {
            if (idx == w.startCell || idx == w.doorCell || w.openDegree(idx) == 0)
                continue;
            float minD = std::numeric_limits<float>::max();
            for (const Fixture& f : w.fixtures)
            {
                if (f.kind == FixtureKind::Dead)
                    continue;
                glm::vec2 a = w.cellCenter(idx);
                glm::vec2 b = w.cellCenter(f.cell);
                minD = std::min(minD, glm::length(a - b));
            }
            if (minD > bestMin)
            {
                bestMin = minD;
                darkCell = idx;
            }
        }
        if (darkCell >= 0)
        {
            // Face along the open side that points most directly towards the
            // nearest working fixture, so a weak light glows at the end of the
            // dark corridor instead of looking purely black.
            glm::vec2 here = w.cellCenter(darkCell);
            glm::vec2 nearest = here;
            float nearestDist = std::numeric_limits<float>::max();
            for (const Fixture& f : w.fixtures)
            {
                if (f.kind == FixtureKind::Dead)
                    continue;
                glm::vec2 fc = w.cellCenter(f.cell);
                float d2 = glm::length(fc - here);
                if (d2 < nearestDist)
                {
                    nearestDist = d2;
                    nearest = fc;
                }
            }
            glm::vec2 toLight = nearest - here;
            int chosenDir = bestOpenDir(w, darkCell);
            float bestDot = -1e9f;
            if (glm::length(toLight) > 0.01f)
            {
                toLight = glm::normalize(toLight);
                for (int d : w.openDirs(darkCell))
                {
                    float dot = static_cast<float>(World::DX[d]) * toLight.x +
                                static_cast<float>(World::DZ[d]) * toLight.y;
                    if (dot > bestDot)
                    {
                        bestDot = dot;
                        chosenDir = d;
                    }
                }
            }
            add("05_dark_corridor", eyeAt(w, darkCell), yawAlong(chosenDir), 0.0f, 5.1f,
                "Dark corridor: farthest cell from a working light, looking towards a faint source in the fog.");
        }
    }

    // Fixture close-up: stand in an adjacent cell and look at a stable panel.
    {
        int targetCell = -1;
        for (const Fixture& f : w.fixtures)
        {
            if (f.kind == FixtureKind::Stable && f.cell != w.doorCell)
            {
                targetCell = f.cell;
                if (hasActiveFixture(w, f.cell))
                    break;
            }
        }
        if (targetCell >= 0)
        {
            const Fixture* target = nullptr;
            for (const Fixture& f : w.fixtures)
            {
                if (f.cell == targetCell && f.kind == FixtureKind::Stable)
                {
                    target = &f;
                    break;
                }
            }
            int fromCell = -1;
            int openDir = -1;
            int fromX = targetCell % w.W, fromZ = targetCell / w.W;
            for (int d : w.openDirs(targetCell))
            {
                int nx = fromX + World::DX[d];
                int nz = fromZ + World::DZ[d];
                if (nx >= 0 && nz >= 0 && nx < w.W && nz < w.H)
                {
                    fromCell = w.cellIndex(nx, nz);
                    openDir = d;
                    break;
                }
            }
            if (fromCell >= 0 && target)
            {
                glm::vec2 a = w.cellCenter(fromCell);
                glm::vec2 b = w.cellCenter(targetCell);
                float yaw = yawTo(a, b);
                float dist = glm::length(b - a);
                float pitch = glm::degrees(std::atan2(target->pos.y - eyeAt(w, fromCell).y, dist));
                add("06_fluorescent_light", eyeAt(w, fromCell), yaw, pitch, 3.7f,
                    "Fluorescent fixture: visible panel and its matching point light source.");
            }
            else
            {
                add("06_fluorescent_light", eyeAt(w, targetCell), yawAlong(bestOpenDir(w, targetCell)), 45.0f,
                    3.7f, "Fluorescent fixture seen from below.");
            }
            (void)openDir;
        }
    }

    // Red door at the dead end, seen from the adjacent corridor.
    {
        std::vector<int> dirs = w.openDirs(w.doorCell);
        if (!dirs.empty())
        {
            int d = dirs[0];
            int nx = w.doorCell % w.W + World::DX[d];
            int nz = w.doorCell / w.W + World::DZ[d];
            if (nx >= 0 && nz >= 0 && nx < w.W && nz < w.H)
            {
                int fromCell = w.cellIndex(nx, nz);
                glm::vec2 a = w.cellCenter(fromCell);
                glm::vec2 b = w.cellCenter(w.doorCell);
                add("07_red_exit_door", eyeAt(w, fromCell), yawTo(a, b), 0.0f, 6.0f,
                    "Dead end: red EXIT door and its dim red sign light.");
            }
        }
    }

    // A long straight corridor somewhere other than the start cell.
    {
        int bestCell = -1;
        int bestDir = -1;
        int bestRun = -1;
        for (int idx = 0; idx < w.W * w.H; ++idx)
        {
            if (idx == w.startCell)
                continue;
            for (int d : w.openDirs(idx))
            {
                int run = w.straightRun(idx, d);
                if (run > bestRun)
                {
                    bestRun = run;
                    bestCell = idx;
                    bestDir = d;
                }
            }
        }
        if (bestCell >= 0)
        {
            add("08_long_corridor", eyeAt(w, bestCell), yawAlong(bestDir), -1.5f, 4.4f,
                "Long corridor: wall/carpet procedural textures and linear fog perspective.");
        }
    }

    return views;
}

bool writeBMP(const std::string& path, int width, int height,
              const std::vector<unsigned char>& rgb)
{
    if (width <= 0 || height <= 0 || rgb.size() < static_cast<size_t>(width) * height * 3)
        return false;
    std::ofstream out(path, std::ios::binary);
    if (!out)
        return false;

    const int rowSize = (width * 3 + 3) & ~3;
    const uint32_t pixelBytes = static_cast<uint32_t>(rowSize) * static_cast<uint32_t>(height);

    auto u16 = [&](uint16_t v) {
        out.put(static_cast<char>(v & 0xFF));
        out.put(static_cast<char>((v >> 8) & 0xFF));
    };
    auto u32 = [&](uint32_t v) {
        out.put(static_cast<char>(v & 0xFF));
        out.put(static_cast<char>((v >> 8) & 0xFF));
        out.put(static_cast<char>((v >> 16) & 0xFF));
        out.put(static_cast<char>((v >> 24) & 0xFF));
    };

    out.put('B');
    out.put('M');
    u32(54 + pixelBytes);
    u16(0);
    u16(0);
    u32(54);
    u32(40);
    u32(static_cast<uint32_t>(width));
    u32(static_cast<uint32_t>(height));
    u16(1);
    u16(24);
    u32(0);
    u32(pixelBytes);
    u32(0);
    u32(0);
    u32(0);
    u32(0);

    std::vector<unsigned char> row(rowSize, 0);
    for (int y = 0; y < height; ++y)
    {
        const unsigned char* src = &rgb[static_cast<size_t>(y) * width * 3];
        for (int x = 0; x < width; ++x)
        {
            row[x * 3 + 0] = src[x * 3 + 2];
            row[x * 3 + 1] = src[x * 3 + 1];
            row[x * 3 + 2] = src[x * 3 + 0];
        }
        out.write(reinterpret_cast<const char*>(row.data()), rowSize);
    }
    return static_cast<bool>(out);
}
} // namespace Capture
