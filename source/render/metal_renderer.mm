#include "render/metal_renderer.h"

#include "game/game.h"
#include "platform/file_system.h"
#include "platform/log.h"
#include "render/effect_geometry.h"
#include "render/frame_allocator.h"
#include "render/frame_setup.h"
#include "render/level_geometry.h"
#include "render/material_binder.h"
#include "render/post_effects.h"
#include "render/shader_types.h"
#include "render/view_math.h"
#include "render/water_renderer.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace beamng {

namespace {

constexpr MTLPixelFormat kOutputFormat = MTLPixelFormatBGRA8Unorm;
constexpr MTLPixelFormat kSceneFormat = MTLPixelFormatRG11B10Float;
constexpr MTLPixelFormat kPrepassFormat = MTLPixelFormatRGBA16Float;
constexpr MTLPixelFormat kDepthFormat = MTLPixelFormatDepth32Float;

struct SectionDraw {
    std::string material;
    NSUInteger firstIndex = 0;
    NSUInteger indexCount = 0;
};

struct MeshBuffers {
    id<MTLBuffer> vertices = nil;
    id<MTLBuffer> indices = nil;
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

struct FlexBuffers {
    std::array<id<MTLBuffer>, kFramesInFlight> vertices{};
    id<MTLBuffer> indices = nil;
};

struct DrawItem {
    id<MTLBuffer> vertices = nil;
    NSUInteger vertexOffset = 0;
    id<MTLBuffer> indices = nil;
    NSUInteger firstIndex = 0;
    NSUInteger indexCount = 0;
    BufferSlice instances;
    NSUInteger instanceCount = 1;
    const MaterialBinding* material = nullptr;
    bool painted = false;
    Color4 paint;
    float opacity = 1.0f;
};

struct Pipelines {
    std::map<std::pair<BlendMode, bool>, id<MTLRenderPipelineState>> mesh;
    id<MTLRenderPipelineState> meshShadow = nil;
    id<MTLRenderPipelineState> meshPrepass = nil;
    id<MTLRenderPipelineState> terrainPrepass = nil;
    id<MTLRenderPipelineState> terrain = nil;
    id<MTLRenderPipelineState> sky = nil;
    id<MTLRenderPipelineState> clouds = nil;
    id<MTLRenderPipelineState> water = nil;
    id<MTLRenderPipelineState> underwater = nil;
    id<MTLRenderPipelineState> grass = nil;
    id<MTLRenderPipelineState> sprites = nil;
    id<MTLRenderPipelineState> additiveSprites = nil;
    id<MTLRenderPipelineState> lines = nil;
    id<MTLRenderPipelineState> marks = nil;
};

struct SceneView {
    const Pipelines* pipelines = nullptr;
    simd_float4x4 viewProjection;
    BufferSlice uniforms;
    id<MTLTexture> occlusion = nil;
    MTLWinding winding = MTLWindingCounterClockwise;
};

void configureBlend(MTLRenderPipelineColorAttachmentDescriptor* target, BlendMode mode)
{
    target.blendingEnabled = mode != BlendMode::None;
    target.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
    target.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    target.sourceAlphaBlendFactor = MTLBlendFactorZero;
    target.destinationAlphaBlendFactor = MTLBlendFactorOne;
    if (mode == BlendMode::Add || mode == BlendMode::AddAlpha) {
        target.destinationRGBBlendFactor = MTLBlendFactorOne;
    } else if (mode == BlendMode::Subtract) {
        target.sourceRGBBlendFactor = MTLBlendFactorZero;
        target.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceColor;
    } else if (mode == BlendMode::Multiply) {
        target.sourceRGBBlendFactor = MTLBlendFactorDestinationColor;
        target.destinationRGBBlendFactor = MTLBlendFactorZero;
    }
}

}

struct MetalRenderer::Implementation {
    Implementation(MTKView* view, const std::string& shaderDirectory);

    void draw(Game& game, MTKView* view, const FrameRequest& request);

    bool createLibrary(const std::string& shaderDirectory);
    void createScenePipelines(NSUInteger samples);
    Pipelines scenePipelines(NSUInteger samples);
    void createShadowMap(NSUInteger size);
    id<MTLRenderPipelineState> pipeline(NSString* vertexName, NSString* fragmentName, BlendMode blend, NSUInteger samples, MTLPixelFormat format = kSceneFormat, bool cutout = false);
    void applySettings(const Game& game, CGSize size);
    id<MTLDepthStencilState> depthState(MTLCompareFunction compare, bool write);
    id<MTLBuffer> staticBuffer(const void* data, std::size_t size);
    MeshBuffers uploadMesh(const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices, const std::vector<MeshSection>& sections);

    void loadLevel(const Level& level);
    void loadTerrain(const TerrainSurface& terrain);
    void loadGrass(const Level& level);
    void loadRoads(const Level& level);
    const MeshBuffers& propBuffers(const MeshData& mesh);

    void prepareFrame(Game& game, CGSize viewSize);
    void collectShapes(const Level& level, float viewportHeight);
    void collectVehicles(Game& game);
    void collectVehicle(Vehicle& vehicle, const MaterialLibrary& materials, Color4 paint);
    void addItem(const DrawItem& item);

