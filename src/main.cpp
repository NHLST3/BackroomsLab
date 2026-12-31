#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "Camera.h"
#include "Capture.h"
#include "Renderer.h"
#include "World.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr int DEFAULT_WIDTH = 1280;
constexpr int DEFAULT_HEIGHT = 720;
constexpr float PLAYER_RADIUS = 0.28f;
constexpr float CAMERA_FOV = 70.0f;

struct AppState
{
    Camera* camera = nullptr;
    float lastX = 0.0f;
    float lastY = 0.0f;
    bool firstMouse = true;
    bool mouseCaptured = false;
};

void glfwErrorCallback(int code, const char* description)
{
    std::cerr << "GLFW error " << code << ": " << description << std::endl;
}

void framebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    (void)window;
    glViewport(0, 0, width, height);
}

void mouseCallback(GLFWwindow* window, double xpos, double ypos)
{
    AppState* state = static_cast<AppState*>(glfwGetWindowUserPointer(window));
    if (!state || !state->camera || !state->mouseCaptured)
        return;

    float x = static_cast<float>(xpos);
    float y = static_cast<float>(ypos);
    if (state->firstMouse)
    {
        state->lastX = x;
        state->lastY = y;
        state->firstMouse = false;
    }
    float dx = x - state->lastX;
    float dy = state->lastY - y;
    state->lastX = x;
    state->lastY = y;
    state->camera->ProcessMouseMovement(dx, dy);
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS)
        return;
    AppState* state = static_cast<AppState*>(glfwGetWindowUserPointer(window));
    if (state && !state->mouseCaptured)
    {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        state->mouseCaptured = true;
        state->firstMouse = true;
    }
}

void updatePlayer(Camera& camera, const World& world, GLFWwindow* window, float dt,
                  float& bobPhase, float& bobAmount)
{
    float forward = 0.0f;
    float strafe = 0.0f;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        forward += 1.0f;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        forward -= 1.0f;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        strafe += 1.0f;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        strafe -= 1.0f;

    const float yawRad = glm::radians(camera.Yaw);
    const glm::vec2 fwd(std::cos(yawRad), std::sin(yawRad));
    const glm::vec2 right(-fwd.y, fwd.x);
    glm::vec2 move = fwd * forward + right * strafe;
    const float mag = glm::length(move);
    const bool moving = mag > 0.001f;
    if (moving)
        move /= mag;

    const bool running = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                         glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
    const float speed = running ? 4.2f : 2.6f;

    glm::vec2 pos(camera.Position.x, camera.Position.z);
    const glm::vec2 step = move * (speed * dt);
    // Sub-step so the player cannot tunnel through the 0.25 m thin walls.
    const int substeps = std::max(1, static_cast<int>(std::ceil(glm::length(step) / 0.06f)));
    for (int s = 0; s < substeps; ++s)
    {
        pos += step / static_cast<float>(substeps);
        world.resolveCollision(pos, PLAYER_RADIUS);
    }

    bobAmount += ((moving ? 1.0f : 0.0f) - bobAmount) * std::min(1.0f, dt * 7.0f);
    if (moving)
        bobPhase += dt * speed * 3.0f;
    const float bob = std::sin(bobPhase) * 0.022f * bobAmount;
    const float y = world.floorAt(pos.x, pos.y) + world.eyeHeight + bob;
    camera.Position = glm::vec3(pos.x, y, pos.y);
}

std::filesystem::path resolveShaderDir(const char* argv0)
{
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    std::error_code ec;

    fs::path exeDir = fs::absolute(argv0, ec).parent_path();
    if (!ec)
    {
        candidates.push_back(exeDir / "shaders");
        candidates.push_back(exeDir.parent_path() / "shaders");
        candidates.push_back(exeDir.parent_path().parent_path() / "shaders");
        candidates.push_back(exeDir.parent_path().parent_path().parent_path() / "shaders");
    }
    fs::path cwd = fs::current_path(ec);
    if (!ec)
    {
        candidates.push_back(cwd / "shaders");
        candidates.push_back(cwd.parent_path() / "shaders");
        candidates.push_back(cwd.parent_path().parent_path() / "shaders");
    }
    candidates.push_back(fs::path("shaders"));
    candidates.push_back(fs::path("..") / "shaders");

    for (const fs::path& c : candidates)
    {
        if (fs::exists(c / "scene.vert", ec) && fs::exists(c / "scene.frag", ec))
            return c;
    }
    return fs::path("shaders");
}

