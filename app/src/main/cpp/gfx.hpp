// M8AX - Framebuffer 320x240, Como La CYD, Sobre Un DIB De GDI
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX // Que windows.h No Pise Std::min/std::max Con Sus Macros
#endif
#include <windows.h>
#else
// Para Que El Selftest Pueda Probar La Capa De Fondo Sin Windows.
struct HWND__;
struct HDC__;
struct HBITMAP__;
struct HFONT__;
using HWND = HWND__ *;
using HDC = HDC__ *;
using HBITMAP = HBITMAP__ *;
using HFONT = HFONT__ *;
#endif
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <map>
#include "titulo.hpp"

namespace m8ax
{

    constexpr int FB_W = 320;
    constexpr int FB_H = 240;

    struct Color
    {
        uint8_t r, g, b;
    };
    static inline uint32_t rgb(Color c) { return (uint32_t(c.r) << 16) | (uint32_t(c.g) << 8) | c.b; }
    static inline Color col(uint8_t r, uint8_t g, uint8_t b) { return {r, g, b}; }
    // RGB565 Tal Cual Lo Usa El Firmware Original ( TFT_eSPI ).
    static inline Color c565(uint16_t v)
    {
        return col(uint8_t(((v >> 11) & 0x1F) * 255 / 31),
                   uint8_t(((v >> 5) & 0x3F) * 255 / 63),
                   uint8_t((v & 0x1F) * 255 / 31));
    }
    static inline uint16_t to565(Color c)
    {
        return uint16_t(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));
    }

    namespace palette
    {
        static const Color BLACK{0, 0, 0}, WHITE{255, 255, 255}, YELLOW{255, 210, 0},
            ORANGE{247, 147, 26}, CYAN{0, 220, 255}, GREEN{0, 230, 90}, RED{255, 60, 60},
            BLUE{40, 90, 255}, MAGENTA{255, 0, 200}, GRAY{150, 150, 150}, DARK{18, 18, 28},
            NAVY{8, 16, 48}, TEAL{0, 180, 160}, PINK{255, 140, 180}, LIME{160, 255, 0},
            BROWN{140, 90, 40}, SKY{110, 190, 255};
    }

    class Gfx
    {
    public:
        bool init(HWND hwnd);
        bool initAndroid();
        void setFontData(const uint8_t *data, size_t size);
        void shutdown();
        HDC dc() const { return memDc_; }
        uint32_t *pixels() { return bits_; }

        // Mascara De Fondo Sin Tocar: Al Presentar, Main Pone Ahi La Imagen x4 De
        // images.cpp Y Lo Dibujado Encima Lo Deja Tal Cual. De 320 px No Salen 1280
        // De Detalle Real, Solo Sale Limpio, Sin Bloques Ni Bandas Del RGB565.
        struct BgPlacement
        {
            int img, x, y, w, h;
        };
        void beginFrame()
        {
            std::fill(bgMask_.begin(), bgMask_.end(), uint8_t(0));
            bgPlacements_.clear();
        }
        void noteBackgroundImage(int img, int x, int y, int w, int h)
        {
            if (bgPlacements_.size() >= 250)
                return;
            bgPlacements_.push_back(BgPlacement{img, x, y, w, h});
            uint8_t marca = uint8_t(bgPlacements_.size()); // Indice + 1
            int x0 = std::max(0, x), y0 = std::max(0, y);
            int x1 = std::min(FB_W, x + w), y1 = std::min(FB_H, y + h);
            for (int yy = y0; yy < y1; yy++)
                std::fill(bgMask_.begin() + yy * FB_W + x0,
                          bgMask_.begin() + yy * FB_W + x1, marca);
        }
        void markDrawn(int x, int y)
        {
            if (x >= 0 && x < FB_W && y >= 0 && y < FB_H)
                bgMask_[y * FB_W + x] = 0;
        }
        void markDrawnRect(int x, int y, int w, int h)
        {
            int x0 = std::max(0, x), y0 = std::max(0, y);
            int x1 = std::min(FB_W, x + w), y1 = std::min(FB_H, y + h);
            for (int yy = y0; yy < y1; yy++)
                std::fill(bgMask_.begin() + yy * FB_W + x0,
                          bgMask_.begin() + yy * FB_W + x1, uint8_t(0));
        }
        const std::vector<uint8_t> &bgMask() const { return bgMask_; }
        const std::vector<BgPlacement> &bgPlacements() const
        {
            return bgPlacements_;
        }
        bool hasBackground() const { return !bgPlacements_.empty(); }

        void clear(Color c) { fillRect(0, 0, FB_W, FB_H, c); }
        void pixel(int x, int y, Color c)
        {
            if (x >= 0 && x < FB_W && y >= 0 && y < FB_H)
            {
                bits_[y * FB_W + x] = rgb(c);
                bgMask_[y * FB_W + x] = 0;
            }
        }
        uint32_t getPixel(int x, int y) const
        {
            if (x < 0 || x >= FB_W || y < 0 || y >= FB_H)
                return 0;
            return bits_[y * FB_W + x];
        }
        void fillRect(int x, int y, int w, int h, Color c)
        {
            uint32_t v = rgb(c);
            int x0 = std::max(0, x), y0 = std::max(0, y);
            int x1 = std::min(FB_W, x + w), y1 = std::min(FB_H, y + h);
            for (int yy = y0; yy < y1; yy++)
            {
                // std::fill Por Filas: Se Convierte En Relleno Por Bloques.
                std::fill(bits_ + yy * FB_W + x0, bits_ + yy * FB_W + x1, v);
                std::fill(bgMask_.begin() + yy * FB_W + x0,
                          bgMask_.begin() + yy * FB_W + x1, uint8_t(0));
            }
        }
        void rect(int x, int y, int w, int h, Color c)
        {
            fillRect(x, y, w, 1, c);
            fillRect(x, y + h - 1, w, 1, c);
            fillRect(x, y, 1, h, c);
            fillRect(x + w - 1, y, 1, h, c);
        }
        void line(int x0, int y0, int x1, int y1, Color c)
        {
            int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
            int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
            while (true)
            {
                pixel(x0, y0, c);
                if (x0 == x1 && y0 == y1)
                    break;
                int e2 = 2 * err;
                if (e2 >= dy)
                {
                    err += dy;
                    x0 += sx;
                }
                if (e2 <= dx)
                {
                    err += dx;
                    y0 += sy;
                }
            }
        }
        void circle(int cx, int cy, int r, Color c, bool filled = false)
        {
            if (filled)
            {
                for (int y = -r; y <= r; y++)
                {
                    int w = int(std::sqrt(double(r * r - y * y)));
                    fillRect(cx - w, cy + y, 2 * w + 1, 1, c);
                }
            }
            else
            {
                int x = r, y = 0, err = 0;
                while (x >= y)
                {
                    pixel(cx + x, cy + y, c);
                    pixel(cx + y, cy + x, c);
                    pixel(cx - y, cy + x, c);
                    pixel(cx - x, cy + y, c);
                    pixel(cx - x, cy - y, c);
                    pixel(cx - y, cy - x, c);
                    pixel(cx + y, cy - x, c);
                    pixel(cx + x, cy - y, c);
                    y++;
                    err += 2 * y + 1;
                    if (2 * (err - x) + 1 > 0)
                    {
                        x--;
                        err -= 2 * x + 1;
                    }
                }
            }
        }
        void triangle(int x0, int y0, int x1, int y1, int x2, int y2, Color c)
        {
            line(x0, y0, x1, y1, c);
            line(x1, y1, x2, y2, c);
            line(x2, y2, x0, y0, c);
        }
        // Equivalentes A Las Primitivas TFT_eSPI Que Usa El Firmware Original.
        void drawPixel(int x, int y, Color c) { pixel(x, y, c); }
        void fillCircle(int cx, int cy, int r, Color c) { circle(cx, cy, r, c, true); }
        void drawCircle(int cx, int cy, int r, Color c) { circle(cx, cy, r, c, false); }
        void drawRect(int x, int y, int w, int h, Color c) { rect(x, y, w, h, c); }
        void drawLine(int x0, int y0, int x1, int y1, Color c) { line(x0, y0, x1, y1, c); }
        void drawFastHLine(int x, int y, int w, Color c) { fillRect(x, y, w, 1, c); }
        void drawFastVLine(int x, int y, int h, Color c) { fillRect(x, y, 1, h, c); }
        void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Color c)
        {
            int minY = std::min(y0, std::min(y1, y2)), maxY = std::max(y0, std::max(y1, y2));
            for (int y = minY; y <= maxY; y++)
            {
                int xs[3], n = 0;
                const int px[3] = {x0, x1, x2}, py[3] = {y0, y1, y2};
                for (int i = 0; i < 3; i++)
                {
                    int j = (i + 1) % 3;
                    if ((py[i] <= y && py[j] > y) || (py[j] <= y && py[i] > y))
                        xs[n++] = px[i] + (y - py[i]) * (px[j] - px[i]) / (py[j] - py[i]);
                }
                if (n >= 2)
                {
                    int a = std::min(xs[0], xs[1]), b = std::max(xs[0], xs[1]);
                    fillRect(a, y, b - a + 1, 1, c);
                }
            }
        }
        void fillRoundRect(int x, int y, int w, int h, int r, Color c)
        {
            r = std::min(r, std::min(w, h) / 2);
            fillRect(x + r, y, w - 2 * r, h, c);
            fillRect(x, y + r, w, h - 2 * r, c);
            fillCircle(x + r, y + r, r, c);
            fillCircle(x + w - r - 1, y + r, r, c);
            fillCircle(x + r, y + h - r - 1, r, c);
            fillCircle(x + w - r - 1, y + h - r - 1, r, c);
        }
        void drawRoundRect(int x, int y, int w, int h, int r, Color c)
        {
            r = std::min(r, std::min(w, h) / 2);
            drawFastHLine(x + r, y, w - 2 * r, c);
            drawFastHLine(x + r, y + h - 1, w - 2 * r, c);
            drawFastVLine(x, y + r, h - 2 * r, c);
            drawFastVLine(x + w - 1, y + r, h - 2 * r, c);
            for (int i = 0; i <= r; i++)
            {
                int j = int(std::sqrt(double(r * r - i * i)));
                pixel(x + r - i, y + r - j, c);
                pixel(x + w - r - 1 + i, y + r - j, c);
                pixel(x + r - i, y + h - r - 1 + j, c);
                pixel(x + w - r - 1 + i, y + h - r - 1 + j, c);
            }
        }
        void fillEllipse(int cx, int cy, int rx, int ry, Color c)
        {
            for (int y = -ry; y <= ry; y++)
            {
                double f = ry ? 1.0 - double(y * y) / double(ry * ry) : 0;
                int w = int(rx * std::sqrt(std::max(0.0, f)));
                fillRect(cx - w, cy + y, 2 * w + 1, 1, c);
            }
        }
        void drawEllipse(int cx, int cy, int rx, int ry, Color c)
        {
            for (double a = 0; a < 6.2832; a += 0.01)
                pixel(cx + int(rx * std::cos(a)), cy + int(ry * std::sin(a)), c);
        }
        // Arco Como El drawArc De TFT_eSPI: Angulos En Grados, 0 Arriba Y Sentido Horario.
        void drawArc(int cx, int cy, int r, int ir, int startDeg, int endDeg, Color c)
        {
            for (int rr = ir; rr <= r; rr++)
                for (double a = startDeg; a <= endDeg; a += 0.5)
                {
                    double rad = (a - 90.0) * 3.14159265 / 180.0;
                    pixel(cx + int(rr * std::cos(rad)), cy + int(rr * std::sin(rad)), c);
                }
        }
        void thickLine(int x0, int y0, int x1, int y1, int w, Color c)
        {
            for (int i = -w / 2; i <= w / 2; i++)
            {
                line(x0 + i, y0, x1 + i, y1, c);
                line(x0, y0 + i, x1, y1 + i, c);
            }
        }
        void text(int x, int y, const std::string &s, int size, Color c,
                  int align = 0); // 0 Izquierda, 1 Centro ( x Es El Centro ), 2 Derecha
        int textWidth(const std::string &s, int size);
        // Si Esta Activa, Text() Encola Y Main Dibuja La Letra Despues De Escalar,
        // A Resolucion De Ventana. Directo A Pantalla Nunca: Eso Era El Parpadeo.
        // Sin Capa, Text() Dibuja En El Framebuffer Como Antes.
        void beginTextOverlay(bool on)
        {
            overlayOn_ = on;
            textQueue_.clear();
        }
        bool textOverlayOn() const { return overlayOn_; }
        // Si La Cola Y El Framebuffer No Cambiaron, Main Ni Recompone Ni Repinta
        // La Letra. Esa CPU Va Para Minar.
        uint64_t textQueueHash() const
        {
            uint64_t h = 1469598103934665603ull;
            auto mezcla = [&h](uint64_t v)
            {
                h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
            };
            mezcla(textQueue_.size());
            for (const TextCmd &t : textQueue_)
            {
                mezcla(uint64_t(uint32_t(t.x)) | (uint64_t(uint32_t(t.y)) << 32));
                mezcla(uint64_t(uint32_t(t.size)) |
                       (uint64_t(uint32_t(t.align)) << 16) |
                       (uint64_t(rgb(t.c)) << 32));
                for (unsigned char c : t.s)
                    mezcla(c);
            }
            return h;
        }
        void flushTextOverlay(HDC hdc, int ox, int oy, double scale,
                              double brightness);
        // En Android, Lo Mismo Que flushTextOverlay En El PC: La Letra
        // Encolada Se Dibuja Despues De Componer, A Resolucion De Panel.
        void flushTextOverlayAndroid(uint32_t *dst, int dstW, int dstH,
                                     double scale, double brightness);
        void textFit(int x, int y, const std::string &s, int size, Color c,
                     int align, int maxWidth)
        {
            int sz = size;
            while (sz > 7 && textWidth(s, sz) > maxWidth)
                sz--;
            text(x, y, s, sz, c, align);
        }

    private:
        HDC memDc_ = nullptr;
        HBITMAP bitmap_ = nullptr;
        HBITMAP oldBitmap_ = nullptr;
        uint32_t *bits_ = nullptr;
        std::vector<uint32_t> ownBits_;
        std::vector<uint8_t> fontData_;
        HFONT fonts_[64] = {nullptr};
        HFONT fontFor(int size);
        std::map<int, HFONT> overlayFonts_;
        HFONT overlayFontFor(int pxSize);
        struct TextCmd
        {
            int x, y, size, align;
            Color c;
            std::string s;
        };
        bool overlayOn_ = false;
        std::vector<TextCmd> textQueue_;
        std::vector<uint8_t> bgMask_ = std::vector<uint8_t>(FB_W * FB_H, 0);
        std::vector<BgPlacement> bgPlacements_;
    };

}