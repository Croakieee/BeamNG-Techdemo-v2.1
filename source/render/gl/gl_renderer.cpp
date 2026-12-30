#include "render/gl/gl_renderer.h"

#include "game/game.h"
#include "render/effect_geometry.h"
#include "render/frame_setup.h"
#include "render/gl/gl_material_binder.h"
#include "render/gl/gl_post_effects.h"
#include "render/gl/gl_water.h"
#include "render/level_geometry.h"
#include "render/view_math.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace beamng {

using namespace gl;

namespace {

constexpr GLuint kFrameBlock = 0;
constexpr GLuint kMaterialBlock = 1;
constexpr GLuint kTerrainBlock = 2;
constexpr GLuint kPassBlock = 4;
constexpr GLuint kStorage = 0;
constexpr GLuint kShadowUnit = 26;
constexpr GLuint kOcclusionUnit = 27;
constexpr int kCloudVertices = 48 * 48 * 6;
constexpr std::size_t kTimers = 4;

struct SectionDraw {
    std::string material;
    std::size_t firstIndex = 0;
    std::size_t indexCount = 0;
};

struct MeshBuffers {
    Buffer vertices;
    Buffer indices;
    std::vector<SectionDraw> sections;
};

struct DetailBuffers {
    float pixelSize = 0.0f;
    std::vector<MeshBuffers> meshes;
};

struct ShapeGroup {
    std::shared_ptr<const Shape> shape;
    std::vector<DetailBuffers> details;
    std::vector<InstanceUniforms> transforms;
    std::vector<Vector3> centers;
    std::vector<float> scales;
};

struct DrawItem {
    GLuint vertices = 0;
    GLintptr vertexOffset = 0;
    GLuint indices = 0;
    std::size_t firstIndex = 0;
    std::size_t indexCount = 0;
    BufferSlice instances;
    std::size_t instanceCount = 1;
    const MaterialBinding* material = nullptr;
    bool painted = false;
    Color4 paint;
    float opacity = 1.0f;
};

struct SceneView {
    simd_float4x4 viewProjection{};
    BufferSlice uniforms;
    TexturePointer occlusion;
    GLenum winding = GL_CCW;
};

void setBlend(BlendMode mode)
{
    if (mode == BlendMode::None) {
        glDisable(GL_BLEND);
        return;
    }
    glEnable(GL_BLEND);
    GLenum source = GL_SRC_ALPHA;
    GLenum destination = GL_ONE_MINUS_SRC_ALPHA;
    if (mode == BlendMode::Add || mode == BlendMode::AddAlpha) {
        destination = GL_ONE;
    } else if (mode == BlendMode::Subtract) {
        source = GL_ZERO;
        destination = GL_ONE_MINUS_SRC_COLOR;
    } else if (mode == BlendMode::Multiply) {
        source = GL_DST_COLOR;
        destination = GL_ZERO;
    }
    glBlendFuncSeparate(source, destination, GL_ZERO, GL_ONE);
}

void setCulling(bool enabled)
{
    if (enabled)
        glEnable(GL_CULL_FACE);
    else
        glDisable(GL_CULL_FACE);
}

void setDepth(bool test, bool write)
{
    if (test)
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);
    glDepthMask(write ? GL_TRUE : GL_FALSE);
}

void bindBlock(GLuint slot, const BufferSlice& slice)
{
    glBindBufferRange(GL_UNIFORM_BUFFER, slot, slice.buffer, slice.offset, slice.size);
}

void bindStorage(const BufferSlice& slice)
{
    glBindBufferRange(GL_SHADER_STORAGE_BUFFER, kStorage, slice.buffer, slice.offset, slice.size);
}

GLuint meshLayout()
{
    struct Attribute {
        GLint size;
        std::size_t offset;
    };
    const std::array<Attribute, 4> attributes{{{3, offsetof(Vertex, position)}, {3, offsetof(Vertex, normal)}, {4, offsetof(Vertex, tangent)}, {2, offsetof(Vertex, u)}}};
    GLuint layout = 0;
    glCreateVertexArrays(1, &layout);
    for (GLuint i = 0; i < attributes.size(); ++i) {
        glEnableVertexArrayAttrib(layout, i);
        glVertexArrayAttribFormat(layout, i, attributes[i].size, GL_FLOAT, GL_FALSE, static_cast<GLuint>(attributes[i].offset));
        glVertexArrayAttribBinding(layout, i, 0);
    }
    return layout;
}