uint32_t makeRandomSeed()
{
    std::random_device rd;
    uint64_t now = static_cast<uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    uint64_t x = (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(rd()) ^ now;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    return static_cast<uint32_t>(x);
}

std::string makeHudLine(float fps, const Camera& camera, uint32_t seed)
{
    char buf[256];
    std::snprintf(buf, sizeof(buf), "FPS %02d  X %+.2f  Y %+.2f  Z %+.2f  SEED %u",
                  static_cast<int>(std::lround(fps)), camera.Position.x, camera.Position.y,
                  camera.Position.z, seed);
    return std::string(buf);
}

std::string makeTitle(float fps, const Camera& camera, uint32_t seed)
{
    char buf[256];
    std::snprintf(buf, sizeof(buf), "Backrooms | FPS %d | Pos (%.2f, %.2f, %.2f) | Seed %u",
                  static_cast<int>(std::lround(fps)), camera.Position.x, camera.Position.y,
                  camera.Position.z, seed);
    return std::string(buf);
}

void printWorldStats(const World& world, uint32_t seed, const std::string& shaderDir)
{
    std::cout << "============================================================\n";
    std::cout << " BackroomsLab - procedural low-horror backrooms (OpenGL 3.3)\n";
    std::cout << "============================================================\n";
    std::cout << "Seed                : " << seed << "\n";
    std::cout << "Grid                : " << world.W << " x " << world.H << " cells\n";
    std::cout << "Open corridor edges : " << world.openEdgeCount << "\n";
    std::cout << "Ramps (height diff) : " << world.rampEdgeCount << "\n";
    std::cout << "Branch cells (>=3)  : " << world.branchCells << "\n";
    std::cout << "Turn cells          : " << world.turnCells << "\n";
    std::cout << "Dead ends           : " << world.deadEnds << "\n";
    std::cout << "Ceiling fixtures    : " << world.fixtures.size() << "\n";
    std::cout << "Red door cell       : " << world.doorCell << " (side " << world.doorDir << ")\n";
    std::cout << "Shader directory    : " << shaderDir << "\n";
}

int runCapture(GLFWwindow* window, const World& world, Renderer& renderer, uint32_t seed,
               const std::string& directory)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(directory, ec);

    int fbWidth = 0;
    int fbHeight = 0;
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
    if (fbWidth <= 0 || fbHeight <= 0)
    {
        std::cerr << "Cannot capture: invalid framebuffer size " << fbWidth << "x" << fbHeight << "\n";
        return 1;
    }

    const std::vector<Capture::View> views = Capture::plan(world);
    std::ofstream manifest(fs::path(directory) / "capture_manifest.txt");
    manifest << "seed " << seed << "\n";
    manifest << "framebuffer " << fbWidth << " x " << fbHeight << "\n";
    manifest << "format 24-bit BMP (OpenGL rows are bottom-up, BMP is bottom-up too)\n\n";

    for (const Capture::View& view : views)
    {
        Camera camera(view.eye, glm::vec3(0.0f, 1.0f, 0.0f), view.yaw, view.pitch);
        camera.Zoom = CAMERA_FOV;
        const std::string hud = makeHudLine(60.0f, camera, seed);
        glfwSetWindowTitle(window, makeTitle(60.0f, camera, seed).c_str());

        // Two identical frames guarantee that the dynamic HUD/minimap textures
        // for this view are already uploaded before the read-back.
        renderer.render(camera, view.time, hud, fbWidth, fbHeight);
        renderer.render(camera, view.time, hud, fbWidth, fbHeight);

        glFinish();
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        std::vector<unsigned char> pixels(static_cast<size_t>(fbWidth) * fbHeight * 3);
        glReadPixels(0, 0, fbWidth, fbHeight, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

        const fs::path path = fs::path(directory) / (view.name + ".bmp");
        const bool ok = Capture::writeBMP(path.string(), fbWidth, fbHeight, pixels);
        std::cout << (ok ? "captured " : "FAILED   ") << path.string() << "\n";
        manifest << view.name
                 << " | pos (" << view.eye.x << ", " << view.eye.y << ", " << view.eye.z
                 << ") | yaw " << view.yaw << " | pitch " << view.pitch
                 << " | t " << view.time << " | " << view.note << "\n";
        glfwPollEvents();
    }
    manifest.close();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

int runInteractive(GLFWwindow* window, const World& world, Renderer& renderer, uint32_t seed)
{
    Camera camera(world.startCameraPosition(), glm::vec3(0.0f, 1.0f, 0.0f), world.startYaw(), 0.0f);
    camera.Zoom = CAMERA_FOV;
    camera.MouseSensitivity = 0.085f;

    AppState state;
    state.camera = &camera;
    state.mouseCaptured = true;
    state.firstMouse = true;
    glfwSetWindowUserPointer(window, &state);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    std::string hudLine = makeHudLine(60.0f, camera, seed);
    glfwSetWindowTitle(window, makeTitle(60.0f, camera, seed).c_str());

    std::cout << "Controls: W/A/S/D move, mouse look, Shift run, ESC quit.\n";

    double lastTime = glfwGetTime();
    double fpsTimer = 0.0;
    int fpsFrames = 0;
    float bobPhase = 0.0f;
    float bobAmount = 0.0f;

    while (!glfwWindowShouldClose(window))
    {
        const double now = glfwGetTime();
        float dt = static_cast<float>(now - lastTime);
        lastTime = now;
        dt = std::clamp(dt, 0.0f, 0.05f);

        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, GLFW_TRUE);

        int fbWidth = 0;
        int fbHeight = 0;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        if (fbWidth <= 0 || fbHeight <= 0)
        {
            glfwPollEvents();
            continue;
        }

        updatePlayer(camera, world, window, dt, bobPhase, bobAmount);

        ++fpsFrames;
        fpsTimer += dt;
        if (fpsTimer >= 0.25)
        {
            const float fps = static_cast<float>(fpsFrames) / static_cast<float>(fpsTimer);
            fpsFrames = 0;
            fpsTimer = 0.0;
            hudLine = makeHudLine(fps, camera, seed);
            glfwSetWindowTitle(window, makeTitle(fps, camera, seed).c_str());
        }

        renderer.render(camera, static_cast<float>(now), hudLine, fbWidth, fbHeight);
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

void printUsage()
{
    std::cout << "Usage: BackroomsLab [options]\n"
              << "  --seed <number>      reproducible layout (default: random each run)\n"
              << "  --capture <dir>      render the eight report screenshots as BMP and exit\n"
              << "  --help               show this help\n";
}
} // namespace

int main(int argc, char** argv)
{
    uint32_t seed = makeRandomSeed();
    bool seedProvided = false;
    std::string captureDir;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--seed" && i + 1 < argc)
        {
            seed = static_cast<uint32_t>(std::strtoull(argv[++i], nullptr, 10));
            seedProvided = true;
        }
        else if (arg == "--capture" && i + 1 < argc)
        {
            captureDir = argv[++i];
        }
        else if (arg == "--help" || arg == "-h")
        {
            printUsage();
            return 0;
        }
        else
        {
            std::cerr << "Unknown or incomplete argument: " << arg << "\n";
            printUsage();
            return 1;
        }
    }

    // A fixed seed keeps the report screenshots reproducible.
    if (!captureDir.empty() && !seedProvided)
        seed = 20261220u;

    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit())
    {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    glfwWindowHint(GLFW_VISIBLE, captureDir.empty() ? GLFW_TRUE : GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(DEFAULT_WIDTH, DEFAULT_HEIGHT, "Backrooms", nullptr, nullptr);
    if (!window)
    {
        // MSAA can be unavailable on some drivers; retry without it.
        glfwWindowHint(GLFW_SAMPLES, 0);
        window = glfwCreateWindow(DEFAULT_WIDTH, DEFAULT_HEIGHT, "Backrooms", nullptr, nullptr);
    }
    if (!window)
    {
        std::cerr << "Failed to create a GLFW window (OpenGL 3.3 core required)\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)))
    {
        std::cerr << "Failed to initialize GLAD\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    glfwSwapInterval(captureDir.empty() ? 1 : 0);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glEnable(GL_MULTISAMPLE);

    const auto* glVersion = glGetString(GL_VERSION);
    const auto* glRenderer = glGetString(GL_RENDERER);
    std::cout << "OpenGL " << (glVersion ? reinterpret_cast<const char*>(glVersion) : "?")
              << " | " << (glRenderer ? reinterpret_cast<const char*>(glRenderer) : "?") << "\n";

    World world;
    world.generate(seed, 7, 7);

    const std::string shaderDir = resolveShaderDir(argv[0]).string();
    printWorldStats(world, seed, shaderDir);

    std::cout << "Layout facts: cells=" << world.W * world.H
              << " corridors(open edges)=" << world.openEdgeCount
              << " ramps=" << world.rampEdgeCount
              << " branches=" << world.branchCells
              << " turns=" << world.turnCells
              << " deadEnds=" << world.deadEnds << "\n";

    try
    {
        Renderer renderer(world, shaderDir);
        if (!captureDir.empty())
            return runCapture(window, world, renderer, seed, captureDir);
        return runInteractive(window, world, renderer, seed);
    }
    catch (const std::exception& e)
    {
        std::cerr << "Fatal error: " << e.what() << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }
}