    void drawShadows(id<MTLCommandBuffer> commands);
    void drawPrepass(id<MTLCommandBuffer> commands);
    void drawScene(id<MTLRenderCommandEncoder> encoder, Game& game);
    void drawTerrainChunks(id<MTLRenderCommandEncoder> encoder);
    void drawItems(id<MTLRenderCommandEncoder> encoder, const std::vector<DrawItem>& items);
    void drawTerrain(id<MTLRenderCommandEncoder> encoder);
    void bindScene(id<MTLRenderCommandEncoder> encoder);
    void drawSky(id<MTLRenderCommandEncoder> encoder, const Level& level);
    void drawSolid(id<MTLRenderCommandEncoder> encoder, Game& game);
    void drawWater(id<MTLRenderCommandEncoder> encoder, const Level& level);
    void drawWaterViews(id<MTLCommandBuffer> commands, Game& game);
    void drawWaterView(id<MTLCommandBuffer> commands, MTLRenderPassDescriptor* pass, Game& game, FrameUniforms values, MTLWinding winding);
    void drawGrass(id<MTLRenderCommandEncoder> encoder, const Level& level);
    void drawMarks(id<MTLRenderCommandEncoder> encoder, const Game& game);
    void drawParticles(id<MTLRenderCommandEncoder> encoder, const Game& game);
    void drawDebug(id<MTLRenderCommandEncoder> encoder, Vehicle& vehicle);

    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLLibrary> library = nil;
    TextureCache textures;
    MaterialBinder binder;
    FrameAllocator allocator;
    dispatch_semaphore_t available = dispatch_semaphore_create(kFramesInFlight);
    int frame = 0;
    std::shared_ptr<std::atomic<double>> drawingTime = std::make_shared<std::atomic<double>>(0.0);
    double waitingTime = 0.0;

    Pipelines pipelines;
    Pipelines plainPipelines;
    SceneView scene;
    WaterRenderer water;
    bool waterRefracted = false;
    id<MTLDepthStencilState> depthWrite = nil;
    id<MTLDepthStencilState> depthRead = nil;
    id<MTLDepthStencilState> depthIgnore = nil;
    id<MTLTexture> shadowMap = nil;
    std::unique_ptr<PostEffects> effects;
    GraphicsSettings settings;
    NSUInteger sampleCount = 0;
    int textureVersion = 0;

    int levelNumber = 0;
    std::vector<ShapeGroup> groups;
    std::vector<MeshBuffers> roads;
    TerrainGeometry terrain_;
    id<MTLBuffer> terrainVertices = nil;
    id<MTLBuffer> terrainIndices = nil;
    id<MTLTexture> terrainHeights = nil;
    id<MTLTexture> terrainLayers = nil;
    std::vector<id<MTLTexture>> terrainDiffuse;
    std::vector<id<MTLTexture>> terrainDetail;
    std::vector<id<MTLTexture>> terrainNormal;
    id<MTLBuffer> grass = nil;
    NSUInteger grassCount = 0;
    std::map<int, std::vector<FlexBuffers>> flexes;
    std::vector<Vertex> deformed;
    std::map<const MeshData*, MeshBuffers> props;

    FrameSetup setup;
    BufferSlice frameSlice;
    std::vector<DrawItem> opaque;
    std::vector<DrawItem> translucent;
};

MetalRenderer::MetalRenderer(MTKView* view, const std::string& shaderDirectory)
    : implementation_(std::make_unique<Implementation>(view, shaderDirectory))
{
}

MetalRenderer::~MetalRenderer() = default;

double MetalRenderer::drawingTime() const
{
    return implementation_->drawingTime->load();
}

double MetalRenderer::waitingTime() const
{
    return implementation_->waitingTime;
}

void MetalRenderer::draw(Game& game, MTKView* view, const FrameRequest& request)
{
    implementation_->draw(game, view, request);
}

MetalRenderer::Implementation::Implementation(MTKView* view, const std::string& shaderDirectory)
    : device(view.device), queue([view.device newCommandQueue]), textures(device), binder(textures), allocator(device), water(device, textures)
{
    view.colorPixelFormat = kOutputFormat;
    view.depthStencilPixelFormat = MTLPixelFormatInvalid;
    view.sampleCount = 1;
    view.clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    if (!createLibrary(shaderDirectory))
        std::exit(EXIT_FAILURE);
    effects = std::make_unique<PostEffects>(device, library, textures, kOutputFormat);
    depthWrite = depthState(MTLCompareFunctionLessEqual, true);
    depthRead = depthState(MTLCompareFunctionLessEqual, false);
    depthIgnore = depthState(MTLCompareFunctionAlways, false);
}

void MetalRenderer::Implementation::createShadowMap(NSUInteger size)
{
    if (shadowMap && shadowMap.width == size)
        return;
    MTLTextureDescriptor* description = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:kDepthFormat width:size height:size mipmapped:NO];
    description.textureType = MTLTextureType2DArray;
    description.arrayLength = BEAMNG_CASCADES;
    description.storageMode = MTLStorageModePrivate;
    description.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    shadowMap = [device newTextureWithDescriptor:description];
}

