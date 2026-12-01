#ifndef GOS_FONT_H
#define GOS_FONT_H

#include <map>
#include <stdint.h>

typedef struct {
    int32_t minx;
    int32_t maxx;
    int32_t miny;
    int32_t maxy;
    int32_t advance;
    uint32_t valid;
    uint32_t u;
    uint32_t v;
} gosGlyphMetrics;

struct gosGlyphInfo {
    gosGlyphInfo():num_glyphs_(0), start_glyph_(0), glyphs_(0), max_advance_(0),
        font_ascent_(0), font_line_skip_(0), super_sample_(1) {}
    uint32_t num_glyphs_;
    uint32_t start_glyph_;
    gosGlyphMetrics* glyphs_;
    uint32_t max_advance_;
    uint32_t font_ascent_;
    uint32_t font_line_skip_;
    // ZH_PATCH: atlas texels per logical pixel.  The runtime CJK atlas is
    // rasterised at fontPx*super_sample_ so it stays crisp when the low-res
    // logical frame (800x600) is upscaled to the real window.
    uint32_t super_sample_;
    // Optional CJK extension: codepoint -> glyph slot. Filled from the
    // trailing ZHCMP block in a zh_*.glyph file; empty for stock fonts.
    std::map<uint32_t, uint32_t> cp_map_;
};

bool gos_load_glyphs(const char* glyphFile, gosGlyphInfo& gi);

#endif // GOS_FONT_H
