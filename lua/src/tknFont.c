#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tknFont.h"
#include FT_OUTLINE_H
#include "tknGfx.h"

#define TKN_TEXTURE_FORMAT_R8_UNORM 9 // tkn.TKN_TEXTURE_FORMAT_R8_UNORM of tknConstants.lua

bool loadTknChar(TknFont *pTknFont, uint32_t unicode, TknChar *pTknChar)
{
    // The first font that has it; the last one draws its missing glyph otherwise
    uint32_t fontIndex = 0;
    while (fontIndex < pTknFont->fontCount - 1 && 0 == FT_Get_Char_Index(pTknFont->ftFaces[fontIndex], unicode))
    {
        fontIndex++;
    }
    FT_Face ftFace = pTknFont->ftFaces[fontIndex];
    if (0 != FT_Load_Char(ftFace, unicode, FT_LOAD_DEFAULT))
    {
        return false;
    }
    FT_GlyphSlot glyph = ftFace->glyph;
    if (pTknFont->boldStrengths[fontIndex] > 0 && glyph->outline.n_points > 0)
    {
        FT_Outline_Embolden(&glyph->outline, pTknFont->boldStrengths[fontIndex]);
    }
    if (0 != FT_Render_Glyph(glyph, FT_RENDER_MODE_NORMAL))
    {
        return false;
    }
    FT_Bitmap *ftBitmap = &glyph->bitmap;

    if (pTknFont->penX + ftBitmap->width > pTknFont->atlasLength)
    {
        pTknFont->penX = 0;
        pTknFont->penY += pTknFont->maxRowHeight;
        pTknFont->maxRowHeight = 0;
    }
    if (pTknFont->penY + ftBitmap->rows > pTknFont->atlasLength)
    {
        fprintf(stderr, "Font atlas %ux%u is full, cannot load U+%04X\n", pTknFont->atlasLength, pTknFont->atlasLength, unicode);
        return false;
    }

    *pTknChar = (TknChar){
        .x = pTknFont->penX,
        .y = pTknFont->penY,
        .width = ftBitmap->width,
        .height = ftBitmap->rows,
        .bearingX = glyph->bitmap_left,
        .bearingY = glyph->bitmap_top,
        .advance = (uint32_t)(glyph->advance.x >> 6),
    };

    // A bitmap row is pitch bytes, of which width are texels
    for (uint32_t row = 0; row < ftBitmap->rows; row++)
    {
        memcpy(pTknFont->atlas + (size_t)(pTknChar->y + row) * pTknFont->atlasLength + pTknChar->x, ftBitmap->buffer + (ptrdiff_t)row * ftBitmap->pitch, ftBitmap->width);
    }
    if (ftBitmap->rows > 0)
    {
        if (pTknFont->dirtyMinY == pTknFont->dirtyMaxY)
        {
            pTknFont->dirtyMinY = pTknChar->y;
            pTknFont->dirtyMaxY = pTknChar->y;
        }
        pTknFont->dirtyMinY = pTknChar->y < pTknFont->dirtyMinY ? pTknChar->y : pTknFont->dirtyMinY;
        pTknFont->dirtyMaxY = pTknChar->y + ftBitmap->rows > pTknFont->dirtyMaxY ? pTknChar->y + ftBitmap->rows : pTknFont->dirtyMaxY;
    }

    // One texel between glyphs, so the linear filter does not blend in a neighbor
    pTknFont->penX += ftBitmap->width + 1;
    if (ftBitmap->rows + 1 > pTknFont->maxRowHeight)
    {
        pTknFont->maxRowHeight = ftBitmap->rows + 1;
    }
    return true;
}

void flushTknFontPtr(TknFont *pTknFont, void *pTknGfx)
{
    if (pTknFont->dirtyMinY == pTknFont->dirtyMaxY)
    {
        return;
    }
    uint32_t rowCount = pTknFont->dirtyMaxY - pTknFont->dirtyMinY;
    tknUpdateTexturePtr(pTknGfx, pTknFont->pTexture, 0, pTknFont->dirtyMinY, pTknFont->atlasLength, rowCount,
                        pTknFont->atlas + (size_t)pTknFont->dirtyMinY * pTknFont->atlasLength, rowCount * pTknFont->atlasLength);
    pTknFont->dirtyMinY = 0;
    pTknFont->dirtyMaxY = 0;
}

TknFont *createTknFontPtr(FT_Library ftLibrary, void *pTknGfx, uint32_t fontPathCount, const char **fontPaths, uint32_t fontSize, uint32_t atlasLength, const FT_Pos *boldStrengths)
{
    FT_Face *ftFaces = malloc(sizeof(FT_Face) * fontPathCount);
    int32_t maxAscender = INT32_MIN;
    int32_t minDescender = INT32_MAX;
    for (uint32_t fontIndex = 0; fontIndex < fontPathCount; fontIndex++)
    {
        if (0 != FT_New_Face(ftLibrary, fontPaths[fontIndex], 0, &ftFaces[fontIndex]) ||
            0 != FT_Set_Pixel_Sizes(ftFaces[fontIndex], 0, fontSize))
        {
            fprintf(stderr, "Cannot load the font %s\n", fontPaths[fontIndex]);
            for (uint32_t loadedIndex = 0; loadedIndex < fontIndex; loadedIndex++)
            {
                FT_Done_Face(ftFaces[loadedIndex]);
            }
            free(ftFaces);
            return NULL;
        }
        // One line height for all the fonts
        FT_Face ftFace = ftFaces[fontIndex];
        int32_t ascender = (int32_t)((int64_t)ftFace->ascender * fontSize / ftFace->units_per_EM);
        int32_t descender = (int32_t)((int64_t)ftFace->descender * fontSize / ftFace->units_per_EM);
        maxAscender = ascender > maxAscender ? ascender : maxAscender;
        minDescender = descender < minDescender ? descender : minDescender;
    }

    TknFont *pTknFont = malloc(sizeof(TknFont));
    *pTknFont = (TknFont){
        .ftFaces = ftFaces,
        .boldStrengths = calloc(fontPathCount, sizeof(FT_Pos)),
        .fontCount = fontPathCount,
        .atlas = calloc((size_t)atlasLength * atlasLength, 1),
        .pTexture = tknCreateTexturePtr(pTknGfx, TKN_TEXTURE_FORMAT_R8_UNORM, atlasLength, atlasLength),
        .atlasLength = atlasLength,
        .maxAscender = maxAscender,
        .minDescender = minDescender,
    };
    if (NULL != boldStrengths)
    {
        memcpy(pTknFont->boldStrengths, boldStrengths, sizeof(FT_Pos) * fontPathCount);
    }
    return pTknFont;
}

void destroyTknFontPtr(TknFont *pTknFont, void *pTknGfx)
{
    for (uint32_t fontIndex = 0; fontIndex < pTknFont->fontCount; fontIndex++)
    {
        FT_Done_Face(pTknFont->ftFaces[fontIndex]);
    }
    tknDestroyTexturePtr(pTknGfx, pTknFont->pTexture);
    free(pTknFont->ftFaces);
    free(pTknFont->boldStrengths);
    free(pTknFont->atlas);
    free(pTknFont);
}

FT_Library createTknFontLibrary(void)
{
    FT_Library ftLibrary;
    FT_Init_FreeType(&ftLibrary);
    return ftLibrary;
}

void destroyTknFontLibrary(FT_Library ftLibrary)
{
    FT_Done_FreeType(ftLibrary);
}
