#include "resources/collada.h"

#include "platform/file_system.h"
#include "platform/log.h"
#include "resources/xml.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <map>
#include <unordered_map>
#include <utility>

namespace beamng {

namespace {

constexpr float kPi = 3.1415926535f;

struct Transform {
    Matrix3 linear;
    Vector3 translation;
};

Transform operator*(const Transform& a, const Transform& b)
{
    return {a.linear * b.linear, a.linear * b.translation + a.translation};
}

struct Source {
    std::vector<float> values;
    int stride = 1;

    float at(int index, int component) const
    {
        const std::size_t position = static_cast<std::size_t>(index) * static_cast<std::size_t>(stride) + static_cast<std::size_t>(component);
        return component < stride && position < values.size() ? values[position] : 0.0f;
    }
};

struct Corner {
    int position = 0;
    int normal = -1;
    int uv = -1;
    int uv2 = -1;
    int color = -1;

    bool operator==(const Corner& other) const
    {
        return position == other.position && normal == other.normal && uv == other.uv && uv2 == other.uv2 && color == other.color;
    }
};

struct CornerHash {
    std::size_t operator()(const Corner& corner) const
    {
        std::size_t hash = static_cast<std::size_t>(corner.position);
        for (int part : {corner.normal, corner.uv, corner.uv2, corner.color})
            hash = hash * 1000003u + static_cast<std::size_t>(part + 1);
        return hash;
    }
};

struct Input {
    int offset = -1;
    const Source* source = nullptr;
};

std::vector<float> parseFloats(std::string_view text)
{
    std::vector<float> values;
    const char* cursor = text.data();
    const char* const end = cursor + text.size();
    while (cursor < end) {
        char* next = nullptr;
        const float value = std::strtof(cursor, &next);
        if (next == cursor || next > end)
            break;
        values.push_back(value);
        cursor = next;
    }
    return values;
}

std::vector<int> parseIntegers(std::string_view text)
{
    std::vector<int> values;
    const char* cursor = text.data();
    const char* const end = cursor + text.size();
    while (cursor < end) {
        while (cursor < end && (*cursor == ' ' || *cursor == '\n' || *cursor == '\r' || *cursor == '\t'))
            ++cursor;
        int value = 0;
        const auto result = std::from_chars(cursor, end, value);
        if (result.ec != std::errc{})
            break;
        values.push_back(value);
        cursor = result.ptr;
    }
    return values;
}

int integerAttribute(const XmlNode& node, std::string_view name, int fallback)
{
    const std::string_view text = node.attribute(name);
    int value = fallback;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

std::string_view referenceId(std::string_view url)
{
    return !url.empty() && url.front() == '#' ? url.substr(1) : url;
}

class ColladaReader {
public:
    explicit ColladaReader(const XmlNode& root)
        : root_(root)
    {
        const XmlNode* unit = root.path({"asset", "unit"});
        if (unit) {
            const std::vector<float> meter = parseFloats(unit->attribute("meter"));
            if (!meter.empty())
                unitScale_ = meter.front();
        }
        const XmlNode* axis = root.path({"asset", "up_axis"});
        if (axis && axis->text.find("Y_UP") != std::string_view::npos)
            base_.linear = {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, -1.0f, 0.0f}};
        base_.linear = {base_.linear.columnX * unitScale_, base_.linear.columnY * unitScale_, base_.linear.columnZ * unitScale_};

        if (const XmlNode* materials = root.child("library_materials")) {
            for (const XmlNode& material : materials->children) {
                const std::string_view name = material.attribute("name");
                materialNames_[material.attribute("id")] = name.empty() ? material.attribute("id") : name;
            }
        }
        if (const XmlNode* geometries = root.child("library_geometries")) {
            for (const XmlNode& geometry : geometries->children)
                geometries_[geometry.attribute("id")] = &geometry;
        }
        if (const XmlNode* nodes = root.child("library_nodes")) {
            for (const XmlNode& node : nodes->children)
                libraryNodes_[node.attribute("id")] = &node;
        }
    }

    std::vector<MeshData> read()
    {
        if (const XmlNode* scenes = root_.child("library_visual_scenes")) {
            for (const XmlNode& scene : scenes->children) {
                for (const XmlNode& node : scene.children) {
                    if (node.name == "node")
                        visit(node, base_);
                }
            }
        }
        return std::move(meshes_);
    }

private:
    static Transform localTransform(const XmlNode& node)
    {
        Transform result;
        for (const XmlNode& child : node.children) {
            const std::vector<float> v = child.children.empty() ? parseFloats(child.text) : std::vector<float>{};
            Transform step;
            if (child.name == "matrix" && v.size() >= 16) {
                step.linear = {{v[0], v[4], v[8]}, {v[1], v[5], v[9]}, {v[2], v[6], v[10]}};
                step.translation = {v[3], v[7], v[11]};
            } else if (child.name == "translate" && v.size() >= 3) {
                step.translation = {v[0], v[1], v[2]};
            } else if (child.name == "rotate" && v.size() >= 4) {
                step.linear = rotationAround(normalized({v[0], v[1], v[2]}), v[3] * kPi / 180.0f);
            } else if (child.name == "scale" && v.size() >= 3) {
                step.linear = {{v[0], 0.0f, 0.0f}, {0.0f, v[1], 0.0f}, {0.0f, 0.0f, v[2]}};
            } else {
                continue;
            }
            result = result * step;
        }
        return result;
    }

    void visit(const XmlNode& node, const Transform& parent)
    {
        const Transform transform = parent * localTransform(node);
        for (const XmlNode& child : node.children) {
            if (child.name == "node") {
                visit(child, transform);
            } else if (child.name == "instance_node") {
                const auto found = libraryNodes_.find(referenceId(child.attribute("url")));
                if (found != libraryNodes_.end())
                    visit(*found->second, transform);
            } else if (child.name == "instance_geometry") {
                const std::string_view name = node.attribute("name").empty() ? node.attribute("id") : node.attribute("name");
                addGeometry(std::string(name), child, transform);
            }
        }
    }

    std::string materialFor(const XmlNode& instance, std::string_view symbol) const
    {
        if (const XmlNode* common = instance.path({"bind_material", "technique_common"})) {
            for (const XmlNode& binding : common->children) {
                if (binding.attribute("symbol") != symbol)
                    continue;
                const auto found = materialNames_.find(referenceId(binding.attribute("target")));
                if (found != materialNames_.end())
                    return std::string(found->second);
            }
        }
        const auto direct = materialNames_.find(symbol);
        return std::string(direct != materialNames_.end() ? direct->second : symbol);
    }

    void addGeometry(const std::string& name, const XmlNode& instance, const Transform& transform)
    {
        const auto geometry = geometries_.find(referenceId(instance.attribute("url")));
        if (geometry == geometries_.end())
            return;
        const XmlNode* meshNode = geometry->second->child("mesh");
        if (!meshNode)
            return;

        std::map<std::string_view, Source> sources;
        std::map<std::string_view, std::string_view> positionsOf;
        for (const XmlNode& child : meshNode->children) {
            if (child.name == "source") {
                Source source;
                if (const XmlNode* array = child.child("float_array"))
                    source.values = parseFloats(array->text);
                if (const XmlNode* accessor = child.path({"technique_common", "accessor"}))
                    source.stride = integerAttribute(*accessor, "stride", 1);
                sources[child.attribute("id")] = std::move(source);
            } else if (child.name == "vertices") {
                for (const XmlNode& input : child.children) {
                    if (input.attribute("semantic") == "POSITION")
                        positionsOf[child.attribute("id")] = referenceId(input.attribute("source"));
                }
            }
        }

        MeshData mesh;
        mesh.name = name;
        mesh.pivot = transform.translation;
        mesh.pivotRotation = {normalized(transform.linear.columnX), normalized(transform.linear.columnY), normalized(transform.linear.columnZ)};
        const Matrix3 normalTransform = transpose(inverse(transform.linear));
        const bool mirrored = determinant(transform.linear) < 0.0f;
        std::unordered_map<Corner, std::uint32_t, CornerHash> known;

        for (const XmlNode& primitive : meshNode->children) {
            if (primitive.name != "triangles" && primitive.name != "polylist")
                continue;
            Input position, normal, uv, uv2, color;
            int stride = 0;
            for (const XmlNode& input : primitive.children) {
                if (input.name != "input")
                    continue;
                const int offset = integerAttribute(input, "offset", 0);
                stride = std::max(stride, offset + 1);
                std::string_view id = referenceId(input.attribute("source"));
                const std::string_view semantic = input.attribute("semantic");
                if (semantic == "VERTEX")
                    id = positionsOf[id];
                const auto source = sources.find(id);
                if (source == sources.end())
                    continue;
                Input* target = nullptr;
                if (semantic == "VERTEX")
                    target = &position;
                else if (semantic == "NORMAL")
                    target = &normal;
                else if (semantic == "COLOR")
                    target = &color;
                else if (semantic == "TEXCOORD")
                    target = uv.source ? (uv2.source ? nullptr : &uv2) : &uv;
                if (target)
                    *target = {offset, &source->second};
            }
            const XmlNode* indexNode = primitive.child("p");
            if (!indexNode || !position.source || stride == 0)
                continue;
            const std::vector<int> raw = parseIntegers(indexNode->text);
            const int cornerCount = static_cast<int>(raw.size()) / stride;
            std::vector<int> counts;
            if (const XmlNode* countNode = primitive.child("vcount"))
                counts = parseIntegers(countNode->text);
            else
                counts.assign(static_cast<std::size_t>(cornerCount / 3), 3);

            const auto vertexAt = [&](int cornerIndex) {
                const int* entry = &raw[static_cast<std::size_t>(cornerIndex) * static_cast<std::size_t>(stride)];
                const auto pick = [&](const Input& input) { return input.source ? entry[input.offset] : -1; };
                const Corner corner{pick(position), pick(normal), pick(uv), pick(uv2), pick(color)};
                const auto [found, inserted] = known.try_emplace(corner, static_cast<std::uint32_t>(mesh.vertices.size()));
                if (inserted) {
                    Vertex vertex;
                    const Source& points = *position.source;
                    vertex.position = transform.linear * Vector3{points.at(corner.position, 0), points.at(corner.position, 1), points.at(corner.position, 2)} + transform.translation;
                    if (normal.source)
                        vertex.normal = normalized(normalTransform * Vector3{normal.source->at(corner.normal, 0), normal.source->at(corner.normal, 1), normal.source->at(corner.normal, 2)});
                    if (uv.source) {
                        vertex.u = uv.source->at(corner.uv, 0);
                        vertex.v = 1.0f - uv.source->at(corner.uv, 1);
                    }
                    if (uv2.source) {
                        vertex.u2 = uv2.source->at(corner.uv2, 0);
                        vertex.v2 = 1.0f - uv2.source->at(corner.uv2, 1);
                    }
                    if (color.source) {
                        vertex.color = 0;
                        for (int c = 0; c < 4; ++c) {
                            const float channel = c < color.source->stride ? color.source->at(corner.color, c) : 1.0f;
                            vertex.color |= static_cast<std::uint32_t>(std::fmin(std::fmax(channel, 0.0f), 1.0f) * 255.0f + 0.5f) << (8 * c);
                        }
                    }
                    mesh.vertices.push_back(vertex);
                }
                return found->second;
            };

            MeshSection section;
            section.material = materialFor(instance, primitive.attribute("material"));
            section.firstIndex = static_cast<std::uint32_t>(mesh.indices.size());
            int first = 0;
            for (int count : counts) {
                if (first + count > cornerCount)
                    break;
                for (int i = 1; i + 1 < count; ++i) {
                    const std::uint32_t a = vertexAt(first);
                    const std::uint32_t b = vertexAt(first + i);
                    const std::uint32_t c = vertexAt(first + i + 1);
                    mesh.indices.insert(mesh.indices.end(), {a, mirrored ? c : b, mirrored ? b : c});
                }
                first += count;
            }
            section.indexCount = static_cast<std::uint32_t>(mesh.indices.size()) - section.firstIndex;
            if (section.indexCount > 0)
                mesh.sections.push_back(std::move(section));
        }
        if (mesh.indices.empty())
            return;
        computeTangents(mesh);
        meshes_.push_back(std::move(mesh));
    }

    const XmlNode& root_;
    float unitScale_ = 1.0f;
    Transform base_;
    std::map<std::string_view, std::string_view> materialNames_;
    std::map<std::string_view, const XmlNode*> geometries_;
    std::map<std::string_view, const XmlNode*> libraryNodes_;
    std::vector<MeshData> meshes_;
};

}

void computeTangents(MeshData& mesh)
{
    std::vector<Vector3> tangents(mesh.vertices.size());
    std::vector<Vector3> bitangents(mesh.vertices.size());
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const Vector3 edge1 = b.position - a.position;
        const Vector3 edge2 = c.position - a.position;
        const float u1 = b.u - a.u, v1 = b.v - a.v;
        const float u2 = c.u - a.u, v2 = c.v - a.v;
        const float area = u1 * v2 - u2 * v1;
        if (std::fabs(area) < 1.0e-12f)
            continue;
        const Vector3 tangent = (edge1 * v2 - edge2 * v1) * (1.0f / area);
        const Vector3 bitangent = (edge2 * u1 - edge1 * u2) * (1.0f / area);
        for (std::size_t corner = 0; corner < 3; ++corner) {
            tangents[mesh.indices[i + corner]] += tangent;
            bitangents[mesh.indices[i + corner]] += bitangent;
        }
    }
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        Vertex& vertex = mesh.vertices[i];
        if (length(vertex.normal) < 0.5f)
            vertex.normal = {0.0f, 0.0f, 1.0f};
        Vector3 tangent = normalized(tangents[i] - vertex.normal * dot(vertex.normal, tangents[i]));
        if (length(tangent) < 0.5f) {
            const Vector3 helper = std::fabs(vertex.normal.z) < 0.9f ? Vector3{0.0f, 0.0f, 1.0f} : Vector3{1.0f, 0.0f, 0.0f};
            tangent = normalized(cross(helper, vertex.normal));
        }
        vertex.tangent = tangent;
        vertex.handedness = dot(cross(vertex.normal, tangent), bitangents[i]) < 0.0f ? -1.0f : 1.0f;
    }
}

std::vector<MeshData> loadCollada(const std::string& path)
{
    std::optional<std::string> content = files::readFile(path);
    if (!content) {
        log::error("unable to read model " + path);
        return {};
    }
    const XmlDocument document(std::move(*content));
    const XmlNode* root = document.root().child("COLLADA");
    if (!root) {
        log::error("not a Collada file: " + path);
        return {};
    }
    return ColladaReader(*root).read();
}

}