GLuint terrainLayout()
{
    GLuint layout = 0;
    glCreateVertexArrays(1, &layout);
    glEnableVertexArrayAttrib(layout, 0);
    glVertexArrayAttribIFormat(layout, 0, 2, GL_UNSIGNED_SHORT, 0);
    glVertexArrayAttribBinding(layout, 0, 0);
    return layout;
}

const void* indexOffset(std::size_t index)
{
    return reinterpret_cast<const void*>(index * sizeof(std::uint32_t));
}

}

struct GlRenderer::Implementation {
    explicit Implementation(const std::string& shaderDirectory);
    ~Implementation();

    void draw(Game& game, int width, int height, double scale, const OverlayImage& overlay);
    void drawLevel(Game& game, const Level& level, int width, int height);
    void show(const Framebuffer* picture, int width, int height);
    void drawOverlay(const OverlayImage& overlay, int width, int height);
    void beginTiming();
    void applySettings(const Game& game, int width, int height);
    void createShadowMap(int size);

    MeshBuffers uploadMesh(const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices, const std::vector<MeshSection>& sections);
    const MeshBuffers& propBuffers(const MeshData& mesh);
    void loadLevel(const Level& level);
    void loadTerrain(const TerrainSurface& surface);

    template <typename Value>
    BufferSlice upload(const Value& value) { return allocator.upload(&value, sizeof value); }

    void addItem(const DrawItem& item);
    void collectShapes(const Level& level, float viewportHeight);
    void collectRoads(const Level& level);
    void collectVehicles(Game& game);
    void collectVehicle(Vehicle& vehicle, const MaterialLibrary& materials, Color4 paint);

    void bindMesh(const DrawItem& item);
    void bindLighting();
    void drawShadows();
    void drawPrepass();
    void drawItems(const std::vector<DrawItem>& items);
    void drawTerrain();
    void drawTerrainChunks(const TerrainUniforms& values);
    void drawSolid();
    void drawSky(const Level& level);
    void drawGrass(const Level& level);
    void drawMarks(const Game& game);
    void drawWater(const Level& level);
    void drawWaterView(const Framebuffer& target, const Level& level, FrameUniforms values, GLenum winding);
    void drawWaterViews(const Level& level);
    void drawParticles(const Game& game);
    void drawDebug(Vehicle& vehicle);
    void drawScene(Game& game, const Level& level);

    Programs programs;
    Samplers samplers;
    TextureCache textures;
    MaterialBinder binder;
    FrameAllocator allocator;
    PostEffects effects;
    WaterSurfaces water;
    FrameSetup setup;
    SceneView scene;
    GraphicsSettings settings;
    GLuint meshes = meshLayout();
    GLuint cells = terrainLayout();
    GLuint empty = 0;
    TexturePointer shadowMap;
    std::vector<FramebufferPointer> cascades;
    TexturePointer overlayTexture;
    std::array<GLuint, kTimers> timers{};
    std::array<bool, kTimers> timed{};
    std::size_t timer = 0;
    double drawingTime = 0.0;
    int textureVersion = 0;
    int levelNumber = 0;
    bool waterRefracted = false;

    std::vector<ShapeGroup> groups;
    std::vector<MeshBuffers> roads;
    TerrainGeometry terrain;
    Buffer terrainVertices;
    Buffer terrainIndices;
    TexturePointer terrainHeights;
    TexturePointer terrainLayers;
    std::array<TexturePointer, BEAMNG_TERRAIN_LAYERS> terrainDiffuse;
    std::array<TexturePointer, BEAMNG_TERRAIN_LAYERS> terrainDetail;
    std::array<TexturePointer, BEAMNG_TERRAIN_LAYERS> terrainNormal;
    Buffer grass;
    std::size_t grassCount = 0;
    std::map<const MeshData*, MeshBuffers> props;
    std::vector<Vertex> deformed;
    std::vector<DrawItem> opaque;
    std::vector<DrawItem> translucent;
};

GlRenderer::GlRenderer(const std::string& shaderDirectory) : implementation_(std::make_unique<Implementation>(shaderDirectory))
{
}

GlRenderer::~GlRenderer() = default;

double GlRenderer::drawingTime() const
{
    return implementation_->drawingTime;
}

void GlRenderer::draw(Game& game, int width, int height, double scale, const OverlayImage& overlay)
{
    implementation_->draw(game, width, height, scale, overlay);
}

