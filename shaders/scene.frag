#version 330 core

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;

out vec4 FragColor;

const int MAX_LIGHTS = 16;

uniform sampler2D uTexture;
uniform vec3 uViewPos;
uniform vec4 uTint;
uniform float uEmissive;
uniform int uLightCount;
uniform vec3 uLightPos[MAX_LIGHTS];
uniform vec3 uLightColor[MAX_LIGHTS];
uniform vec3 uAmbient;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;

void main()
{
    vec3 texel = texture(uTexture, vTexCoord).rgb;
    vec3 base = texel * uTint.rgb;
    vec3 color;

    if (uEmissive > 0.001)
    {
        // Light fixtures and the EXIT sign are self-lit.
        color = base * uEmissive;
    }
    else
    {
        vec3 N = normalize(vNormal);
        vec3 V = normalize(uViewPos - vWorldPos);
        color = base * uAmbient;

        for (int i = 0; i < uLightCount; ++i)
        {
            vec3 toLight = uLightPos[i] - vWorldPos;
            float dist = length(toLight);
            vec3 L = toLight / max(dist, 0.0001);

            // Distance attenuation for the point / area-like fluorescent lights.
            float attenuation = 1.0 / (1.0 + 0.12 * dist + 0.055 * dist * dist);
            float diff = max(dot(N, L), 0.0);

            vec3 H = normalize(L + V);
            float spec = pow(max(dot(N, H), 0.0), 48.0) * 0.16;

            color += (base * diff + vec3(spec) * diff) * uLightColor[i] * attenuation;
        }
    }

    // Linear distance fog. The far end of a corridor sinks into darkness.
    float viewDist = length(uViewPos - vWorldPos);
    float fogFactor = clamp((uFogEnd - viewDist) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);
    color = mix(uFogColor, color, fogFactor);

    FragColor = vec4(color, 1.0);
}
