#include<inttypes.h>
#include <stdio.h>
// errno + strerror
#include <errno.h>
#include <string.h>

#include "gameos.hpp"
#include "gos_font.h"

bool gos_load_glyphs(const char* glyphFile, gosGlyphInfo& gi)
{
    FILE* glyph_info = fopen(glyphFile, "rb");
    if(!glyph_info) {
        int last_err = errno;
        SPEW(("fopen: %s\n", strerror(last_err)));
        return false;
    }

    fread(&gi.num_glyphs_, sizeof(gi.num_glyphs_), 1, glyph_info);
    fread(&gi.start_glyph_, sizeof(gi.start_glyph_), 1, glyph_info);

    fread(&gi.max_advance_, sizeof(gi.max_advance_), 1, glyph_info);
    fread(&gi.font_ascent_, sizeof(gi.font_ascent_), 1, glyph_info);
    fread(&gi.font_line_skip_, sizeof(gi.font_line_skip_), 1, glyph_info);

    size_t num_structs_read = 0;

    gi.glyphs_ = new gosGlyphMetrics[gi.num_glyphs_];

    while(num_structs_read!= gi.num_glyphs_) {
        size_t got = fread(&gi.glyphs_[num_structs_read],
                sizeof(gosGlyphMetrics),
                gi.num_glyphs_ - num_structs_read,
                glyph_info);
        if(got == 0) // truncated file: avoid an infinite loop
            break;
        num_structs_read+= got;
    }

    // Optional CJK extension block appended by tools_zh/build_zh_font.py:
    //   codepoints (count*4) + uint32 count + "ZHCM" marker
    // Codepoint i maps to glyph slot (num_glyphs - count + i).
    fseek(glyph_info, 0, SEEK_END);
    long file_end = ftell(glyph_info);
    if(file_end >= 12) {
        fseek(glyph_info, file_end - 8, SEEK_SET);
        uint32_t count = 0;
        char magic[4] = {0};
        if(fread(&count, sizeof(count), 1, glyph_info) == 1 &&
           fread(magic, 1, 4, glyph_info) == 4 &&
           memcmp(magic, "ZHCM", 4) == 0 &&
           count > 0 && count <= gi.num_glyphs_) {
            fseek(glyph_info, file_end - 8 - (long)(count * 4), SEEK_SET);
            uint32_t base = gi.num_glyphs_ - count;
            for(uint32_t i = 0; i < count; ++i) {
                uint32_t cp = 0;
                if(fread(&cp, sizeof(cp), 1, glyph_info) != 1)
                    break;
                gi.cp_map_[cp] = base + i;
            }
        }
    }

    fclose(glyph_info);

    return true;
}