GlRenderer::Implementation::Implementation(const std::string& shaderDirectory)
    : programs(shaderDirectory), binder(textures), effects(programs, samplers, textures, allocator), water(samplers, textures, allocator)
{
    glCreateVertexArrays(1, &empty);
    glCreateQueries(GL_TIME_ELAPSED, static_cast<GLsizei>(timers.size()), timers.data());
    glDepthFunc(GL_LEQUAL);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
}

GlRenderer::Implementation::~Implementation()
{
    for (const GLuint layout : {meshes, cells, empty})
        glDeleteVertexArrays(1, &layout);
    glDeleteQueries(static_cast<GLsizei>(timers.size()), timers.data());
}

MeshBuffers GlRenderer::Implementation::uploadMesh(const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices,
                                                   const std::vector<MeshSection>& sections)
{
    MeshBuffers buffers;
    buffers.vertices = Buffer(vertices.data(), vertices.size() * sizeof(Vertex));
    buffers.indices = Buffer(indices.data(), indices.size() * sizeof(std::uint32_t));
    for (const MeshSection& section : sections)
        buffers.sections.push_back({section.material, section.firstIndex, section.indexCount});
    return buffers;
}

const MeshBuffers& GlRenderer::Implementation::propBuffers(const MeshData& mesh)
{
    const auto [entry, inserted] = props.try_emplace(&mesh);
    if (inserted)
        entry->second = uploadMesh(mesh.vertices, mesh.indices, mesh.sections);
    return entry->second;
}

void GlRenderer::Implementation::loadLevel(const Level& level)
{
    binder.clear();
    props.clear();
    groups.clear();
    roads.clear();
    std::map<const Shape*, std::size_t> known;
    for (const ShapeInstance& instance : level.instances) {
        if (instance.shape->details.empty())
            continue;
        const auto [entry, inserted] = known.try_emplace(instance.shape.get(), groups.size());
        if (inserted) {
            ShapeGroup group;
            group.shape = instance.shape;
            for (const ShapeDetail& detail : instance.shape->details) {
                DetailBuffers buffers{detail.pixelSize, {}};
                for (const auto& mesh : detail.meshes)
                    buffers.meshes.push_back(uploadMesh(mesh->vertices, mesh->indices, mesh->sections));
                group.details.push_back(std::move(buffers));
            }
            groups.push_back(std::move(group));
        }
        ShapeGroup& group = groups[entry->second];
        group.transforms.push_back({transformOf(instance.basis, instance.position)});
        group.centers.push_back(instance.position + instance.basis * instance.shape->center);
        group.scales.push_back(instance.scale);
    }
    for (const Road& road : level.roads)
        roads.push_back(uploadMesh(roadVertices(road), road.indices, {{road.material, 0, static_cast<std::uint32_t>(road.indices.size())}}));
    loadTerrain(level.terrain);
    water.reset(level.waters.size());
    const std::vector<GrassUniforms> blades = grassBlades(level);
    grassCount = blades.size();
    grass = Buffer(blades.data(), blades.size() * sizeof(GrassUniforms));
}

void GlRenderer::Implementation::loadTerrain(const TerrainSurface& surface)
{
    terrain = {};
    if (surface.size == 0)
        return;
    terrainHeights = colorTarget(GL_R16UI, surface.size, surface.size);
    glTextureSubImage2D(terrainHeights->id, 0, 0, 0, surface.size, surface.size, GL_RED_INTEGER, GL_UNSIGNED_SHORT, surface.heights.data());
    terrainLayers = colorTarget(GL_R8UI, surface.size, surface.size);
    glTextureSubImage2D(terrainLayers->id, 0, 0, 0, surface.size, surface.size, GL_RED_INTEGER, GL_UNSIGNED_BYTE, surface.layerIndices.data());
    terrain = terrainGeometry(surface);
    terrainVertices = Buffer(terrain.cells.data(), terrain.cells.size() * sizeof(std::uint16_t));
    terrainIndices = Buffer(terrain.indices.data(), terrain.indices.size() * sizeof(std::uint32_t));
    terrainDiffuse.fill(textures.white());
    terrainDetail.fill(textures.white());
    terrainNormal.fill(textures.flatNormal());
    for (std::size_t i = 0; i < static_cast<std::size_t>(terrain.uniforms.layerCount); ++i) {
        terrainDiffuse[i] = textures.color(surface.layers[i].diffuseMap);
        terrainDetail[i] = textures.color(surface.layers[i].detailMap);
        terrainNormal[i] = textures.normalMap(surface.layers[i].normalMap);
    }
}

