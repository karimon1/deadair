#include "renderer/shader.h"

#include <chrono>

#include <sstream>

#include "core/fs.h"
#include "core/log.h"

namespace da {

void Shader::use() const { glUseProgram(program_); }

GLint Shader::loc(const char* uniform) {
    auto it = locs_.find(uniform);
    if (it != locs_.end()) return it->second;
    GLint l = glGetUniformLocation(program_, uniform);
    locs_[uniform] = l;
    return l;
}

ShaderManager::~ShaderManager() {
    for (auto& [n, s] : shaders_)
        if (s->program_) glDeleteProgram(s->program_);
}

bool ShaderManager::preprocess(const std::string& file, std::string& out,
                               std::vector<std::pair<std::string, int64_t>>& deps, int depth) {
    if (depth > 8) {
        lastError_ = "include depth exceeded in " + file;
        return false;
    }
    std::string path = fsDataPath("shaders/" + file);
    auto text = fsReadText(path);
    if (!text) {
        lastError_ = "missing shader file " + path;
        return false;
    }
    deps.push_back({path, fsModTime(path)});
    std::istringstream in(*text);
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        size_t p = line.find("#include");
        if (p != std::string::npos && line.find_first_not_of(" \t") == p) {
            size_t a = line.find('"', p), b = line.find('"', a + 1);
            if (a == std::string::npos || b == std::string::npos) {
                lastError_ = file + ":" + std::to_string(lineNo) + ": malformed #include";
                return false;
            }
            if (!preprocess(line.substr(a + 1, b - a - 1), out, deps, depth + 1)) return false;
            out += "\n";
        } else {
            out += line;
            out += "\n";
        }
    }
    return true;
}

GLuint ShaderManager::compile(GLenum stage, const std::string& src, const std::string& label) {
    GLuint sh = glCreateShader(stage);
    const char* p = src.c_str();
    glShaderSource(sh, 1, &p, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        lastError_ = label + ": " + log;
        LOGE("shader compile failed %s:\n%s", label.c_str(), log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

bool ShaderManager::build(Shader& s) {
    std::string vsrc, fsrc;
    std::vector<std::pair<std::string, int64_t>> deps;
    // Post-processing passes share one fullscreen vertex shader unless they provide their own.
    std::string vfile = s.name_ + ".vert";
    if (!fsExists(fsDataPath("shaders/" + vfile))) vfile = "common/fullscreen.vert";
    if (!preprocess(vfile, vsrc, deps, 0) || !preprocess(s.name_ + ".frag", fsrc, deps, 0)) {
        LOGE("%s", lastError_.c_str());
        s.deps_ = deps;  // still watch the files that exist
        return false;
    }
    s.deps_ = deps;
    GLuint vs = compile(GL_VERTEX_SHADER, vsrc, s.name_ + ".vert");
    if (!vs) return false;
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsrc, s.name_ + ".frag");
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    // fixed attribute slots shared by all vertex layouts
    const char* attribs[] = {"aPos", "aNormal", "aUV", "aColor", "aLight", "aStyled", "aStyleColor", "aLayer"};
    for (int i = 0; i < 8; ++i) glBindAttribLocation(prog, (GLuint)i, attribs[i]);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        lastError_ = s.name_ + " link: " + log;
        LOGE("shader link failed %s:\n%s", s.name_.c_str(), log);
        glDeleteProgram(prog);
        return false;
    }
    if (s.program_) glDeleteProgram(s.program_);
    s.program_ = prog;
    s.locs_.clear();
    return true;
}

Shader* ShaderManager::get(const std::string& name) {
    auto it = shaders_.find(name);
    if (it != shaders_.end()) return it->second->program_ ? it->second.get() : nullptr;
    auto s = std::make_unique<Shader>();
    s->name_ = name;
    bool ok = build(*s);
    if (ok) LOGI("shader %s compiled", name.c_str());
    Shader* raw = s.get();
    shaders_[name] = std::move(s);
    return ok ? raw : nullptr;
}

int ShaderManager::pollReload() {
    if (!hotReload_) return 0;
    // stat() the sources at most twice a second
    auto now = std::chrono::steady_clock::now();
    if (now - lastPoll_ < std::chrono::milliseconds(500)) return 0;
    lastPoll_ = now;
    int n = 0;
    for (auto& [name, s] : shaders_) {
        bool changed = false;
        for (auto& [file, mt] : s->deps_)
            if (fsModTime(file) != mt) changed = true;
        if (!changed) continue;
        lastError_.clear();
        if (build(*s)) {
            LOGI("shader %s hot-reloaded", name.c_str());
            ++n;
        } else {
            LOGW("shader %s reload failed; keeping previous version", name.c_str());
        }
    }
    return n;
}

int ShaderManager::reloadAll() {
    int n = 0;
    for (auto& [name, s] : shaders_) n += build(*s) ? 1 : 0;
    return n;
}

}  // namespace da
