#pragma once

#include "Camera.h"
#include "Procedural.h"
#include "Shader.h"
#include "World.h"

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>

struct Vertex
{
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct Mesh
{
    GLuint vao = 0;
    GLuint vbo = 0;
    GLsizei count = 0;

    void upload(const std::vector<Vertex>& vertices);
    void draw() const;
};

// Builds every mesh and texture from the generated World, then draws the
// scene (shader-driven lighting, fog) plus the 2D overlay (vignette, minimap,
// FPS / coordinate HUD and crosshair).
class Renderer
{
public:
    Renderer(const World& world, const std::string& shaderDir);

    void render(Camera& camera, float timeSeconds, const std::string& hudLine,
                int fbWidth, int fbHeight);

private:
    const World& world;
    Shader sceneShader;
    Shader overlayShader;

    Mesh wallMesh;
    Mesh floorMesh;
    Mesh ceilingMesh;
    Mesh doorMesh;
    Mesh signMesh;
    Mesh trimMesh;
    std::vector<Mesh> panelMeshes;

    GLuint overlayVao = 0;
    GLuint overlayVbo = 0;

    GLuint texWall = 0;
    GLuint texCarpet = 0;
    GLuint texCeiling = 0;
    GLuint texLight = 0;
    GLuint texDoor = 0;
    GLuint texExit = 0;
    GLuint texWhite = 0;
    GLuint texVignette = 0;
    GLuint texMinimap = 0;
    GLuint texHud = 0;
    GLuint texHint = 0;

    Procedural::Image minimapBaseImage;
    int hudWidth = 0;
    int hudHeight = 0;
    int hintWidth = 0;
    int hintHeight = 0;
    std::string lastHudLine;

    void buildGeometry();
    void buildTextures();
    float fixtureIntensity(const Fixture& fixture, float timeSeconds) const;
};
