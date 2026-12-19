#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <ft2build.h>
#include FT_FREETYPE_H

// A glyph of the atlas: its texels at x, y, and its metrics in pixels
typedef struct TknChar
{
    uint32_t unicode;
    uint32_t x, y;
    uint32_t width, height;
    int32_t bearingX, bearingY;
    uint32_t advance;
    struct TknChar *pNext; // The next of its hash bucket
} TknChar;

// Glyphs rendered once into an atlas, an R8 texture of atlasLength x atlasLength. A glyph comes from the first of the
// fonts that has it. The atlas is kept on the CPU too: the rows written since the last flush are uploaded by it at once.
typedef struct TknFont
{
    FT_Face *ftFaces;
    FT_Pos *boldStrengths; // Per face, 0 for none
    uint32_t fontCount;
    uint32_t tknCharCapacity;
    TknChar **tknCharPtrs;
    uint8_t *atlas;
    void *pTexture;
    uint32_t atlasLength;
    uint32_t penX, penY;
    uint32_t maxRowHeight;
    uint32_t dirtyMinY, dirtyMaxY; // The rows written since the last flush, none if equal
    int32_t maxAscender;           // In pixels, of all the fonts
    int32_t minDescender;
    struct TknFont *pNext;
} TknFont;

typedef struct
{
    FT_Library ftLibrary;
    TknFont *pTknFont; // Its fonts, destroyed with it
} TknFontLibrary;

TknFontLibrary *createTknFontLibraryPtr(void);
void destroyTknFontLibraryPtr(TknFontLibrary *pTknFontLibrary, void *pTknGfx);

// NULL if a font cannot be read
TknFont *createTknFontPtr(TknFontLibrary *pTknFontLibrary, void *pTknGfx, uint32_t fontPathCount, const char **fontPaths, uint32_t fontSize, uint32_t atlasLength, const FT_Pos *boldStrengths);
void destroyTknFontPtr(TknFontLibrary *pTknFontLibrary, TknFont *pTknFont, void *pTknGfx);

// The glyph of unicode, rendered into the atlas unless it was (*pHasLoaded); NULL if no font renders it or the atlas is full
TknChar *loadTknChar(TknFont *pTknFont, uint32_t unicode, bool *pHasLoaded);
// Uploads the glyphs rendered since the last flush
void flushTknFontPtr(TknFont *pTknFont, void *pTknGfx);
