// The AutoRun lines in the two HENs' settings files; other entries are left as they are
#pragma once
#include <string>

// GoldHEN: /data/GoldHEN/payloads.ini, "path = 1" under [AutoRun]
static std::string goldhenAutorun(std::string ini, const std::string &path) {
    if (ini.find(path) != std::string::npos) return ini; // the user's own "= 0" stays
    const std::string line = path + " = 1\n";
    size_t at = ini.find("[AutoRun]");
    if (at == std::string::npos) {
        if (!ini.empty() && ini.back() != '\n') ini += '\n';
        return ini + "[AutoRun]\n" + line;
    }
    size_t end = ini.find('\n', at);
    if (end == std::string::npos) return ini + "\n" + line;
    return ini.insert(end + 1, line);
}
// nexHEN: /data/nexHEN/payloads.ini, one file name per line, "?autoload" starts it at boot
static std::string nexhenAutorun(std::string ini, const std::string &name) {
    if (ini.find(name) != std::string::npos) return ini; // switched off in the toolbox stays off
    if (!ini.empty() && ini.back() != '\n') ini += '\n';
    return ini + name + "?autoload\n";
}
