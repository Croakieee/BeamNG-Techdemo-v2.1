#include "world/level.h"

#include "engine/beam_engine.h"
#include "platform/file_system.h"
#include "platform/log.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>

namespace beamng {

namespace {

constexpr float kDegrees = 3.1415927f / 180.0f;
constexpr int kNewestTerrainVersion = 7;
constexpr float kRoadStep = 1.0f;
constexpr int kRoadColumns = 4;
constexpr float kRoadLift = 0.02f;
constexpr float kRoadSnapDistance = 3.0f;

class ByteReader {
public:
    explicit ByteReader(const std::string& data) : data_(data) {}

    bool has(std::size_t count) const { return at_ + count <= data_.size(); }

    template <typename Value>
    Value read()
    {
        Value value{};
        if (has(sizeof value))
            std::memcpy(&value, data_.data() + at_, sizeof value);
        at_ += sizeof value;
        return value;
    }

    template <typename Value>
    std::vector<Value> readArray(std::size_t count)
    {
        std::vector<Value> values(count);
        const std::size_t bytes = count * sizeof(Value);
        if (has(bytes))
            std::memcpy(values.data(), data_.data() + at_, bytes);
        at_ += bytes;
        return values;
    }

    std::string readName()
    {
        const auto size = read<std::uint8_t>();
        const std::string name = has(size) ? data_.substr(at_, size) : std::string{};
        at_ += size;
        return name;
    }