bool MetalRenderer::Implementation::createLibrary(const std::string& shaderDirectory)
{
    const std::string types = files::readFile(shaderDirectory + "/shader_types.h").value_or("");
    std::string source = files::readFile(shaderDirectory + "/shaders.metal").value_or("");
    const std::string include = "#include \"shader_types.h\"";
    const std::size_t at = source.find(include);
    if (at == std::string::npos || types.empty()) {
        log::error("shaders are missing in " + shaderDirectory);
        return false;
    }
    source.replace(at, include.size(), types.substr(types.find("#include")));
    for (const char* part : {"/post_effects.metal", "/water.metal"})
        source += files::readFile(shaderDirectory + part).value_or("");
    NSError* error = nil;
    library = [device newLibraryWithSource:[NSString stringWithUTF8String:source.c_str()] options:nil error:&error];
    if (!library) {
        log::error(error.localizedDescription.UTF8String);
        return false;
    }
    pipelines.meshPrepass = pipeline(@"meshVertex", @"meshPrepassFragment", BlendMode::None, 1, kPrepassFormat);
    pipelines.terrainPrepass = pipeline(@"terrainVertex", @"terrainPrepassFragment", BlendMode::None, 1, kPrepassFormat);
    MTLRenderPipelineDescriptor* shadow = [MTLRenderPipelineDescriptor new];
    shadow.vertexFunction = [library newFunctionWithName:@"shadowVertex"];
    shadow.fragmentFunction = [library newFunctionWithName:@"shadowFragment"];
    shadow.depthAttachmentPixelFormat = kDepthFormat;
    pipelines.meshShadow = [device newRenderPipelineStateWithDescriptor:shadow error:&error];
    if (!pipelines.meshShadow)
        log::error(error.localizedDescription.UTF8String);
    return pipelines.meshShadow != nil;
}

void MetalRenderer::Implementation::createScenePipelines(NSUInteger samples)
{
    if (std::exchange(sampleCount, samples) == samples)
        return;
    pipelines = scenePipelines(samples);
    if (!plainPipelines.terrain)
        plainPipelines = scenePipelines(1);
}

Pipelines MetalRenderer::Implementation::scenePipelines(NSUInteger samples)
{
    Pipelines result = pipelines;
    for (const BlendMode mode : {BlendMode::None, BlendMode::Mix, BlendMode::Add, BlendMode::AddAlpha, BlendMode::Subtract, BlendMode::Multiply})
        for (const bool cutout : {false, true})
            result.mesh[{mode, cutout}] = pipeline(@"meshVertex", @"meshFragment", mode, samples, kSceneFormat, cutout);
    result.terrain = pipeline(@"terrainVertex", @"terrainFragment", BlendMode::None, samples);
    result.sky = pipeline(@"skyVertex", @"skyFragment", BlendMode::None, samples);
    result.clouds = pipeline(@"cloudVertex", @"cloudFragment", BlendMode::Mix, samples);
    result.water = pipeline(@"waterVertex", @"waterFragment", BlendMode::None, samples);
    result.underwater = pipeline(@"skyVertex", @"underwaterFragment", BlendMode::Mix, samples);
    result.grass = pipeline(@"grassVertex", @"grassFragment", BlendMode::None, samples);
    result.sprites = pipeline(@"spriteVertex", @"spriteFragment", BlendMode::Mix, samples);
    result.additiveSprites = pipeline(@"spriteVertex", @"spriteFragment", BlendMode::Add, samples);
    result.lines = pipeline(@"coloredVertex", @"coloredFragment", BlendMode::Mix, samples);
    result.marks = pipeline(@"coloredVertex", @"markFragment", BlendMode::Mix, samples);
    return result;
}

id<MTLRenderPipelineState> MetalRenderer::Implementation::pipeline(NSString* vertexName, NSString* fragmentName, BlendMode blend, NSUInteger samples,
                                                                       MTLPixelFormat format, bool cutout)
{
    MTLRenderPipelineDescriptor* description = [MTLRenderPipelineDescriptor new];
    description.vertexFunction = [library newFunctionWithName:vertexName];
    MTLFunctionConstantValues* constants = [MTLFunctionConstantValues new];
    [constants setConstantValue:&cutout type:MTLDataTypeBool atIndex:0];
    description.fragmentFunction = [library newFunctionWithName:fragmentName constantValues:constants error:nil];
    description.rasterSampleCount = samples;
    description.depthAttachmentPixelFormat = kDepthFormat;
    description.colorAttachments[0].pixelFormat = format;
    configureBlend(description.colorAttachments[0], blend);
    NSError* error = nil;
    id<MTLRenderPipelineState> state = [device newRenderPipelineStateWithDescriptor:description error:&error];
    if (!state) {
        log::error(std::string(fragmentName.UTF8String) + ": " + error.localizedDescription.UTF8String);
        std::exit(EXIT_FAILURE);
    }
    return state;
}

id<MTLDepthStencilState> MetalRenderer::Implementation::depthState(MTLCompareFunction compare, bool write)
{
    MTLDepthStencilDescriptor* description = [MTLDepthStencilDescriptor new];
    description.depthCompareFunction = compare;
    description.depthWriteEnabled = write;
    return [device newDepthStencilStateWithDescriptor:description];
}

id<MTLBuffer> MetalRenderer::Implementation::staticBuffer(const void* data, std::size_t size)
{
    return size == 0 ? nil : [device newBufferWithBytes:data length:size options:MTLResourceStorageModeShared];
}

MeshBuffers MetalRenderer::Implementation::uploadMesh(const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices,
                                                      const std::vector<MeshSection>& sections)
{
    MeshBuffers buffers;
    buffers.vertices = staticBuffer(vertices.data(), vertices.size() * sizeof(Vertex));
    buffers.indices = staticBuffer(indices.data(), indices.size() * sizeof(std::uint32_t));
    for (const MeshSection& section : sections)
        buffers.sections.push_back({section.material, section.firstIndex, section.indexCount});
    return buffers;
}

