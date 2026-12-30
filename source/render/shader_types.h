#pragma once

#include <simd/simd.h>

#define BEAMNG_CASCADES 4
#define BEAMNG_MAX_LIGHTS 32
#define BEAMNG_MATERIAL_LAYERS 4
#define BEAMNG_TERRAIN_LAYERS 8

#define FRAME_BRIGHTEST 4.0

#define FRAME_HIGH_RANGE 1u
#define FRAME_OCCLUSION 2u
#define FRAME_SPECULAR 4u
#define FRAME_NORMAL_MAPS 8u
#define FRAME_SHADOWS 16u
#define FRAME_PREPASS 32u

#define LAYER_NORMAL_MAP 1u
#define LAYER_SPECULAR_MAP 2u
#define LAYER_EMISSIVE 4u
#define LAYER_DETAIL_MAP 8u
#define LAYER_GLOW 16u

struct LightUniforms {
    simd_float4 positionAndRange;
    simd_float4 directionAndOuter;
    simd_float4 colorAndInner;
};

struct FrameUniforms {
    simd_float4x4 viewProjection;
    simd_float4x4 inverseViewProjection;
    simd_float4x4 shadowMatrices[BEAMNG_CASCADES];
    simd_float4 cascadeEnds;
    simd_float4 eyeAndTime;
    simd_float4 cameraRight;
    simd_float4 cameraUp;
    simd_float4 cameraForward;
    simd_float4 sunDirection;
    simd_float4 sunColor;
    simd_float4 ambientColor;
    simd_float4 fogColor;
    simd_float4 fogParameters;
    simd_float4 skyScattering;
    simd_float4 skyWavelengths;
    simd_float4 skyColorize;
    simd_float4 cloudOffsets01;
    simd_float4 cloudOffset2AndScale0;
    simd_float4 cloudScale12HeightCoverage;
    simd_float4 cloudColorAndExposure;
    simd_float4 screen;
    struct LightUniforms lights[BEAMNG_MAX_LIGHTS];
    int lightCount;
    unsigned int options;
    int shadowTaps;
};

struct InstanceUniforms {
    simd_float4x4 transform;
};

struct LayerUniforms {
    simd_float4 diffuseColor;
    simd_float4 specularColorAndPower;
    float detailScale;
    unsigned int flags;
    simd_float2 padding;
};

struct MaterialUniforms {
    struct LayerUniforms layers[BEAMNG_MATERIAL_LAYERS];
    int layerCount;
    int opaque;
    int alphaTest;
    int reflective;
    float alphaReference;
    float opacity;
};

struct TerrainLayerUniforms {
    simd_float4 sizes;
    simd_float4 strengths;
};

struct TerrainUniforms {
    simd_float4 originAndSquare;
    int size;
    int layerCount;
    struct TerrainLayerUniforms layers[BEAMNG_TERRAIN_LAYERS];
};

struct WaterUniforms {
    simd_float4 surface;
    simd_float4 size;
    simd_float4 grid;
    simd_float4 waves[3];
    simd_float4 ripples[3];
    simd_float4 rippleMotions[3];
    simd_float4 foamLayers[2];
    simd_float4 foam;
    simd_float4 color;
    simd_float4 underwater;
    simd_float4 specular;
    simd_float4 fresnel;
    simd_float4 fog;
    simd_float4 distortion;
    simd_float4 options;
};

struct SpriteUniforms {
    simd_float4 positionAndSize;
    simd_float4 color;
    simd_float4 rotation;
};

struct GrassUniforms {
    simd_float4 positionAndSize;
};

struct ColoredVertex {
    simd_float4 position;
    simd_float4 color;
    simd_float4 coordinates;
};

struct OcclusionUniforms {
    simd_float4 projection;
    simd_float4 nearRing;
    simd_float4 farRing;
    simd_float4 counts;
};

struct FocusUniforms {
    simd_float4 nearEquation;
    simd_float4 farEquation;
    simd_float4 lerpScale;
    simd_float4 lerpBias;
};

struct RangeUniforms {
    simd_float4 tone;
    simd_float4 bloom;
    simd_float4 shift;
    simd_float4 output;
};

struct RayUniforms {
    simd_float4 sunAndAmount;
    simd_float4 march;
    simd_float4 exposure;
};
