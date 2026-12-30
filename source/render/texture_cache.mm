#include "render/texture_cache.h"

#include "platform/log.h"
#include "render/dds_image.h"

#include <algorithm>
#include <optional>

namespace beamng {

namespace {

MTLPixelFormat formatOf(PixelLayout layout)
{
    switch (layout) {
    case PixelLayout::Bc1: return MTLPixelFormatBC1_RGBA;
    case PixelLayout::Bc2: return MTLPixelFormatBC2_RGBA;
    case PixelLayout::Bc3: return MTLPixelFormatBC3_RGBA;
    case PixelLayout::Rgba: return MTLPixelFormatRGBA8Unorm;
    case PixelLayout::Bgra: return MTLPixelFormatBGRA8Unorm;
    }
    return MTLPixelFormatInvalid;
}

void upload(id<MTLTexture> texture, const DdsImage& image, NSUInteger slice)
{
    for (NSUInteger level = 0; level < image.levels; ++level) {
        const MTLRegion region = MTLRegionMake2D(0, 0, std::max<NSUInteger>(image.width >> level, 1), std::max<NSUInteger>(image.height >> level, 1));
        [texture replaceRegion:region mipmapLevel:level slice:slice withBytes:image.data.data() + image.offset(level)
                   bytesPerRow:image.rowBytes(level) bytesPerImage:0];
    }
}

}

TextureCache::TextureCache(id<MTLDevice> device)
    : device_(device), loader_([[MTKTextureLoader alloc] initWithDevice:device])
{
    white_ = solid({255, 255, 255, 255});
    flatNormal_ = solid({128, 128, 255, 255});
    MTLTextureDescriptor* description = [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm size:1 mipmapped:NO];
    emptyCube_ = [device newTextureWithDescriptor:description];
    const std::array<unsigned char, 4> sky{140, 170, 210, 255};
    for (NSUInteger face = 0; face < 6; ++face)
        [emptyCube_ replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 slice:face withBytes:sky.data() bytesPerRow:4 bytesPerImage:0];
}

id<MTLTexture> TextureCache::solid(const std::array<unsigned char, 4>& color)
{
    MTLTextureDescriptor* description = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
    id<MTLTexture> texture = [device_ newTextureWithDescriptor:description];
    [texture replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:color.data() bytesPerRow:4];
    return texture;
}

void TextureCache::clear()
{
    textures_.clear();
    normalMaps_.clear();
    cubes_.clear();
}

id<MTLTexture> TextureCache::reduced(id<MTLTexture> texture) const
{
    if (!texture || reduction_ <= 0 || texture.mipmapLevelCount < 2)
        return texture;
    const NSUInteger skipped = std::min<NSUInteger>(static_cast<NSUInteger>(reduction_), texture.mipmapLevelCount - 1);
    return [texture newTextureViewWithPixelFormat:texture.pixelFormat textureType:texture.textureType
                                           levels:NSMakeRange(skipped, texture.mipmapLevelCount - skipped) slices:NSMakeRange(0, 1)];
}

id<MTLTexture> TextureCache::load(const std::string& path)
{
    if (const std::optional<DdsImage> image = readDds(path)) {
        MTLTextureDescriptor* description = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:formatOf(image->layout) width:image->width
                                                                                             height:image->height mipmapped:NO];
        const bool complete = image->levels > 1 || image->blockSize > 1;
        description.mipmapLevelCount = complete ? image->levels : 1;
        description.usage = MTLTextureUsageShaderRead | MTLTextureUsagePixelFormatView;
        id<MTLTexture> texture = [device_ newTextureWithDescriptor:description];
        upload(texture, *image, 0);
        return texture;
    }
    NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];
    NSDictionary* options = @{MTKTextureLoaderOptionSRGB : @NO, MTKTextureLoaderOptionGenerateMipmaps : @YES,
                              MTKTextureLoaderOptionTextureUsage : @(MTLTextureUsageShaderRead | MTLTextureUsagePixelFormatView)};
    NSError* error = nil;
    id<MTLTexture> texture = [loader_ newTextureWithContentsOfURL:url options:options error:&error];
    if (!texture)
        log::warning("unable to read texture " + path);
    return texture;
}

id<MTLTexture> TextureCache::color(const std::string& path)
{
    if (path.empty())
        return white_;
    const auto [entry, inserted] = textures_.try_emplace(path);
    if (inserted) {
        id<MTLTexture> loaded = reduced(load(path));
        entry->second = loaded ? loaded : white_;
    }
    return entry->second;
}

id<MTLTexture> TextureCache::normalMap(const std::string& path)
{
    if (path.empty())
        return flatNormal_;
    const auto [entry, inserted] = normalMaps_.try_emplace(path);
    if (inserted) {
        id<MTLTexture> loaded = reduced(load(path));
        if (loaded && loaded.pixelFormat == MTLPixelFormatBC3_RGBA) {
            const MTLTextureSwizzleChannels channels = MTLTextureSwizzleChannelsMake(MTLTextureSwizzleAlpha, MTLTextureSwizzleGreen,
                                                                                     MTLTextureSwizzleBlue, MTLTextureSwizzleOne);
            loaded = [loaded newTextureViewWithPixelFormat:loaded.pixelFormat textureType:loaded.textureType
                                                    levels:NSMakeRange(0, loaded.mipmapLevelCount) slices:NSMakeRange(0, 1) swizzle:channels];
        }
        entry->second = loaded ? loaded : flatNormal_;
    }
    return entry->second;
}

id<MTLTexture> TextureCache::cube(const std::array<std::string, 6>& faces)
{
    if (faces[0].empty())
        return emptyCube_;
    const auto [entry, inserted] = cubes_.try_emplace(faces[0]);
    if (!inserted)
        return entry->second;
    entry->second = emptyCube_;
    std::array<DdsImage, 6> images;
    for (std::size_t face = 0; face < faces.size(); ++face) {
        std::optional<DdsImage> image = readDds(faces[face]);
        if (!image || (face > 0 && (image->layout != images[0].layout || image->width != images[0].width)))
            return entry->second;
        images[face] = std::move(*image);
    }
    MTLTextureDescriptor* description = [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:formatOf(images[0].layout) size:images[0].width mipmapped:NO];
    description.mipmapLevelCount = images[0].levels;
    id<MTLTexture> texture = [device_ newTextureWithDescriptor:description];
    for (std::size_t face = 0; face < faces.size(); ++face)
        upload(texture, images[face], face);
    entry->second = texture;
    return texture;
}

}
