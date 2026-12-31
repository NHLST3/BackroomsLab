#include "Procedural.h"

#include "World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace Procedural
{
namespace
{
inline uint32_t hashU(int x, int y, uint32_t seed)
{
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float hashF(int x, int y, uint32_t seed)
{
    return static_cast<float>(hashU(x, y, seed) & 0xFFFFFFu) / 16777216.0f;
}

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

inline float smoothCurve(float t) { return t * t * (3.0f - 2.0f * t); }

inline float smoothstep(float e0, float e1, float x)
{
    float t = clamp01((x - e0) / std::max(e1 - e0, 1e-6f));
    return t * t * (3.0f - 2.0f * t);
}

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

// Tileable value noise. x/y are in lattice units; px/py are the periods.
inline float valueNoise(float x, float y, int px, int py, uint32_t seed)
{
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float tx = x - xi;
    float ty = y - yi;
    int x0 = ((xi % px) + px) % px;
    int x1 = (x0 + 1) % px;
    int y0 = ((yi % py) + py) % py;
    int y1 = (y0 + 1) % py;
    float a = hashF(x0, y0, seed);
    float b = hashF(x1, y0, seed);
    float c = hashF(x0, y1, seed);
    float d = hashF(x1, y1, seed);
    float sx = smoothCurve(tx);
    float sy = smoothCurve(ty);
    return lerp(lerp(a, b, sx), lerp(c, d, sx), sy);
}

// Tileable fractal noise in [0,1], u/v in [0,1).
inline float fbm(float u, float v, int basePeriod, int octaves, uint32_t seed)
{
    float sum = 0.0f;
    float amp = 1.0f;
    float norm = 0.0f;
    int period = basePeriod;
    for (int o = 0; o < octaves; ++o)
    {
        sum += amp * valueNoise(u * period, v * period, period, period, seed + static_cast<uint32_t>(o) * 131u);
        norm += amp;
        amp *= 0.5f;
        period *= 2;
    }
    return sum / norm;
}

inline float fract(float v) { return v - std::floor(v); }

inline void putOpaque(Image& img, int x, int y, unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255)
{
    if (x < 0 || y < 0 || x >= img.width || y >= img.height)
        return;
    size_t i = (static_cast<size_t>(y) * img.width + x) * 4;
    img.rgba[i + 0] = r;
    img.rgba[i + 1] = g;
    img.rgba[i + 2] = b;
    img.rgba[i + 3] = a;
}

inline void blendPixel(Image& img, int x, int y, unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    if (x < 0 || y < 0 || x >= img.width || y >= img.height || a == 0)
        return;
    size_t i = (static_cast<size_t>(y) * img.width + x) * 4;
    float sa = a / 255.0f;
    float da = img.rgba[i + 3] / 255.0f;
    float oa = sa + da * (1.0f - sa);
    if (oa <= 1e-6f)
        return;
    for (int c = 0; c < 3; ++c)
    {
        float src = (c == 0 ? r : (c == 1 ? g : b)) / 255.0f;
        float dst = img.rgba[i + c] / 255.0f;
        img.rgba[i + c] = static_cast<unsigned char>(clamp01((src * sa + dst * da * (1.0f - sa)) / oa) * 255.0f + 0.5f);
    }
    img.rgba[i + 3] = static_cast<unsigned char>(clamp01(oa) * 255.0f + 0.5f);
}

std::vector<unsigned char> filled(int w, int h, unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255)
{
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 4);
    for (int i = 0; i < w * h; ++i)
    {
        px[i * 4 + 0] = r;
        px[i * 4 + 1] = g;
        px[i * 4 + 2] = b;
        px[i * 4 + 3] = a;
    }
    return px;
}

inline void writeRGB(Image& img, int x, int y, const glm::vec3& c)
{
    putOpaque(img, x, y,
              static_cast<unsigned char>(clamp01(c.r) * 255.0f + 0.5f),
              static_cast<unsigned char>(clamp01(c.g) * 255.0f + 0.5f),
              static_cast<unsigned char>(clamp01(c.b) * 255.0f + 0.5f));
}

const std::array<const char*, 7>& glyph(char c)
{
    static const std::unordered_map<char, std::array<const char*, 7>> font = {
        {'0', {"01110", "10001", "10011", "10101", "11001", "10001", "01110"}},
        {'1', {"00100", "01100", "00100", "00100", "00100", "00100", "01110"}},
        {'2', {"01110", "10001", "00001", "00010", "00100", "01000", "11111"}},
        {'3', {"11110", "00001", "00001", "01110", "00001", "00001", "11110"}},
        {'4', {"00010", "00110", "01010", "10010", "11111", "00010", "00010"}},
        {'5', {"11111", "10000", "10000", "11110", "00001", "00001", "11110"}},
        {'6', {"01110", "10000", "10000", "11110", "10001", "10001", "01110"}},
        {'7', {"11111", "00001", "00010", "00100", "01000", "01000", "01000"}},
        {'8', {"01110", "10001", "10001", "01110", "10001", "10001", "01110"}},
        {'9', {"01110", "10001", "10001", "01111", "00001", "00001", "01110"}},
        {'A', {"01110", "10001", "10001", "11111", "10001", "10001", "10001"}},
        {'B', {"11110", "10001", "10001", "11110", "10001", "10001", "11110"}},
        {'C', {"01110", "10001", "10000", "10000", "10000", "10001", "01110"}},
        {'D', {"11110", "10001", "10001", "10001", "10001", "10001", "11110"}},
        {'E', {"11111", "10000", "10000", "11110", "10000", "10000", "11111"}},
        {'F', {"11111", "10000", "10000", "11110", "10000", "10000", "10000"}},
        {'G', {"01110", "10001", "10000", "10111", "10001", "10001", "01110"}},
        {'H', {"10001", "10001", "10001", "11111", "10001", "10001", "10001"}},
        {'I', {"01110", "00100", "00100", "00100", "00100", "00100", "01110"}},
        {'J', {"00111", "00010", "00010", "00010", "00010", "10010", "01100"}},
        {'K', {"10001", "10010", "10100", "11000", "10100", "10010", "10001"}},
        {'L', {"10000", "10000", "10000", "10000", "10000", "10000", "11111"}},
        {'M', {"10001", "11011", "10101", "10101", "10001", "10001", "10001"}},
        {'N', {"10001", "11001", "10101", "10011", "10001", "10001", "10001"}},
        {'O', {"01110", "10001", "10001", "10001", "10001", "10001", "01110"}},
        {'P', {"11110", "10001", "10001", "11110", "10000", "10000", "10000"}},
        {'Q', {"01110", "10001", "10001", "10001", "10101", "10010", "01101"}},
        {'R', {"11110", "10001", "10001", "11110", "10100", "10010", "10001"}},
        {'S', {"01111", "10000", "10000", "01110", "00001", "00001", "11110"}},
        {'T', {"11111", "00100", "00100", "00100", "00100", "00100", "00100"}},
        {'U', {"10001", "10001", "10001", "10001", "10001", "10001", "01110"}},
        {'V', {"10001", "10001", "10001", "10001", "10001", "01010", "00100"}},
        {'W', {"10001", "10001", "10001", "10101", "10101", "10101", "01010"}},
        {'X', {"10001", "10001", "01010", "00100", "01010", "10001", "10001"}},
        {'Y', {"10001", "10001", "01010", "00100", "00100", "00100", "00100"}},
        {'Z', {"11111", "00001", "00010", "00100", "01000", "10000", "11111"}},
        {'.', {"00000", "00000", "00000", "00000", "00000", "00110", "00110"}},
        {':', {"00000", "00110", "00110", "00000", "00110", "00110", "00000"}},
        {'-', {"00000", "00000", "00000", "11111", "00000", "00000", "00000"}},
        {'+', {"00000", "00100", "00100", "11111", "00100", "00100", "00000"}},
        {'/', {"00001", "00010", "00010", "00100", "01000", "01000", "10000"}},
        {'|', {"00100", "00100", "00100", "00100", "00100", "00100", "00100"}},
        {'(', {"00010", "00100", "01000", "01000", "01000", "00100", "00010"}},
        {')', {"01000", "00100", "00010", "00010", "00010", "00100", "01000"}},
        {'!', {"00100", "00100", "00100", "00100", "00100", "00000", "00100"}},
    };
    static const std::array<const char*, 7> blank = {"00000", "00000", "00000", "00000", "00000", "00000", "00000"};
    auto it = font.find(c);
    return it == font.end() ? blank : it->second;
}

struct MapXf
{
    float margin;
    float sx;
    float sy;
    MapXf(const World& w, int size)
    {
        margin = 6.0f;
        float inner = static_cast<float>(size) - margin * 2.0f;
        sx = inner / (w.W * w.pitch);
        sy = inner / (w.H * w.pitch);
    }
    glm::vec2 toPx(const World& w, float x, float z) const
    {
        return glm::vec2(margin + (x + w.pitch * 0.5f) * sx,
                         margin + (z + w.pitch * 0.5f) * sy);
    }
};

void fillRectOpaque(Image& img, int x0, int y0, int x1, int y1, unsigned char r, unsigned char g, unsigned char b)
{
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(img.width - 1, x1);
    y1 = std::min(img.height - 1, y1);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            putOpaque(img, x, y, r, g, b);
}

float edge(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
{
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

void fillTriangle(Image& img, glm::vec2 a, glm::vec2 b, glm::vec2 c,
                  unsigned char r, unsigned char g, unsigned char bl, unsigned char al)
{
    int minx = static_cast<int>(std::floor(std::min({a.x, b.x, c.x})));
    int maxx = static_cast<int>(std::ceil(std::max({a.x, b.x, c.x})));
    int miny = static_cast<int>(std::floor(std::min({a.y, b.y, c.y})));
    int maxy = static_cast<int>(std::ceil(std::max({a.y, b.y, c.y})));
    minx = std::max(minx, 0);
    miny = std::max(miny, 0);
    maxx = std::min(maxx, img.width - 1);
    maxy = std::min(maxy, img.height - 1);
    float area = edge(a, b, c);
    if (std::fabs(area) < 1e-6f)
        return;
    for (int y = miny; y <= maxy; ++y)
    {
        for (int x = minx; x <= maxx; ++x)
        {
            glm::vec2 p(x + 0.5f, y + 0.5f);
            float w0 = edge(b, c, p);
            float w1 = edge(c, a, p);
            float w2 = edge(a, b, p);
            bool inside = (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) ||
                          (w0 <= 0.0f && w1 <= 0.0f && w2 <= 0.0f);
            if (inside)
                blendPixel(img, x, y, r, g, bl, al);
        }
    }
}

void rectOutline(Image& img, int x0, int y0, int x1, int y1, int thickness,
                 unsigned char r, unsigned char g, unsigned char b)
{
    for (int t = 0; t < thickness; ++t)
    {
        for (int x = x0 + t; x <= x1 - t; ++x)
        {
            putOpaque(img, x, y0 + t, r, g, b);
            putOpaque(img, x, y1 - t, r, g, b);
        }
        for (int y = y0 + t; y <= y1 - t; ++y)
        {
            putOpaque(img, x0 + t, y, r, g, b);
            putOpaque(img, x1 - t, y, r, g, b);
        }
    }
}

} // namespace

Image wallpaper(int size)
{
    Image img{size, size, std::vector<unsigned char>(static_cast<size_t>(size) * size * 4)};
    const uint32_t seed = 0xA11CEu;
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float u = (x + 0.5f) / size;
            float v = (y + 0.5f) / size;

            // Vertical stripes: 9 per tile, alternating two tones.
            float sp = u * 9.0f;
            float sid = std::floor(sp);
            float f = sp - sid;
            float tone = (static_cast<int>(sid) % 2 == 0) ? 1.0f : 0.93f;
            float edgeTone = smoothstep(0.0f, 0.10f, f) * (1.0f - smoothstep(0.90f, 1.0f, f));
            tone *= 0.94f + 0.06f * edgeTone;

            float grime = fbm(u, v, 6, 4, seed);
            float fine = fbm(u, v, 64, 2, seed + 7u);
            float stain = smoothstep(0.60f, 0.78f, fbm(u + 0.37f, v + 0.21f, 4, 3, seed + 19u));
            float streak = smoothstep(0.70f, 0.86f, valueNoise(u * 48.0f, v * 3.0f, 48, 3, seed + 41u));
            float seamDist = std::min(v, 1.0f - v);
            float seam = smoothstep(0.0f, 0.014f, seamDist);

            glm::vec3 base(0.80f, 0.72f, 0.43f);
            float shade = tone * (0.80f + 0.30f * grime) * (0.94f + 0.10f * fine);
            glm::vec3 col = base * shade;
            col = glm::mix(col, glm::vec3(0.40f, 0.33f, 0.19f), stain * 0.55f);
            col = glm::mix(col, glm::vec3(0.33f, 0.28f, 0.16f), streak * 0.30f);
            col *= (1.0f - 0.25f * (1.0f - seam));
            writeRGB(img, x, y, col);
        }
    }
    return img;
}

Image carpet(int size)
{
    Image img{size, size, std::vector<unsigned char>(static_cast<size_t>(size) * size * 4)};
    const uint32_t seed = 0xCA9E7u;
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float u = (x + 0.5f) / size;
            float v = (y + 0.5f) / size;
            float large = fbm(u, v, 4, 4, seed);
            float fine = fbm(u, v, 128, 2, seed + 5u);
            float fiber = valueNoise(u * 160.0f, v * 160.0f, 160, 160, seed + 17u);
            float stain = smoothstep(0.55f, 0.78f, fbm(u + 0.13f, v + 0.41f, 3, 4, seed + 11u));

            glm::vec3 base(0.36f, 0.30f, 0.17f);
            float shade = (0.62f + 0.55f * fine) * (0.80f + 0.30f * large) * (0.90f + 0.15f * fiber);
            glm::vec3 col = base * shade;
            col = glm::mix(col, glm::vec3(0.14f, 0.13f, 0.08f), stain * 0.55f);
            writeRGB(img, x, y, col);
        }
    }
    return img;
}

