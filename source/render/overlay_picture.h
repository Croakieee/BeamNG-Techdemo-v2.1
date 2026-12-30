#pragma once

#import <Metal/Metal.h>

#include <simd/simd.h>

namespace beamng {

struct OverlayPicture {
    id<MTLTexture> texture = nil;
    simd_float4 area{};
};

}