void MetalRenderer::Implementation::loadLevel(const Level& level)
{
    groups.clear();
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
    loadTerrain(level.terrain);
    water.reset(level);
    loadRoads(level);
    loadGrass(level);
}

void MetalRenderer::Implementation::loadTerrain(const TerrainSurface& terrain)
{
    terrain_ = {};
    if (terrain.size == 0)
        return;
    const auto size = static_cast<NSUInteger>(terrain.size);
    MTLTextureDescriptor* heights = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR16Uint width:size height:size mipmapped:NO];
    terrainHeights = [device newTextureWithDescriptor:heights];
    [terrainHeights replaceRegion:MTLRegionMake2D(0, 0, size, size) mipmapLevel:0 withBytes:terrain.heights.data() bytesPerRow:size * 2];
    MTLTextureDescriptor* layers = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Uint width:size height:size mipmapped:NO];
    terrainLayers = [device newTextureWithDescriptor:layers];
    [terrainLayers replaceRegion:MTLRegionMake2D(0, 0, size, size) mipmapLevel:0 withBytes:terrain.layerIndices.data() bytesPerRow:size];

    terrain_ = terrainGeometry(terrain);
    terrainVertices = staticBuffer(terrain_.cells.data(), terrain_.cells.size() * sizeof(std::uint16_t));
    terrainIndices = staticBuffer(terrain_.indices.data(), terrain_.indices.size() * sizeof(std::uint32_t));
    terrainDiffuse.assign(BEAMNG_TERRAIN_LAYERS, textures.white());
    terrainDetail.assign(BEAMNG_TERRAIN_LAYERS, textures.white());
    terrainNormal.assign(BEAMNG_TERRAIN_LAYERS, textures.flatNormal());
    for (std::size_t i = 0; i < static_cast<std::size_t>(terrain_.uniforms.layerCount); ++i) {
        terrainDiffuse[i] = textures.color(terrain.layers[i].diffuseMap);
        terrainDetail[i] = textures.color(terrain.layers[i].detailMap);
        terrainNormal[i] = textures.normalMap(terrain.layers[i].normalMap);
    }
}

void MetalRenderer::Implementation::loadRoads(const Level& level)
{
    roads.clear();
    for (const Road& road : level.roads)
        roads.push_back(uploadMesh(roadVertices(road), road.indices, {{road.material, 0, static_cast<std::uint32_t>(road.indices.size())}}));
}

void MetalRenderer::Implementation::loadGrass(const Level& level)
{
    const std::vector<GrassUniforms> blades = grassBlades(level);
    grassCount = blades.size();
    grass = staticBuffer(blades.data(), blades.size() * sizeof(GrassUniforms));
}

const MeshBuffers& MetalRenderer::Implementation::propBuffers(const MeshData& mesh)
{
    const auto [entry, inserted] = props.try_emplace(&mesh);
    if (inserted)
        entry->second = uploadMesh(mesh.vertices, mesh.indices, mesh.sections);
    return entry->second;
}

void MetalRenderer::Implementation::prepareFrame(Game& game, CGSize viewSize)
{
    setup.prepare(game, settings, simd_make_float2(static_cast<float>(viewSize.width), static_cast<float>(viewSize.height)), static_cast<float>(shadowMap.width));
    frameSlice = allocator.upload(&setup.uniforms, sizeof setup.uniforms);
    scene = {&pipelines, setup.uniforms.viewProjection, frameSlice, nil, MTLWindingCounterClockwise};
}

void MetalRenderer::Implementation::addItem(const DrawItem& item)
{
    if (item.indexCount == 0 || !item.indices || !item.vertices)
        return;
    (item.material->blend == BlendMode::None ? opaque : translucent).push_back(item);
}