Image ceiling(int size)
{
    Image img{size, size, std::vector<unsigned char>(static_cast<size_t>(size) * size * 4)};
    const uint32_t seed = 0xC311Fu;
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float u = (x + 0.5f) / size;
            float v = (y + 0.5f) / size;
            float fu = fract(u * 2.0f);
            float fv = fract(v * 2.0f);
            float eu = std::min(fu, 1.0f - fu);
            float ev = std::min(fv, 1.0f - fv);
            float line = 1.0f - smoothstep(0.0f, 0.035f, std::min(eu, ev));
            float speck = fbm(u, v, 96, 2, seed);
            float large = fbm(u, v, 5, 3, seed + 3u);
            float stain = smoothstep(0.64f, 0.82f, fbm(u + 0.2f, v + 0.4f, 3, 3, seed + 9u));

            glm::vec3 base(0.64f, 0.60f, 0.44f);
            glm::vec3 col = base * (0.86f + 0.20f * speck) * (0.90f + 0.15f * large);
            col = glm::mix(col, glm::vec3(0.39f, 0.34f, 0.20f), stain * 0.45f);
            col *= (1.0f - 0.55f * line);
            writeRGB(img, x, y, col);
        }
    }
    return img;
}

Image lightPanel(int size)
{
    Image img{size, size, std::vector<unsigned char>(static_cast<size_t>(size) * size * 4)};
    const uint32_t seed = 0x1157u;
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float u = (x + 0.5f) / size;
            float v = (y + 0.5f) / size;
            float n = fbm(u, v, 16, 2, seed);
            float fu = fract(u * 16.0f) - 0.5f;
            float fv = fract(v * 8.0f) - 0.5f;
            float dot = 1.0f - smoothstep(0.18f, 0.32f, std::sqrt(fu * fu + fv * fv));
            float edge = 1.0f - 0.22f * smoothstep(0.34f, 0.5f, std::max(std::fabs(u - 0.5f), std::fabs(v - 0.5f)));
            glm::vec3 base(1.0f, 0.97f, 0.86f);
            glm::vec3 col = base * (0.92f + 0.08f * n) * (1.0f - 0.16f * dot) * edge;
            writeRGB(img, x, y, col);
        }
    }
    return img;
}

