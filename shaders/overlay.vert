#version 330 core

layout (location = 0) in vec2 aPos;      // unit quad, 0..1
layout (location = 1) in vec2 aTexCoord;

uniform vec2 uScreenSize;   // framebuffer size in pixels
uniform vec2 uOrigin;       // top-left corner in pixels
uniform vec2 uSize;         // size in pixels

out vec2 vTexCoord;

void main()
{
    vec2 pixel = uOrigin + aPos * uSize;
    vec2 ndc = vec2(pixel.x / uScreenSize.x * 2.0 - 1.0,
                    1.0 - pixel.y / uScreenSize.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
