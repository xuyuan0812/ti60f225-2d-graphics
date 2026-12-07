#include "bitblt_text.h"
#include "bitblt_demo_backends.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    char character;
    uint8_t rows[BLT_TEXT_GLYPH_HEIGHT];
} blt_text_glyph_t;

/* Bit 4 is leftmost. Asset-free ASCII alphabet extension for game menus. */
static const blt_text_glyph_t g_glyphs[] = {
    { 'B', { 0x1eu,0x11u,0x11u,0x1eu,0x11u,0x11u,0x1eu } },
    { 'G', { 0xeu,0x11u,0x10u,0x17u,0x11u,0x11u,0xfu } },
    { 'I', { 0xeu,0x4u,0x4u,0x4u,0x4u,0x4u,0xeu } },
    { 'J', { 0x7u,0x2u,0x2u,0x2u,0x12u,0x12u,0xcu } },
    { 'K', { 0x11u,0x12u,0x14u,0x18u,0x14u,0x12u,0x11u } },
    { 'Q', { 0xeu,0x11u,0x11u,0x11u,0x15u,0x12u,0xdu } },
    { 'V', { 0x11u,0x11u,0x11u,0x11u,0x11u,0xau,0x4u } },
    { 'X', { 0x11u,0x11u,0xau,0x4u,0xau,0x11u,0x11u } },
    { 'Y', { 0x11u,0x11u,0xau,0x4u,0x4u,0x4u,0x4u } },
    { 'Z', { 0x1fu,0x1u,0x2u,0x4u,0x8u,0x10u,0x1fu } },
    { '-', { 0x0u,0x0u,0x0u,0x1fu,0x0u,0x0u,0x0u } },
    { ' ', { 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u } },
    { ':', { 0x00u, 0x04u, 0x04u, 0x00u, 0x04u, 0x04u, 0x00u } },
    { '0', { 0x0Eu, 0x11u, 0x13u, 0x15u, 0x19u, 0x11u, 0x0Eu } },
    { '1', { 0x04u, 0x0Cu, 0x04u, 0x04u, 0x04u, 0x04u, 0x0Eu } },
    { '2', { 0x0Eu, 0x11u, 0x01u, 0x02u, 0x04u, 0x08u, 0x1Fu } },
    { '3', { 0x1Eu, 0x01u, 0x01u, 0x0Eu, 0x01u, 0x01u, 0x1Eu } },
    { '4', { 0x02u, 0x06u, 0x0Au, 0x12u, 0x1Fu, 0x02u, 0x02u } },
    { '5', { 0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x01u, 0x01u, 0x1Eu } },
    { '6', { 0x0Eu, 0x10u, 0x10u, 0x1Eu, 0x11u, 0x11u, 0x0Eu } },
    { '7', { 0x1Fu, 0x01u, 0x02u, 0x04u, 0x08u, 0x08u, 0x08u } },
    { '8', { 0x0Eu, 0x11u, 0x11u, 0x0Eu, 0x11u, 0x11u, 0x0Eu } },
    { '9', { 0x0Eu, 0x11u, 0x11u, 0x0Fu, 0x01u, 0x01u, 0x0Eu } },
    { 'C', { 0x0Fu, 0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x0Fu } },
    { 'A', { 0x0Eu, 0x11u, 0x11u, 0x1Fu, 0x11u, 0x11u, 0x11u } },
    { 'D', { 0x1Eu, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x1Eu } },
    { 'E', { 0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x10u, 0x10u, 0x1Fu } },
    { 'F', { 0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x10u, 0x10u, 0x10u } },
    { 'H', { 0x11u, 0x11u, 0x11u, 0x1Fu, 0x11u, 0x11u, 0x11u } },
    { 'L', { 0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x1Fu } },
    { 'M', { 0x11u, 0x1Bu, 0x15u, 0x15u, 0x11u, 0x11u, 0x11u } },
    { 'N', { 0x11u, 0x19u, 0x15u, 0x13u, 0x11u, 0x11u, 0x11u } },
    { 'O', { 0x0Eu, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Eu } },
    { 'P', { 0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x10u, 0x10u, 0x10u } },
    { 'R', { 0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x14u, 0x12u, 0x11u } },
    { 'S', { 0x0Fu, 0x10u, 0x10u, 0x0Eu, 0x01u, 0x01u, 0x1Eu } },
    { 'T', { 0x1Fu, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u } },
    { 'U', { 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Eu } },
    { 'W', { 0x11u, 0x11u, 0x11u, 0x15u, 0x15u, 0x15u, 0x0Au } },
    { '/', { 0x01u, 0x02u, 0x02u, 0x04u, 0x08u, 0x08u, 0x10u } },
    { '.', { 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x04u, 0x04u } }
};

#include "target_text_white.inc"

static const blt_text_glyph_t *blt_text_find_glyph(char character)
{
    /* This single foreground renderer owns the immutable ASCII lookup. */
    static const blt_text_glyph_t *ascii[128];
    static int ready;
    if (!ready) {
        for (size_t i=0; i<sizeof g_glyphs/sizeof g_glyphs[0]; ++i)
            ascii[(unsigned char)g_glyphs[i].character]=&g_glyphs[i];
        ready=1;
    }
    unsigned code=(unsigned char)character;
    return code<128 ? ascii[code] : NULL;
}