Image door(int width, int height)
{
    Image img{width, height, std::vector<unsigned char>(static_cast<size_t>(width) * height * 4)};
    const uint32_t seed = 0xD00Fu;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            float u = (x + 0.5f) / width;
            float v = (y + 0.5f) / height;
            float grain = fbm(u, v, 3, 4, seed);
            float vertical = valueNoise(u * 90.0f, v * 5.0f, 90, 5, seed + 3u);
            glm::vec3 wood(0.34f, 0.06f, 0.045f);
            glm::vec3 col = wood * ((0.78f + 0.30f * grain) * (0.90f + 0.15f * vertical));

            auto panel = [&](float u0, float u1, float v0, float v1) {
                if (u <= u0 || u >= u1 || v <= v0 || v >= v1)
                    return;
                float e = std::min(std::min(u - u0, u1 - u), std::min(v - v0, v1 - v));
                float bevel = 1.0f - smoothstep(0.0f, 0.022f, e);
                col *= (1.0f - 0.45f * bevel);
                float inner = smoothstep(0.03f, 0.075f, e);
                col *= 0.86f + 0.14f * inner;
            };
            panel(0.14f, 0.86f, 0.07f, 0.45f);
            panel(0.14f, 0.86f, 0.55f, 0.93f);

            // Brass-ish handle.
            float hx = u - 0.85f;
            float hy = (v - 0.52f) * static_cast<float>(height) / width;
            float hd = std::sqrt(hx * hx + hy * hy);
            if (hd < 0.035f)
            {
                float shine = 1.0f - smoothstep(0.0f, 0.035f, hd);
                col = glm::mix(glm::vec3(0.12f, 0.09f, 0.04f), glm::vec3(0.72f, 0.58f, 0.28f), shine);
            }

            // Dark outer frame and grime towards the floor.
            float fe = std::min(std::min(u, 1.0f - u), std::min(v, 1.0f - v));
            col *= 0.55f + 0.45f * smoothstep(0.0f, 0.03f, fe);
            col *= 1.0f - 0.20f * smoothstep(0.75f, 1.0f, v);
            writeRGB(img, x, y, col);
        }
    }
    return img;
}