void GlRenderer::Implementation::createShadowMap(int size)
{
    if (shadowMap && shadowMap->width == size)
        return;
    cascades.clear();
    shadowMap = std::make_shared<Texture>(GL_TEXTURE_2D_ARRAY, GL_DEPTH_COMPONENT32F, size, size, 1, BEAMNG_CASCADES);
    for (int cascade = 0; cascade < BEAMNG_CASCADES; ++cascade)
        cascades.push_back(std::make_unique<Framebuffer>(shadowMap, cascade));
}

void GlRenderer::Implementation::applySettings(const Game& game, int width, int height)
{
    settings = game.graphicsSettings();
    GLint mostSamples = 1;
    glGetIntegerv(GL_MAX_SAMPLES, &mostSamples);
    createShadowMap(static_cast<int>(kShadowMapSize * settings.shadowScale));
    effects.resize(width, height, std::min(settings.samples, mostSamples));
    water.resize(width, height);
    textures.setReduction(settings.textureReduction);
    if (std::exchange(textureVersion, settings.textureVersion) == settings.textureVersion)
        return;
    textures.clear();
    binder.clear();
    if (const Level* level = game.level())
        loadTerrain(level->terrain);
}

void GlRenderer::Implementation::addItem(const DrawItem& item)
{
    if (item.indexCount == 0 || item.indices == 0 || item.vertices == 0)
        return;
    (item.material->blend == BlendMode::None ? opaque : translucent).push_back(item);
}

void GlRenderer::Implementation::collectShapes(const Level& level, float viewportHeight)
{
    const Frustum frustum(setup.uniforms.viewProjection);
    const float pixelScale = viewportHeight / (2.0f * std::tan(setup.fieldOfView * 0.5f));
    for (const ShapeGroup& group : groups) {
        std::vector<std::vector<InstanceUniforms>> chosen(group.details.size());
        for (std::size_t i = 0; i < group.transforms.size(); ++i) {
            const float radius = group.shape->radius * group.scales[i];
            const float distance = length(group.centers[i] - setup.camera.position);
            if (distance >= radius + kSecondCascadeEnd && !frustum.contains(group.centers[i], radius))
                continue;
            const float pixels = radius * 2.0f / std::fmax(distance, 0.1f) * pixelScale * settings.meshDetail;
            if (pixels < 2.0f)
                continue;
            std::size_t detail = 0;
            while (detail + 1 < group.details.size() && group.details[detail].pixelSize > pixels)
                ++detail;
            chosen[detail].push_back(group.transforms[i]);
        }
        for (std::size_t detail = 0; detail < chosen.size(); ++detail) {
            if (chosen[detail].empty())
                continue;
            DrawItem item;
            item.instances = allocator.upload(chosen[detail]);
            item.instanceCount = chosen[detail].size();
            for (const MeshBuffers& mesh : group.details[detail].meshes) {
                item.vertices = mesh.vertices.id();
                item.indices = mesh.indices.id();
                for (const SectionDraw& section : mesh.sections) {
                    item.firstIndex = section.firstIndex;
                    item.indexCount = section.indexCount;
                    item.material = &binder.bindingFor(level.materials, section.material);
                    addItem(item);
                }
            }
        }
    }
}

void GlRenderer::Implementation::collectRoads(const Level& level)
{
    if (roads.empty())
        return;
    DrawItem item;
    item.instances = upload(InstanceUniforms{transformOf({}, {})});
    for (const MeshBuffers& road : roads) {
        item.vertices = road.vertices.id();
        item.indices = road.indices.id();
        item.indexCount = road.sections.front().indexCount;
        item.material = &binder.bindingFor(level.materials, road.sections.front().material);
        if (item.indexCount > 0)
            translucent.push_back(item);
    }
}

void GlRenderer::Implementation::collectVehicles(Game& game)
{
    std::vector<Vehicle*> vehicles;
    for (int slot = 0; slot < game.engine()->slotCount(); ++slot)
        vehicles.push_back(game.engine()->vehicle(slot));
    std::sort(vehicles.begin(), vehicles.end(), [&](const Vehicle* a, const Vehicle* b) {
        return length(a->drawnOrigin() - setup.camera.position) > length(b->drawnOrigin() - setup.camera.position);
    });
    for (Vehicle* vehicle : vehicles)
        collectVehicle(*vehicle, game.level()->materials, game.vehicleColor(vehicle->slot()));
}

