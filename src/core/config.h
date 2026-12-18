// DEAD AIR - key/value configuration ("cvars") loaded from simple INI-like files.
// Format: `key = value` lines, '#' or ';' comments, [sections] are flattened as "section.key".
#pragma once
#include <map>
#include <string>
#include <vector>

namespace da {
class Config {
public:
    bool loadFile(const std::string& path);           // merges into current values
    bool saveFile(const std::string& path) const;
    void parseText(const std::string& text);
    // Apply "+key value" or "--key=value" style command line overrides.
    void applyArgs(int argc, char** argv);

    bool has(const std::string& key) const { return values_.count(key) != 0; }
    void erase(const std::string& key) { values_.erase(key); }
    std::string getString(const std::string& key, const std::string& def = "") const;
    int getInt(const std::string& key, int def = 0) const;
    float getFloat(const std::string& key, float def = 0.0f) const;
    bool getBool(const std::string& key, bool def = false) const;

    void set(const std::string& key, const std::string& v) { values_[key] = v; }
    void setInt(const std::string& key, int v) { values_[key] = std::to_string(v); }
    void setFloat(const std::string& key, float v);
    void setBool(const std::string& key, bool v) { values_[key] = v ? "1" : "0"; }

    const std::map<std::string, std::string>& all() const { return values_; }

private:
    std::map<std::string, std::string> values_;
};

std::string trim(const std::string& s);
std::vector<std::string> splitWs(const std::string& s);  // whitespace split honoring "quotes"
}  // namespace da
