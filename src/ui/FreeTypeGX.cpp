/*
 * FreeTypeGX is a wrapper class for libFreeType which renders a compiled
 * FreeType parsable font into a GX texture for Wii homebrew development.
 * Copyright (C) 2008 Armin Tamzarian
 * Modified by Tantric, 2009
 *
 * This file is part of FreeTypeGX.
 *
 * FreeTypeGX is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published
 * by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * FreeTypeGX is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with FreeTypeGX.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "FreeTypeGX.h"
#include "gui_lock.h"
#include "safety.h"
#include "filelist.h"
#include <ogc/system.h>
#include <stdio.h>
#include <stdarg.h>

#define ft_malloc(x) malloc(x)
#define ft_free(x) free(x)
#define ft_memalign(x,y) memalign(x,y)

// Global font load failure state for non-blocking error screen (see menu.cpp)
bool g_fontLoadFailed = false;
static char g_fontErrorMsg[256] = {0};

static void LogFontError(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    // Dolphin OSReport via SYS_Report (visible in Dolphin logs with OSReport uart)
    SYS_Report("WiiBrowser-Lite Font: %s\n", buf);
    // Console / stdout
    printf("WiiBrowser-Lite Font: %s\n", buf);

    // File logging for HW (sd:/wiibrowser.log) — best effort, ignore if FAT not ready
    FILE *f = fopen("sd:/wiibrowser.log", "a");
    if(!f) f = fopen("wiibrowser.log", "a");
    if(f)
    {
        fprintf(f, "Font: %s\n", buf);
        fclose(f);
    }
    // Remember first error for error screen
    if(!g_fontLoadFailed || g_fontErrorMsg[0]==0)
    {
        snprintf(g_fontErrorMsg, sizeof(g_fontErrorMsg), "%s", buf);
    }
}

extern "C" bool IsFontLoadFailed() { return g_fontLoadFailed; }
extern "C" const char* GetFontErrorMsg() { return g_fontErrorMsg; }

FreeTypeGX *fontSystem[MAX_FONT_SIZE+1];
static size_t glyphTextureBytes = 0;

static FT_Byte * MainFont = (FT_Byte *) font_regular_ttf;
static u32 MainFontSize = font_regular_ttf_size;

// Fallback fonts (bundled, used if regular fails)
static FT_Byte * FallbackBoldFont = (FT_Byte *) font_bold_ttf;
static u32 FallbackBoldSize = font_bold_ttf_size;
static FT_Byte * FallbackItalicFont = (FT_Byte *) font_italic_ttf;
static u32 FallbackItalicSize = font_italic_ttf_size;

void InitFreeType()
{
    for(int i=0; i<=MAX_FONT_SIZE; i++)
        fontSystem[i] = NULL;
}

void ClearFontData()
{
    GuiScopedLock lock;
    for(int i=0; i<=MAX_FONT_SIZE; i++)
    {
        if(fontSystem[i])
            delete fontSystem[i];
        fontSystem[i] = NULL;
    }
}

/**
 * Convert a short char string to a wide char string.
 *
 * This routine converts a supplied shot character string into a wide character string.
 * Note that it is the user's responsibility to clear the returned buffer once it is no longer needed.
 *
 * @param strChar       Character string to be converted.
 * @return Wide character representation of supplied character string.
 */

wchar_t* charToWideChar(const char* strChar)
{
    if (!strChar) strChar = "";
    const size_t length = strnlen(strChar, wbl::MaxDocument);
    if (length == wbl::MaxDocument) return NULL;
    wchar_t *wide = new (std::nothrow) wchar_t[length + 1];
    if (!wide) return NULL;
    size_t input = 0, output = 0;
    const unsigned char *bytes = reinterpret_cast<const unsigned char *>(strChar);
    while (input < length) {
        unsigned value = bytes[input];
        size_t count = value < 0x80 ? 1 : value >= 0xc2 && value <= 0xdf ? 2 :
                       value >= 0xe0 && value <= 0xef ? 3 : value >= 0xf0 && value <= 0xf4 ? 4 : 0;
        bool valid = count && count <= length - input;
        if (valid && count > 1) {
            value &= (1u << (7 - count)) - 1;
            for (size_t i = 1; i < count; ++i) {
                if ((bytes[input + i] & 0xc0) != 0x80) { valid = false; break; }
                value = (value << 6) | (bytes[input + i] & 0x3f);
            }
            const unsigned minimum[] = {0, 0, 0x80, 0x800, 0x10000};
            if (value < minimum[count] || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) valid = false;
        }
        wide[output++] = static_cast<wchar_t>(valid ? value : 0xfffd);
        input += valid ? count : 1;
    }
    wide[output] = 0;
    return wide;
}