void GlRenderer::Implementation::collectVehicle(Vehicle& vehicle, const MaterialLibrary& materials, Color4 paint)
{
    const MeshContainer& container = *vehicle.meshes();
    vehicle.updateVisuals();
    const BufferSlice body = upload(InstanceUniforms{transformOf({}, vehicle.drawnOrigin())});
    const auto addSections = [&](DrawItem item, const std::string& name, const std::vector<MeshSection>& sections) {
        item.painted = true;
        item.paint = paint;
        item.opacity = container.getAlpha(name);
        if (item.opacity <= 0.0f)
            return;
        for (const MeshSection& section : sections) {
            item.firstIndex = section.firstIndex;
            item.indexCount = section.indexCount;
            item.material = &binder.bindingFor(materials, container.materialFor(name, section.material));
            addItem(item);
        }
    };
    for (int i = 0; i < vehicle.flexMeshCount(); ++i) {
        FlexMesh& mesh = *vehicle.flexMesh(i);
        if (!mesh.ready() || !mesh.source() || mesh.indices().empty())
            continue;
        mesh.deform(deformed);
        if (deformed.empty())
            continue;
        const BufferSlice vertices = allocator.upload(deformed);
        const BufferSlice indices = allocator.upload(mesh.indices());
        DrawItem item;
        item.vertices = vertices.buffer;
        item.vertexOffset = vertices.offset;
        item.indices = indices.buffer;
        item.instances = body;
        std::vector<MeshSection> sections = mesh.source()->sections;
        for (MeshSection& section : sections)
            section.firstIndex += static_cast<std::uint32_t>(static_cast<std::size_t>(indices.offset) / sizeof(std::uint32_t));
        addSections(item, mesh.name(), sections);
    }
    for (int i = 0; i < vehicle.propCount(); ++i) {
        const Prop& prop = *vehicle.prop(i);
        const MeshData* mesh = prop.mesh();
        if (!mesh || prop.light())
            continue;
        const Matrix3 rotation = prop.placement().rotation * transpose(mesh->pivotRotation);
        const MeshBuffers& buffers = propBuffers(*mesh);
        DrawItem item;
        item.vertices = buffers.vertices.id();
        item.indices = buffers.indices.id();
        item.instances = upload(InstanceUniforms{transformOf(rotation, vehicle.drawnOrigin() + prop.placement().position - rotation * mesh->pivot)});
        addSections(item, prop.name(), mesh->sections);
    }
}

void GlRenderer::Implementation::bindMesh(const DrawItem& item)
{
    glVertexArrayVertexBuffer(meshes, 0, item.vertices, item.vertexOffset, sizeof(Vertex));
    glVertexArrayElementBuffer(meshes, item.indices);
    bindStorage(item.instances);
}

void GlRenderer::Implementation::bindLighting()
{
    samplers.bind(kShadowUnit, *shadowMap, samplers.shadow);
    samplers.bind(kOcclusionUnit, scene.occlusion ? *scene.occlusion : *textures.white(), samplers.smooth);
}

void GlRenderer::Implementation::drawShadows()
{
    setDepth(true, true);
    setCulling(false);
    setBlend(BlendMode::None);
    glEnable(GL_DEPTH_CLAMP);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 2.0f);
    glBindVertexArray(meshes);
    programs.use("shadow", "shadow");
    for (std::size_t cascade = 0; cascade < cascades.size(); ++cascade) {
        cascades[cascade]->bind();
        cascades[cascade]->clearDepth();
        bindBlock(kPassBlock, upload(setup.uniforms.shadowMatrices[cascade]));
        for (const DrawItem& item : opaque) {
            if (!item.material->castShadows || item.opacity < 1.0f)
                continue;
            MaterialUniforms material = item.material->uniforms;
            if (material.layerCount > 1)
                material.alphaTest = 0;
            bindMesh(item);
            bindBlock(kMaterialBlock, upload(material));
            samplers.bind(0, *item.material->diffuse[0], samplers.surface);
            glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(item.indexCount), GL_UNSIGNED_INT, indexOffset(item.firstIndex),
                                    static_cast<GLsizei>(item.instanceCount));
        }
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_DEPTH_CLAMP);
}

void GlRenderer::Implementation::drawPrepass()
{
    effects.prepass().bind();
    effects.prepass().clear(0.0f, -1.0f, 0.0f, 1.0f);
    setDepth(true, true);
    setBlend(BlendMode::None);
    glFrontFace(GL_CCW);
    glBindVertexArray(meshes);
    programs.use("mesh", "mesh_prepass");
    for (const DrawItem& item : opaque) {
        if (item.opacity < 1.0f)
            continue;
        setCulling(!item.material->doubleSided);
        bindMesh(item);
        bindBlock(kMaterialBlock, upload(item.material->uniforms));
        samplers.bind(0, *item.material->diffuse[0], samplers.surface);
        glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(item.indexCount), GL_UNSIGNED_INT, indexOffset(item.firstIndex),
                                static_cast<GLsizei>(item.instanceCount));
    }
    if (terrain.chunks.empty())
        return;
    programs.use("terrain", "terrain_prepass");
    drawTerrainChunks(terrain.uniforms);
}

