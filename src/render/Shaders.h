#pragma once

namespace temple::shaders {

// ============================================================================
// 1. 3D Temple Pillar Shader with Live Vertical Sound-Wave Displacement & Glow
// ============================================================================
inline const char* kPillarVert = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in float aHeightNorm; // [0..1] along pillar height

uniform mat4 uViewProj;
uniform vec3 uPillarOrigin;
uniform int uPillarIndex;
uniform int uMaxPillars;
uniform sampler2D uWaveTex;   // R32F texture: width=64 (height tier), height=uMaxPillars
uniform float uWaveScale;

out vec3 vWorldPos;
out vec3 vNormal;
out float vHeightNorm;
out float vWaveVal;

void main() {
    // One texel per mesh ring. Only the rasterizer interpolates between tiers.
    int tier = int(round(aHeightNorm * float(textureSize(uWaveTex, 0).x - 1)));
    int row = clamp(uPillarIndex, 0, uMaxPillars - 1);
    float wave = texelFetch(uWaveTex, ivec2(tier, row), 0).r;
    vWaveVal = wave;
    vHeightNorm = aHeightNorm;

    // Limit excursions on narrow shafts so troughs cannot invert the mesh.
    float radius = length(aPos.xz);
    float offset = min(uWaveScale, 0.5 * radius) * wave / (1.0 + abs(wave));
    vec3 displaced = aPos;
    displaced.xz += aPos.xz * (offset / max(radius, 1e-5));
    vec3 worldPos = uPillarOrigin + displaced;

    vWorldPos = worldPos;
    vNormal = normalize(aNormal);
    gl_Position = uViewProj * vec4(worldPos, 1.0);
}
)";

inline const char* kPillarFrag = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in float vHeightNorm;
in float vWaveVal;

uniform vec3 uCameraPos;
uniform vec3 uBaseColor;
uniform float uEnvelope;
uniform float uSelected;
uniform float uSympathetic;

out vec4 FragColor;

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 key = normalize(vec3(0.0, 6.0, 0.0) - vWorldPos);
    vec3 fill = normalize(vec3(8.0, 4.0, 6.0));
    vec3 warm = vec3(1.0, 0.86, 0.65);
    vec3 cool = vec3(0.60, 0.78, 1.0);
    float ndl = max(dot(N, key), 0.0);
    float ndf = max(dot(N, fill), 0.0);
    float grazing = 1.0 - clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.04 + 0.96 * pow(grazing, 5.0);

    // Broad stone sheen with a tighter glint on the polished moldings.
    float nh = max(dot(N, normalize(key + V)), 0.0);
    float sheen = 0.14 * pow(nh, 12.0) + 0.36 * pow(nh, 72.0);
    float fillSpec = pow(max(dot(N, normalize(fill + V)), 0.0), 36.0);
    vec3 stone = uBaseColor * (0.28 + warm * (0.86 * ndl) + cool * (0.46 * ndf));
    stone += warm * sheen * ndl + cool * (0.20 * fillSpec * ndf + 0.32 * fresnel);
    stone *= mix(0.62, 1.0, smoothstep(0.0, 0.10, vHeightNorm));

    // Keep selection and sympathetic cues on the edges, clear of the wave peaks.
    stone += (uSelected * vec3(1.0, 0.78, 0.28) + uSympathetic * vec3(0.15, 1.0, 0.62))
           * (0.065 + 0.54 * grazing * grazing);

    // Leave nodes dark. Follow the signed signal, smoothing transitions at pixel scale.
    float amplitude = abs(vWaveVal);
    float aa = max(0.012, 0.5 * fwidth(vWaveVal));
    float band = smoothstep(0.04, 0.28 + aa, amplitude);
    float core = smoothstep(0.28, 0.80 + aa, amplitude);
    vec3 wave = mix(vec3(0.04, 0.75, 1.0), vec3(1.0, 0.60, 0.08),
                    smoothstep(-aa, aa, vWaveVal));
    float intensity = band * (0.56 + 0.12 * uEnvelope + 0.24 * core);
    vec3 color = mix(stone, wave, intensity) + vec3(0.08, 0.19, 0.08) * core;
    FragColor = vec4(color, 1.0);
}
)";

// ============================================================================
// 2. Simple Colored Line / Architecture / Wavefront Shader
// ============================================================================
inline const char* kBasicVert = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec3 vWorldPos;
void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    gl_Position = uViewProj * wp;
}
)";

inline const char* kBasicFrag = R"(
#version 330 core
in vec3 vWorldPos;
uniform vec4 uColor;
out vec4 FragColor;
void main() {
    float distSq = dot(vWorldPos.xz, vWorldPos.xz);
    float fade = max(0.15, 1.0 / (1.0 + 0.005 * distSq));
    FragColor = vec4(uColor.rgb * fade, uColor.a);
}
)";

} // namespace temple::shaders
