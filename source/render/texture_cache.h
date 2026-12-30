#pragma once

#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>

#include <array>
#include <map>
#include <string>

namespace beamng {

class TextureCache {
public:
    explicit TextureCache(id<MTLDevice> device);

    void clear();
    void setReduction(int levels) { reduction_ = levels; }
    id<MTLTexture> color(const std::string& path);
    id<MTLTexture> normalMap(const std::string& path);
    id<MTLTexture> cube(const std::array<std::string, 6>& faces);
    id<MTLTexture> white() const { return white_; }
    id<MTLTexture> flatNormal() const { return flatNormal_; }
    id<MTLTexture> emptyCube() const { return emptyCube_; }

private:
    id<MTLTexture> load(const std::string& path);
    id<MTLTexture> reduced(id<MTLTexture> texture) const;
    id<MTLTexture> solid(const std::array<unsigned char, 4>& color);

    id<MTLDevice> device_;
    int reduction_ = 0;
    MTKTextureLoader* loader_;
    id<MTLTexture> white_;
    id<MTLTexture> flatNormal_;
    id<MTLTexture> emptyCube_;
    std::map<std::string, id<MTLTexture>> textures_;
    std::map<std::string, id<MTLTexture>> normalMaps_;
    std::map<std::string, id<MTLTexture>> cubes_;
};

}