void GlRenderer::Implementation::drawItems(const std::vector<DrawItem>& items)
{
    bindLighting();
    glBindVertexArray(meshes);
    glFrontFace(scene.winding);
    programs.use("mesh", "mesh");
    for (const DrawItem& item : items) {
        const MaterialBinding& material = *item.material;
        MaterialUniforms values = material.uniforms;
        values.opacity = item.opacity;
        for (std::size_t layer = 0; item.painted && layer < material.painted.size(); ++layer) {
            if (material.painted[layer])
                values.layers[layer].diffuseColor = values.layers[layer].diffuseColor * simd_make_float4(item.paint.r, item.paint.g, item.paint.b, item.paint.a);
        }
        setBlend(item.opacity < 1.0f && material.blend == BlendMode::None ? BlendMode::Mix : material.blend);
        setCulling(!material.doubleSided);
        bindMesh(item);
        bindBlock(kMaterialBlock, upload(values));
        for (GLuint layer = 0; layer < BEAMNG_MATERIAL_LAYERS; ++layer) {
            samplers.bind(layer, *material.diffuse[layer], samplers.surface);
            samplers.bind(4 + layer, *material.normals[layer], samplers.surface);
            samplers.bind(8 + layer, *material.speculars[layer], samplers.surface);
        }
        samplers.bind(12, *material.detail, samplers.surface);
        samplers.bind(13, *material.environment, samplers.clamped);
        glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(item.indexCount), GL_UNSIGNED_INT, indexOffset(item.firstIndex),
                                static_cast<GLsizei>(item.instanceCount));
    }
}

void GlRenderer::Implementation::drawTerrain()
{
    if (terrain.chunks.empty())
        return;
    TerrainUniforms values = terrain.uniforms;
    for (TerrainLayerUniforms& layer : values.layers)
        layer.sizes.z *= settings.terrainDetail;
    setBlend(BlendMode::None);
    programs.use("terrain", "terrain");
    samplers.bind(1, *terrainLayers, samplers.point);
    for (GLuint layer = 0; layer < BEAMNG_TERRAIN_LAYERS; ++layer) {
        samplers.bind(2 + layer, *terrainDiffuse[layer], samplers.surface);
        samplers.bind(10 + layer, *terrainDetail[layer], samplers.surface);
        samplers.bind(18 + layer, *terrainNormal[layer], samplers.surface);
    }
    bindLighting();
    drawTerrainChunks(values);
}

void GlRenderer::Implementation::drawTerrainChunks(const TerrainUniforms& values)
{
    const Frustum frustum(scene.viewProjection);
    setCulling(false);
    bindBlock(kTerrainBlock, upload(values));
    samplers.bind(0, *terrainHeights, samplers.point);
    glVertexArrayVertexBuffer(cells, 0, terrainVertices.id(), 0, 2 * sizeof(std::uint16_t));
    glVertexArrayElementBuffer(cells, terrainIndices.id());
    glBindVertexArray(cells);
    for (const TerrainChunk& chunk : terrain.chunks) {
        if (frustum.contains(chunk.center, chunk.radius))
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(chunk.indexCount), GL_UNSIGNED_INT, indexOffset(chunk.firstIndex));
    }
}

void GlRenderer::Implementation::drawSolid()
{
    setDepth(true, true);
    drawItems(opaque);
    drawTerrain();
}

void GlRenderer::Implementation::drawSky(const Level& level)
{
    setDepth(true, false);
    setCulling(false);
    setBlend(BlendMode::None);
    glBindVertexArray(empty);
    programs.use("sky", "sky");
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (!level.clouds.enabled)
        return;
    setBlend(BlendMode::Mix);
    programs.use("cloud", "cloud");
    samplers.bind(0, *textures.color(level.clouds.texture), samplers.surface);
    glDrawArrays(GL_TRIANGLES, 0, kCloudVertices);
}

