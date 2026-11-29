#pragma once
#include "1sp_renderer_config.h"
#include <cstdint>

namespace RendererConfig {
enum class State { cpu, probing, gpu, lost, failed };
struct Lifecycle {
    State state = State::cpu;
    std::uint64_t generation = 0;
    Options options{};
    const char* reason = "CPU default";
    void invalidate() { ++generation; }
    void configure(Options value, bool headless) {
        options = value;
        if (value.requested == Mode::invalid) { state=State::failed; reason="invalid renderer"; }
        else if (value.strict && value.requested == Mode::cpu) { state=State::failed; reason="strict GPU conflicts with renderer=cpu"; }
        else if (headless) unavailable("headless/Node requires CPU");
        else if (value.requested == Mode::cpu && !value.strict) { state=State::cpu; reason="CPU requested"; }
        else if (!value.gl) unavailable("gl=0 disables GPU");
        else { state=State::probing; reason="probing"; }
    }
    void unavailable(const char* why) {
        reason=why;
        state=options.strict ? State::failed : State::cpu;
    }
    void ready(bool live_backend) {
        if (state != State::probing) return;
        if (live_backend) { state=State::gpu; reason="GPU ready"; }
        else unavailable("live GPU rasterizer not integrated");
    }
    void context_lost() { invalidate(); state=State::lost; reason="GL context lost"; }
    // Called only after a complete CPU-authoritative frame or a backend-defined rebuild.
    void safe_boundary(bool cpu_authoritative) {
        if (state != State::lost) return;
        if (!cpu_authoritative) { state=State::failed; reason="GPU-only frame cannot be recovered"; }
        else unavailable("GL context lost; CPU frame authoritative");
    }
};
}
