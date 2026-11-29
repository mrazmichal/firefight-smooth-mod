#pragma once

// Temporary R7 integration hook. Ownership policy belongs to the Screen agent.
// Install only on the render thread. A callback must return true for GPU-owned
// glyphs (including clipped ones); on backend failure it must abort/drop the
// frame at a safe boundary, not silently write stale CPU storage.
class Screen;
namespace ff_gpu {
using UiGlyphSink = bool (*)(Screen&,int family,unsigned code,
                            const unsigned char* mask,int x,int y,int scale,
                            unsigned ink);
inline UiGlyphSink ui_glyph_sink=nullptr;
}