Image exitSign()
{
    Image img{256, 96, filled(256, 96, 9, 6, 6)};
    rectOutline(img, 2, 2, 253, 93, 4, 150, 22, 16);
    // 4 glyphs * 5 columns + 3 gaps, scaled by 8 -> 184 x 56 px.
    drawText(img, 36, 20, "EXIT", 8, 255, 46, 32);
    return img;
}

Image white()
{
    Image img{1, 1, filled(1, 1, 255, 255, 255)};
    return img;
}

Image vignette(int size)
{
    Image img{size, size, filled(size, size, 0, 0, 0, 0)};
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float nx = ((x + 0.5f) / size - 0.5f) * 2.0f;
            float ny = ((y + 0.5f) / size - 0.5f) * 2.0f;
            float r = std::sqrt(nx * nx + ny * ny) / 1.41421356f;
            float a = smoothstep(0.45f, 1.0f, r) * 0.72f;
            putOpaque(img, x, y, 0, 0, 0, static_cast<unsigned char>(a * 255.0f + 0.5f));
        }
    }
    return img;
}

void drawText(Image& img, int x, int y, const std::string& value, int scale,
              unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    int cx = x;
    for (char ch : value)
    {
        if (ch == '\n')
            continue;
        const auto& rows = glyph(ch);
        for (int row = 0; row < 7; ++row)
        {
            for (int col = 0; col < 5; ++col)
            {
                if (rows[row][col] != '1')
                    continue;
                for (int sy = 0; sy < scale; ++sy)
                    for (int sx = 0; sx < scale; ++sx)
                        blendPixel(img, cx + col * scale + sx, y + row * scale + sy, r, g, b, a);
            }
        }
        cx += 6 * scale;
    }
}

