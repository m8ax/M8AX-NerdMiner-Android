#include "gfx.hpp"
#include <unordered_map>

namespace m8ax
{

    bool Gfx::init(HWND hwnd)
    {
        HDC screen = GetDC(hwnd);
        memDc_ = CreateCompatibleDC(screen);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = FB_W;
        bi.bmiHeader.biHeight = -FB_H; // De Arriba Abajo
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void *bits = nullptr;
        bitmap_ = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        ReleaseDC(hwnd, screen);
        if (!bitmap_ || !bits)
            return false;
        bits_ = static_cast<uint32_t *>(bits);
        oldBitmap_ = (HBITMAP)SelectObject(memDc_, bitmap_);
        SetBkMode(memDc_, TRANSPARENT);
        return true;
    }

    void Gfx::shutdown()
    {
        for (HFONT f : fonts_)
            if (f)
                DeleteObject(f);
        for (auto &kv : overlayFonts_)
            if (kv.second)
                DeleteObject(kv.second);
        overlayFonts_.clear();
        if (memDc_ && oldBitmap_)
            SelectObject(memDc_, oldBitmap_);
        if (bitmap_)
            DeleteObject(bitmap_);
        if (memDc_)
            DeleteDC(memDc_);
        memDc_ = nullptr;
        bitmap_ = nullptr;
        bits_ = nullptr;
    }

    // Segoe UI Bold Se Lee Mejor A 8-16 px Y Es Mas Estrecha. Antialiasing En
    // Grises, Que ClearType Necesita Fondo Opaco Y Detras Va La Imagen.
    static HFONT makeFont(int pxSize)
    {
        return CreateFontA(-pxSize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                           VARIABLE_PITCH | FF_SWISS, "Segoe UI");
    }

    HFONT Gfx::fontFor(int size)
    {
        size = std::max(6, std::min(size, 63));
        if (!fonts_[size])
            fonts_[size] = makeFont(size);
        return fonts_[size];
    }

    HFONT Gfx::overlayFontFor(int pxSize)
    {
        pxSize = std::max(6, std::min(pxSize, 512));
        auto it = overlayFonts_.find(pxSize);
        if (it != overlayFonts_.end())
            return it->second;
        HFONT f = makeFont(pxSize);
        overlayFonts_[pxSize] = f;
        return f;
    }

    static std::wstring utf8ToWide(const std::string &s)
    {
        if (s.empty())
            return L"";
        // Cacheo La Conversion: Las Etiquetas Son Siempre Las Mismas. Con Tope, Que
        // Los Textos Con Numeros Cambian Y No Quiero Que Crezca Sin Fin.
        static std::unordered_map<std::string, std::wstring> cache;
        auto it = cache.find(s);
        if (it != cache.end())
            return it->second;
        int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
        std::wstring w(size_t(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &w[0], n);
        if (cache.size() >= 512)
            cache.clear();
        cache.emplace(s, w);
        return w;
    }

    static const std::string &tituloCacheado(const std::string &s)
    {
        static std::unordered_map<std::string, std::string> cache;
        auto it = cache.find(s);
        if (it != cache.end())
            return it->second;
        if (cache.size() >= 512)
            cache.clear();
        return cache.emplace(s, tituloM8AX(s)).first->second;
    }

    int Gfx::textWidth(const std::string &s, int size)
    {
        HFONT old = (HFONT)SelectObject(memDc_, fontFor(size));
        std::wstring w = utf8ToWide(tituloCacheado(s));
        SIZE sz{};
        GetTextExtentPoint32W(memDc_, w.c_str(), int(w.size()), &sz);
        SelectObject(memDc_, old);
        return sz.cx;
    }

    void Gfx::text(int x, int y, const std::string &s0, int size, Color c, int align)
    {
        if (s0.empty())
            return;
        const std::string &s = tituloCacheado(s0); // Tipo Titulo En Todo, Menos Cripto Y Codigos
        if (overlayOn_)
        {
            // Lo Encolo Y Mido El Ancho Al Dibujar, Ya A Tamano De Ventana.
            if (textQueue_.size() < 8192)
                textQueue_.push_back(TextCmd{x, y, size, align, c, s});
            return;
        }
        GdiFlush();
        HFONT old = (HFONT)SelectObject(memDc_, fontFor(size));
        SetTextColor(memDc_, RGB(c.r, c.g, c.b));
        std::wstring w = utf8ToWide(s);
        SIZE sz{};
        GetTextExtentPoint32W(memDc_, w.c_str(), int(w.size()), &sz);
        if (align != 0)
            x = (align == 1) ? x - sz.cx / 2 : x - sz.cx;
        // Esa Zona Ya No Es Fondo Intacto, Que La Capa Grande No La Tape.
        markDrawnRect(x, y, sz.cx, size);
        TextOutW(memDc_, x, y, w.c_str(), int(w.size()));
        SelectObject(memDc_, old);
        GdiFlush();
    }

    void Gfx::flushTextOverlay(HDC hdc, int ox, int oy, double scale,
                               double brightness)
    {
        if (textQueue_.empty())
            return;
        SetBkMode(hdc, TRANSPARENT);
        HFONT old = nullptr;
        int curPx = -1;
        for (const TextCmd &t : textQueue_)
        {
            int px = int(t.size * scale + 0.5);
            if (px != curPx)
            {
                HFONT prev = (HFONT)SelectObject(hdc, overlayFontFor(px));
                if (!old)
                    old = prev;
                curPx = px;
            }
            Color c = t.c;
            if (brightness < 0.999)
                c = col(uint8_t(c.r * brightness), uint8_t(c.g * brightness),
                        uint8_t(c.b * brightness));
            SetTextColor(hdc, RGB(c.r, c.g, c.b));
            std::wstring w = utf8ToWide(t.s);
            int x = ox + int(t.x * scale + 0.5);
            int y = oy + int(t.y * scale + 0.5);
            if (t.align != 0)
            {
                SIZE sz{};
                GetTextExtentPoint32W(hdc, w.c_str(), int(w.size()), &sz);
                x = (t.align == 1) ? x - sz.cx / 2 : x - sz.cx;
            }
            TextOutW(hdc, x, y, w.c_str(), int(w.size()));
        }
        if (old)
            SelectObject(hdc, old);
        textQueue_.clear();
    }

}