void MetalRenderer::Implementation::collectShapes(const Level& level, float viewportHeight)
{
    const Frustum frustum(setup.uniforms.viewProjection);
    const float pixelScale = viewportHeight / (2.0f * std::tan(setup.fieldOfView * 0.5f));
    for (const ShapeGroup& group : groups) {
        std::vector<std::vector<InstanceUniforms>> chosen(group.details.size());
        for (std::size_t i = 0; i < group.transforms.size(); ++i) {
            const float radius = group.shape->radius * group.scales[i];
            const float distance = length(group.centers[i] - setup.camera.position);
            const bool nearby = distance < radius + kSecondCascadeEnd;
            if (!nearby && !frustum.contains(group.centers[i], radius))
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
                item.vertices = mesh.vertices;
                item.indices = mesh.indices;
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

void MetalRenderer::Implementation::collectVehicles(Game& game)
{
    BeamEngine& engine = *game.engine();
    std::vector<Vehicle*> vehicles;
    for (int slot = 0; slot < engine.slotCount(); ++slot)
        vehicles.push_back(engine.vehicle(slot));
    for (auto entry = flexes.begin(); entry != flexes.end();) {
        const bool present = std::any_of(vehicles.begin(), vehicles.end(), [&](const Vehicle* vehicle) { return vehicle->number() == entry->first; });
        entry = present ? std::next(entry) : flexes.erase(entry);
    }
    std::sort(vehicles.begin(), vehicles.end(), [&](const Vehicle* a, const Vehicle* b) {
        return length(a->drawnOrigin() - setup.camera.position) > length(b->drawnOrigin() - setup.camera.position);
    });
    for (Vehicle* vehicle : vehicles)
        collectVehicle(*vehicle, game.level()->materials, game.vehicleColor(vehicle->slot()));
}

void MetalRenderer::Implementation::collectVehicle(Vehicle& vehicle, const MaterialLibrary& materials, Color4 paint)
{
    std::vector<FlexBuffers>& buffersOfMeshes = flexes[vehicle.number()];
    if (buffersOfMeshes.size() != static_cast<std::size_t>(vehicle.flexMeshCount()))
        buffersOfMeshes.assign(static_cast<std::size_t>(vehicle.flexMeshCount()), {});
    const MeshContainer& container = *vehicle.meshes();
    vehicle.updateVisuals();

    const InstanceUniforms body{transformOf({}, vehicle.drawnOrigin())};
    const BufferSlice bodySlice = allocator.upload(&body, sizeof body);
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
        if (!mesh.ready() || !mesh.source())
            continue;
        FlexBuffers& buffers = buffersOfMeshes[static_cast<std::size_t>(i)];
        mesh.deform(deformed);
        const std::size_t size = deformed.size() * sizeof(Vertex);
        id<MTLBuffer> __strong& vertices = buffers.vertices[static_cast<std::size_t>(frame)];
        if (!vertices || vertices.length < size)
            vertices = [device newBufferWithLength:size options:MTLResourceStorageModeShared];
        std::memcpy(vertices.contents, deformed.data(), size);
        if (!buffers.indices || mesh.indicesChanged()) {
            buffers.indices = staticBuffer(mesh.indices().data(), mesh.indices().size() * sizeof(std::uint32_t));
            mesh.markIndicesUploaded();
        }
        DrawItem item;
        item.vertices = vertices;
        item.indices = buffers.indices;
        item.instances = bodySlice;
        addSections(item, mesh.name(), mesh.source()->sections);
    }
    for (int i = 0; i < vehicle.propCount(); ++i) {
        const Prop& prop = *vehicle.prop(i);
        const MeshData* mesh = prop.mesh();
        if (!mesh || prop.light())
            continue;
        const Matrix3 rotation = prop.placement().rotation * transpose(mesh->pivotRotation);
        const InstanceUniforms placed{transformOf(rotation, vehicle.drawnOrigin() + prop.placement().position - rotation * mesh->pivot)};
        const MeshBuffers& buffers = propBuffers(*mesh);
        DrawItem item;
        item.vertices = buffers.vertices;
        item.indices = buffers.indices;
        item.instances = allocator.upload(&placed, sizeof placed);
        addSections(item, prop.name(), mesh->sections);
    }
}

void MetalRenderer::Implementation::drawShadows(id<MTLCommandBuffer> commands)
{
    for (NSUInteger cascade = 0; cascade < BEAMNG_CASCADES; ++cascade) {
        MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.depthAttachment.texture = shadowMap;
        pass.depthAttachment.slice = cascade;
        pass.depthAttachment.loadAction = MTLLoadActionClear;
        pass.depthAttachment.storeAction = MTLStoreActionStore;
        pass.depthAttachment.clearDepth = 1.0;
        id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
        [encoder setRenderPipelineState:pipelines.meshShadow];
        [encoder setDepthStencilState:depthWrite];
        [encoder setDepthClipMode:MTLDepthClipModeClamp];
        [encoder setDepthBias:2.0f slopeScale:2.0f clamp:0.02f];
        [encoder setVertexBytes:&setup.uniforms.shadowMatrices[cascade] length:sizeof(simd_float4x4) atIndex:2];
        for (const DrawItem& item : opaque) {
            if (!item.material->castShadows || item.opacity < 1.0f)
                continue;
            [encoder setVertexBuffer:item.vertices offset:item.vertexOffset atIndex:0];
            [encoder setVertexBuffer:item.instances.buffer offset:item.instances.offset atIndex:1];
            MaterialUniforms material = item.material->uniforms;
            if (material.layerCount > 1)
                material.alphaTest = 0;
            [encoder setFragmentBytes:&material length:sizeof material atIndex:3];
            [encoder setFragmentTexture:item.material->diffuse[0] atIndex:0];
            [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:item.indexCount indexType:MTLIndexTypeUInt32
                               indexBuffer:item.indices indexBufferOffset:item.firstIndex * 4 instanceCount:item.instanceCount];
        }
        [encoder endEncoding];
    }
}

void MetalRenderer::Implementation::drawItems(id<MTLRenderCommandEncoder> encoder, const std::vector<DrawItem>& items)
{
    [encoder setFragmentTexture:shadowMap atIndex:14];
    [encoder setFragmentTexture:scene.occlusion ?: textures.white() atIndex:15];
    [encoder setFrontFacingWinding:scene.winding];
    for (const DrawItem& item : items) {
        const MaterialBinding& material = *item.material;
        MaterialUniforms values = material.uniforms;
        values.opacity = item.opacity;
        for (std::size_t layer = 0; item.painted && layer < material.painted.size(); ++layer) {
            if (material.painted[layer])
                values.layers[layer].diffuseColor *= simd_make_float4(item.paint.r, item.paint.g, item.paint.b, item.paint.a);
        }
        const BlendMode blend = item.opacity < 1.0f && material.blend == BlendMode::None ? BlendMode::Mix : material.blend;
        [encoder setRenderPipelineState:scene.pipelines->mesh.at({blend, material.uniforms.alphaTest != 0})];
        [encoder setCullMode:material.doubleSided ? MTLCullModeNone : MTLCullModeBack];
        [encoder setVertexBuffer:item.vertices offset:item.vertexOffset atIndex:0];
        [encoder setVertexBuffer:item.instances.buffer offset:item.instances.offset atIndex:1];
        [encoder setFragmentBytes:&values length:sizeof values atIndex:3];
        for (NSUInteger layer = 0; layer < BEAMNG_MATERIAL_LAYERS; ++layer) {
            [encoder setFragmentTexture:material.diffuse[layer] atIndex:layer];
            [encoder setFragmentTexture:material.normals[layer] atIndex:4 + layer];
            [encoder setFragmentTexture:material.speculars[layer] atIndex:8 + layer];
        }
        [encoder setFragmentTexture:material.detail atIndex:12];
        [encoder setFragmentTexture:material.environment atIndex:13];
        [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:item.indexCount indexType:MTLIndexTypeUInt32
                           indexBuffer:item.indices indexBufferOffset:item.firstIndex * 4 instanceCount:item.instanceCount];
    }
}

void MetalRenderer::Implementation::drawTerrain(id<MTLRenderCommandEncoder> encoder)
{
    if (terrain_.chunks.empty())
        return;
    TerrainUniforms values = terrain_.uniforms;
    for (TerrainLayerUniforms& layer : values.layers)
        layer.sizes.z *= settings.terrainDetail;
    [encoder setRenderPipelineState:scene.pipelines->terrain];
    [encoder setFragmentBytes:&values length:sizeof values atIndex:1];
    [encoder setFragmentTexture:terrainLayers atIndex:1];
    [encoder setFragmentTextures:terrainDiffuse.data() withRange:NSMakeRange(2, BEAMNG_TERRAIN_LAYERS)];
    [encoder setFragmentTextures:terrainDetail.data() withRange:NSMakeRange(10, BEAMNG_TERRAIN_LAYERS)];
    [encoder setFragmentTextures:terrainNormal.data() withRange:NSMakeRange(18, BEAMNG_TERRAIN_LAYERS)];
    [encoder setFragmentTexture:shadowMap atIndex:26];
    [encoder setFragmentTexture:scene.occlusion ?: textures.white() atIndex:27];
    drawTerrainChunks(encoder);
}

void MetalRenderer::Implementation::drawTerrainChunks(id<MTLRenderCommandEncoder> encoder)
{
    const Frustum frustum(scene.viewProjection);
    [encoder setCullMode:MTLCullModeNone];
    [encoder setVertexBuffer:terrainVertices offset:0 atIndex:0];
    [encoder setVertexBytes:&terrain_.uniforms length:sizeof terrain_.uniforms atIndex:1];
    [encoder setVertexTexture:terrainHeights atIndex:0];
    for (const TerrainChunk& chunk : terrain_.chunks) {
        if (frustum.contains(chunk.center, chunk.radius))
            [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:chunk.indexCount indexType:MTLIndexTypeUInt32
                               indexBuffer:terrainIndices indexBufferOffset:chunk.firstIndex * 4];
    }
}

void MetalRenderer::Implementation::drawGrass(id<MTLRenderCommandEncoder> encoder, const Level& level)
{
    if (static_cast<float>(grassCount) * settings.grassDensity < 1.0f)
        return;
    const GrassDescription& cover = level.grass.front();
    const simd_float4 fade = simd_make_float4(cover.dissolveRadius, cover.radius, 0.0f, 0.0f);
    [encoder setRenderPipelineState:pipelines.grass];
    [encoder setCullMode:MTLCullModeNone];
    [encoder setVertexBuffer:grass offset:0 atIndex:0];
    [encoder setVertexBytes:&fade length:sizeof fade atIndex:1];
    [encoder setFragmentTexture:binder.bindingFor(level.materials, cover.material).diffuse[0] atIndex:0];
    [encoder setFragmentTexture:shadowMap atIndex:1];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6
            instanceCount:static_cast<NSUInteger>(static_cast<float>(grassCount) * settings.grassDensity)];
}

void MetalRenderer::Implementation::drawWater(id<MTLRenderCommandEncoder> encoder, const Level& level)
{
    [encoder setCullMode:MTLCullModeNone];
    [encoder setRenderPipelineState:pipelines.water];
    for (std::size_t i = 0; i < level.waters.size(); ++i) {
        const WaterVolume& volume = level.waters[i];
        const bool reflected = settings.waterReflections && volume.planarReflection && water.seen(i);
        [encoder setVisibilityResultMode:MTLVisibilityResultModeBoolean offset:i * sizeof(std::uint64_t)];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:water.bind(encoder, i, volume, waterRefracted, reflected)];
        [encoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
    }
    if (!waterRefracted)
        return;
    for (std::size_t i = 0; i < level.waters.size(); ++i) {
        if (!level.waters[i].contains(setup.camera.position))
            continue;
        [encoder setDepthStencilState:depthIgnore];
        [encoder setRenderPipelineState:pipelines.underwater];
        water.bind(encoder, i, level.waters[i], true, false);
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [encoder setDepthStencilState:depthRead];
    }
}

void MetalRenderer::Implementation::drawWaterView(id<MTLCommandBuffer> commands, MTLRenderPassDescriptor* pass, Game& game, FrameUniforms values, MTLWinding winding)
{
    values.options &= ~FRAME_OCCLUSION;
    const SceneView before = scene;
    scene = {&plainPipelines, values.viewProjection, allocator.upload(&values, sizeof values), nil, winding};
    id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
    bindScene(encoder);
    drawSolid(encoder, game);
    drawSky(encoder, *game.level());
    [encoder endEncoding];
    scene = before;
}

void MetalRenderer::Implementation::drawWaterViews(id<MTLCommandBuffer> commands, Game& game)
{
    const std::vector<WaterVolume>& waters = game.level()->waters;
    waterRefracted = false;
    for (std::size_t i = 0; i < waters.size(); ++i) {
        const bool inside = waters[i].contains(setup.camera.position);
        waterRefracted = waterRefracted || inside || water.seen(i);
        if (!settings.waterReflections || !waters[i].planarReflection || !water.seen(i) || setup.camera.position.z <= waters[i].position.z)
            continue;
        const float pixel = 1.0f / static_cast<float>(waters[i].reflectionSize);
        drawWaterView(commands, water.reflectionPass(i, waters[i]), game, setup.mirrored(waters[i].position.z, simd_make_float2(pixel, pixel)), MTLWindingClockwise);
    }
    if (!waterRefracted)
        return;
    FrameUniforms values = setup.uniforms;
    values.screen.xy = water.refractionPixel();
    drawWaterView(commands, water.refractionPass(), game, values, MTLWindingCounterClockwise);
}

void MetalRenderer::Implementation::drawMarks(id<MTLRenderCommandEncoder> encoder, const Game& game)
{
    if (!settings.decals)
        return;
    const std::vector<ColoredVertex> vertices = markVertices(game);
    if (vertices.empty())
        return;
    const BufferSlice slice = allocator.upload(vertices);
    [encoder setRenderPipelineState:pipelines.marks];
    [encoder setCullMode:MTLCullModeNone];
    [encoder setVertexBuffer:slice.buffer offset:slice.offset atIndex:0];
    [encoder setFragmentTexture:textures.color("art/shapes/particles/particle_smoke_soft_01.dds") atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:vertices.size()];
}

void MetalRenderer::Implementation::drawParticles(id<MTLRenderCommandEncoder> encoder, const Game& game)
{
    [encoder setCullMode:MTLCullModeNone];
    [encoder setFragmentTexture:effects->prepass() atIndex:1];
    for (const auto& [look, sprites] : spriteBatches(game, setup.uniforms)) {
        const BufferSlice slice = allocator.upload(sprites);
        [encoder setRenderPipelineState:look.first ? pipelines.additiveSprites : pipelines.sprites];
        [encoder setVertexBuffer:slice.buffer offset:slice.offset atIndex:0];
        [encoder setFragmentTexture:textures.color(look.second) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6 instanceCount:sprites.size()];
    }
}

void MetalRenderer::Implementation::drawDebug(id<MTLRenderCommandEncoder> encoder, Vehicle& vehicle)
{
    const std::vector<ColoredVertex> vertices = debugVertices(vehicle);
    if (vertices.empty())
        return;
    const BufferSlice slice = allocator.upload(vertices);
    [encoder setRenderPipelineState:pipelines.lines];
    [encoder setDepthStencilState:depthIgnore];
    [encoder setVertexBuffer:slice.buffer offset:slice.offset atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeLine vertexStart:0 vertexCount:vertices.size()];
}

void MetalRenderer::Implementation::applySettings(const Game& game, CGSize size)
{
    settings = game.graphicsSettings();
    createScenePipelines(static_cast<NSUInteger>(settings.samples));
    createShadowMap(static_cast<NSUInteger>(kShadowMapSize * settings.shadowScale));
    effects->resize(static_cast<NSUInteger>(std::fmax(size.width, 1.0)), static_cast<NSUInteger>(std::fmax(size.height, 1.0)), sampleCount, kDepthFormat);
    water.resize(static_cast<NSUInteger>(std::fmax(size.width, 1.0)), static_cast<NSUInteger>(std::fmax(size.height, 1.0)), kSceneFormat, kDepthFormat);
    textures.setReduction(settings.textureReduction);
    if (std::exchange(textureVersion, settings.textureVersion) == settings.textureVersion)
        return;
    textures.clear();
    binder.clear();
    if (const Level* level = game.level())
        loadTerrain(level->terrain);
}

void MetalRenderer::Implementation::drawPrepass(id<MTLCommandBuffer> commands)
{
    id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:effects->prepassPass()];
    [encoder setVertexBuffer:frameSlice.buffer offset:frameSlice.offset atIndex:2];
    [encoder setFragmentBuffer:frameSlice.buffer offset:frameSlice.offset atIndex:2];
    [encoder setDepthStencilState:depthWrite];
    [encoder setFrontFacingWinding:MTLWindingCounterClockwise];
    [encoder setRenderPipelineState:pipelines.meshPrepass];
    for (const DrawItem& item : opaque) {
        if (item.opacity < 1.0f)
            continue;
        [encoder setCullMode:item.material->doubleSided ? MTLCullModeNone : MTLCullModeBack];
        [encoder setVertexBuffer:item.vertices offset:item.vertexOffset atIndex:0];
        [encoder setVertexBuffer:item.instances.buffer offset:item.instances.offset atIndex:1];
        [encoder setFragmentBytes:&item.material->uniforms length:sizeof item.material->uniforms atIndex:3];
        [encoder setFragmentTexture:item.material->diffuse[0] atIndex:0];
        [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:item.indexCount indexType:MTLIndexTypeUInt32
                           indexBuffer:item.indices indexBufferOffset:item.firstIndex * 4 instanceCount:item.instanceCount];
    }
    if (!terrain_.chunks.empty()) {
        [encoder setRenderPipelineState:pipelines.terrainPrepass];
        drawTerrainChunks(encoder);
    }
    [encoder endEncoding];
}

