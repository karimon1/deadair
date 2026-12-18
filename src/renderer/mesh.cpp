#include "renderer/mesh.h"

namespace da {

void GpuMesh::upload(const MeshBuilder& mb) {
    destroy();
    bounds_ = mb.bounds();
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(mb.verts.size() * sizeof(MVertex)), mb.verts.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(mb.indices.size() * 4), mb.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MVertex), (void*)offsetof(MVertex, p));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(MVertex), (void*)offsetof(MVertex, n));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(MVertex), (void*)offsetof(MVertex, uv));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(MVertex), (void*)offsetof(MVertex, c));
    glBindVertexArray(0);
    count_ = (GLsizei)mb.indices.size();
}

void GpuMesh::draw() const {
    if (!vao_) return;
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr);
}

void GpuMesh::destroy() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ibo_) glDeleteBuffers(1, &ibo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = ibo_ = 0;
}

void VertexBuffer::create(size_t stride, const std::vector<AttribSpec>& attribs, bool dynamic) {
    destroy();
    stride_ = stride;
    dynamic_ = dynamic;
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    for (const AttribSpec& a : attribs) {
        glEnableVertexAttribArray(a.slot);
        glVertexAttribPointer(a.slot, a.components, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)a.offset);
    }
    glBindVertexArray(0);
}

void VertexBuffer::upload(const void* data, size_t bytes) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    if (bytes > capacity_ || !dynamic_) {
        // grow geometrically for streamed buffers to avoid reallocating every frame
        size_t cap = dynamic_ ? std::max(bytes, capacity_ * 2) : bytes;
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)cap, nullptr, dynamic_ ? GL_STREAM_DRAW : GL_STATIC_DRAW);
        capacity_ = cap;
    }
    if (bytes) glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, data);
}

void VertexBuffer::draw(GLenum mode, GLsizei first, GLsizei count) const {
    if (!vao_ || count <= 0) return;
    glBindVertexArray(vao_);
    glDrawArrays(mode, first, count);
}

void VertexBuffer::destroy() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = 0;
    capacity_ = 0;
}

}  // namespace da
