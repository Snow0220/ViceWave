// Only this translation unit needs the C++ Windows SDK headers.
// No COM registration or system font installation. All calls run on the HUD thread.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdint.h>
#include <math.h>
#include <dwrite_2.h>
#include "police_dw.h"

static HMODULE library;
static IDWriteFactory2 *factory;
static IDWriteFontFace *faces[2];
static const GUID factory_id = {0x0439fc60,0xca44,0x4994,{0x8d,0xee,0x3a,0x9a,0xf7,0xb7,0x32,0xec}};
static BYTE gray[1024*192];

void police_dw_close(void)
{
    for (auto &face : faces) {
        if (face) face->Release();
        face = nullptr;
    }
    if (factory) factory->Release();
    factory = nullptr;
    if (library) FreeLibrary(library);
    library = nullptr;
}

static bool load_face(unsigned index, const wchar_t *path)
{
    IDWriteFontFile *file = nullptr;
    if (!path[0] || FAILED(factory->CreateFontFileReference(path,nullptr,&file))) return false;
    BOOL supported = FALSE;
    DWRITE_FONT_FILE_TYPE type;
    DWRITE_FONT_FACE_TYPE face_type;
    UINT32 count = 0;
    bool ok = SUCCEEDED(file->Analyze(&supported,&type,&face_type,&count)) && supported && count &&
        SUCCEEDED(factory->CreateFontFace(face_type,1,&file,0,DWRITE_FONT_SIMULATIONS_NONE,&faces[index]));
    file->Release();
    return ok;
}

int police_dw_open(const wchar_t *cjk,const wchar_t *latin)
{
    if (factory) return 1;
    library = LoadLibraryExW(L"dwrite.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) return 0;
    auto create = reinterpret_cast<decltype(&DWriteCreateFactory)>(GetProcAddress(library,"DWriteCreateFactory"));
    if (create && SUCCEEDED(create(DWRITE_FACTORY_TYPE_SHARED,factory_id,reinterpret_cast<IUnknown **>(&factory))) &&
        load_face(0,cjk) && load_face(1,latin)) {
        SIZE size{};
        uint32_t probe[64*48] = {};
        for (int i=0;i<2;i++) {
            bool ink = false;
            if (police_dw_run(i ? L"Ag" : L"\u8b66",!i,16,&size,probe,64,48,0,0)) {
                for (auto &v : probe) { ink |= v != 0; v = 0; }
            }
            if (!ink) { police_dw_close(); return 0; }
        }
        return 1;
    }
    police_dw_close();
    return 0;
}

// Plain Han and Latin HUD labels. Defer other scripts, combining text and
// missing glyphs to the existing Windows shaping path.
int police_dw_run(const wchar_t *text,int cjk,int px,SIZE *extent,
                  uint32_t *dst,int width,int height,int x,int y)
{
    if (!factory || px < 1) return 0;
    UINT32 cp[512], n = 0;
    while (text[n]) {
        unsigned v = text[n];
        if (n == 512 || v < 32 || (v >= 0x300 && v < 0x2000) ||
            (v >= 0xd800 && v <= 0xdfff)) return 0;
        cp[n++] = v;
    }
    if (!n) return 0;
    auto face = faces[cjk ? 0 : 1];
    UINT16 glyph[512];
    DWRITE_GLYPH_METRICS gm[512];
    DWRITE_FONT_METRICS fm;
    face->GetMetrics(&fm);
    if (!fm.designUnitsPerEm || FAILED(face->GetGlyphIndices(cp,n,glyph)) ||
        FAILED(face->GetDesignGlyphMetrics(glyph,n,gm,FALSE))) return 0;
    const float scale = float(px)/fm.designUnitsPerEm;
    FLOAT advances[512];
    float total = 0;
    for (UINT32 i=0;i<n;i++) {
        if (!glyph[i]) return 0;
        advances[i] = gm[i].advanceWidth * scale;
        total += advances[i];
    }
    extent->cx = LONG(ceilf(total));
    extent->cy = LONG(ceilf((fm.ascent+fm.descent)*scale));
    if (!dst) return 1;
    DWRITE_GLYPH_RUN run = {face,float(px),n,glyph,advances,nullptr,FALSE,0};
    IDWriteGlyphRunAnalysis *analysis = nullptr;
    if (FAILED(factory->CreateGlyphRunAnalysis(&run,nullptr,DWRITE_RENDERING_MODE_NATURAL,
        DWRITE_MEASURING_MODE_NATURAL,DWRITE_GRID_FIT_MODE_ENABLED,
        DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE,float(x),y+roundf(fm.ascent*scale),&analysis))) return 0;
    RECT bounds = {x>0?x:0,y>0?y:0,x+extent->cx+1,y+extent->cy+1};
    if (bounds.right>width) bounds.right=width;
    if (bounds.bottom>height) bounds.bottom=height;
    int w=bounds.right-bounds.left, h=bounds.bottom-bounds.top;
    bool ok = w<=0 || h<=0;
    if (!ok && size_t(w)*h<=sizeof gray &&
        SUCCEEDED(analysis->CreateAlphaTexture(DWRITE_TEXTURE_ALIASED_1x1,&bounds,gray,UINT32(w*h)))) {
        for (int row=0;row<h;row++)
            for (int col=0;col<w;col++)
                dst[(row+bounds.top)*width+bounds.left+col] = gray[row*w+col];
        ok = true;
    }
    analysis->Release();
    return ok;
}
