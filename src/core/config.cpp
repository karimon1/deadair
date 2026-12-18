#include "core/config.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "core/fs.h"
#include "core/log.h"

namespace da {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::vector<std::string> splitWs(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && isspace((unsigned char)s[i])) ++i;
        if (i >= s.size()) break;
        std::string tok;
        if (s[i] == '"') {
            ++i;
            while (i < s.size() && s[i] != '"') tok += s[i++];
            ++i;
        } else {
            while (i < s.size() && !isspace((unsigned char)s[i])) tok += s[i++];
        }
        out.push_back(tok);
    }
    return out;
}

void Config::parseText(const std::string& text) {
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq));
        std::string v = line.substr(eq + 1);
        // strip trailing comments: '#' or ';' preceded by whitespace and outside quotes
        bool quoted = false;
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i] == '"') quoted = !quoted;
            else if (!quoted && (v[i] == '#' || v[i] == ';') && (i == 0 || v[i - 1] == ' ' || v[i - 1] == '\t')) {
                v.resize(i);
                break;
            }
        }
        v = trim(v);
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
        if (!section.empty()) k = section + "." + k;
        values_[k] = v;
    }
}

bool Config::loadFile(const std::string& path) {
    auto t = fsReadText(path);
    if (!t) return false;
    parseText(*t);
    LOGI("config loaded: %s", path.c_str());
    return true;
}

bool Config::saveFile(const std::string& path) const {
    std::ostringstream out;
    out << "# DEAD AIR configuration (auto-saved)\n";
    std::string curSection;
    // keys without section first
    auto writeValue = [&](const std::string& v) {
        if (v.find_first_of(";#\"") != std::string::npos) out << '"' << v << '"';
        else out << v;
    };
    for (auto& [k, v] : values_)
        if (k.find('.') == std::string::npos) { out << k << " = "; writeValue(v); out << "\n"; }
    for (auto& [k, v] : values_) {
        size_t dot = k.find('.');
        if (dot == std::string::npos) continue;
        std::string sec = k.substr(0, dot);
        if (sec != curSection) {
            out << "\n[" << sec << "]\n";
            curSection = sec;
        }
        out << k.substr(dot + 1) << " = "; writeValue(v); out << "\n";
    }
    return fsWriteText(path, out.str());
}

void Config::applyArgs(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a.rfind("--", 0) == 0) {
            size_t eq = a.find('=');
            if (eq != std::string::npos) values_[a.substr(2, eq - 2)] = a.substr(eq + 1);
            else values_[a.substr(2)] = "1";
        } else if (a[0] == '+' && i + 1 < argc) {
            values_[a.substr(1)] = argv[++i];
        }
    }
}

std::string Config::getString(const std::string& key, const std::string& def) const {
    auto it = values_.find(key);
    return it == values_.end() ? def : it->second;
}
int Config::getInt(const std::string& key, int def) const {
    auto it = values_.find(key);
    if (it == values_.end()) return def;
    char* end = nullptr;
    long v = strtol(it->second.c_str(), &end, 10);
    return end == it->second.c_str() ? def : (int)v;
}
float Config::getFloat(const std::string& key, float def) const {
    auto it = values_.find(key);
    if (it == values_.end()) return def;
    char* end = nullptr;
    float v = strtof(it->second.c_str(), &end);
    return end == it->second.c_str() ? def : v;
}
bool Config::getBool(const std::string& key, bool def) const {
    auto it = values_.find(key);
    if (it == values_.end()) return def;
    const std::string& v = it->second;
    return v == "1" || v == "true" || v == "yes" || v == "on";
}
void Config::setFloat(const std::string& key, float v) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%g", v);
    values_[key] = buf;
}
}  // namespace da
