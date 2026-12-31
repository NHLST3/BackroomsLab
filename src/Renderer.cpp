#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>

namespace
{
constexpr int MAX_LIGHTS = 16;

GLuint createTexture(const Procedural::Image& img, bool mipmap, bool repeat)
{
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    if (mipmap)
        glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

void updateTexture(GLuint id, const Procedural::Image& img)
{
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void addQuad(std::vector<Vertex>& v, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d,
             glm::vec3 normal, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc, glm::vec2 ud)
{
    v.push_back({a, normal, ua});
    v.push_back({b, normal, ub});
    v.push_back({c, normal, uc});
    v.push_back({a, normal, ua});
    v.push_back({c, normal, uc});
    v.push_back({d, normal, ud});
}

void addBox(std::vector<Vertex>& v, float x0, float x1, float y0, float y1, float z0, float z1, float uvScale)
{
    auto uvX = [&](float z, float y) { return glm::vec2(z / uvScale, y / uvScale); };
    auto uvZ = [&](float x, float y) { return glm::vec2(x / uvScale, y / uvScale); };
    auto uvY = [&](float x, float z) { return glm::vec2(x / uvScale, z / uvScale); };

    addQuad(v, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, {-1, 0, 0},
            uvX(z0, y0), uvX(z1, y0), uvX(z1, y1), uvX(z0, y1));
    addQuad(v, {x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}, {1, 0, 0},
            uvX(z0, y0), uvX(z1, y0), uvX(z1, y1), uvX(z0, y1));

    addQuad(v, {x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {0, 0, -1},
            uvZ(x0, y0), uvZ(x1, y0), uvZ(x1, y1), uvZ(x0, y1));
    addQuad(v, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, {0, 0, 1},
            uvZ(x0, y0), uvZ(x1, y0), uvZ(x1, y1), uvZ(x0, y1));

    addQuad(v, {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}, {0, 1, 0},
            uvY(x0, z0), uvY(x1, z0), uvY(x1, z1), uvY(x0, z1));
    addQuad(v, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {0, -1, 0},
            uvY(x0, z0), uvY(x1, z0), uvY(x1, z1), uvY(x0, z1));
}
} // namespace

void Mesh::upload(const std::vector<Vertex>& vertices)
{
    if (vao == 0)
        glGenVertexArrays(1, &vao);
    if (vbo == 0)
        glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glBindVertexArray(0);
    count = static_cast<GLsizei>(vertices.size());
}

void Mesh::draw() const
{
    if (count == 0)
        return;
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, count);
    glBindVertexArray(0);
}

Renderer::Renderer(const World& world_, const std::string& shaderDir)
    : world(world_),
      sceneShader((shaderDir + "/scene.vert").c_str(), (shaderDir + "/scene.frag").c_str()),
      overlayShader((shaderDir + "/overlay.vert").c_str(), (shaderDir + "/overlay.frag").c_str())
{
    buildGeometry();
    buildTextures();

    const float quad[] = {
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        0.0f, 1.0f, 0.0f, 1.0f,
    };
    glGenVertexArrays(1, &overlayVao);
    glGenBuffers(1, &overlayVbo);
    glBindVertexArray(overlayVao);
    glBindBuffer(GL_ARRAY_BUFFER, overlayVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glBindVertexArray(0);
}

float Renderer::fixtureIntensity(const Fixture& fixture, float timeSeconds) const
{
    float v = 1.0f;
    switch (fixture.kind)
    {
    case FixtureKind::Stable:
        v = 0.97f + 0.03f * std::sin(timeSeconds * 0.7f + fixture.phase);
        break;
    case FixtureKind::SlowFlicker:
        v = 0.86f + 0.09f * std::sin(timeSeconds * 1.3f + fixture.phase) +
            0.05f * std::sin(timeSeconds * 4.7f + fixture.phase * 1.7f);
        break;
    case FixtureKind::Dying:
        v = 0.45f + 0.25f * std::sin(timeSeconds * 2.1f + fixture.phase) +
            0.15f * std::sin(timeSeconds * 7.3f + fixture.phase * 2.3f);
        break;
    case FixtureKind::Dead:
        v = 0.0f;
        break;
    }
    return std::clamp(v, 0.0f, 1.0f);
}

void Renderer::buildGeometry()
{
    std::vector<Vertex> wallVerts;
    std::vector<Vertex> floorVerts;
    std::vector<Vertex> ceilVerts;
    std::vector<Vertex> doorVerts;
    std::vector<Vertex> signVerts;
    std::vector<Vertex> trimVerts;

    const float hc = world.corridor * 0.5f;
    const float WALL_UV = 2.0f;
    const float FLOOR_UV = 2.0f;
    const float CEIL_UV = 1.2f;

    // Walls.
    for (const WallSeg& seg : world.walls)
        addBox(wallVerts, seg.x0, seg.x1, seg.y0, seg.y1, seg.z0, seg.z1, WALL_UV);

    auto floorUV = [&](float x, float z) { return glm::vec2(x / FLOOR_UV, z / FLOOR_UV); };
    auto ceilUV = [&](float x, float z) { return glm::vec2(x / CEIL_UV, z / CEIL_UV); };

    // Floors and ceilings: one flat tile per cell and one possibly sloped tile
    // per open corridor connector.
    for (int j = 0; j < world.H; ++j)
    {
        for (int i = 0; i < world.W; ++i)
        {
            int idx = world.cellIndex(i, j);
            glm::vec2 c = world.cellCenter(i, j);
            float fy = world.cellFloor(idx);
            float cy = fy + world.ceilingHeight;

            addQuad(floorVerts,
                    {c.x - hc, fy, c.y - hc}, {c.x + hc, fy, c.y - hc},
                    {c.x + hc, fy, c.y + hc}, {c.x - hc, fy, c.y + hc},
                    {0, 1, 0},
                    floorUV(c.x - hc, c.y - hc), floorUV(c.x + hc, c.y - hc),
                    floorUV(c.x + hc, c.y + hc), floorUV(c.x - hc, c.y + hc));

            addQuad(ceilVerts,
                    {c.x - hc, cy, c.y - hc}, {c.x + hc, cy, c.y - hc},
                    {c.x + hc, cy, c.y + hc}, {c.x - hc, cy, c.y + hc},
                    {0, -1, 0},
                    ceilUV(c.x - hc, c.y - hc), ceilUV(c.x + hc, c.y - hc),
                    ceilUV(c.x + hc, c.y + hc), ceilUV(c.x - hc, c.y + hc));

            const float run = world.pitch - world.corridor;

            if (world.isOpen(i, j, World::DIR_E))
            {
                int b = world.cellIndex(i + 1, j);
                float yA = fy;
                float yB = world.cellFloor(b);
                float slope = (yB - yA) / run;
                glm::vec3 nFloor = glm::normalize(glm::vec3(-slope, 1.0f, 0.0f));
                glm::vec3 nCeil = -nFloor;
                float xA = c.x + hc;
                float xB = (i + 1) * world.pitch - hc;

                addQuad(floorVerts,
                        {xA, yA, c.y - hc}, {xB, yB, c.y - hc},
                        {xB, yB, c.y + hc}, {xA, yA, c.y + hc},
                        nFloor,
                        floorUV(xA, c.y - hc), floorUV(xB, c.y - hc),
                        floorUV(xB, c.y + hc), floorUV(xA, c.y + hc));

                addQuad(ceilVerts,
                        {xA, yA + world.ceilingHeight, c.y - hc}, {xB, yB + world.ceilingHeight, c.y - hc},
                        {xB, yB + world.ceilingHeight, c.y + hc}, {xA, yA + world.ceilingHeight, c.y + hc},
                        nCeil,
                        ceilUV(xA, c.y - hc), ceilUV(xB, c.y - hc),
                        ceilUV(xB, c.y + hc), ceilUV(xA, c.y + hc));
            }

            if (world.isOpen(i, j, World::DIR_S))
            {
                int b = world.cellIndex(i, j + 1);
                float yA = fy;
                float yB = world.cellFloor(b);
                float slope = (yB - yA) / run;
                glm::vec3 nFloor = glm::normalize(glm::vec3(0.0f, 1.0f, -slope));
                glm::vec3 nCeil = -nFloor;
                float zA = c.y + hc;
                float zB = (j + 1) * world.pitch - hc;

                addQuad(floorVerts,
                        {c.x - hc, yA, zA}, {c.x + hc, yA, zA},
                        {c.x + hc, yB, zB}, {c.x - hc, yB, zB},
                        nFloor,
                        floorUV(c.x - hc, zA), floorUV(c.x + hc, zA),
                        floorUV(c.x + hc, zB), floorUV(c.x - hc, zB));

                addQuad(ceilVerts,
                        {c.x - hc, yA + world.ceilingHeight, zA}, {c.x + hc, yA + world.ceilingHeight, zA},
                        {c.x + hc, yB + world.ceilingHeight, zB}, {c.x - hc, yB + world.ceilingHeight, zB},
                        nCeil,
                        ceilUV(c.x - hc, zA), ceilUV(c.x + hc, zA),
                        ceilUV(c.x + hc, zB), ceilUV(c.x - hc, zB));
            }
        }
    }

    // Red door and EXIT sign at the chosen dead end.
    {
        int dd = world.doorDir;
        glm::vec2 outv(static_cast<float>(World::DX[dd]), static_cast<float>(World::DZ[dd]));
        glm::vec2 inv = -outv;
        // Viewer's right when facing the wall, so door/sign textures are not mirrored.
        glm::vec2 tangent(inv.y, -inv.x);
        float floorY = world.cellFloor(world.doorCell);
        glm::vec3 n(inv.x, 0.0f, inv.y);

        auto P = [&](float s, float y) {
            return glm::vec3(world.doorFace.x + tangent.x * s, y, world.doorFace.y + tangent.y * s);
        };
        addQuad(doorVerts,
                P(-0.5f, floorY + 0.03f), P(0.5f, floorY + 0.03f),
                P(0.5f, floorY + 2.05f), P(-0.5f, floorY + 2.05f),
                n,
                {0, 1}, {1, 1}, {1, 0}, {0, 0});

        glm::vec2 signXZ(world.exitSignPos.x, world.exitSignPos.z);
        auto Q = [&](float s, float dy) {
            return glm::vec3(signXZ.x + tangent.x * s, world.exitSignPos.y + dy, signXZ.y + tangent.y * s);
        };
        addQuad(signVerts,
                Q(-0.33f, -0.12f), Q(0.33f, -0.12f),
                Q(0.33f, 0.12f), Q(-0.33f, 0.12f),
                n,
                {0, 1}, {1, 1}, {1, 0}, {0, 0});
    }

    // Ceiling fluorescent fixtures: dark frame + emissive diffuser panel.
    panelMeshes.reserve(world.fixtures.size());
    for (const Fixture& f : world.fixtures)
    {
        float ceilingY = world.cellFloor(f.cell) + world.ceilingHeight;
        float longX = f.alongX ? 1.20f : 0.40f;
        float shortX = f.alongX ? 0.40f : 1.20f;
        float longZ = f.alongX ? 0.40f : 1.20f;
        float shortZ = f.alongX ? 1.20f : 0.40f;

        glm::vec2 c = world.cellCenter(f.cell);
        addBox(trimVerts,
               c.x - longX * 0.5f, c.x + longX * 0.5f,
               ceilingY - 0.055f, ceilingY + 0.005f,
               c.y - longZ * 0.5f, c.y + longZ * 0.5f,
               1.0f);
        (void)shortX;
        (void)shortZ;

        std::vector<Vertex> panelVerts;
        addBox(panelVerts,
               c.x - (longX - 0.14f) * 0.5f, c.x + (longX - 0.14f) * 0.5f,
               ceilingY - 0.075f, ceilingY - 0.020f,
               c.y - (longZ - 0.10f) * 0.5f, c.y + (longZ - 0.10f) * 0.5f,
               1.0f);
        Mesh panel;
        panel.upload(panelVerts);
        panelMeshes.push_back(panel);
    }

    wallMesh.upload(wallVerts);
    floorMesh.upload(floorVerts);
    ceilingMesh.upload(ceilVerts);
    doorMesh.upload(doorVerts);
    signMesh.upload(signVerts);
    trimMesh.upload(trimVerts);
}

void Renderer::buildTextures()
{
    texWall = createTexture(Procedural::wallpaper(512), true, true);
    texCarpet = createTexture(Procedural::carpet(512), true, true);
    texCeiling = createTexture(Procedural::ceiling(512), true, true);
    texLight = createTexture(Procedural::lightPanel(256), false, false);
    texDoor = createTexture(Procedural::door(256, 512), true, false);
    texExit = createTexture(Procedural::exitSign(), false, false);
    texWhite = createTexture(Procedural::white(), false, false);
    texVignette = createTexture(Procedural::vignette(256), false, false);

    minimapBaseImage = Procedural::minimapBase(world, 256);
    texMinimap = createTexture(minimapBaseImage, false, false);

    Procedural::Image hint = Procedural::text("WASD MOVE  MOUSE LOOK  SHIFT RUN  ESC QUIT", 2);
    hintWidth = hint.width;
    hintHeight = hint.height;
    texHint = createTexture(hint, false, false);

    Procedural::Image initial = Procedural::text("BACKROOMS", 2);
    hudWidth = initial.width;
    hudHeight = initial.height;
    texHud = createTexture(initial, false, false);
}

void Renderer::render(Camera& camera, float timeSeconds, const std::string& hudLine,
                      int fbWidth, int fbHeight)
{
    if (fbWidth <= 0 || fbHeight <= 0)
        return;

    const glm::vec3 fogColor(0.015f, 0.014f, 0.011f);

    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(fogColor.r, fogColor.g, fogColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);

    // ---- Lights -----------------------------------------------------------
    std::vector<glm::vec3> lightPositions;
    std::vector<glm::vec3> lightColors;
    const glm::vec3 warm(1.0f, 0.87f, 0.63f);
    for (const Fixture& f : world.fixtures)
    {
        if (f.kind == FixtureKind::Dead)
            continue;
        float intensity = fixtureIntensity(f, timeSeconds);
        lightPositions.push_back(f.pos);
        lightColors.push_back(warm * (1.45f * intensity));
    }
    // The red EXIT sign is a small, clearly visible point light as well.
    float signPulse = 0.85f + 0.10f * std::sin(timeSeconds * 1.4f);
    lightPositions.push_back(world.exitLightPos);
    lightColors.push_back(glm::vec3(1.0f, 0.12f, 0.07f) * (0.85f * signPulse));
    if (static_cast<int>(lightPositions.size()) > MAX_LIGHTS)
    {
        lightPositions.resize(MAX_LIGHTS);
        lightColors.resize(MAX_LIGHTS);
    }

    sceneShader.use();
    sceneShader.setMat4("uProjection",
                        glm::perspective(glm::radians(camera.Zoom),
                                         static_cast<float>(fbWidth) / static_cast<float>(fbHeight),
                                         0.05f, 100.0f));
    sceneShader.setMat4("uView", camera.GetViewMatrix());
    sceneShader.setMat4("uModel", glm::mat4(1.0f));
    sceneShader.setVec3("uViewPos", camera.Position);
    sceneShader.setVec3("uAmbient", glm::vec3(0.07f, 0.062f, 0.046f));
    sceneShader.setVec3("uFogColor", fogColor);
    sceneShader.setFloat("uFogStart", 2.2f);
    sceneShader.setFloat("uFogEnd", 22.0f);
    sceneShader.setInt("uLightCount", static_cast<int>(lightPositions.size()));
    sceneShader.setInt("uTexture", 0);
    glUniform3fv(glGetUniformLocation(sceneShader.ID, "uLightPos"),
                 static_cast<GLsizei>(lightPositions.size()), &lightPositions[0].x);
    glUniform3fv(glGetUniformLocation(sceneShader.ID, "uLightColor"),
                 static_cast<GLsizei>(lightColors.size()), &lightColors[0].x);

    glActiveTexture(GL_TEXTURE0);
    auto drawMesh = [&](const Mesh& mesh, GLuint texture, const glm::vec4& tint, float emissive) {
        glBindTexture(GL_TEXTURE_2D, texture);
        sceneShader.setVec4("uTint", tint);
        sceneShader.setFloat("uEmissive", emissive);
        mesh.draw();
    };

    drawMesh(wallMesh, texWall, glm::vec4(1.0f), 0.0f);
    drawMesh(floorMesh, texCarpet, glm::vec4(1.0f), 0.0f);
    drawMesh(ceilingMesh, texCeiling, glm::vec4(1.0f), 0.0f);
    drawMesh(doorMesh, texDoor, glm::vec4(1.0f), 0.0f);
    drawMesh(trimMesh, texWhite, glm::vec4(0.20f, 0.20f, 0.18f, 1.0f), 0.0f);
    drawMesh(signMesh, texExit, glm::vec4(1.0f), 2.4f);
    for (size_t i = 0; i < panelMeshes.size(); ++i)
    {
        float intensity = fixtureIntensity(world.fixtures[i], timeSeconds);
        float emissive = (world.fixtures[i].kind == FixtureKind::Dead) ? 0.015f : (0.12f + intensity * 2.6f);
        drawMesh(panelMeshes[i], texLight, glm::vec4(1.0f, 0.96f, 0.84f, 1.0f), emissive);
    }

    // ---- 2D overlay -------------------------------------------------------
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    overlayShader.use();
    overlayShader.setInt("uTexture", 0);
    overlayShader.setVec2("uScreenSize", static_cast<float>(fbWidth), static_cast<float>(fbHeight));

    auto drawUI = [&](GLuint texture, float x, float y, float w, float h, const glm::vec4& color) {
        glBindTexture(GL_TEXTURE_2D, texture);
        overlayShader.setVec2("uOrigin", x, y);
        overlayShader.setVec2("uSize", w, h);
        overlayShader.setVec4("uColor", color);
        glBindVertexArray(overlayVao);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
    };

    const float ui = static_cast<float>(fbHeight) / 720.0f;
    const float margin = std::max(8.0f, 14.0f * ui);

    // Subtle dark vignette.
    drawUI(texVignette, 0.0f, 0.0f, static_cast<float>(fbWidth), static_cast<float>(fbHeight),
           glm::vec4(1.0f));

    // Minimap in the top-right corner, with player marker and view cone.
    Procedural::Image mapFrame = Procedural::minimapWithPlayer(
        world, minimapBaseImage, glm::vec2(camera.Position.x, camera.Position.z), camera.Yaw);
    updateTexture(texMinimap, mapFrame);
    const float mapPx = std::round(static_cast<float>(fbHeight) * 0.30f);
    drawUI(texMinimap, static_cast<float>(fbWidth) - mapPx - margin, margin, mapPx, mapPx,
           glm::vec4(1.0f));

    // FPS + camera coordinate HUD (also mirrored in the window title).
    if (hudLine != lastHudLine)
    {
        Procedural::Image textImage = Procedural::text(hudLine, 2);
        updateTexture(texHud, textImage);
        hudWidth = textImage.width;
        hudHeight = textImage.height;
        lastHudLine = hudLine;
    }
    drawUI(texHud, margin, margin, hudWidth * ui, hudHeight * ui, glm::vec4(1.0f, 1.0f, 1.0f, 0.92f));
    drawUI(texHint, margin, margin + hudHeight * ui + 4.0f * ui,
           hintWidth * ui, hintHeight * ui, glm::vec4(1.0f, 1.0f, 1.0f, 0.72f));

    // Crosshair dot.
    const float dot = std::max(2.0f, std::round(2.0f * ui));
    drawUI(texWhite, static_cast<float>(fbWidth) * 0.5f - dot * 0.5f,
           static_cast<float>(fbHeight) * 0.5f - dot * 0.5f, dot, dot,
           glm::vec4(1.0f, 1.0f, 1.0f, 0.55f));

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}