void GlRenderer::Implementation::drawGrass(const Level& level)
{
    const auto count = static_cast<GLsizei>(static_cast<float>(grassCount) * settings.grassDensity);
    if (count < 1)
        return;
    const GrassDescription& cover = level.grass.front();
    setCulling(false);
    setBlend(BlendMode::None);
    glBindVertexArray(empty);
    programs.use("grass", "grass");
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, kStorage, grass.id());
    bindBlock(kPassBlock, upload(simd_make_float4(cover.dissolveRadius, cover.radius, 0.0f, 0.0f)));
    samplers.bind(0, *binder.bindingFor(level.materials, cover.material).diffuse[0], samplers.clamped);
    bindLighting();
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, count);
}

void GlRenderer::Implementation::drawMarks(const Game& game)
{
    const std::vector<ColoredVertex> vertices = settings.decals ? markVertices(game) : std::vector<ColoredVertex>{};
    if (vertices.empty())
        return;
    setCulling(false);
    setBlend(BlendMode::Mix);
    glBindVertexArray(empty);
    programs.use("colored", "mark");
    bindStorage(allocator.upload(vertices));
    samplers.bind(0, *textures.color("art/shapes/particles/particle_smoke_soft_01.dds"), samplers.surface);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
}

void GlRenderer::Implementation::drawWater(const Level& level)
{
    setCulling(false);
    setBlend(BlendMode::None);
    glBindVertexArray(empty);
    programs.use("water", "water");
    for (std::size_t i = 0; i < level.waters.size(); ++i) {
        const WaterVolume& volume = level.waters[i];
        const int count = water.bind(i, volume, waterRefracted, settings.waterReflections && volume.planarReflection && water.seen(i));
        water.beginCounting(i);
        glDrawArrays(GL_TRIANGLES, 0, count);
        water.endCounting();
    }
    if (!waterRefracted)
        return;
    for (std::size_t i = 0; i < level.waters.size(); ++i) {
        if (!level.waters[i].contains(setup.camera.position))
            continue;
        setDepth(false, false);
        setBlend(BlendMode::Mix);
        programs.use("sky", "underwater");
        water.bind(i, level.waters[i], true, false);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        setDepth(true, false);
    }
}

void GlRenderer::Implementation::drawWaterView(const Framebuffer& target, const Level& level, FrameUniforms values, GLenum winding)
{
    values.options &= ~FRAME_OCCLUSION;
    const SceneView before = scene;
    scene = {values.viewProjection, upload(values), nullptr, winding};
    bindBlock(kFrameBlock, scene.uniforms);
    target.bind();
    target.clear(0.0f, 0.0f, 0.0f, 1.0f);
    drawSolid();
    drawSky(level);
    scene = before;
    bindBlock(kFrameBlock, scene.uniforms);
}

void GlRenderer::Implementation::drawWaterViews(const Level& level)
{
    waterRefracted = false;
    for (std::size_t i = 0; i < level.waters.size(); ++i) {
        const WaterVolume& volume = level.waters[i];
        waterRefracted = waterRefracted || volume.contains(setup.camera.position) || water.seen(i);
        if (!settings.waterReflections || !volume.planarReflection || !water.seen(i) || setup.camera.position.z <= volume.position.z)
            continue;
        const Framebuffer& target = water.reflection(i, volume);
        const float pixel = 1.0f / static_cast<float>(target.color->width);
        drawWaterView(target, level, setup.mirrored(volume.position.z, simd_make_float2(pixel, pixel)), GL_CW);
    }
    if (!waterRefracted)
        return;
    const Framebuffer& target = water.refraction();
    FrameUniforms values = setup.uniforms;
    values.screen.x = 1.0f / static_cast<float>(target.color->width);
    values.screen.y = 1.0f / static_cast<float>(target.color->height);
    drawWaterView(target, level, values, GL_CCW);
}

void GlRenderer::Implementation::drawParticles(const Game& game)
{
    setCulling(false);
    glBindVertexArray(empty);
    programs.use("sprite", "sprite");
    samplers.bind(1, *effects.prepass().color, samplers.smooth);
    for (const auto& [look, sprites] : spriteBatches(game, setup.uniforms)) {
        setBlend(look.first ? BlendMode::Add : BlendMode::Mix);
        bindStorage(allocator.upload(sprites));
        samplers.bind(0, *textures.color(look.second), samplers.clamped);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(sprites.size()));
    }
}

void GlRenderer::Implementation::drawDebug(Vehicle& vehicle)
{
    const std::vector<ColoredVertex> vertices = debugVertices(vehicle);
    if (vertices.empty())
        return;
    setDepth(false, false);
    setBlend(BlendMode::Mix);
    glBindVertexArray(empty);
    programs.use("colored", "colored");
    bindStorage(allocator.upload(vertices));
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(vertices.size()));
}

