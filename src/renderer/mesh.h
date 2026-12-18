// DEAD AIR - GPU mesh containers.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "assets/mesh_builder.h"
#include "core/math.h"
#include "renderer/gl.h"

namespace da {

// Vertex attribute slots (bound by name in ShaderManager):
//   0 aPos  1 aNormal  2 aUV  3 aColor  4 aLight  5 aStyled  6 aStyleColor  7 aLayer
struct AttribSpec {
    GLuint slot;
    GLint components;
    size_t offset;
};

// Static indexed model mesh built from a MeshBuilder (pos, normal, uv, color).
class GpuMesh {
public:
    ~GpuMesh() { destroy(); }
    void upload(const MeshBuilder& mb);
    void draw() const;
    void destroy();
    bool valid() const { return vao_ != 0; }
    const AABB& bounds() const { return bounds_; }

private:
    GLuint vao_ = 0, vbo_ = 0, ibo_ = 0;
    GLsizei count_ = 0;
    AABB bounds_;
};

// Generic (optionally streamed) non-indexed vertex buffer with an arbitrary float layout.
class VertexBuffer {
public:
    ~VertexBuffer() { destroy(); }
    void create(size_t strideBytes, const std::vector<AttribSpec>& attribs, bool dynamic);
    void upload(const void* data, size_t bytes);
    void draw(GLenum mode, GLsizei first, GLsizei count) const;
    void destroy();
    size_t stride() const { return stride_; }

private:
    GLuint vao_ = 0, vbo_ = 0;
    size_t stride_ = 0;
    size_t capacity_ = 0;
    bool dynamic_ = false;
};

}  // namespace da
