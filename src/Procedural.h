#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

class World;

// Every texture in the project is generated at runtime by the algorithms in
// this file. No image files are loaded from disk.
namespace Procedural
{
struct Image
{
    int width = 0;
    int height = 0;
    std::vector<unsigned char> rgba;
};

Image wallpaper(int size = 512);
Image carpet(int size = 512);
Image ceiling(int size = 512);
Image lightPanel(int size = 256);
Image door(int width = 256, int height = 512);
Image exitSign();
Image white();
Image vignette(int size = 256);

// Bitmap HUD text (5x7 glyph table defined in Procedural.cpp).
Image text(const std::string& value, int scale = 2);
void drawText(Image& img, int x, int y, const std::string& value, int scale,
              unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255);

Image minimapBase(const World& world, int size = 256);
Image minimapWithPlayer(const World& world, const Image& base,
                        const glm::vec2& player, float yawDeg);
} // namespace Procedural
