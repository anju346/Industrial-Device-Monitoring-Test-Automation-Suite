#ifndef IDMS_APP_SIMPLE_JSON_PARAMS_H_
#define IDMS_APP_SIMPLE_JSON_PARAMS_H_

#include <cstddef>
#include <cstdlib>
#include <string>

namespace idms {
namespace app {

// Minimal dependency-free flat JSON object parser for test_steps.params_json.
// Supports string, integer, and floating-point values cleanly in strict C++11.
class SimpleJsonParams {
public:
    static std::string GetString(const std::string& json,
                                 const std::string& key,
                                 const std::string& defaultVal = std::string()) {
        std::size_t valStart = 0U;
        if (!FindValueStart(json, key, valStart)) {
            return defaultVal;
        }
        if (json[valStart] != '\"') {
            return defaultVal;
        }
        std::string out;
        for (std::size_t i = valStart + 1U; i < json.size(); ++i) {
            if (json[i] == '\\' && i + 1U < json.size()) {
                ++i;
                out.push_back(json[i]);
            } else if (json[i] == '\"') {
                return out;
            } else {
                out.push_back(json[i]);
            }
        }
        return defaultVal;
    }

    static double GetDouble(const std::string& json,
                            const std::string& key,
                            double defaultVal) {
        std::size_t valStart = 0U;
        if (!FindValueStart(json, key, valStart)) {
            return defaultVal;
        }
        const char* startPtr = json.c_str() + valStart;
        char* endPtr = nullptr;
        const double parsed = std::strtod(startPtr, &endPtr);
        return (endPtr != startPtr) ? parsed : defaultVal;
    }

    static int GetInt(const std::string& json,
                      const std::string& key,
                      int defaultVal) {
        return static_cast<int>(GetDouble(json, key, static_cast<double>(defaultVal)));
    }

private:
    static bool FindValueStart(const std::string& json,
                               const std::string& key,
                               std::size_t& outStart) {
        const std::string pattern = "\"" + key + "\"";
        std::size_t pos = json.find(pattern);
        if (pos == std::string::npos) {
            return false;
        }
        pos = json.find(':', pos + pattern.size());
        if (pos == std::string::npos) {
            return false;
        }
        ++pos;
        while (pos < json.size() &&
               (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) {
            ++pos;
        }
        if (pos >= json.size()) {
            return false;
        }
        outStart = pos;
        return true;
    }
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_SIMPLE_JSON_PARAMS_H_
