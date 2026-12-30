#include "render/gl/gl_texture_cache.h"

#include "platform/file_system.h"
#include "platform/log.h"
#include "render/dds_image.h"

#include <SDL3/SDL_surface.h>

#include <algorithm>
#include <cmath>

namespace beamng::gl {

namespace {

GLenum formatOf(PixelLayout layout)
{
    switch (layout) {
    case PixelLayout::Bc1: return GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
    case PixelLayout::Bc2: return GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
    case PixelLayout::Bc3: return GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
    default: return GL_RGBA8;
    }
}

int shrunk(std::size_t size, std::size_t level)
{
    return static_cast<int>(std::max<std::size_t>(size >> level, 1));
}

void upload(const Texture& texture, const DdsImage& image, int face)
{
    const bool compressed = image.blockSize > 1;
    const GLenum layout = image.layout == PixelLayout::Bgra ? GL_BGRA : GL_RGBA;
    for (int level = 0; level < texture.levels; ++level) {
        const auto index = static_cast<std::size_t>(level);
        const int width = shrunk(image.width, index);
        const int height = shrunk(image.height, index);
        const auto size = static_cast<GLsizei>(image.rowBytes(index) * image.rows(index));
        const char* data = image.data.data() + image.offset(index);
        if (compressed && face < 0)
            glCompressedTextureSubImage2D(texture.id, level, 0, 0, width, height, texture.format, size, data);
        else if (compressed)
            glCompressedTextureSubImage3D(texture.id, level, 0, 0, face, width, height, 1, texture.format, size, data);
        else if (face < 0)
            glTextureSubImage2D(texture.id, level, 0, 0, width, height, layout, GL_UNSIGNED_BYTE, data);
        else
            glTextureSubImage3D(texture.id, level, 0, 0, face, width, height, 1, layout, GL_UNSIGNED_BYTE, data);
    }
}

TexturePointer solid(const std::array<unsigned char, 4>& color)
{
    TexturePointer texture = colorTarget(GL_RGBA8, 1, 1);
    glTextureSubImage2D(texture->id, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
    return texture;
}

TexturePointer loadPicture(const std::string& path)
{
    SDL_Surface* source = SDL_LoadSurface(files::readablePath(path).c_str());
    SDL_Surface* picture = source ? SDL_ConvertSurface(source, SDL_PIXELFORMAT_RGBA32) : nullptr;
    SDL_DestroySurface(source);
    if (!picture)
        return nullptr;
    const int levels = 1 + static_cast<int>(std::log2(std::max(picture->w, picture->h)));
    TexturePointer texture = std::make_shared<Texture>(GL_TEXTURE_2D, GL_RGBA8, picture->w, picture->h, levels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, picture->pitch / 4);
    glTextureSubImage2D(texture->id, 0, 0, 0, picture->w, picture->h, GL_RGBA, GL_UNSIGNED_BYTE, picture->pixels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glGenerateTextureMipmap(texture->id);
    SDL_DestroySurface(picture);
    return texture;
}

}

TextureCache::TextureCache()
    : white_(solid({255, 255, 255, 255})), flatNormal_(solid({128, 128, 255, 255})), emptyCube_(std::make_shared<Texture>(GL_TEXTURE_CUBE_MAP, GL_RGBA8, 1, 1))
{
    const std::array<unsigned char, 4> sky{140, 170, 210, 255};
    for (int face = 0; face < 6; ++face)
        glTextureSubImage3D(emptyCube_->id, 0, 0, 0, face, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, sky.data());
}

void TextureCache::clear()
{
    textures_.clear();
    normalMaps_.clear();
    cubes_.clear();
}

TexturePointer TextureCache::load(const std::string& path) const
{
    TexturePointer texture;
    if (const std::optional<DdsImage> image = readDds(path)) {
        texture = std::make_shared<Texture>(GL_TEXTURE_2D, formatOf(image->layout), static_cast<int>(image->width), static_cast<int>(image->height),
                                            static_cast<int>(image->levels));
        upload(*texture, *image, -1);
    } else {
        texture = loadPicture(path);
    }
    if (!texture)
        log::warning("unable to read texture " + path);
    else
        glTextureParameteri(texture->id, GL_TEXTURE_BASE_LEVEL, std::min(reduction_, texture->levels - 1));
    return texture;
}

const TexturePointer& TextureCache::color(const std::string& path)
{
    if (path.empty())
        return white_;
    const auto [entry, inserted] = textures_.try_emplace(path);
    if (inserted) {
        const TexturePointer loaded = load(path);
        entry->second = loaded ? loaded : white_;
    }
    return entry->second;
}

const TexturePointer& TextureCache::normalMap(const std::string& path)
{
    if (path.empty())
        return flatNormal_;
    const auto [entry, inserted] = normalMaps_.try_emplace(path);
    if (inserted) {
        const TexturePointer loaded = load(path);
        if (loaded && loaded->format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT) {
            glTextureParameteri(loaded->id, GL_TEXTURE_SWIZZLE_R, GL_ALPHA);
            glTextureParameteri(loaded->id, GL_TEXTURE_SWIZZLE_A, GL_ONE);
        }
        entry->second = loaded ? loaded : flatNormal_;
    }
    return entry->second;
}

TexturePointer TextureCache::loadCube(const std::array<std::string, 6>& faces) const
{
    std::array<DdsImage, 6> images;
    for (std::size_t face = 0; face < faces.size(); ++face) {
        std::optional<DdsImage> image = readDds(faces[face]);
        if (!image || (face > 0 && (image->layout != images[0].layout || image->width != images[0].width || image->levels != images[0].levels)))
            return emptyCube_;
        images[face] = std::move(*image);
    }
    const auto size = static_cast<int>(images[0].width);
    TexturePointer texture = std::make_shared<Texture>(GL_TEXTURE_CUBE_MAP, formatOf(images[0].layout), size, size, static_cast<int>(images[0].levels));
    for (std::size_t face = 0; face < faces.size(); ++face)
        upload(*texture, images[face], static_cast<int>(face));
    return texture;
}

const TexturePointer& TextureCache::cube(const std::array<std::string, 6>& faces)
{
    if (faces[0].empty())
        return emptyCube_;
    const auto [entry, inserted] = cubes_.try_emplace(faces[0]);
    if (inserted)
        entry->second = loadCube(faces);
    return entry->second;
}

}