Image text(const std::string& value, int scale)
{
    size_t maxLen = 0;
    size_t curLen = 0;
    int lines = 1;
    for (char ch : value)
    {
        if (ch == '\n')
        {
            ++lines;
            maxLen = std::max(maxLen, curLen);
            curLen = 0;
        }
        else
        {
            ++curLen;
        }
    }
    maxLen = std::max(maxLen, curLen);
    int w = static_cast<int>(maxLen * 6 * scale) + 4;
    int h = lines * 7 * scale + (lines - 1) * 2 * scale + 4;
    // RGB is filled with the text colour even where alpha is zero so that
    // bilinear filtering does not create dark fringes around glyphs.
    Image img{w, h, filled(w, h, 240, 232, 200, 0)};
    int line = 0;
    int cx = 2;
    int cy = 2;
    for (char ch : value)
    {
        if (ch == '\n')
        {
            ++line;
            cx = 2;
            cy = 2 + line * (9 * scale);
            continue;
        }
        const auto& rows = glyph(ch);
        for (int row = 0; row < 7; ++row)
        {
            for (int col = 0; col < 5; ++col)
            {
                if (rows[row][col] != '1')
                    continue;
                for (int sy = 0; sy < scale; ++sy)
                    for (int sx = 0; sx < scale; ++sx)
                        putOpaque(img, cx + col * scale + sx, cy + row * scale + sy, 240, 232, 200, 255);
            }
        }
        cx += 6 * scale;
    }
    return img;
}

