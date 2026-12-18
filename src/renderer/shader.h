// DEAD AIR - GLSL shader management.
// Programs are named "dir/name" and built from shaders/dir/name.vert + shaders/dir/name.frag.
// Sources may `#include "common/file.glsl"` (resolved relative to shaders/). Every file a program
// touches is tracked; when hot reload is on, changed programs are recompiled at runtime and the
// previous working version stays active if the new one fails to compile or link.
#pragma once

#include <chrono>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/math.h"
#include "renderer/gl.h"

namespace da {

class Shader {
public:
    GLuint id() const { return program_; }
    const std::string& name() const { return name_; }
    void use() const;
    GLint loc(const char* uniform);
    void set(const char* u, int v) { glUniform1i(loc(u), v); }
    void set(const char* u, float v) { glUniform1f(loc(u), v); }
    void set(const char* u, const Vec2& v) { glUniform2f(loc(u), v.x, v.y); }
    void set(const char* u, const Vec3& v) { glUniform3f(loc(u), v.x, v.y, v.z); }
    void set(const char* u, const Vec4& v) { glUniform4f(loc(u), v.x, v.y, v.z, v.w); }
    void set(const char* u, const Mat4& m) { glUniformMatrix4fv(loc(u), 1, GL_FALSE, m.m); }

private:
    friend class ShaderManager;
    std::string name_;
    GLuint program_ = 0;
    std::unordered_map<std::string, GLint> locs_;
    std::vector<std::pair<std::string, int64_t>> deps_;  // file, mtime
};

class ShaderManager {
public:
    ~ShaderManager();
    // Loads (or returns the cached) program. Returns nullptr if the first compile fails.
    Shader* get(const std::string& name);
    // Polls source files; recompiles changed programs. Returns number reloaded.
    int pollReload();
    int reloadAll();
    void setHotReload(bool on) { hotReload_ = on; }
    bool hotReload() const { return hotReload_; }
    const std::string& lastError() const { return lastError_; }
    double lastErrorTime = -1;

private:
    bool build(Shader& s);
    bool preprocess(const std::string& file, std::string& out, std::vector<std::pair<std::string, int64_t>>& deps,
                    int depth);
    GLuint compile(GLenum stage, const std::string& src, const std::string& label);

    std::unordered_map<std::string, std::unique_ptr<Shader>> shaders_;
    bool hotReload_ = false;
    std::chrono::steady_clock::time_point lastPoll_{};
    std::string lastError_;
};

}  // namespace da
