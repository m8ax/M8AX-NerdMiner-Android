#include "images.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX // Que windows.h No Pise Std::min/std::max Con Sus Macros
#endif
#include <windows.h>
#endif

namespace m8ax
{

    static std::vector<uint8_t> g_blob;
    static const uint8_t *g_data = nullptr;
    static size_t g_size = 0;

    bool loadEmbeddedImages()
    {
#ifdef _WIN32
        HRSRC res = FindResourceA(nullptr, MAKEINTRESOURCEA(101), RT_RCDATA);
        if (res)
        {
            HGLOBAL handle = LoadResource(nullptr, res);
            if (handle)
            {
                g_data = static_cast<const uint8_t *>(LockResource(handle));
                g_size = SizeofResource(nullptr, res);
                if (g_data && g_size >= IMAGE_BLOB_SIZE)
                    return true;
            }
        }
#endif
        // En Desarrollo: Fichero Suelto Junto Al exe O En src/assets.
        const char *paths[] = {"m8ax_images.bin", "src/assets/m8ax_images.bin",
                               "../src/assets/m8ax_images.bin"};
        for (const char *path : paths)
        {
            FILE *f = fopen(path, "rb");
            if (!f)
                continue;
            fseek(f, 0, SEEK_END);
            long size = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (size > 0)
            {
                g_blob.resize(size_t(size));
                if (fread(g_blob.data(), 1, g_blob.size(), f) == g_blob.size())
                {
                    g_data = g_blob.data();
                    g_size = g_blob.size();
                    fclose(f);
                    return g_size >= IMAGE_BLOB_SIZE;
                }
            }
            fclose(f);
        }
        return false;
    }

    bool loadImagesFromMemory(const uint8_t *data, size_t size)
    {
        if (!data || size < IMAGE_BLOB_SIZE) return false;
        g_blob.assign(data, data + size);
        g_data = g_blob.data();
        g_size = g_blob.size();
        return true;
    }
    bool imagesLoaded() { return g_data != nullptr; }

    void drawImage(Gfx &gfx, Img img, int x, int y)
    {
        if (!g_data)
            return;
        const ImageInfo &info = IMAGE_INFO[int(img)];
        if (info.offset + size_t(info.width) * info.height * 2 > g_size)
            return;
        // Convierto RGB565 A RGB888 Una Sola Vez Y Lo Guardo. Cada Frame Era CPU
        // Robada Al Minero Para Nada.
        static std::map<int, std::vector<uint32_t>> cacheRgb;
        auto it = cacheRgb.find(int(img));
        if (it == cacheRgb.end())
        {
            const uint16_t *src =
                reinterpret_cast<const uint16_t *>(g_data + info.offset);
            std::vector<uint32_t> rgb(size_t(info.width) * info.height);
            for (int i = 0; i < info.width * info.height; i++)
            {
                uint16_t v = src[i];
                // Con Redondeo, Que Da Menos Bandas Que Truncando.
                uint32_t r = (((v >> 11) & 31) * 255 + 15) / 31;
                uint32_t g = (((v >> 5) & 63) * 255 + 31) / 63;
                uint32_t b = ((v & 31) * 255 + 15) / 31;
                rgb[size_t(i)] = (r << 16) | (g << 8) | b;
            }
            it = cacheRgb.emplace(int(img), std::move(rgb)).first;
        }
        const std::vector<uint32_t> &rgb = it->second;
        for (int row = 0; row < info.height; row++)
        {
            int dy = y + row;
            if (dy < 0 || dy >= FB_H)
                continue;
            int x0 = std::max(0, x), x1 = std::min(FB_W, x + info.width);
            if (x1 <= x0)
                continue;
            std::memcpy(gfx.pixels() + dy * FB_W + x0,
                        rgb.data() + size_t(row) * info.width + (x0 - x),
                        size_t(x1 - x0) * sizeof(uint32_t));
        }
        gfx.noteBackgroundImage(int(img), x, y, info.width, info.height);
    }