Image minimapBase(const World& world, int size)
{
    Image img{size, size, filled(size, size, 18, 18, 21)};
    MapXf xf(world, size);
    const float hc = world.corridor * 0.5f;

    auto levelColor = [](int level, unsigned char& r, unsigned char& g, unsigned char& b) {
        if (level <= 0)
        {
            r = 112;
            g = 99;
            b = 64;
        }
        else if (level == 1)
        {
            r = 134;
            g = 116;
            b = 72;
        }
        else
        {
            r = 156;
            g = 134;
            b = 82;
        }
    };

    auto fillWorldRect = [&](float x0, float x1, float z0, float z1, int level) {
        glm::vec2 a = xf.toPx(world, x0, z0);
        glm::vec2 b = xf.toPx(world, x1, z1);
        unsigned char r, g, bl;
        levelColor(level, r, g, bl);
        fillRectOpaque(img, static_cast<int>(std::floor(a.x + 0.5f)), static_cast<int>(std::floor(a.y + 0.5f)),
                       static_cast<int>(std::floor(b.x + 0.5f)) - 1, static_cast<int>(std::floor(b.y + 0.5f)) - 1, r, g, bl);
    };

    for (int j = 0; j < world.H; ++j)
    {
        for (int i = 0; i < world.W; ++i)
        {
            int idx = world.cellIndex(i, j);
            glm::vec2 c = world.cellCenter(i, j);
            fillWorldRect(c.x - hc, c.x + hc, c.y - hc, c.y + hc, world.cells[idx].level);
        }
    }
    for (int j = 0; j < world.H; ++j)
    {
        for (int i = 0; i < world.W; ++i)
        {
            int idx = world.cellIndex(i, j);
            glm::vec2 c = world.cellCenter(i, j);
            if (world.isOpen(i, j, World::DIR_E) && i + 1 < world.W)
            {
                int b = world.cellIndex(i + 1, j);
                int level = (world.cells[idx].level + world.cells[b].level) / 2;
                fillWorldRect(c.x + hc, c.x + world.pitch - hc, c.y - hc, c.y + hc, level);
            }
            if (world.isOpen(i, j, World::DIR_S) && j + 1 < world.H)
            {
                int b = world.cellIndex(i, j + 1);
                int level = (world.cells[idx].level + world.cells[b].level) / 2;
                fillWorldRect(c.x - hc, c.x + hc, c.y + hc, c.y + world.pitch - hc, level);
            }
        }
    }

    // Wall / map border.
    rectOutline(img, 1, 1, size - 2, size - 2, 2, 150, 132, 82);

    // Fixture dots.
    for (const Fixture& f : world.fixtures)
    {
        glm::vec2 c = world.cellCenter(f.cell);
        glm::vec2 p = xf.toPx(world, c.x, c.y);
        int px = static_cast<int>(std::floor(p.x + 0.5f));
        int py = static_cast<int>(std::floor(p.y + 0.5f));
        unsigned char r = 255, g = 226, b = 140;
        if (f.kind == FixtureKind::Dead)
        {
            r = 76;
            g = 76;
            b = 76;
        }
        else if (f.kind == FixtureKind::Dying)
        {
            r = 160;
            g = 122;
            b = 62;
        }
        fillRectOpaque(img, px - 1, py - 1, px + 1, py + 1, r, g, b);
    }

    // Red door marker.
    glm::vec2 dp = xf.toPx(world, world.doorFace.x, world.doorFace.y);
    int dx = static_cast<int>(std::floor(dp.x + 0.5f));
    int dy = static_cast<int>(std::floor(dp.y + 0.5f));
    fillRectOpaque(img, dx - 3, dy - 3, dx + 3, dy + 3, 30, 8, 8);
    fillRectOpaque(img, dx - 2, dy - 2, dx + 2, dy + 2, 224, 44, 32);
    return img;
}

