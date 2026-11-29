#pragma once
#include <cstring>

namespace RendererConfig {
enum class Mode { cpu, gpu, automatic, invalid };
inline bool equal(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char x=*a++, y=*b++;
        if (x >= 'A' && x <= 'Z') x += 'a'-'A';
        if (y >= 'A' && y <= 'Z') y += 'a'-'A';
        if (x != y) return false;
    }
    return *a == *b;
}
inline Mode parse(const char* value) {
    if (equal(value,"cpu")) return Mode::cpu;
    if (equal(value,"gpu")) return Mode::gpu;
    if (equal(value,"auto")) return Mode::automatic;
    return Mode::invalid;
}
inline const char* name(Mode mode) {
    switch (mode) {
    case Mode::cpu: return "cpu";
    case Mode::gpu: return "gpu";
    case Mode::automatic: return "auto";
    default: return "invalid";
    }
}
struct Options {
    Mode requested = Mode::cpu;
    bool strict = false;
    bool gl = true;
};
inline Options resolve(const char* saved, const char* override_value, bool gl, bool strict) {
    return {parse(override_value ? override_value : saved ? saved : "cpu"), strict, gl};
}
}