char* wideCharToChar(const wchar_t* strWChar, int len)
{
    if (!strWChar) return NULL;
    const size_t count = wcslen(strWChar);
    if (count > wbl::MaxDocument / 4) return NULL;
    const size_t capacity = len > 0 ? static_cast<size_t>(len) : count * 4 + 1;
    char *bytes = new (std::nothrow) char[capacity];
    if (!bytes) return NULL;
    size_t used = 0;
    for (size_t i = 0; i < count; ++i) {
        unsigned value = static_cast<unsigned>(strWChar[i]);
        if (value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) value = 0xfffd;
        const size_t n = value < 0x80 ? 1 : value < 0x800 ? 2 : value < 0x10000 ? 3 : 4;
        if (n >= capacity - used) break;
        if (n == 1) bytes[used++] = static_cast<char>(value);
        else {
            bytes[used++] = static_cast<char>((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | (value >> (6 * (n - 1))));
            for (size_t j = n - 1; j > 0; --j) bytes[used++] = static_cast<char>(0x80 | ((value >> (6 * (j - 1))) & 0x3f));
        }
    }
    bytes[used] = 0;
    return bytes;
}

/**
 * Default constructor for the FreeTypeGX class for WiiXplorer.
 * Falls back to font_bold / font_italic if font_regular fails, logs via OSReport + sd:/wiibrowser.log,
 * and sets g_fontLoadFailed for non-blocking error overlay in menu.cpp.
 */
FreeTypeGX::FreeTypeGX(FT_UInt pixelSize, const uint8_t* fontBuffer, FT_Long bufferSize)
    : ftLibrary(nullptr), ftFace(nullptr), ftSlot(nullptr), ftPointSize(pixelSize),
      ftKerningEnabled(false), ftValid(false), vertexIndex(GX_VTXFMT1), compatibilityMode(0)
{
    GuiScopedLock lock;
    FT_Error err = FT_Init_FreeType(&ftLibrary);
    if(err)
    {
        LogFontError("FT_Init_FreeType failed: 0x%x size=%u", (unsigned)err, pixelSize);
        g_fontLoadFailed = true;
        ftLibrary = nullptr;
        ftFace = nullptr;
        ftSlot = nullptr;
        ftValid = false;
        return;
    }

    // Try primary buffer first, then fallbacks
    struct Candidate { FT_Byte* data; u32 size; const char* name; };
    Candidate candidates[4];
    int candCount = 0;

    if(fontBuffer && bufferSize > 0)
    {
        candidates[candCount++] = {(FT_Byte*)fontBuffer, (u32)bufferSize, "custom"};
    }
    else
    {
        candidates[candCount++] = {MainFont, MainFontSize, "font_regular"};
        candidates[candCount++] = {FallbackBoldFont, FallbackBoldSize, "font_bold"};
        candidates[candCount++] = {FallbackItalicFont, FallbackItalicSize, "font_italic"};
    }

    for(int i=0;i<candCount;i++)
    {
        FT_Byte* data = candidates[i].data;
        u32 size = candidates[i].size;
        const char* name = candidates[i].name;

        if(!data || size==0)
        {
            LogFontError("FT_New_Memory_Face skip %s: null data or size 0", name);
            continue;
        }
        // Basic TTF sanity: '00 01 00 00' or 'OTTO' or 'true' header
        if(size < 12)
        {
            LogFontError("FT_New_Memory_Face skip %s: size %u too small", name, size);
            continue;
        }
        err = FT_New_Memory_Face(ftLibrary, data, size, 0, &ftFace);
        if(!err && ftFace)
        {
            if(i>0)
            {
                LogFontError("Fell back to %s (size %u) for pixelSize %u (primary failed)", name, size, pixelSize);
                // Non-blocking: remember fallback used but do not block UI
                // Keep g_fontLoadFailed true so overlay can inform user
                if(strcmp(name,"font_regular")!=0)
                    g_fontLoadFailed = true;
            }
            break;
        }
        else
        {
            LogFontError("FT_New_Memory_Face failed for %s size %u: err 0x%x", name, size, (unsigned)err);
            ftFace = nullptr;
            // Try next fallback
            if(i < candCount-1)
                continue;
        }
    }

    if(err || !ftFace)
    {
        LogFontError("All font candidates failed for pixelSize %u (last err 0x%x)", pixelSize, (unsigned)err);
        g_fontLoadFailed = true;
        ftFace = nullptr;
        ftSlot = nullptr;
        ftValid = false;
        return;
    }

    ftValid = true;
    ftSlot = ftFace->glyph;
    setVertexFormat(GX_VTXFMT1);
    setCompatibilityMode(FTGX_COMPATIBILITY_DEFAULT_TEVOP_GX_PASSCLR | FTGX_COMPATIBILITY_DEFAULT_VTXDESC_GX_NONE);
    ftKerningEnabled = FT_HAS_KERNING(ftFace);
    FT_Error szErr = FT_Set_Pixel_Sizes(ftFace, 0, pixelSize);
    if(szErr)
    {
        LogFontError("FT_Set_Pixel_Sizes failed for %u: 0x%x, trying fallback size", pixelSize, (unsigned)szErr);
        // Keep valid but mark failed; ChangeFontSize will handle
        g_fontLoadFailed = true;
    }
    ftPointSize = pixelSize;
}

/**
 * Default destructor for the FreeTypeGX class.
 */
FreeTypeGX::~FreeTypeGX()
{
    GuiScopedLock lock;
    unloadFont();
    if(ftFace)
        FT_Done_Face(ftFace);
    if(ftLibrary)
        FT_Done_FreeType(ftLibrary);
    ftFace = nullptr;
    ftSlot = nullptr;
    ftLibrary = nullptr;
    ftValid = false;
}

/**
 * Setup the vertex attribute formats for the glyph textures.
 *
 * This function sets up the vertex format for the glyph texture on the specified vertex format index.
 * Note that this function should not need to be called except if the vertex formats are cleared or the specified
 * vertex format index is modified.
 *
 * @param vertexIndex   Vertex format index (GX_VTXFMT*) of the glyph textures as defined by the libogc gx.h header file.
*/
void FreeTypeGX::setVertexFormat(uint8_t vertexInd)
{
    vertexIndex = vertexInd;
    GX_SetVtxAttrFmt(vertexIndex, GX_VA_POS, GX_POS_XYZ, GX_S16, 0);
    GX_SetVtxAttrFmt(vertexIndex, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetVtxAttrFmt(vertexIndex, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
}

/**
 * Sets the TEV and VTX rendering compatibility requirements for the class.
 *
 * This sets up the default TEV opertion and VTX descriptions rendering values for the class. This ensures that FreeTypeGX
 * can remain compatible with external liraries or project code. Certain external libraries or code by design or lack of
 * foresight assume that the TEV opertion and VTX descriptions values will remain constant or are always returned to a
 * certain value. This will enable compatibility with those libraries and any other code which cannot or will not be changed.
 *
 * @param compatibilityMode     Compatibility descritor (FTGX_COMPATIBILITY_*) as defined in FreeTypeGX.h
*/
void FreeTypeGX::setCompatibilityMode(uint32_t compatibilityMode)
{
    this->compatibilityMode = compatibilityMode;
}

/**
 * Sets the TEV operation and VTX descriptor values after texture rendering it complete.
 *
 * This function calls the GX_SetTevOp and GX_SetVtxDesc functions with the compatibility parameters specified
 * in setCompatibilityMode.
 */
void FreeTypeGX::setDefaultMode()
{
    if(this->compatibilityMode)
    {
        switch(this->compatibilityMode & 0x00FF)
        {
        case FTGX_COMPATIBILITY_DEFAULT_TEVOP_GX_MODULATE:
            GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
            break;
        case FTGX_COMPATIBILITY_DEFAULT_TEVOP_GX_DECAL:
            GX_SetTevOp(GX_TEVSTAGE0, GX_DECAL);
            break;
        case FTGX_COMPATIBILITY_DEFAULT_TEVOP_GX_BLEND:
            GX_SetTevOp(GX_TEVSTAGE0, GX_BLEND);
            break;
        case FTGX_COMPATIBILITY_DEFAULT_TEVOP_GX_REPLACE:
            GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
            break;
        case FTGX_COMPATIBILITY_DEFAULT_TEVOP_GX_PASSCLR:
            GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
            break;
        default:
            break;
        }

        switch(this->compatibilityMode & 0xFF00)
        {
        case FTGX_COMPATIBILITY_DEFAULT_VTXDESC_GX_NONE:
            GX_SetVtxDesc(GX_VA_TEX0, GX_NONE);
            break;
        case FTGX_COMPATIBILITY_DEFAULT_VTXDESC_GX_DIRECT:
            GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
            break;
        case FTGX_COMPATIBILITY_DEFAULT_VTXDESC_GX_INDEX8:
            GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX8);
            break;
        case FTGX_COMPATIBILITY_DEFAULT_VTXDESC_GX_INDEX16:
            GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX16);
            break;
        default:
            break;
        }
    }
}

/**
 * Clears all loaded font glyph data.
 *
 * This routine clears all members of the font map structure and frees all allocated memory back to the system.
 */
void FreeTypeGX::unloadFont()
{
    GuiScopedLock lock;
    if(this->fontData.size() == 0)
        return;

    std::map<wchar_t, ftgxCharData>::iterator itr;

    for(itr = fontData.begin(); itr != fontData.end(); itr++)
        if (itr->second.glyphDataTexture) {
            glyphTextureBytes -= static_cast<size_t>(itr->second.textureWidth) * itr->second.textureHeight * 4;
            free(itr->second.glyphDataTexture);
        }

    this->fontData.clear();
}

/**
 * Set the font size.
*/
void FreeTypeGX::ChangeFontSize(FT_UInt pixelSize)
{
    GuiScopedLock lock;
    if(!ftValid || !ftFace)
        return;
    FT_Error err = FT_Set_Pixel_Sizes(ftFace, 0, pixelSize);
    if(err)
        return;
    if (ftPointSize != pixelSize) unloadFont();
    ftPointSize = pixelSize;
}

/**
 * Caches the given font glyph in the instance font texture buffer.
 *
 * This routine renders and stores the requested glyph's bitmap and relevant information into its own quickly addressible
 * structure within an instance-specific map.
 *
 * @param charCode      The requested glyph's character code.
 * @return A pointer to the allocated font structure.
 */
ftgxCharData *FreeTypeGX::cacheGlyphData(wchar_t charCode)
{
    GuiScopedLock lock;
    if (fontData.size() >= 512) return NULL;
    if(!ftValid || !ftFace || !ftSlot)
        return NULL;

    FT_UInt gIndex;
    uint16_t textureWidth = 0, textureHeight = 0;

    gIndex = FT_Get_Char_Index( ftFace, charCode );
    if (gIndex && !FT_Load_Glyph(ftFace, gIndex, FT_LOAD_DEFAULT | FT_LOAD_RENDER ))
    {
        if(ftSlot->format == FT_GLYPH_FORMAT_BITMAP)
        {
            FT_Bitmap *glyphBitmap = &ftSlot->bitmap;

            textureWidth = glyphBitmap->width + (4 - glyphBitmap->width % 4) % 4;
            textureHeight = glyphBitmap->rows + (4 - glyphBitmap->rows % 4) % 4;

            fontData[charCode] = (ftgxCharData)
            {
                (int16_t)ftSlot->bitmap_left,
                (uint16_t)(ftSlot->advance.x >> 6),
                (uint16_t)gIndex,
                textureWidth,
                textureHeight,
                (int16_t)ftSlot->bitmap_top,
                (int16_t)ftSlot->bitmap_top,
                (int16_t)(glyphBitmap->rows - ftSlot->bitmap_top),
                NULL
            };
            loadGlyphData(glyphBitmap, &fontData[charCode]);

            return &fontData[charCode];
        }
    }
    return NULL;
}

/**
 * Locates each character in this wrapper's configured font face and proccess them.
 *
 * This routine locates each character in the configured font face and renders the glyph's bitmap.
 * Each bitmap and relevant information is loaded into its own quickly addressible structure within an instance-specific map.
 */
uint16_t FreeTypeGX::cacheGlyphDataComplete()
{
    if(!ftValid || !ftFace)
        return 0;
    uint32_t i = 0;
    FT_UInt gIndex;
    FT_ULong charCode = FT_Get_First_Char( ftFace, &gIndex );
    while ( gIndex != 0 )
    {
        if(cacheGlyphData(charCode) != NULL)
            ++i;
        charCode = FT_Get_Next_Char( ftFace, charCode, &gIndex );
    }
    return (uint16_t)(i);
}

/**
 * Loads the rendered bitmap into the relevant structure's data buffer.
 *
 * This routine does a simple byte-wise copy of the glyph's rendered 8-bit grayscale bitmap into the structure's buffer.
 * Each byte is converted from the bitmap's intensity value into the a uint32_t RGBA value.
 *
 * @param bmp   A pointer to the most recently rendered glyph's bitmap.
 * @param charData      A pointer to an allocated ftgxCharData structure whose data represent that of the last rendered glyph.
 *
 *
 * Optimized for RGBA8 use by Dimok.
 */
void FreeTypeGX::loadGlyphData(FT_Bitmap *bmp, ftgxCharData *charData)
{
    int length = charData->textureWidth * charData->textureHeight * 4;
    if (length <= 0 || !bmp || !bmp->buffer || static_cast<size_t>(length) > 2 * 1024 * 1024 - glyphTextureBytes) return;

    uint8_t * glyphData = (uint8_t *) memalign(32, length);
    if(!glyphData)
        return;

    memset(glyphData, 0x00, length);

    const int pitch = bmp->pitch >= 0 ? bmp->pitch : -bmp->pitch;
    uint32_t offset;

    for (unsigned int imagePosY = 0; imagePosY < bmp->rows; ++imagePosY)
    {
        const uint8_t *row = bmp->pitch >= 0
            ? (const uint8_t *)bmp->buffer + imagePosY * (unsigned int)pitch
            : (const uint8_t *)bmp->buffer + (bmp->rows - 1 - imagePosY) * (unsigned int)pitch;
        for (unsigned int imagePosX = 0; imagePosX < bmp->width; ++imagePosX)
        {
            const uint8_t pixel = row[imagePosX];
            offset = ((((imagePosY >> 2) * (charData->textureWidth >> 2) + (imagePosX >> 2)) << 5) + ((imagePosY & 3) << 2) + (imagePosX & 3)) << 1;
            glyphData[offset] = pixel;
            glyphData[offset+1] = pixel;
            glyphData[offset+32] = pixel;
            glyphData[offset+33] = pixel;
        }
    }
    DCFlushRange(glyphData, length);

    charData->glyphDataTexture = (uint32_t *) glyphData;
    glyphTextureBytes += length;
}

/**
 * Determines the x offset of the rendered string.
 *
 * This routine calculates the x offset of the rendered string based off of a supplied positional format parameter.
 *
 * @param width Current pixel width of the string.
 * @param format        Positional format of the string.
 */
int16_t FreeTypeGX::getStyleOffsetWidth(uint16_t width, uint16_t format)
{
    if (format & FTGX_JUSTIFY_LEFT)
        return 0;
    else if (format & FTGX_JUSTIFY_CENTER)
        return -(width >> 1);
    else if (format & FTGX_JUSTIFY_RIGHT)
        return -width;
    return 0;
}

/**
 * Determines the y offset of the rendered string.
 *
 * This routine calculates the y offset of the rendered string based off of a supplied positional format parameter.
 *
 * @param offset        Current pixel offset data of the string.
 * @param format        Positional format of the string.
 */
int16_t FreeTypeGX::getStyleOffsetHeight(ftgxDataOffset *offset, uint16_t format)
{
    switch(format & FTGX_ALIGN_MASK)
    {
    case FTGX_ALIGN_TOP:
        return offset->ascender;

    default:
    case FTGX_ALIGN_MIDDLE:
        return  (offset->ascender + offset->descender + 1) >> 1;

    case FTGX_ALIGN_BOTTOM:
        return offset->descender;

    case FTGX_ALIGN_BASELINE:
        return 0;

    case FTGX_ALIGN_GLYPH_TOP:
        return offset->max;

    case FTGX_ALIGN_GLYPH_MIDDLE:
        return (offset->max + offset->min + 1) >> 1;

    case FTGX_ALIGN_GLYPH_BOTTOM:
        return offset->min;
    }
    return 0;
}

/**
 * Processes the supplied text string and prints the results at the specified coordinates.
 *
 * This routine processes each character of the supplied text string, loads the relevant preprocessed bitmap buffer,
 * a texture from said buffer, and loads the resultant texture into the EFB.
 *
 * @param x     Screen X coordinate at which to output the text.
 * @param y Screen Y coordinate at which to output the text. Note that this value corresponds to the text string origin and not the top or bottom of the glyphs.
 * @param text  NULL terminated string to output.
 * @param color Optional color to apply to the text characters. If not specified default value is ftgxWhite: (GXColor){0xff, 0xff, 0xff, 0xff}
 * @param textStyle     Flags which specify any styling which should be applied to the rendered string.
 * @return The number of characters printed.
 */
uint16_t FreeTypeGX::drawText(int16_t x, int16_t y, const wchar_t *text, GXColor color, uint16_t textStyle, uint16_t textWidth, uint16_t widthLimit)
{
    if(!text || !ftValid || !ftFace)
        return 0;

    uint16_t fullTextWidth = textWidth > 0 ? textWidth : getWidth(text);
    uint16_t x_pos = x, printed = 0;
    uint16_t x_offset = 0, y_offset = 0;

    GXTexObj glyphTexture;
    FT_Vector pairDelta;
    ftgxDataOffset offset;

    if(textStyle & FTGX_JUSTIFY_MASK)
    {
        x_offset = this->getStyleOffsetWidth(fullTextWidth, textStyle);
    }
    if(textStyle & FTGX_ALIGN_MASK)
    {
        this->getOffset(text, &offset, widthLimit);
        y_offset = this->getStyleOffsetHeight(&offset, textStyle);
    }

    int i = 0;
    std::map<wchar_t, ftgxCharData>::iterator itr;

    while (text[i])
    {
        if(widthLimit > 0 && (x_pos-x) > widthLimit)
            break;

        ftgxCharData* glyphData = NULL;
        itr = fontData.find(text[i]);

        if (itr != fontData.end())
        {
            glyphData = &itr->second;
        }
        else
        {
            glyphData = cacheGlyphData(text[i]);
        }

        if (glyphData != NULL)
        {
            if (ftKerningEnabled && i)
            {
                std::map<wchar_t, ftgxCharData>::const_iterator prevItr = fontData.find(text[i - 1]);
                if (prevItr != fontData.end()) {
                    FT_Get_Kerning(ftFace, prevItr->second.glyphIndex, glyphData->glyphIndex, FT_KERNING_DEFAULT, &pairDelta);
                    x_pos += pairDelta.x >> 6;
                }
            }

            if (glyphData->glyphDataTexture) {
                GX_InitTexObj(&glyphTexture, glyphData->glyphDataTexture, glyphData->textureWidth, glyphData->textureHeight, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
                copyTextureToFramebuffer(&glyphTexture, glyphData->textureWidth, glyphData->textureHeight, x_pos + glyphData->renderOffsetX + x_offset, y - glyphData->renderOffsetY + y_offset, 0, color);
            }

            x_pos += glyphData->glyphAdvanceX;
            ++printed;
        }
        ++i;
    }

    if(textStyle & FTGX_STYLE_MASK)
    {
        getOffset(text, &offset, widthLimit);
        drawTextFeature(x + x_offset, y + y_offset, fullTextWidth, &offset, textStyle, color);
    }

    return printed;
}

uint16_t FreeTypeGX::drawLongText(int16_t x, int16_t y, const wchar_t *text, GXColor color,
		uint16_t textStyle, uint16_t lineDistance, uint16_t maxLines, uint16_t startWidth, uint16_t maxWidth)
{
	if (!text || !ftValid || !ftFace) return 0;

	bool bIsTab;
	uint16_t cur_line = 0;
	uint16_t x_pos = 0;
	uint16_t x_offset = -startWidth, y_offset = 0;

	GXTexObj glyphTexture;
	FT_Vector pairDelta;
	ftgxDataOffset offset;

	if (textStyle & FTGX_ALIGN_MASK)
	{
	    this->getOffset(text, &offset, maxWidth);
        y_offset = this->getStyleOffsetHeight(&offset, textStyle);
	}

	startWidth++;

	int i = 0;
	std::map<wchar_t, ftgxCharData>::iterator itr;

	while (text[i])
	{
		if (maxWidth > 0 && x_pos > startWidth+maxWidth)
		{
            cur_line++;
			x_pos = 0;
			y_offset += lineDistance;

			if(text[i] == ' ')
			{
                i++;
                continue;
			}

            /*
			while(text[i] != 0 && text[i] != '\n')
				i++;

			if(!text[i])
				break;
            */
		}

		if(text[i] == '\n') {
			cur_line++;
			i++;
			x_pos = 0;
			y_offset += lineDistance;
			continue;
		}

		if (maxLines > 0 && cur_line >= maxLines)
			break;

		bIsTab = (text[i] == L'\t');
        ftgxCharData* glyphData = NULL;
        itr = fontData.find(text[i]);

        if (itr != fontData.end())
        {
            glyphData = &itr->second;
        }
        else
        {
            glyphData = cacheGlyphData(bIsTab ? L' ' : text[i]);
        }

		if (glyphData != NULL)
		{
			if (ftKerningEnabled && i > 0)
			{
			    std::map<wchar_t, ftgxCharData>::const_iterator prevItr = fontData.find(text[i - 1]);
			    if (prevItr != fontData.end()) {
			        FT_Get_Kerning(ftFace, prevItr->second.glyphIndex, glyphData->glyphIndex, FT_KERNING_DEFAULT, &pairDelta);
			        x_pos += pairDelta.x >> 6;
			    }
			}

            if(glyphData->glyphDataTexture && ((startWidth == 0) || (x_pos + glyphData->glyphAdvanceX > startWidth))) {
				GX_InitTexObj(&glyphTexture, glyphData->glyphDataTexture, glyphData->textureWidth, glyphData->textureHeight, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
				copyTextureToFramebuffer(&glyphTexture, glyphData->textureWidth, glyphData->textureHeight, x + x_pos + glyphData->renderOffsetX + x_offset, y - glyphData->renderOffsetY + y_offset, 0, color);
			}

			if(bIsTab)
				x_pos += glyphData->glyphAdvanceX * 4;
			else
				x_pos += glyphData->glyphAdvanceX;
		}
		++i;
	}

	return 0;
}

void FreeTypeGX::drawTextFeature(int16_t x, int16_t y, uint16_t width, ftgxDataOffset *offsetData, uint16_t format, GXColor color)
{
    uint16_t featureHeight = this->ftPointSize >> 4 > 0 ? this->ftPointSize >> 4 : 1;

    if (format & FTGX_STYLE_UNDERLINE)
        this->copyFeatureToFramebuffer(width, featureHeight, x, y + 1, 0, color);

    if (format & FTGX_STYLE_STRIKE)
        this->copyFeatureToFramebuffer(width, featureHeight, x, y - ((offsetData->max) >> 1), 0, color);
}

/**
 * Processes the supplied string and return the width of the string in pixels.
 *
 * This routine processes each character of the supplied text string and calculates the width of the entire string.
 * Note that if precaching of the entire font set is not enabled any uncached glyph will be cached after the call to this function.
 *
 * @param text  NULL terminated string to calculate.
 * @return The width of the text string in pixels.
 */
uint16_t FreeTypeGX::getWidth(const wchar_t *text)
{
    GuiScopedLock lock;
    if(!text || !ftValid || !ftFace)
        return 0;

    uint16_t strWidth = 0;
    FT_Vector pairDelta;
    std::map<wchar_t, ftgxCharData>::iterator itr;

    int i = 0;
    while (text[i])
    {
        ftgxCharData* glyphData = NULL;
        itr = fontData.find(text[i]);

        if (itr != fontData.end())
        {
            glyphData = &itr->second;
        }
        else
        {
            glyphData = cacheGlyphData(text[i]);
        }

        if (glyphData != NULL)
        {
            if (ftKerningEnabled && (i > 0))
            {
                std::map<wchar_t, ftgxCharData>::const_iterator prevItr = this->fontData.find(text[i - 1]);
                if (prevItr != this->fontData.end()) {
                    FT_Get_Kerning(ftFace, prevItr->second.glyphIndex, glyphData->glyphIndex, FT_KERNING_DEFAULT, &pairDelta);
                    strWidth += pairDelta.x >> 6;
                }
            }

            strWidth += glyphData->glyphAdvanceX;
        }
        ++i;
    }
    return strWidth;
}

/**
 * Single char width
*/
uint16_t FreeTypeGX::getCharWidth(const wchar_t wChar, const wchar_t prevChar)
{
    GuiScopedLock lock;
    if(!ftValid || !ftFace)
        return 0;
    uint16_t strWidth = 0;
    ftgxCharData * glyphData = NULL;

    std::map<wchar_t, ftgxCharData>::iterator itr = fontData.find(wChar);
    if(itr != fontData.end())
    {
        glyphData = &itr->second;
    }
    else
    {
        glyphData = cacheGlyphData(wChar);
    }

    if(glyphData != NULL)
    {
        if (ftKerningEnabled && prevChar != 0x0000)
        {
            std::map<wchar_t, ftgxCharData>::const_iterator prevItr = fontData.find(prevChar);
            if (prevItr != fontData.end()) {
                FT_Vector pairDelta;
                FT_Get_Kerning(ftFace, prevItr->second.glyphIndex, glyphData->glyphIndex, FT_KERNING_DEFAULT, &pairDelta);
                strWidth += pairDelta.x >> 6;
            }
        }
        strWidth += glyphData->glyphAdvanceX;
    }

    return strWidth;
}

/**
 * Processes the supplied string and return the height of the string in pixels.
 *
 * This routine processes each character of the supplied text string and calculates the height of the entire string.
 * Note that if precaching of the entire font set is not enabled any uncached glyph will be cached after the call to this function.
 *
 * @param text  NULL terminated string to calculate.
 * @return The height of the text string in pixels.
 */
uint16_t FreeTypeGX::getHeight(const wchar_t *text)
{
    if(!ftValid || !ftFace)
        return 0;
    ftgxDataOffset offset;
    this->getOffset(text, &offset);
    return offset.max - offset.min;
}

/**
 * Get the maximum offset above and minimum offset below the font origin line.
 *
 * This function calculates the maximum pixel height above the font origin line and the minimum
 * pixel height below the font origin line and returns the values in an addressible structure.
 *
 * @param text  NULL terminated string to calculate.
 * @param offset returns the max and min values above and below the font origin line
 *
 */
void FreeTypeGX::getOffset(const wchar_t *text, ftgxDataOffset* offset, uint16_t widthLimit)
{
    if(!offset) return;
    if(!text || !ftValid || !ftFace || !ftFace->size)
    {
        offset->ascender = 0;
        offset->descender = 0;
        offset->max = 0;
        offset->min = 0;
        return;
    }
    int16_t strMax = 0, strMin = 9999;
    uint16_t currWidth = 0;

    int i = 0;
    std::map<wchar_t, ftgxCharData>::iterator itr;

    while (text[i])
    {
        if(widthLimit > 0 && currWidth >= widthLimit)
            break;

        ftgxCharData* glyphData = NULL;
        itr = fontData.find(text[i]);

        if (itr != fontData.end())
        {
            glyphData = &itr->second;
        }
        else
        {
            glyphData = cacheGlyphData(text[i]);
        }

        if(glyphData != NULL)
        {
            strMax = glyphData->renderOffsetMax > strMax ? glyphData->renderOffsetMax : strMax;
            strMin = glyphData->renderOffsetMin < strMin ? glyphData->renderOffsetMin : strMin;
            currWidth += glyphData->glyphAdvanceX;
        }

        ++i;
    }
    offset->ascender = ftFace->size->metrics.ascender>>6;
    offset->descender = ftFace->size->metrics.descender>>6;
    offset->max = strMax;
    offset->min = strMin;
}

/**
 * Copies the supplied texture quad to the EFB.
 *
 * This routine uses the in-built GX quad builder functions to define the texture bounds and location on the EFB target.
 *
 * @param texObj        A pointer to the glyph's initialized texture object.
 * @param texWidth      The pixel width of the texture object.
 * @param texHeight     The pixel height of the texture object.
 * @param screenX       The screen X coordinate at which to output the rendered texture.
 * @param screenY       The screen Y coordinate at which to output the rendered texture.
 * @param color Color to apply to the texture.
 */
void FreeTypeGX::copyTextureToFramebuffer(GXTexObj *texObj, f32 texWidth, f32 texHeight, int16_t screenX, int16_t screenY, int16_t screenZ, GXColor color)
{
    GX_LoadTexObj(texObj, GX_TEXMAP0);
    GX_InvalidateTexAll();

    GX_SetTevOp (GX_TEVSTAGE0, GX_MODULATE);
    GX_SetVtxDesc (GX_VA_TEX0, GX_DIRECT);

    GX_Begin(GX_QUADS, this->vertexIndex, 4);
    GX_Position3s16(screenX, screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);
    GX_TexCoord2f32(0.0f, 0.0f);

    GX_Position3s16(texWidth + screenX, screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);
    GX_TexCoord2f32(1.0f, 0.0f);

    GX_Position3s16(texWidth + screenX, texHeight + screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);
    GX_TexCoord2f32(1.0f, 1.0f);

    GX_Position3s16(screenX, texHeight + screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);
    GX_TexCoord2f32(0.0f, 1.0f);
    GX_End();

    this->setDefaultMode();
}

/**
 * Creates a feature quad to the EFB.
 *
 * This function creates a simple quad for displaying underline or strikeout text styling.
 *
 * @param featureWidth  The pixel width of the quad.
 * @param featureHeight The pixel height of the quad.
 * @param screenX       The screen X coordinate at which to output the quad.
 * @param screenY       The screen Y coordinate at which to output the quad.
 * @param color Color to apply to the texture.
 */
void FreeTypeGX::copyFeatureToFramebuffer(f32 featureWidth, f32 featureHeight, int16_t screenX, int16_t screenY, int16_t screenZ, GXColor color)
{
    GX_SetTevOp (GX_TEVSTAGE0, GX_PASSCLR);
    GX_SetVtxDesc (GX_VA_TEX0, GX_NONE);

    GX_Begin(GX_QUADS, this->vertexIndex, 4);
    GX_Position3s16(screenX, screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);

    GX_Position3s16(featureWidth + screenX, screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);

    GX_Position3s16(featureWidth + screenX, featureHeight + screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);

    GX_Position3s16(screenX, featureHeight + screenY, screenZ);
    GX_Color4u8(color.r, color.g, color.b, color.a);
    GX_End();

    this->setDefaultMode();
}

// overloaded new operator
void *FreeTypeGX::operator new(size_t size)
{
	void *p = ft_malloc(size);

	if (!p)
	{
		std::bad_alloc ba;
		throw ba;
	}
	return p;
}

void *FreeTypeGX::operator new(size_t size, const std::nothrow_t&) noexcept
{
	return ft_malloc(size);
}

void FreeTypeGX::operator delete(void *p, const std::nothrow_t&) noexcept
{
	ft_free(p);
}

// overloaded delete operator
void FreeTypeGX::operator delete(void *p)
{
	ft_free(p);
}

// overloaded new operator for arrays
void *FreeTypeGX::operator new[](size_t size)
{
	void *p = ft_malloc(size);

	if (!p)
	{
		std::bad_alloc ba;
		throw ba;
	}
	return p;
}

void *FreeTypeGX::operator new[](size_t size, const std::nothrow_t&) noexcept
{
	return ft_malloc(size);
}

void FreeTypeGX::operator delete[](void *p, const std::nothrow_t&) noexcept
{
	ft_free(p);
}

// overloaded delete operator for arrays
void FreeTypeGX::operator delete[](void *p)
{
	ft_free(p);
}