Image minimapWithPlayer(const World& world, const Image& base,
                        const glm::vec2& player, float yawDeg)
{
    Image img = base;
    int size = base.width;
    MapXf xf(world, size);
    glm::vec2 p = xf.toPx(world, player.x, player.y);
    float yaw = glm::radians(yawDeg);
    glm::vec2 dir(std::cos(yaw), std::sin(yaw));
    glm::vec2 perp(-dir.y, dir.x);

    auto rotate = [](const glm::vec2& v, float a) {
        return glm::vec2(v.x * std::cos(a) - v.y * std::sin(a),
                         v.x * std::sin(a) + v.y * std::cos(a));
    };

    // Field-of-view wedge, deliberately faint.
    float coneLen = size * 0.20f;
    glm::vec2 c1 = p + rotate(dir, 0.48f) * coneLen;
    glm::vec2 c2 = p + rotate(dir, -0.48f) * coneLen;
    fillTriangle(img, p, c1, c2, 255, 228, 150, 38);

    // Player arrow with a dark outline.
    float len = size * 0.075f;
    float halfW = size * 0.038f;
    glm::vec2 tip = p + dir * (len + 2.5f);
    glm::vec2 b1 = p - dir * (len * 0.45f) + perp * (halfW + 2.0f);
    glm::vec2 b2 = p - dir * (len * 0.45f) - perp * (halfW + 2.0f);
    fillTriangle(img, tip, b1, b2, 12, 12, 12, 255);

    tip = p + dir * len;
    b1 = p - dir * (len * 0.45f) + perp * halfW;
    b2 = p - dir * (len * 0.45f) - perp * halfW;
    fillTriangle(img, tip, b1, b2, 255, 248, 225, 255);
    return img;
}

} // namespace Procedural