void MetalRenderer::Implementation::bindScene(id<MTLRenderCommandEncoder> encoder)
{
    [encoder setVertexBuffer:scene.uniforms.buffer offset:scene.uniforms.offset atIndex:2];
    [encoder setFragmentBuffer:scene.uniforms.buffer offset:scene.uniforms.offset atIndex:2];
}

void MetalRenderer::Implementation::drawSky(id<MTLRenderCommandEncoder> encoder, const Level& level)
{
    [encoder setDepthStencilState:depthRead];
    [encoder setCullMode:MTLCullModeNone];
    [encoder setRenderPipelineState:scene.pipelines->sky];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    if (level.clouds.enabled) {
        [encoder setRenderPipelineState:scene.pipelines->clouds];
        [encoder setFragmentTexture:textures.color(level.clouds.texture) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:48 * 48 * 6];
    }
}

void MetalRenderer::Implementation::drawSolid(id<MTLRenderCommandEncoder> encoder, Game& game)
{
    [encoder setDepthStencilState:depthWrite];
    drawItems(encoder, opaque);
    drawTerrain(encoder);
}

void MetalRenderer::Implementation::drawScene(id<MTLRenderCommandEncoder> encoder, Game& game)
{
    const Level& level = *game.level();
    bindScene(encoder);
    drawSolid(encoder, game);
    drawGrass(encoder, level);
    drawSky(encoder, level);
    [encoder setDepthStencilState:depthRead];
    [encoder setDepthBias:-8.0f slopeScale:-1.0f clamp:0.0f];
    const auto firstGlass = translucent.end() - static_cast<std::ptrdiff_t>(std::count_if(translucent.begin(), translucent.end(), [](const DrawItem& item) { return item.painted; }));
    const std::vector<DrawItem> scenery(translucent.begin(), firstGlass);
    const std::vector<DrawItem> glass(firstGlass, translucent.end());
    drawItems(encoder, scenery);
    drawMarks(encoder, game);
    [encoder setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
    drawWater(encoder, level);
    drawItems(encoder, glass);
    drawParticles(encoder, game);
    for (int slot = 0; slot < game.engine()->slotCount(); ++slot)
        drawDebug(encoder, *game.engine()->vehicle(slot));
}

void MetalRenderer::Implementation::draw(Game& game, MTKView* view, const FrameRequest& request)
{
    const double waitingSince = CACurrentMediaTime();
    dispatch_semaphore_wait(available, DISPATCH_TIME_FOREVER);
    waitingTime = CACurrentMediaTime() - waitingSince;
    id<MTLCommandBuffer> commands = [queue commandBuffer];
    dispatch_semaphore_t semaphore = available;
    const std::shared_ptr<std::atomic<double>> measured = drawingTime;
    [commands addCompletedHandler:^(id<MTLCommandBuffer> finished) {
        measured->store(finished.GPUEndTime - finished.GPUStartTime);
        dispatch_semaphore_signal(semaphore);
    }];
    frame = (frame + 1) % kFramesInFlight;
    allocator.begin(frame);
    opaque.clear();
    translucent.clear();

    const CGSize size = CGSizeMake(std::round(view.drawableSize.width * request.scale), std::round(view.drawableSize.height * request.scale));
    applySettings(game, size);
    const Level* level = game.level();
    if (level) {
        if (std::exchange(levelNumber, game.levelNumber()) != game.levelNumber()) {
            binder.clear();
            flexes.clear();
            props.clear();
            loadLevel(*level);
        }
        water.beginFrame(frame);
        prepareFrame(game, size);
        collectShapes(*level, static_cast<float>(size.height));
        for (const MeshBuffers& road : roads) {
            const InstanceUniforms identity{matrix_identity_float4x4};
            DrawItem item;
            item.vertices = road.vertices;
            item.indices = road.indices;
            item.indexCount = road.sections.front().indexCount;
            item.instances = allocator.upload(&identity, sizeof identity);
            item.material = &binder.bindingFor(level->materials, road.sections.front().material);
            translucent.push_back(item);
        }
        collectVehicles(game);
        if (settings.shadows)
            drawShadows(commands);
        const PostView post = setup.postView(game, settings);
        effects->skipOcclusion();
        if (needsPrepass(settings))
            drawPrepass(commands);
        if (settings.occlusion.enabled)
            effects->drawOcclusion(commands, settings.occlusion, post);
        scene.occlusion = effects->occlusion();
        drawWaterViews(commands, game);
        MTLRenderPassDescriptor* scenePass = effects->scenePass();
        scenePass.visibilityResultBuffer = water.visibility();
        id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:scenePass];
        drawScene(encoder, game);
        [encoder endEncoding];
    }

    const double askedAt = CACurrentMediaTime();
    MTLRenderPassDescriptor* pass = view.currentRenderPassDescriptor;
    waitingTime += CACurrentMediaTime() - askedAt;
    if (!pass) {
        [commands commit];
        return;
    }
    if (level)
        effects->drawFinal(commands, pass, settings, setup.postView(game, settings));
    else
        [[commands renderCommandEncoderWithDescriptor:pass] endEncoding];
    if (!request.pictures.empty())
        effects->drawPictures(commands, pass.colorAttachments[0].texture, request.pictures);
    if (view.currentDrawable && request.showAt > 0.0)
        [commands presentDrawable:view.currentDrawable atTime:request.showAt];
    else if (view.currentDrawable)
        [commands presentDrawable:view.currentDrawable];
    [commands commit];
}

}
