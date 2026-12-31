// M8AX - Framebuffer 320x240 En Android: La Letra Con stb_truetype
#include "gfx.hpp"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <unordered_map>

namespace m8ax
{
    static stbtt_fontinfo g_font;
    static bool g_fontOk = false;

    bool Gfx::init(HWND) { return initAndroid(); }
    bool Gfx::initAndroid()
    {
        ownBits_.assign(FB_W * FB_H, 0);
        bits_ = ownBits_.data();
        return true;
    }
    void Gfx::setFontData(const uint8_t *data, size_t size)
    {
        fontData_.assign(data, data + size);
        g_fontOk = stbtt_InitFont(&g_font, fontData_.data(),
                                  stbtt_GetFontOffsetForIndex(fontData_.data(), 0)) != 0;
    }
    void Gfx::shutdown() { bits_ = nullptr; }
    HFONT Gfx::fontFor(int) { return nullptr; }
    HFONT Gfx::overlayFontFor(int) { return nullptr; }
    void Gfx::flushTextOverlay(HDC, int, int, double, double) { textQueue_.clear(); }

    static const std::string &tituloCacheado(const std::string &s)
    {
        static std::unordered_map<std::string, std::string> cache;
        auto it = cache.find(s);
        if (it != cache.end()) return it->second;
        if (cache.size() >= 512) cache.clear();
        return cache.emplace(s, tituloM8AX(s)).first->second;
    }
    // UTF-8 A Codepoints, Que La Letra Trae Acentos Y Simbolos
    static std::vector<int> codepoints(const std::string &s)
    {
        std::vector<int> out;
        for (size_t i = 0; i < s.size();)
        {
            unsigned char c = s[i];
            int cp = c, n = 1;
            if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | (s[i+1] & 0x3F); n = 2; }
            else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | ((s[i+1] & 0x3F) << 6) | (s[i+2] & 0x3F); n = 3; }
            else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) { cp = ((c & 0x07) << 18) | ((s[i+1] & 0x3F) << 12) | ((s[i+2] & 0x3F) << 6) | (s[i+3] & 0x3F); n = 4; }
            out.push_back(cp);
            i += n;
        }
        return out;
    }
    // Como En El PC Con GDI: El Tamano Es El Alto Em Y La Base Cae A
    // 2210/2048 Del Tamano, Que Es La Metrica De Segoe UI Bold, La Letra
    // Con La Que Estan Centradas Mis Pantallas. Antes stb Escalaba Por
    // Alto De Pixel Y La Letra Salia Mas Pequena, Mas Alta Y Descentrada.
    static float escalaEm(float pxSize)
    {
        return stbtt_ScaleForMappingEmToPixels(&g_font, pxSize);
    }
    static float anchoTexto(const std::string &s, float pxSize)
    {
        if (!g_fontOk) return float(s.size()) * pxSize / 2;
        // Ancho Cacheado: Medir Cada Linea En Cada Frame Costaba
        // Tanto Como Dibujarla.
        static std::unordered_map<std::string, float> cacheAncho;
        std::string clave = s;
        clave.push_back('\0');
        int tam = int(pxSize * 64);
        clave.append(reinterpret_cast<const char *>(&tam), sizeof tam);
        auto ita = cacheAncho.find(clave);
        if (ita != cacheAncho.end()) return ita->second;
        float scale = escalaEm(pxSize);
        float w = 0;
        auto cps = codepoints(s);
        for (size_t i = 0; i < cps.size(); i++)
        {
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&g_font, cps[i], &adv, &lsb);
            w += adv * scale;
            if (i + 1 < cps.size())
                w += stbtt_GetCodepointKernAdvance(&g_font, cps[i], cps[i+1]) * scale;
        }
        if (cacheAncho.size() >= 4096) cacheAncho.clear();
        cacheAncho.emplace(std::move(clave), w);
        return w;
    }
    int Gfx::textWidth(const std::string &s, int size)
    {
        return int(anchoTexto(tituloCacheado(s), float(size)) + 0.5f);
    }
    // Dibuja Una Linea En Cualquier Buffer: El Framebuffer 320x240 O El
    // Panel Ya Compuesto. x/y En Pixeles Del Buffer, size En Pixeles Em.
    static void dibujaLinea(uint32_t *dst, int dstW, int dstH,
                            float x, float y, const std::string &s,
                            float pxSize, Color c, int align, double brightness,
                            float estiraX = 1.0f, bool panelRGBA = false)
    {
        if (!g_fontOk || !dst) return;
        // En Expandir La Letra Se Estira A Lo Ancho Como La Imagen,
        // Pero Se Dibuja A Resolucion De Panel: Nitida, No Blanda.
        float w = anchoTexto(s, pxSize) * estiraX;
        if (align == 1) x -= w / 2;
        else if (align == 2) x -= w;
        Color cc = c;
        if (brightness < 0.999)
            cc = col(uint8_t(c.r * brightness), uint8_t(c.g * brightness),
                     uint8_t(c.b * brightness));
        float scale = escalaEm(pxSize);
        float baseline = y + pxSize * 2210.0f / 2048.0f;
        float penX = x;
        auto cps = codepoints(s);
        for (size_t i = 0; i < cps.size(); i++)
        {
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&g_font, cps[i], &adv, &lsb);
            // Glifo Cacheado: Rasterizar Cada Letra En Cada Frame A
            // Resolucion De Panel Era De Lo Que Mas Costaba Dibujar.
            struct Glifo { std::vector<unsigned char> px; int w=0,h=0,x=0,y=0; };
            static std::unordered_map<uint64_t, Glifo> cacheGlifos;
            uint64_t clave = (uint64_t(uint32_t(cps[i])) << 32) |
                (uint64_t(uint32_t(scale * estiraX * 4096)) << 16) |
                uint32_t(scale * 4096);
            auto itg = cacheGlifos.find(clave);
            if (itg == cacheGlifos.end())
            {
                if (cacheGlifos.size() >= 4096) cacheGlifos.clear();
                Glifo g;
                unsigned char *raw = stbtt_GetCodepointBitmap(
                    &g_font, scale * estiraX, scale, cps[i],
                    &g.w, &g.h, &g.x, &g.y);
                if (raw)
                {
                    g.px.assign(raw, raw + size_t(g.w) * g.h);
                    stbtt_FreeBitmap(raw, nullptr);
                }
                itg = cacheGlifos.emplace(clave, std::move(g)).first;
            }
            const Glifo &gl = itg->second;
            int gw = gl.w, gh = gl.h, gx = gl.x, gy = gl.y;
            const unsigned char *bmp = gl.px.empty() ? nullptr : gl.px.data();
            if (bmp)
            {
                int ox = int(std::floor(penX)) + gx, oy = int(std::floor(baseline)) + gy;
                for (int row = 0; row < gh; row++)
                    for (int colx = 0; colx < gw; colx++)
                    {
                        int px = ox + colx, py = oy + row;
                        if (px < 0 || px >= dstW || py < 0 || py >= dstH) continue;
                        int a = bmp[row * gw + colx];
                        if (!a) continue;
                        uint32_t d = dst[py * dstW + px];
                        // En El Panel El Bitmap Es RGBA En Memoria: Rojo
                        // En El Byte Bajo. En El Framebuffer Es Al Reves.
                        int dr = panelRGBA ? int(d & 255) : int((d >> 16) & 255);
                        int dg = (d >> 8) & 255;
                        int db = panelRGBA ? int((d >> 16) & 255) : int(d & 255);
                        // Division Entre 255 Exacta Sin Dividir, Que
                        // Dividir Por Pixel Y Canal Se Notaba.
                        auto mezcla = [a](int d, int c) {
                            int v = (c - d) * a;
                            return d + (v >= 0 ? (v * 0x8081) >> 23
                                               : -(((-v) * 0x8081) >> 23));
                        };
                        int r = mezcla(dr, cc.r);
                        int g = mezcla(dg, cc.g);
                        int b = mezcla(db, cc.b);
                        dst[py * dstW + px] = panelRGBA
                            ? 0xFF000000u | (uint32_t(b) << 16) | (uint32_t(g) << 8) | uint32_t(r)
                            : 0xFF000000u | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
                    }
            }
            penX += adv * scale * estiraX;
            if (i + 1 < cps.size())
                penX += stbtt_GetCodepointKernAdvance(&g_font, cps[i], cps[i+1]) * scale * estiraX;
        }
    }
    void Gfx::text(int x, int y, const std::string &s0, int size, Color c, int align)
    {
        if (s0.empty() || !bits_) return;
        const std::string &s = tituloCacheado(s0);
        if (overlayOn_)
        {
            // Encolada, Sin Tocar La Mascara De Fondo: Al Componer, El
            // Fondo Hi-Res Queda Debajo Y La Letra Va Encima Nitida,
            // Igual Que En El PC.
            if (textQueue_.size() < 8192) textQueue_.push_back(TextCmd{x, y, size, align, c, s});
            return;
        }
        int w = textWidth(s0, size);
        int x0 = align == 1 ? x - w / 2 : align == 2 ? x - w : x;
        markDrawnRect(x0, y, w, size + size / 4);
        dibujaLinea(bits_, FB_W, FB_H, float(x), float(y), s, float(size), c, align, 1.0);
        // Lo Dibujado En El Framebuffer Tampoco Es Fondo Intacto.
        markDrawnRect(x0, y, w, size + size / 4);
    }
    void Gfx::flushTextOverlayAndroid(uint32_t *dst, int dstW, int dstH,
                                      double scale, double brightness)
    {
        // scale Es La Vertical. La Horizontal Sale Del Ancho: En
        // Centrar Son La Misma, En Expandir La Letra Va Con La Imagen.
        double scaleX = dstW / 320.0;
        float estiraX = scale > 0 ? float(scaleX / scale) : 1.0f;
        for (const TextCmd &t : textQueue_)
        {
            float px = float(t.size * scale);
            dibujaLinea(dst, dstW, dstH, float(t.x * scaleX), float(t.y * scale),
                        t.s, px, t.c, t.align, brightness, estiraX, true);
        }
        textQueue_.clear();
    }
}