void GlRenderer::Implementation::drawScene(Game& game, const Level& level)
{
    effects.scene().bind();
    effects.scene().clear(0.0f, 0.0f, 0.0f, 1.0f);
    drawSolid();
    drawGrass(level);
    drawSky(level);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -8.0f);
    const auto firstGlass = std::find_if(translucent.begin(), translucent.end(), [](const DrawItem& item) { return item.painted; });
    drawItems({translucent.begin(), firstGlass});
    drawMarks(game);
    glDisable(GL_POLYGON_OFFSET_FILL);
    drawWater(level);
    drawItems({firstGlass, translucent.end()});
    drawParticles(game);
    for (int slot = 0; slot < game.engine()->slotCount(); ++slot)
        drawDebug(*game.engine()->vehicle(slot));
    effects.resolveScene();
}

void GlRenderer::Implementation::drawLevel(Game& game, const Level& level, int width, int height)
{
    if (std::exchange(levelNumber, game.levelNumber()) != game.levelNumber())
        loadLevel(level);
    water.beginFrame();
    setup.prepare(game, settings, simd_make_float2(static_cast<float>(width), static_cast<float>(height)), static_cast<float>(shadowMap->width));
    scene = {setup.uniforms.viewProjection, upload(setup.uniforms), nullptr, GL_CCW};
    bindBlock(kFrameBlock, scene.uniforms);
    collectShapes(level, static_cast<float>(height));
    collectRoads(level);
    collectVehicles(game);
    if (settings.shadows)
        drawShadows();
    effects.skipOcclusion();
    if (needsPrepass(settings))
        drawPrepass();
    if (settings.occlusion.enabled) {
        setDepth(false, false);
        setCulling(false);
        setBlend(BlendMode::None);
        effects.drawOcclusion(settings.occlusion, setup.postView(game, settings));
    }
    scene.occlusion = effects.occlusion();
    drawWaterViews(level);
    drawScene(game, level);
}

void GlRenderer::Implementation::show(const Framebuffer* picture, int width, int height)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    if (picture) {
        const Texture& source = *picture->color;
        glBlitNamedFramebuffer(picture->id, 0, 0, 0, source.width, source.height, 0, height, width, 0, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        return;
    }
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void GlRenderer::Implementation::drawOverlay(const OverlayImage& overlay, int width, int height)
{
    if (!overlay.pixels || overlay.width <= 0 || overlay.height <= 0)
        return;
    const bool resized = !overlayTexture || overlayTexture->width != overlay.width || overlayTexture->height != overlay.height;
    if (resized)
        overlayTexture = colorTarget(GL_RGBA8, overlay.width, overlay.height);
    if (resized || overlay.changed)
        glTextureSubImage2D(overlayTexture->id, 0, 0, 0, overlay.width, overlay.height, GL_BGRA, GL_UNSIGNED_BYTE, overlay.pixels);
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glViewport(0, 0, width, height);
    setDepth(false, false);
    setCulling(false);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(empty);
    programs.use("screen", "picture");
    samplers.bind(0, *overlayTexture, samplers.smooth);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void GlRenderer::Implementation::beginTiming()
{
    timer = (timer + 1) % timers.size();
    if (std::exchange(timed[timer], true)) {
        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(timers[timer], GL_QUERY_RESULT, &nanoseconds);
        drawingTime = static_cast<double>(nanoseconds) * 1.0e-9;
    }
    glBeginQuery(GL_TIME_ELAPSED, timers[timer]);
}

void GlRenderer::Implementation::draw(Game& game, int width, int height, double scale, const OverlayImage& overlay)
{
    const int sceneWidth = std::max(static_cast<int>(std::lround(width * scale)), 1);
    const int sceneHeight = std::max(static_cast<int>(std::lround(height * scale)), 1);
    allocator.begin();
    beginTiming();
    opaque.clear();
    translucent.clear();
    glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
    applySettings(game, sceneWidth, sceneHeight);
    const Framebuffer* picture = nullptr;
    if (const Level* level = game.level()) {
        drawLevel(game, *level, sceneWidth, sceneHeight);
        glBindVertexArray(empty);
        picture = &effects.drawFinal(settings, setup.postView(game, settings));
    }
    show(picture, width, height);
    drawOverlay(overlay, width, height);
    glEndQuery(GL_TIME_ELAPSED);
    allocator.end();
}

}