    void drawFirmwareBackground(Gfx &gfx, Img top, bool greenBottom)
    {
        if (!g_data)
        {
            gfx.clear(palette::DARK);
            return;
        }
        drawImage(gfx, top, 0, 0);
        drawImage(gfx, greenBottom ? Img::BottomPoolG : Img::BottomPool, 0, 170);
    }

    // Pre-Escalo x4 Una Vez: Primero Quito Las Bandas Del RGB565, Luego
    // Lanczos-3 Y Al Final Un Poco De Nitidez. No Me Invento Dibujo, Es La
    // Misma Imagen; El Detalle Que No Esta En Los 320 px No Aparece.

    using FPixel = std::array<float, 3>;

    static float lanczos3(float x)
    {
        if (x == 0.0f)
            return 1.0f;
        if (x <= -3.0f || x >= 3.0f)
            return 0.0f;
        const float pi = 3.14159265358979f;
        float px = pi * x;
        return (std::sin(px) / px) * (std::sin(px / 3.0f) / (px / 3.0f));
    }

    struct Taps
    {
        std::vector<std::array<int, 6>> idx;
        std::vector<std::array<float, 6>> w;
    };
    static Taps makeTaps(int nIn, int nOut)
    {
        Taps t;
        t.idx.resize(size_t(nOut));
        t.w.resize(size_t(nOut));
        float scale = float(nIn) / float(nOut);
        for (int i = 0; i < nOut; i++)
        {
            float center = (i + 0.5f) * scale - 0.5f;
            int j0 = int(std::floor(center)) - 2;
            float sum = 0.0f;
            for (int k = 0; k < 6; k++)
            {
                int j = j0 + k;
                float weight = lanczos3(center - float(j));
                t.idx[size_t(i)][size_t(k)] = std::clamp(j, 0, nIn - 1);
                t.w[size_t(i)][size_t(k)] = weight;
                sum += weight;
            }
            if (sum != 0.0f)
                for (int k = 0; k < 6; k++)
                    t.w[size_t(i)][size_t(k)] /= sum;
        }
        return t;
    }