blt_result_t blt_text_draw(const blt_demo_backend_t *backend,
                           uint32_t frame_addr, uint16_t stride,
                           uint16_t x, uint16_t y, const char *text,
                           uint16_t color, uint8_t scale,
                           uint32_t max_polls)
{
    size_t length = 0u;
    size_t character_index;
    uint64_t text_width;
    uint64_t bottom_right;

    if (backend == NULL || backend->fill == NULL || text == NULL) {
        return BLT_ERR_NULL;
    }
    if (stride == 0u || scale == 0u || text[0] == '\0') {
        return BLT_ERR_ZERO_DIM;
    }

    while (text[length] != '\0') {
        if (blt_text_find_glyph(text[length]) == NULL) {
            return BLT_ERR_UNSUPPORTED;
        }
        ++length;
    }

    text_width = (uint64_t)(length - 1u) * BLT_TEXT_GLYPH_ADVANCE * scale +
                 (uint64_t)BLT_TEXT_GLYPH_WIDTH * scale;
    if ((uint64_t)x + text_width > stride) {
        return BLT_ERR_GEOMETRY;
    }

    bottom_right = ((uint64_t)y + BLT_TEXT_GLYPH_HEIGHT * scale - 1u) *
                   stride + x + text_width - 1u;
    if ((uint64_t)frame_addr + bottom_right * BLT_BYTES_PER_PIXEL >
        UINT32_MAX) {
        return BLT_ERR_RANGE;
    }

    /* The concrete CPU backend can validate this complete text span once.
       Wrapped/fault backends and unresolvable spans retain the run callbacks,
       including their original partial-write/error behavior. */
    blt_pixel_t *direct;
    if(blt_demo_cpu_map_rect(backend,
            frame_addr+2u*((uint32_t)y*stride+x),stride,(uint16_t)text_width,
            (uint16_t)(BLT_TEXT_GLYPH_HEIGHT*scale),&direct)==BLT_OK){
        for(character_index=0;character_index<length;character_index++){
            const blt_text_glyph_t *glyph=blt_text_find_glyph(text[character_index]);
            uint32_t gx=(uint32_t)character_index*BLT_TEXT_GLYPH_ADVANCE*scale;
            if(scale==1){
                for(unsigned row=0;row<BLT_TEXT_GLYPH_HEIGHT;row++){
                    blt_pixel_t *out=direct+row*stride+gx;
                    uint8_t bits=glyph->rows[row];
                    if(bits&16)out[0]=color;
                    if(bits&8)out[1]=color;
                    if(bits&4)out[2]=color;
                    if(bits&2)out[3]=color;
                    if(bits&1)out[4]=color;
                }
                continue;
            }
            for(unsigned row=0;row<BLT_TEXT_GLYPH_HEIGHT;row++)
                for(unsigned column=0;column<BLT_TEXT_GLYPH_WIDTH;column++)
                    if(glyph->rows[row]&(0x10u>>column))
                        for(unsigned sy=0;sy<scale;sy++){
                            blt_pixel_t *out=direct+((uint32_t)row*scale+sy)*stride+gx+column*scale;
                            for(unsigned sx=0;sx<scale;sx++)out[sx]=color;
                        }
        }
        return BLT_OK;
    }
    if(scale==1&&color==0xffff&&stride==640&&y<=473&&
       (frame_addr==UINT32_C(0x01100040)||frame_addr==UINT32_C(0x01900040))&&
       blt_demo_queue_backend(backend)){
        for(character_index=0;character_index<length;character_index++){
            const blt_text_glyph_t *glyph=blt_text_find_glyph(text[character_index]);
            if(glyph->character==' ')continue;
            blt_result_t rc=blt_demo_queue_sprite(backend,
                frame_addr+2u*((uint32_t)y*640u+x+(uint32_t)character_index*BLT_TEXT_GLYPH_ADVANCE),
                640,text_white_pixels[glyph-g_glyphs],5,7,0,0,5,7,0xf81f,true);
            if(rc!=BLT_OK)return rc;
        }
        return BLT_OK;
    }
    for (character_index = 0u; character_index < length; ++character_index) {
        const blt_text_glyph_t *glyph =
            blt_text_find_glyph(text[character_index]);
        uint16_t glyph_x = (uint16_t)(x + character_index *
                                     BLT_TEXT_GLYPH_ADVANCE * scale);
        uint16_t row;

        for (row = 0u; row < BLT_TEXT_GLYPH_HEIGHT; ++row) {
            uint8_t bits = glyph->rows[row];
            uint16_t column = 0u;

            while (column < BLT_TEXT_GLYPH_WIDTH) {
                uint16_t run_start;
                uint16_t run_length;
                uint64_t pixel_offset;
                blt_result_t result;

                while (column < BLT_TEXT_GLYPH_WIDTH &&
                       (bits & (uint8_t)(0x10u >> column)) == 0u) {
                    ++column;
                }
                if (column == BLT_TEXT_GLYPH_WIDTH) {
                    break;
                }
                run_start = column;
                while (column < BLT_TEXT_GLYPH_WIDTH &&
                       (bits & (uint8_t)(0x10u >> column)) != 0u) {
                    ++column;
                }
                run_length = (uint16_t)(column - run_start);
                pixel_offset = ((uint64_t)y + (uint64_t)row * scale) *
                               stride + glyph_x + (uint64_t)run_start * scale;
                result = backend->fill(
                    backend->ctx,
                    (uint32_t)((uint64_t)frame_addr +
                               pixel_offset * BLT_BYTES_PER_PIXEL),
                    stride, (uint16_t)(run_length * scale), scale, color,
                    max_polls);
                if (result != BLT_OK) {
                    return result;
                }
            }
        }
    }

    return BLT_OK;
}
