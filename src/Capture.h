#pragma once

#include "World.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

// A deterministic set of camera positions used to render the report
// screenshots (run with --capture <dir> --seed <seed>).
namespace Capture
{
struct View
{
    std::string name;
    glm::vec3 eye{0.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float time = 0.0f;
    std::string note;
};

std::vector<View> plan(const World& world);

// 24-bit uncompressed BMP, bottom-up (matches glReadPixels row order).
bool writeBMP(const std::string& path, int width, int height,
              const std::vector<unsigned char>& rgb);
} // namespace Capture