    void skip(std::size_t count) { at_ += count; }

private:
    const std::string& data_;
    std::size_t at_ = 0;
};

Matrix3 basisFromAxisAngle(const std::vector<float>& rotation)
{
    if (rotation.size() < 4 || rotation[3] == 0.0f)
        return {};
    return rotationAround(normalized({rotation[0], rotation[1], rotation[2]}), -rotation[3] * kDegrees);
}

Matrix3 basisFromQuaternion(const Quaternion& q)
{
    return {rotateByInverse(q, {1.0f, 0.0f, 0.0f}), rotateByInverse(q, {0.0f, 1.0f, 0.0f}), rotateByInverse(q, {0.0f, 0.0f, 1.0f})};
}

Vector3 catmullRom(const Vector3& a, const Vector3& b, const Vector3& c, const Vector3& d, float t)
{
    const float t2 = t * t;
    const float t3 = t2 * t;
    return (b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * t2 + (b * 3.0f - a - c * 3.0f + d) * t3) * 0.5f;
}

LightSource readLight(const torque::SimObject& object, bool spot)
{
    LightSource light;
    light.position = object.vector("position", {});
    light.color = toColor(object.get("color"), {});
    light.brightness = object.number("brightness", 1.0f);
    light.spot = spot;
    light.radius = object.number(spot ? "range" : "radius", 10.0f);
    light.innerAngle = object.number("innerAngle", 40.0f);
    light.outerAngle = object.number("outerAngle", 45.0f);
    light.direction = basisFromAxisAngle(object.floats("rotation")).columnY;
    return light;
}

std::array<float, 2> pairOf(const torque::SimObject& object, const std::string& field)
{
    const std::vector<float> values = object.floats(field);
    return values.size() < 2 ? std::array<float, 2>{} : std::array<float, 2>{values[0], values[1]};
}

std::array<float, 2> inverted(std::array<float, 2> scale)
{
    for (float& value : scale)
        value = value > 0.0f ? 1.0f / value : 0.0f;
    return scale;
}

Color4 readByteColor(const torque::SimObject& object, const char* field)
{
    const Color4 color = toColor(object.get(field), {255.0f, 255.0f, 255.0f, 255.0f});
    return {color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f};
}

WaterVolume readWater(torque::Interpreter& scripts, const torque::SimObject& object)
{
    WaterVolume water;
    water.position = object.vector("position", {});
    water.size = object.vector("scale", {1.0f, 1.0f, 1.0f});
    water.density = object.number("density", water.density);
    water.gridSize = object.number("gridElementSize", water.gridSize);
    const float waveMagnitude = object.number("overallWaveMagnitude", 1.0f);
    for (std::size_t i = 0; i < water.waves.size(); ++i) {
        const std::string index = std::to_string(i);
        water.waves[i] = {pairOf(object, "waveDir" + index), object.number("waveSpeed" + index, 0.0f),
                          object.number("waveMagnitude" + index, 0.0f) * waveMagnitude};
        water.ripples[i] = {pairOf(object, "rippleDir" + index), inverted(pairOf(object, "rippleTexScale" + index)),
                            object.number("rippleSpeed" + index, 0.0f), object.number("rippleMagnitude" + index, 0.0f)};
    }
    for (std::size_t i = 0; i < water.foam.size(); ++i) {
        const std::string index = std::to_string(i);
        water.foam[i] = {pairOf(object, "foamDir" + index), inverted(pairOf(object, "foamTexScale" + index)), object.number("foamSpeed" + index, 0.0f)};
    }
    water.rippleMagnitude = object.number("overallRippleMagnitude", water.rippleMagnitude);
    water.foamOpacity = object.number("overallFoamOpacity", water.foamOpacity);
    water.foamDepth = object.number("foamMaxDepth", water.foamDepth);
    water.foamAmbient = object.number("foamAmbientLerp", water.foamAmbient);
    water.foamRipple = object.number("foamRippleInfluence", water.foamRipple);
    water.rippleTexture = resolveTexture(object.get("rippleTex"), {});
    water.foamTexture = resolveTexture(object.get("foamTex"), {});
    water.gradientTexture = resolveTexture(object.get("depthGradientTex"), {});
    water.gradientDepth = object.number("depthGradientMax", water.gradientDepth);
    water.cubemap = cubemapFaces(scripts, object.get("cubemap"));
    water.color = readByteColor(object, "baseColor");
    water.underwaterColor = readByteColor(object, "underwaterColor");
    water.specularColor = toColor(object.get("specularColor"), {});
    water.specularPower = object.number("specularPower", water.specularPower);
    water.fresnelBias = object.number("fresnelBias", water.fresnelBias);
    water.fresnelPower = object.number("fresnelPower", water.fresnelPower);
    water.reflectivity = object.number("reflectivity", water.reflectivity);
    water.planarReflection = object.flag("fullReflect", water.planarReflection);
    water.reflectionSize = static_cast<int>(object.number("reflectTexSize", static_cast<float>(water.reflectionSize)));
    water.emissive = object.flag("emissive", water.emissive);
    water.fogDensity = object.number("waterFogDensity", water.fogDensity);
    water.fogOffset = object.number("waterFogDensityOffset", water.fogOffset);
    water.wetDepth = object.number("wetDepth", water.wetDepth);
    water.wetDarkening = object.number("wetDarkening", water.wetDarkening);
    water.distortStart = object.number("distortStartDist", water.distortStart);
    water.distortEnd = object.number("distortEndDist", water.distortEnd);
    water.distortDepth = object.number("distortFullDepth", water.distortDepth);
    return water;
}

}

float TerrainSurface::height(int x, int y) const
{
    const int column = std::clamp(x, 0, size - 1);
    const int row = std::clamp(y, 0, size - 1);
    return origin.z + static_cast<float>(heights[static_cast<std::size_t>(row * size + column)]) * heightScale;
}

float TerrainSurface::heightAt(float x, float y) const
{
    if (size == 0)
        return 0.0f;
    const float localX = (x - origin.x) / squareSize;
    const float localY = (y - origin.y) / squareSize;
    const int column = static_cast<int>(std::floor(localX));
    const int row = static_cast<int>(std::floor(localY));
    const float fx = localX - static_cast<float>(column);
    const float fy = localY - static_cast<float>(row);
    const float low = height(column, row) * (1.0f - fx) + height(column + 1, row) * fx;
    const float high = height(column, row + 1) * (1.0f - fx) + height(column + 1, row + 1) * fx;
    return low * (1.0f - fy) + high * fy;
}

bool WaterVolume::contains(const Vector3& point) const
{
    return std::fabs(point.x - position.x) <= size.x * 0.5f && std::fabs(point.y - position.y) <= size.y * 0.5f
        && point.z <= position.z && point.z >= position.z - size.z;
}

bool Level::load(torque::Interpreter& scripts, const std::string& missionPath)
{
    const std::size_t slash = missionPath.rfind('/');
    directory = slash == std::string::npos ? std::string{} : missionPath.substr(0, slash + 1);
    materials.loadScripts(scripts, "core/art/");
    materials.loadScripts(scripts, "art/");
    materials.loadScripts(scripts, directory);
    scripts.runFile(directory + "art/forest/managedItemData.cs");
    scripts.clearRoots();
    if (!scripts.runFile(missionPath))
        return false;
    const std::vector<torque::ObjectPointer> roots = scripts.lastCreatedRoots();
    for (const torque::ObjectPointer& root : roots)
        readObject(scripts, *root);
    for (const torque::ObjectPointer& road : roadObjects_)
        readRoad(*road);
    roadObjects_.clear();
    for (const torque::ObjectPointer& root : roots)
        scripts.removeObject(root);
    return true;
}

std::shared_ptr<const Shape> Level::shapeFor(const std::string& path)
{
    const auto [entry, inserted] = shapes_.try_emplace(path);
    if (inserted)
        entry->second = loadShape(path);
    return entry->second;
}

void Level::readObject(torque::Interpreter& scripts, const torque::SimObject& object)
{
    const std::string kind = torque::lowerCase(object.className());
    if (kind == "tsstatic") {
        readStatic(object);
    } else if (kind == "terrainblock") {
        readTerrain(scripts, object);
    } else if (kind == "forest") {
        readForest(scripts, object);
    } else if (kind == "decalroad") {
        roadObjects_.push_back(std::make_shared<torque::SimObject>(object));
    } else if (kind == "waterblock") {
        waters.push_back(readWater(scripts, object));
    } else if (kind == "pointlight" || kind == "spotlight") {
        if (object.flag("isEnabled", true))
            lights.push_back(readLight(object, kind == "spotlight"));
    } else if (kind == "sfxemitter") {
        sounds.push_back({object.get("track"), object.vector("position", {}), object.number("volume", 1.0f),
                          object.number("referenceDistance", 1.0f), object.number("maxDistance", 100.0f)});
    } else if (kind == "groundcover") {
        grass.push_back({object.get("Material"), object.get("layer0"), object.number("radius", 200.0f),
                         object.number("dissolveRadius", 50.0f), static_cast<int>(object.number("maxElements", 0.0f)),
                         object.number("sizeMin0", 1.0f), object.number("sizeMax0", 1.0f)});
    } else if (kind == "scattersky") {
        readSky(object);
    } else if (kind == "cloudlayer") {
        readClouds(object);
    } else if (kind == "timeofday") {
        if (object.number("azimuthOverride", 0.0f) != 0.0f) {
            sky.azimuth = object.number("azimuthOverride", 0.0f) / kDegrees;
            sky.elevation = object.number("startTime", object.number("time", 0.0f)) * 360.0f;
        }
    } else if (kind == "levelinfo") {
        nearClip = object.number("nearClip", 0.1f);
        visibleDistance = object.number("visibleDistance", 1000.0f);
        fogDensity = object.number("fogDensity", 0.0f);
        fogDensityOffset = object.number("fogDensityOffset", 0.0f);
        fogAtmosphereHeight = object.number("fogAtmosphereHeight", 0.0f);
    } else if (kind == "spawnsphere") {
        spawnPosition = object.vector("position", {});
    }
    for (const torque::ObjectPointer& child : object.children)
        readObject(scripts, *child);
}

void Level::readStatic(const torque::SimObject& object)
{
    ShapeInstance instance;
    instance.shape = shapeFor(object.get("shapeName"));
    const Vector3 scale = object.vector("scale", {1.0f, 1.0f, 1.0f});
    const Matrix3 rotation = basisFromAxisAngle(object.floats("rotation"));
    instance.basis = {rotation.columnX * scale.x, rotation.columnY * scale.y, rotation.columnZ * scale.z};
    instance.position = object.vector("position", {});
    instance.scale = std::fmax(scale.x, std::fmax(scale.y, scale.z));
    instance.visibleCollision = torque::sameText(object.get("collisionType"), "Visible Mesh");
    instances.push_back(std::move(instance));
}

void Level::readTerrain(const torque::Interpreter& scripts, const torque::SimObject& object)
{
    const std::optional<std::string> data = files::readFile(object.get("terrainFile"));
    if (!data)
        return;
    ByteReader reader(*data);
    const int version = reader.read<std::uint8_t>();
    if (version != kNewestTerrainVersion) {
        log::error("unsupported terrain version " + std::to_string(version));
        return;
    }
    terrain.size = static_cast<int>(reader.read<std::uint32_t>());
    const std::size_t count = static_cast<std::size_t>(terrain.size) * static_cast<std::size_t>(terrain.size);
    terrain.heights = reader.readArray<std::uint16_t>(count);
    terrain.layerIndices = reader.readArray<std::uint8_t>(count);
    terrain.origin = object.vector("position", {});
    terrain.squareSize = object.number("squareSize", 1.0f);

    const auto materialCount = reader.read<std::uint32_t>();
    const std::vector<torque::ObjectPointer> definitions = scripts.objectsOfClass("TerrainMaterial");
    const std::string folder = directory + "art/terrain/";
    for (std::uint32_t i = 0; i < materialCount; ++i) {
        TerrainLayer layer;
        layer.name = reader.readName();
        for (const torque::ObjectPointer& definition : definitions) {
            if (!torque::sameText(definition->get("internalName"), layer.name))
                continue;
            layer.diffuseMap = resolveTexture(definition->get("diffuseMap"), folder);
            layer.detailMap = resolveTexture(definition->get("detailMap"), folder);
            layer.normalMap = resolveTexture(definition->get("normalMap"), folder);
            layer.macroMap = resolveTexture(definition->get("macroMap"), folder);
            layer.diffuseSize = definition->number("diffuseSize", layer.diffuseSize);
            layer.detailSize = definition->number("detailSize", layer.detailSize);
            layer.detailStrength = definition->number("detailStrength", layer.detailStrength);
            layer.detailDistance = definition->number("detailDistance", layer.detailDistance);
            layer.macroSize = definition->number("macroSize", layer.macroSize);
            layer.macroStrength = definition->number("macroStrength", layer.macroStrength);
        }
        terrain.layers.push_back(std::move(layer));
    }
}

void Level::readForest(const torque::Interpreter& scripts, const torque::SimObject& object)
{
    const std::optional<std::string> data = files::readFile(object.get("dataFile"));
    if (!data || data->compare(0, 4, "FKDF") != 0)
        return;
    ByteReader reader(*data);
    reader.skip(5);
    std::vector<std::shared_ptr<const Shape>> kinds;
    const auto kindCount = reader.read<std::uint32_t>();
    for (std::uint32_t i = 0; i < kindCount; ++i) {
        const torque::ObjectPointer item = scripts.findObject(reader.readName());
        kinds.push_back(item ? shapeFor(item->get("shapeFile")) : nullptr);
    }
    const auto itemCount = reader.read<std::uint32_t>();
    for (std::uint32_t i = 0; i < itemCount; ++i) {
        const auto kind = reader.read<std::uint8_t>();
        const auto position = reader.read<Vector3>();
        const auto rotation = reader.read<Quaternion>();
        const auto scale = reader.read<float>();
        if (kind >= kinds.size() || !kinds[kind])
            continue;
        ShapeInstance instance;
        instance.shape = kinds[kind];
        const Matrix3 basis = basisFromQuaternion(rotation);
        instance.basis = {basis.columnX * scale, basis.columnY * scale, basis.columnZ * scale};
        instance.position = position;
        instance.scale = scale;
        instances.push_back(std::move(instance));
    }
}

void Level::readRoad(const torque::SimObject& object)
{
    std::vector<Vector3> points;
    std::vector<float> widths;
    for (const std::string& node : object.all("Node")) {
        const std::vector<float> values = torque::toFloats(node);
        if (values.size() < 4)
            continue;
        points.push_back({values[0], values[1], values[2]});
        widths.push_back(values[3]);
    }
    if (points.size() < 2)
        return;

    Road road;
    road.material = object.get("Material");
    const float textureLength = std::fmax(object.number("textureLength", 5.0f), 0.01f);
    const int last = static_cast<int>(points.size()) - 1;
    const auto point = [&](int index) {
        if (index < 0)
            return points[0] * 2.0f - points[1];
        if (index > last)
            return points[static_cast<std::size_t>(last)] * 2.0f - points[static_cast<std::size_t>(last - 1)];
        return points[static_cast<std::size_t>(index)];
    };
    float travelled = 0.0f;
    Vector3 previous = points[0];
    for (int segment = 0; segment < last; ++segment) {
        const int steps = std::max(1, static_cast<int>(std::ceil(length(point(segment + 1) - point(segment)) / kRoadStep)));
        for (int step = segment == 0 ? 0 : 1; step <= steps; ++step) {
            const float t = static_cast<float>(step) / static_cast<float>(steps);
            const auto at = [&](float parameter) {
                return catmullRom(point(segment - 1), point(segment), point(segment + 1), point(segment + 2), parameter);
            };
            const Vector3 center = at(t);
            const Vector3 ahead = at(t + 0.01f) - at(t - 0.01f);
            const Vector3 side = normalized(cross(ahead, {0.0f, 0.0f, 1.0f}));
            const float width = widths[static_cast<std::size_t>(segment)] * (1.0f - t) + widths[static_cast<std::size_t>(segment + 1)] * t;
            travelled += length(center - previous);
            previous = center;
            for (int column = 0; column <= kRoadColumns; ++column) {
                const float across = static_cast<float>(column) / static_cast<float>(kRoadColumns);
                Vector3 position = center + side * (width * (across - 0.5f));
                const float ground = terrain.heightAt(position.x, position.y);
                if (std::fabs(ground - position.z) < kRoadSnapDistance)
                    position.z = ground;
                position.z += kRoadLift;
                road.vertices.push_back({position, across, travelled / textureLength});
            }
        }
    }
    const auto rows = static_cast<std::uint32_t>(road.vertices.size()) / (kRoadColumns + 1);
    for (std::uint32_t row = 0; row + 1 < rows; ++row) {
        for (std::uint32_t column = 0; column < kRoadColumns; ++column) {
            const std::uint32_t corner = row * (kRoadColumns + 1) + column;
            const std::uint32_t next = corner + kRoadColumns + 1;
            road.indices.insert(road.indices.end(), {corner, corner + 1, next, next, corner + 1, next + 1});
        }
    }
    roads.push_back(std::move(road));
}

void Level::readSky(const torque::SimObject& object)
{
    const SkyDescription previous = sky;
    sky.skyBrightness = object.number("skyBrightness", previous.skyBrightness);
    sky.rayleighScattering = object.number("rayleighScattering", previous.rayleighScattering);
    sky.exposure = object.number("exposure", previous.exposure);
    sky.brightness = object.number("brightness", previous.brightness);
    sky.sunSize = object.number("sunSize", previous.sunSize);
    sky.moonAzimuth = object.number("moonAzimuth", previous.moonAzimuth);
    sky.moonElevation = object.number("moonElevation", previous.moonElevation);
    sky.moonColor = toColor(object.get("moonLightColor"), previous.moonColor);
    sky.nightColor = toColor(object.get("nightColor"), previous.nightColor);
    sky.nightFogColor = toColor(object.get("nightFogColor"), previous.nightFogColor);
    sky.colorizeAmount = object.number("colorizeAmount", 0.0f);
    sky.colorize = toColor(object.get("colorize"), {});
    sky.sunScale = toColor(object.get("sunScale"), {});
    sky.ambientScale = toColor(object.get("ambientScale"), {});
    sky.fogScale = toColor(object.get("fogScale"), {});
}

void Level::readClouds(const torque::SimObject& object)
{
    clouds.enabled = true;
    clouds.texture = resolveTexture(object.get("texture"), directory);
    for (std::size_t i = 0; i < 3; ++i) {
        const std::string index = std::to_string(i);
        clouds.textureScale[i] = object.number("texScale" + index, 1.0f);
        clouds.textureSpeed[i] = object.number("texSpeed" + index, 0.0f);
        const std::vector<float> direction = object.floats("texDirection" + index);
        if (direction.size() >= 2)
            clouds.textureDirection[i] = {direction[0], direction[1]};
    }
    clouds.baseColor = toColor(object.get("baseColor"), {});
    clouds.exposure = object.number("exposure", 1.0f);
    clouds.coverage = object.number("coverage", 0.5f);
    clouds.windSpeed = object.number("windSpeed", 1.0f);
    clouds.height = object.number("height", 4.0f);
}

MediumSample Level::sampleMedium(const Vector3& position) const
{
    for (const WaterVolume& water : waters) {
        if (water.contains(position))
            return {water.density, water.position.z};
    }
    return {};
}

void Level::buildCollision(BeamEngine& engine) const
{
    StaticCollision& collision = engine.world().staticCollision();
    collision.clear();
    for (const ShapeInstance& instance : instances) {
        const auto place = [&](const Vector3& v) { return instance.position + instance.basis * v; };
        const auto addMesh = [&](const MeshData& mesh) {
            for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                collision.addTriangle(place(mesh.vertices[mesh.indices[i]].position), place(mesh.vertices[mesh.indices[i + 2]].position),
                                      place(mesh.vertices[mesh.indices[i + 1]].position));
        };
        if (!instance.visibleCollision) {
            for (const auto& mesh : instance.shape->collision)
                addMesh(*mesh);
        } else if (!instance.shape->details.empty()) {
            for (const auto& mesh : instance.shape->details.front().meshes)
                addMesh(*mesh);
        }
    }
    collision.build();
    engine.world().setStaticSurface({engine.groundModelIndex("asphalt"), 0.0f});
    engine.world().setMediumSource(this);

    if (terrain.size == 0)
        return;
    TerrainDescription description;
    description.width = terrain.size;
    description.height = terrain.size;
    description.stride = terrain.size;
    description.squareSize = terrain.squareSize;
    description.heightScale = terrain.heightScale;
    description.origin = terrain.origin;
    description.heights = terrain.heights;
    description.heights.insert(description.heights.end(), terrain.heights.end() - terrain.size, terrain.heights.end());
    description.heights.push_back(terrain.heights.back());
    std::vector<int> groundModels;
    for (const TerrainLayer& layer : terrain.layers)
        groundModels.push_back(engine.groundModelIndex(layer.name));
    for (const std::uint8_t index : terrain.layerIndices)
        description.materials.push_back({index < groundModels.size() ? groundModels[index] : 0, 0.0f});
    engine.world().terrain().load(std::move(description));
}

}
