#pragma once

#include "physics/matrix3.h"
#include "physics/physics_world.h"
#include "torque/interpreter.h"
#include "world/material_library.h"
#include "world/shape.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace beamng {

class BeamEngine;

struct ShapeInstance {
    std::shared_ptr<const Shape> shape;
    Matrix3 basis;
    Vector3 position;
    float scale = 1.0f;
    bool visibleCollision = false;
};

struct TerrainLayer {
    std::string name;
    std::string diffuseMap;
    std::string detailMap;
    std::string normalMap;
    std::string macroMap;
    float diffuseSize = 500.0f;
    float detailSize = 5.0f;
    float detailStrength = 1.0f;
    float detailDistance = 50.0f;
    float macroSize = 200.0f;
    float macroStrength = 0.7f;
};

struct TerrainSurface {
    int size = 0;
    float squareSize = 1.0f;
    float heightScale = 1.0f / 32.0f;
    Vector3 origin;
    std::vector<std::uint16_t> heights;
    std::vector<std::uint8_t> layerIndices;
    std::vector<TerrainLayer> layers;

    float height(int x, int y) const;
    float heightAt(float x, float y) const;
};

struct RoadVertex {
    Vector3 position;
    float u = 0.0f;
    float v = 0.0f;
};

struct Road {
    std::string material;
    std::vector<RoadVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct WaterWave {
    std::array<float, 2> direction{};
    float speed = 0.0f;
    float magnitude = 0.0f;
};

struct WaterRipple {
    std::array<float, 2> direction{};
    std::array<float, 2> scale{};
    float speed = 0.0f;
    float magnitude = 0.0f;
};

struct WaterFoam {
    std::array<float, 2> direction{};
    std::array<float, 2> scale{};
    float speed = 0.0f;
};

struct WaterVolume {
    Vector3 position;
    Vector3 size;
    float density = 1000.0f;
    float gridSize = 5.0f;
    std::array<WaterWave, 3> waves;
    std::array<WaterRipple, 3> ripples;
    std::array<WaterFoam, 2> foam;
    float rippleMagnitude = 0.1f;
    float foamOpacity = 1.0f;
    float foamDepth = 2.0f;
    float foamAmbient = 0.5f;
    float foamRipple = 0.05f;
    std::string rippleTexture;
    std::string foamTexture;
    std::string gradientTexture;
    float gradientDepth = 50.0f;
    std::array<std::string, 6> cubemap;
    Color4 color;
    Color4 underwaterColor;
    Color4 specularColor;
    float specularPower = 48.0f;
    float fresnelBias = 0.3f;
    float fresnelPower = 6.0f;
    float reflectivity = 0.5f;
    bool planarReflection = true;
    int reflectionSize = 512;
    bool emissive = false;
    float fogDensity = 0.1f;
    float fogOffset = 1.0f;
    float wetDepth = 1.5f;
    float wetDarkening = 0.2f;
    float distortStart = 0.1f;
    float distortEnd = 20.0f;
    float distortDepth = 3.5f;

    bool contains(const Vector3& point) const;
};

struct LightSource {
    Vector3 position;
    Vector3 direction{0.0f, 1.0f, 0.0f};
    Color4 color;
    float brightness = 1.0f;
    float radius = 10.0f;
    float innerAngle = 0.0f;
    float outerAngle = 0.0f;
    bool spot = false;
};

struct SkyDescription {
    float skyBrightness = 25.0f;
    float rayleighScattering = 0.0035f;
    float exposure = 1.0f;
    float brightness = 1.0f;
    float sunSize = 1.0f;
    float azimuth = 0.0f;
    float elevation = 35.0f;
    float moonAzimuth = 0.0f;
    float moonElevation = 45.0f;
    Color4 moonColor{0.2f, 0.2f, 0.2f, 1.0f};
    Color4 nightColor{0.02f, 0.02f, 0.02f, 1.0f};
    Color4 nightFogColor;
    float darkness = 0.0f;
    float colorizeAmount = 0.0f;
    Color4 colorize;
    Color4 sunScale;
    Color4 ambientScale;
    Color4 fogScale;
};

struct CloudDescription {
    bool enabled = false;
    std::string texture;
    std::array<float, 3> textureScale{1.0f, 1.0f, 1.0f};
    std::array<std::array<float, 2>, 3> textureDirection{};
    std::array<float, 3> textureSpeed{};
    Color4 baseColor;
    float exposure = 1.0f;
    float coverage = 0.5f;
    float windSpeed = 1.0f;
    float height = 4.0f;
};

struct GrassDescription {
    std::string material;
    std::string layer;
    float radius = 200.0f;
    float dissolveRadius = 50.0f;
    int maxElements = 0;
    float minimumSize = 1.0f;
    float maximumSize = 1.0f;
};

struct AmbientSound {
    std::string profile;
    Vector3 position;
    float volume = 1.0f;
    float referenceDistance = 1.0f;
    float maximumDistance = 100.0f;
};

class Level final : public MediumSource {
public:
    bool load(torque::Interpreter& scripts, const std::string& missionPath);
    void buildCollision(BeamEngine& engine) const;

    MediumSample sampleMedium(const Vector3& position) const override;

    std::string directory;
    std::vector<ShapeInstance> instances;
    TerrainSurface terrain;
    std::vector<Road> roads;
    std::vector<WaterVolume> waters;
    std::vector<LightSource> lights;
    std::vector<AmbientSound> sounds;
    std::vector<GrassDescription> grass;
    SkyDescription sky;
    CloudDescription clouds;
    Vector3 spawnPosition;
    float nearClip = 0.1f;
    float visibleDistance = 1000.0f;
    float fogDensity = 0.0f;
    float fogDensityOffset = 0.0f;
    float fogAtmosphereHeight = 0.0f;
    MaterialLibrary materials;

private:
    void readObject(torque::Interpreter& scripts, const torque::SimObject& object);
    void readStatic(const torque::SimObject& object);
    void readTerrain(const torque::Interpreter& scripts, const torque::SimObject& object);
    void readForest(const torque::Interpreter& scripts, const torque::SimObject& object);
    void readRoad(const torque::SimObject& object);
    void readSky(const torque::SimObject& object);
    void readClouds(const torque::SimObject& object);
    std::shared_ptr<const Shape> shapeFor(const std::string& path);

    std::map<std::string, std::shared_ptr<const Shape>> shapes_;
    std::vector<torque::ObjectPointer> roadObjects_;
};

}
