#pragma once

#include <GLES3/gl3.h>

namespace gfxstream {
namespace host {
namespace gl {

// Optional upload-time override used by deprecated GL entry points when the
// guest's requested internal format carries colorspace semantics that are not
// represented by GfxstreamFormat.
struct ColorBufferGlUploadMetadata {
    GLenum guestInternalFormat = 0;
    GLenum guestType = 0;
};

}  // namespace gl
}  // namespace host
}  // namespace gfxstream