    static HiResImage buildHiRes(Img img)
    {
        HiResImage out;
        if (!g_data)
            return out;
        const ImageInfo &info = IMAGE_INFO[int(img)];
        if (info.offset + size_t(info.width) * info.height * 2 > g_size)
            return out;
        const uint16_t *src =
            reinterpret_cast<const uint16_t *>(g_data + info.offset);
        const int W = info.width, H = info.height, S = 4;
        std::vector<FPixel> base(size_t(W) * H);
        for (int i = 0; i < W * H; i++)
        {
            uint16_t v = src[i];
            base[size_t(i)] = {float((((v >> 11) & 31) * 255 + 15) / 31),
                               float((((v >> 5) & 63) * 255 + 31) / 63),
                               float(((v & 31) * 255 + 15) / 31)};
        }
        // Promedio Vecinos Casi Iguales Para Quitar El Escalon Del RGB565. En
        // Bordes De Verdad No Toco Nada, Que La Letra No Se Emborrone.
        std::vector<FPixel> suave = base;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
            {
                const FPixel &c = base[size_t(y) * W + x];
                FPixel acc = {c[0] * 4, c[1] * 4, c[2] * 4};
                float peso = 4.0f;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        if (!dx && !dy)
                            continue;
                        int nx = std::clamp(x + dx, 0, W - 1);
                        int ny = std::clamp(y + dy, 0, H - 1);
                        const FPixel &n = base[size_t(ny) * W + nx];
                        float dif = std::max({std::fabs(n[0] - c[0]),
                                              std::fabs(n[1] - c[1]),
                                              std::fabs(n[2] - c[2])});
                        if (dif <= 14.0f)
                        {
                            acc[0] += n[0];
                            acc[1] += n[1];
                            acc[2] += n[2];
                            peso += 1.0f;
                        }
                    }
                suave[size_t(y) * W + x] = {acc[0] / peso, acc[1] / peso,
                                            acc[2] / peso};
            }
        Taps tx = makeTaps(W, W * S), ty = makeTaps(H, H * S);
        std::vector<FPixel> horiz(size_t(W * S) * H);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W * S; x++)
            {
                FPixel acc = {0, 0, 0};
                for (int k = 0; k < 6; k++)
                {
                    const FPixel &p =
                        suave[size_t(y) * W + tx.idx[size_t(x)][size_t(k)]];
                    float weight = tx.w[size_t(x)][size_t(k)];
                    acc[0] += p[0] * weight;
                    acc[1] += p[1] * weight;
                    acc[2] += p[2] * weight;
                }
                horiz[size_t(y) * W * S + x] = acc;
            }
        std::vector<FPixel> grande(size_t(W * S) * H * S);
        for (int y = 0; y < H * S; y++)
            for (int x = 0; x < W * S; x++)
            {
                FPixel acc = {0, 0, 0};
                for (int k = 0; k < 6; k++)
                {
                    const FPixel &p =
                        horiz[size_t(ty.idx[size_t(y)][size_t(k)]) * W * S + x];
                    float weight = ty.w[size_t(y)][size_t(k)];
                    acc[0] += p[0] * weight;
                    acc[1] += p[1] * weight;
                    acc[2] += p[2] * weight;
                }
                grande[size_t(y) * W * S + x] = acc;
            }
        // Nitidez Suave Con El Empuje Limitado, Que No Salgan Halos.
        out.w = W * S;
        out.h = H * S;
        out.px.resize(grande.size());
        for (int y = 0; y < out.h; y++)
            for (int x = 0; x < out.w; x++)
            {
                FPixel blur = {0, 0, 0};
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        int nx = std::clamp(x + dx, 0, out.w - 1);
                        int ny = std::clamp(y + dy, 0, out.h - 1);
                        const FPixel &p = grande[size_t(ny) * out.w + nx];
                        blur[0] += p[0];
                        blur[1] += p[1];
                        blur[2] += p[2];
                    }
                const FPixel &c = grande[size_t(y) * out.w + x];
                uint32_t px = 0;
                for (int ch = 0; ch < 3; ch++)
                {
                    float delta = std::clamp((c[ch] - blur[ch] / 9.0f) * 0.30f,
                                             -16.0f, 16.0f);
                    int v = int(std::clamp(c[ch] + delta, 0.0f, 255.0f) + 0.5f);
                    px |= uint32_t(v) << (16 - 8 * ch);
                }
                out.px[size_t(y) * out.w + x] = px;
            }
        return out;
    }

    struct HiResEntry
    {
        HiResImage hi;
        uint64_t uso = 0;
    };
    static std::map<int, HiResEntry> g_hiResCache;
    static uint64_t g_hiResClock = 0;

    const HiResImage *hiResImage(Img img)
    {
        auto it = g_hiResCache.find(int(img));
        if (it != g_hiResCache.end())
        {
            it->second.uso = ++g_hiResClock;
            return it->second.hi.w ? &it->second.hi : nullptr;
        }
        HiResEntry entry;
        entry.hi = buildHiRes(img);
        entry.uso = ++g_hiResClock;
        auto inserted = g_hiResCache.emplace(int(img), std::move(entry));
        // Tope De 6: Cada Fondo x4 Son Unos 3,5 MB.
        while (g_hiResCache.size() > 6)
        {
            auto viejo = g_hiResCache.begin();
            for (auto i = g_hiResCache.begin(); i != g_hiResCache.end(); ++i)
                if (i->second.uso < viejo->second.uso)
                    viejo = i;
            if (viejo == inserted.first)
                break;
            g_hiResCache.erase(viejo);
        }
        return inserted.first->second.hi.w ? &inserted.first->second.hi
                                           : nullptr;
    }

    bool compositeHiResBackground(Gfx &gfx, uint32_t *dst, int dstW, int dstH,
                                  int ox, int oy, int w, int h,
                                  double brightness, bool entero,
                                  uint64_t estadoHash)
    {
        if (!dst || !gfx.hasBackground() || w <= FB_W || h <= FB_H)
            return false;
        if (ox < 0 || oy < 0 || ox + w > dstW || oy + h > dstH)
            return false;
        const auto &placements = gfx.bgPlacements();
        const std::vector<uint8_t> &mask = gfx.bgMask();
        const uint32_t *fb = gfx.pixels();
        if (!fb)
            return false;
        float brillo = float(std::clamp(brightness, 0.0, 1.0));
        uint32_t brilloBits = 0;
        std::memcpy(&brilloBits, &brillo, sizeof brilloBits);

        // Guardo El Fondo Ya Escalado A Ventana. Recomponerlo Cada Frame Era Un
        // Nucleito Entero Solo Para Dibujar, Y Salia Del Hashrate. Solo Lo Rehago
        // Si Cambia Tamano, Fondo O Brillo.
        struct CacheFondo
        {
            std::vector<Gfx::BgPlacement> placements;
            int dstW = 0, dstH = 0, ox = 0, oy = 0, w = 0, h = 0;
            uint32_t brilloBits = 0;
            std::vector<uint32_t> base;      // Fondo Escalado + Bandas Negras
            std::vector<int> x0, x1, y0, y1; // Salida De Cada Pixel Del FB
            // Lo Pintado La Ultima Vez En Cada Buffer Del Doble
            // Buffer: Solo Repinto Lo Que Cambie En Ese Buffer. Con
            // Un Solo Estado, Al Alternar Buffers Repintaba El Frame
            // Entero En Cada Vsync Y Las Animaciones Iban Lentas.
            struct EstadoDst
            {
                uint32_t *dst = nullptr;
                std::vector<uint32_t> fbAntes;
                std::vector<uint8_t> maskAntes;
                // La Letra Va Encima Despues De Componer Y No Esta En
                // El Framebuffer: Si En Este Buffer La Letra Era Otra,
                // Hay Que Rehacerlo Entero O Quedan Los Numeros Viejos
                // Debajo De Los Nuevos. Con El Doble Buffer Pasaba Al
                // Frame Siguiente De Cambiar Un Numero, Que El Otro
                // Buffer Aun Tenia El Anterior Y Nadie Lo Borraba.
                uint64_t estadoAntes = 0;
                bool estadoValido = false;
            };
            EstadoDst estados[2];
            int turnoEstado = 0;
        };
        static CacheFondo cache;
        bool misma = cache.dstW == dstW && cache.dstH == dstH &&
                     cache.ox == ox && cache.oy == oy && cache.w == w &&
                     cache.h == h && cache.brilloBits == brilloBits &&
                     cache.placements.size() == placements.size();
        if (misma)
            for (size_t i = 0; i < placements.size(); i++)
            {
                const auto &a = cache.placements[i], &b = placements[i];
                if (a.img != b.img || a.x != b.x || a.y != b.y || a.w != b.w ||
                    a.h != b.h)
                {
                    misma = false;
                    break;
                }
            }
        if (!misma)
        {
            std::vector<const HiResImage *> his;
            his.reserve(placements.size());
            for (const auto &pl : placements)
            {
                const HiResImage *hi = hiResImage(Img(pl.img));
                if (!hi)
                    return false;
                his.push_back(hi);
            }
            CacheFondo nueva;
            nueva.placements = placements;
            nueva.dstW = dstW;
            nueva.dstH = dstH;
            nueva.ox = ox;
            nueva.oy = oy;
            nueva.w = w;
            nueva.h = h;
            nueva.brilloBits = brilloBits;
            nueva.base.assign(size_t(dstW) * dstH, 0xFF000000u);
            // Que Rectangulo De Salida Le Toca A Cada Pixel Del Framebuffer, Con
            // Vecino Mas Cercano Para Que Lo Dibujado Encima Quede Nitido.
            std::vector<int> fbX(w), fbY(h);
            for (int x = 0; x < w; x++)
                fbX[size_t(x)] = std::min(FB_W - 1, int((x + 0.5) * FB_W / w));
            for (int y = 0; y < h; y++)
                fbY[size_t(y)] = std::min(FB_H - 1, int((y + 0.5) * FB_H / h));
            nueva.x0.assign(FB_W, w);
            nueva.x1.assign(FB_W, 0);
            nueva.y0.assign(FB_H, h);
            nueva.y1.assign(FB_H, 0);
            for (int x = 0; x < w; x++)
            {
                int fx = fbX[size_t(x)];
                nueva.x0[size_t(fx)] = std::min(nueva.x0[size_t(fx)], x);
                nueva.x1[size_t(fx)] = std::max(nueva.x1[size_t(fx)], x + 1);
            }
            for (int y = 0; y < h; y++)
            {
                int fy = fbY[size_t(y)];
                nueva.y0[size_t(fy)] = std::min(nueva.y0[size_t(fy)], y);
                nueva.y1[size_t(fy)] = std::max(nueva.y1[size_t(fy)], y + 1);
            }
            // En Orden: Si Dos Fondos Se Solapan Manda El Ultimo, Como En La Mascara.
            for (size_t i = 0; i < placements.size(); i++)
            {
                const Gfx::BgPlacement &pl = placements[i];
                const HiResImage *hi = his[i];
                for (int y = 0; y < h; y++)
                {
                    int fy = fbY[size_t(y)];
                    if (fy < pl.y || fy >= pl.y + pl.h)
                        continue;
                    uint32_t *dstRow =
                        nueva.base.data() + size_t(oy + y) * dstW + ox;
                    double vBase = (y + 0.5) * FB_H / h;
                    float v = float((vBase - pl.y) * hi->h / pl.h - 0.5);
                    v = std::clamp(v, 0.0f, float(hi->h - 1));
                    int yy0 = int(v), yy1 = std::min(yy0 + 1, hi->h - 1);
                    float fyFrac = v - float(yy0);
                    for (int x = 0; x < w; x++)
                    {
                        int fx = fbX[size_t(x)];
                        if (fx < pl.x || fx >= pl.x + pl.w)
                            continue;
                        double uBase = (x + 0.5) * FB_W / w;
                        float u = float((uBase - pl.x) * hi->w / pl.w - 0.5);
                        u = std::clamp(u, 0.0f, float(hi->w - 1));
                        int xx0 = int(u), xx1 = std::min(xx0 + 1, hi->w - 1);
                        float fxFrac = u - float(xx0);
                        uint32_t c00 = hi->px[size_t(yy0) * hi->w + xx0];
                        uint32_t c10 = hi->px[size_t(yy0) * hi->w + xx1];
                        uint32_t c01 = hi->px[size_t(yy1) * hi->w + xx0];
                        uint32_t c11 = hi->px[size_t(yy1) * hi->w + xx1];
                        uint32_t px = 0;
                        for (int ch = 0; ch < 3; ch++)
                        {
                            int sh = 16 - 8 * ch;
#ifdef __ANDROID__
                            // El Bitmap Android Es RGBA En Memoria: El Rojo
                            // Va En El Byte Bajo, No En El Alto Como En El
                            // DIB Del PC. Sin Esto Rojo Y Azul Salen Cambiados.
                            int shOut = 8 * ch;
#else
                            int shOut = sh;
#endif
                            float top = float((c00 >> sh) & 255) * (1 - fxFrac) +
                                        float((c10 >> sh) & 255) * fxFrac;
                            float bot = float((c01 >> sh) & 255) * (1 - fxFrac) +
                                        float((c11 >> sh) & 255) * fxFrac;
                            float val = (top * (1 - fyFrac) + bot * fyFrac) * brillo;
                            px |= uint32_t(std::clamp(val, 0.0f, 255.0f) + 0.5f) << shOut;
                        }
                        dstRow[x] = px | 0xFF000000u;
                    }
                }
            }
            cache = std::move(nueva);
        }
        // El Doble Buffer Se Queda Con Lo De La Ultima Vez Y Solo Repinto Lo Que
        // Cambio. Entero Solo Si Main Lo Pide O Si La Base Se Rehizo.
        CacheFondo::EstadoDst *est = nullptr;
        for (auto &e : cache.estados)
            if (e.dst == dst) est = &e;
        if (!est)
        {
            est = &cache.estados[cache.turnoEstado];
            cache.turnoEstado = 1 - cache.turnoEstado;
            est->dst = dst;
            est->fbAntes.clear();
            est->maskAntes.clear();
            est->estadoValido = false;
        }
        bool todo = entero || !misma || !est->estadoValido ||
                    est->estadoAntes != estadoHash ||
                    est->fbAntes.size() != size_t(FB_W) * FB_H;
        if (todo)
            std::memcpy(dst, cache.base.data(),
                        size_t(dstW) * dstH * sizeof(uint32_t));
        for (int fy = 0; fy < FB_H; fy++)
        {
            const uint8_t *maskRow = &mask[size_t(fy) * FB_W];
            const uint32_t *fbRow = fb + size_t(fy) * FB_W;
            const uint8_t *maskAntesRow =
                todo ? nullptr : &est->maskAntes[size_t(fy) * FB_W];
            const uint32_t *fbAntesRow =
                todo ? nullptr : &est->fbAntes[size_t(fy) * FB_W];
            int oy0 = oy + cache.y0[size_t(fy)];
            int oy1 = oy + cache.y1[size_t(fy)];
            if (oy1 <= oy0)
                continue;
            for (int fx = 0; fx < FB_W;)
            {
                bool fondo = maskRow[fx] != 0;
                bool cambio = todo || maskRow[fx] != maskAntesRow[fx] ||
                              (!fondo && fbRow[fx] != fbAntesRow[fx]);
                if (!cambio || (todo && fondo))
                {
                    fx++; // Fondo Intacto: Ya Va En La Base O No Cambio
                    continue;
                }
                // Tramo Seguido Igual: Se Pinta De Una Vez, No Pixel A Pixel.
                int fx1 = fx + 1;
                while (fx1 < FB_W)
                {
                    bool fondo1 = maskRow[fx1] != 0;
                    bool cambio1 = todo || maskRow[fx1] != maskAntesRow[fx1] ||
                                   (!fondo1 && fbRow[fx1] != fbAntesRow[fx1]);
                    if (!cambio1 || fondo1 != fondo ||
                        (!fondo && fbRow[fx1] != fbRow[fx]))
                        break;
                    fx1++;
                }
                int ox0 = ox + cache.x0[size_t(fx)];
                int ox1 = ox + cache.x1[size_t(fx1 - 1)];
                if (ox1 > ox0)
                {
                    if (fondo)
                    {
                        // Vuelve A Ser Fondo: Se Copia Su Trozo De La Base.
                        for (int y = oy0; y < oy1; y++)
                            std::memcpy(dst + size_t(y) * dstW + ox0,
                                        cache.base.data() +
                                            size_t(y) * dstW + ox0,
                                        size_t(ox1 - ox0) * sizeof(uint32_t));
                    }
                    else
                    {
                        #ifdef __ANDROID__
                        uint32_t v = fbRow[fx];
                        uint32_t c = 0xFF000000u | ((v & 0xFFu) << 16) |
                                     (v & 0xFF00u) | ((v >> 16) & 0xFFu);
#else
                        uint32_t c = fbRow[fx] | 0xFF000000u;
#endif
                        for (int y = oy0; y < oy1; y++)
                            std::fill(dst + size_t(y) * dstW + ox0,
                                      dst + size_t(y) * dstW + ox1, c);
                    }
                }
                fx = fx1;
            }
        }
        if (est->fbAntes.size() != size_t(FB_W) * FB_H)
            est->fbAntes.resize(size_t(FB_W) * FB_H);
        std::memcpy(est->fbAntes.data(), fb,
                    size_t(FB_W) * FB_H * sizeof(uint32_t));
        if (est->maskAntes.size() != mask.size())
            est->maskAntes.resize(mask.size());
        std::memcpy(est->maskAntes.data(), mask.data(), mask.size());
        est->estadoAntes = estadoHash;
        est->estadoValido = true;
        return true;
    }

}