// M8AX - Ayudas Comunes Para Las Pantallas
#pragma once
#include "screens.hpp"
#include "images.hpp"
#include "leds.hpp"
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace m8ax
{
    namespace scr
    {

        static inline std::tm localNow()
        {
            std::time_t t = std::time(nullptr);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &t);
#else
            localtime_r(&t, &tm);
#endif
            return tm;
        }
        static inline std::string timeStr()
        {
            auto tm = localNow();
            char b[16];
            snprintf(b, sizeof b, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
            return b;
        }
        static inline std::string dateStr()
        {
            static const char *days[] = {"Domingo", "Lunes", "Martes", "Miercoles", "Jueves", "Viernes", "Sabado"};
            static const char *months[] = {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                                           "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"};
            auto tm = localNow();
            char b[64];
            snprintf(b, sizeof b, "%s %d %s %d", days[tm.tm_wday], tm.tm_mday,
                     months[tm.tm_mon], tm.tm_year + 1900);
            return b;
        }
        static inline std::string money(double v)
        {
            char b[48];
            if (v >= 1000)
                snprintf(b, sizeof b, "$%.0f", v);
            else if (v >= 1)
                snprintf(b, sizeof b, "$%.2f", v);
            else
                snprintf(b, sizeof b, "$%.4f", v);
            return b;
        }
        static inline std::string num(double v, const char *fmt = "%.2f")
        {
            char b[48];
            snprintf(b, sizeof b, fmt, v);
            return b;
        }
        static inline std::string uptimeStr(int64_t startEpoch)
        {
            int64_t s = nowEpoch() - startEpoch;
            if (s < 0)
                s = 0;
            char b[48];
            snprintf(b, sizeof b, "%lldd %02lld:%02lld:%02lld",
                     (long long)(s / 86400), (long long)((s / 3600) % 24),
                     (long long)((s / 60) % 60), (long long)(s % 60));
            return b;
        }
        static inline void header(ScreenContext &c, const std::string &title, Color accent = palette::ORANGE)
        {
            c.gfx.fillRect(0, 0, FB_W, 22, palette::NAVY);
            c.gfx.text(6, 3, "M8AX", 15, palette::YELLOW);
            c.gfx.text(58, 4, title, 13, accent);
            // La Hora A La Izquierda De Los LEDs, Que Van Arriba A La
            // Derecha Del Todo Y Me La Pisaban.
            c.gfx.text(272, 2, timeStr(), 13, palette::WHITE, 2);
        }
        static inline void footer(ScreenContext &c)
        {
            c.gfx.fillRect(0, FB_H - 16, FB_W, 16, palette::NAVY);
            char b[96];
            // Sin El Numero De Pantalla, Que No Lo Pongo En Ninguna.
            snprintf(b, sizeof b, "%s  Shares %llu/%llu  %s",
                     formatHashrate(c.stats.hashrate.load()).c_str(),
                     (unsigned long long)c.stats.sharesAccepted.load(),
                     (unsigned long long)c.stats.sharesRejected.load(),
                     c.autoMode ? "[MODO AUTO]" : "");
            c.gfx.text(6, FB_H - 14, b, 11, palette::CYAN);
        }
        static inline void stars(ScreenContext &c, int count, uint32_t seed = 42)
        {
            std::mt19937 rng(seed);
            for (int i = 0; i < count; i++)
            {
                int x = int(rng() % FB_W), y = int(rng() % FB_H);
                int tw = int(rng() % 3);
                Color colr = tw == 0 ? palette::WHITE : (tw == 1 ? palette::GRAY : palette::SKY);
                c.gfx.pixel(x, y, colr);
            }
        }
        static inline Color rainbow(double t)
        {
            double r = 0.5 + 0.5 * std::sin(t * 6.2831);
            double g = 0.5 + 0.5 * std::sin(t * 6.2831 + 2.094);
            double b = 0.5 + 0.5 * std::sin(t * 6.2831 + 4.188);
            return col(uint8_t(r * 255), uint8_t(g * 255), uint8_t(b * 255));
        }
        // Barra De Hashrate, Escala Fija 0..500 MH/s. Si Pasa De 500, A Tope.
        // El Numero Pone El Hashrate Real.
        static inline void hashrateBar(ScreenContext &c, int x, int y, int w, int h)
        {
            double frac = std::clamp(c.stats.hashrate.load() / 500000000.0, 0.0, 1.0);
            c.gfx.rect(x, y, w, h, palette::GRAY);
            int fill = int(frac * (w - 2));
            for (int i = 0; i < fill; i++)
            {
                double f = double(i) / std::max(1, w);
                Color cc = f < 0.5 ? palette::GREEN : (f < 0.8 ? palette::YELLOW : palette::RED);
                c.gfx.fillRect(x + 1 + i, y + 1, 1, h - 2, cc);
            }
        }
        // Hashrate Que Nunca Se Sale: Primero Recorta Decimales ( 2, Luego 1, Luego 0 ) Y Despues Encoge La
        // Letra Hasta Caber En maxWidth Pixeles.
        static inline void hashrateFit(ScreenContext &c, int x, int y, int size,
                                       Color color, int align = 1, int maxWidth = 312)
        {
            for (const std::string &candidate :
                 formatHashrateVariants(c.stats.hashrate.load()))
            {
                if (c.gfx.textWidth(candidate, size) <= maxWidth)
                {
                    c.gfx.text(x, y, candidate, size, color, align);
                    return;
                }
            }
            c.gfx.textFit(x, y, formatHashrateVariants(c.stats.hashrate.load()).back(),
                          size, color, align, maxWidth);
        }
        static inline void bigBitcoin(ScreenContext &c, int cx, int cy, int r, double spin = 0)
        {
            c.gfx.circle(cx, cy, r, palette::ORANGE, true);
            c.gfx.circle(cx, cy, r, palette::YELLOW, false);
            c.gfx.circle(cx, cy, r - 3, col(200, 120, 10), false);
            int size = int(r * 1.25);
            c.gfx.text(cx, cy - size / 2, "B", size, palette::WHITE, 1);
            int gx = cx + int(std::cos(spin) * r * 0.7);
            int gy = cy + int(std::sin(spin) * r * 0.7);
            c.gfx.circle(gx, gy, std::max(2, r / 8), col(255, 230, 150), true);
        }

        static inline double khs(ScreenContext &c) { return c.stats.hashrate.load() / 1000.0; }
        // currentHashRate De Mi Firmware: KH/s Con 2 Decimales. En PC, Si Pasa De
        // 999.99, Subo De Unidad ( MH/s Y Para Arriba ), Que Si No No Cabe.
        static inline std::string hashOrig(ScreenContext &c)
        {
            double k = khs(c);
            if (k <= 999.99)
            {
                char b[32];
                snprintf(b, sizeof b, "%.2f", k);
                return b;
            }
            std::string s = formatHashrate(c.stats.hashrate.load());
            size_t sp = s.find(' ');
            return sp == std::string::npos ? s : s.substr(0, sp);
        }
        static inline std::string hashUnit(ScreenContext &c)
        {
            if (khs(c) <= 999.99)
                return "KH/s";
            std::string s = formatHashrate(c.stats.hashrate.load());
            size_t sp = s.find(' ');
            return sp == std::string::npos ? "KH/s" : s.substr(sp + 1);
        }
        // Los Fondos Miner/Price/MinerClock Llevan "KH/s" Impreso En Negro, Cada Uno En
        // Su Sitio: MinerScreen x=135..161, Y=145..153; priceScreen Y minerClockScreen
        // x=102..128, Y=149..157. El Rectangulo De Antes ( 123,145,32x14 ) No Tapaba Bien
        // Ninguno. En PC, Si La Unidad Ya No Es KH/s, Borro La Impresa Y Escribo La Buena
        // Encima, En Negro Y Tam 11 ( El Glifo Impreso Mide 8 px De Alto Y Unos 27 De
        // Ancho; El Texto Va 4 px Mas Arriba Por El Relleno De Celda De Segoe ).
        // Solo Toco Los Pixeles Oscuros Del Glifo ( Canal Maximo < 160; El Fondo Rojo O
        // Morado Va De 160 Para Arriba ) Y Los Relleno Interpolando Entre El Fondo Limpio
        // De Izquierda Y Derecha. Asi No Se Nota El Borrado. (x,Y,W,H) Es Lo Que Limpio,
        // (Tx,Ty) Donde Escribo La Unidad Y Fondo Solo Vale Si En Esa Fila No Hay Pixel
        // Limpio. A 999.99 KH/s O Menos No Toco La Imagen.
        static inline void fixPrintedUnit(ScreenContext &c, int x, int y, int w,
                                          int h, int tx, int ty, Color fondo)
        {
            std::string u = hashUnit(c);
            if (u == "KH/s")
                return;
            auto canalMax = [](uint32_t p)
            {
                int r = int((p >> 16) & 0xFF), g = int((p >> 8) & 0xFF),
                    b = int(p & 0xFF);
                return std::max(r, std::max(g, b));
            };
            const int MARGEN = 8; // Buscar Fondo Limpio Fuera Del Rectangulo
            for (int yy = y; yy < y + h; yy++)
            {
                uint32_t fila[64];
                int n = w + 2 * MARGEN;
                if (n > 64)
                    n = 64;
                for (int i = 0; i < n; i++)
                    fila[i] = c.gfx.getPixel(x - MARGEN + i, yy);
                for (int i = MARGEN; i < MARGEN + w && i < n; i++)
                {
                    if (canalMax(fila[i]) >= 160)
                        continue; // Es Fondo: No Tocar
                    int l = i - 1;
                    while (l >= 0 && canalMax(fila[l]) < 160)
                        l--;
                    int r = i + 1;
                    while (r < n && canalMax(fila[r]) < 160)
                        r++;
                    Color p = fondo;
                    if (l >= 0 && r < n)
                    {
                        double f = double(i - l) / double(r - l);
                        auto mezcla = [&](int sh)
                        {
                            int a = int((fila[l] >> sh) & 0xFF);
                            int b = int((fila[r] >> sh) & 0xFF);
                            return uint8_t(a + (b - a) * f + 0.5);
                        };
                        p = col(mezcla(16), mezcla(8), mezcla(0));
                    }
                    else if (l >= 0 || r < n)
                    {
                        uint32_t q = fila[l >= 0 ? l : r];
                        p = col(uint8_t(q >> 16), uint8_t(q >> 8), uint8_t(q));
                    }
                    c.gfx.pixel(x - MARGEN + i, yy, p);
                }
            }
            c.gfx.text(tx, ty, u, 11, palette::BLACK);
        }
        // Escala Fija 0..500 MH/s En Barras, Aguja Y Graficas. Si Pasa, A Tope.
        // Antes La Escala Se Movia Y La Grafica Subia Y Bajaba Sola. El Numero
        // Sigue Poniendo El Hashrate Real.
        static inline double hashScaleMaxHs(ScreenContext &)
        {
            return 500000000.0;
        }
        static inline double hashFrac(ScreenContext &c)
        {
            return std::clamp(c.stats.hashrate.load() / hashScaleMaxHs(c), 0.0, 1.0);
        }
        static inline std::string hashScaleLabel(ScreenContext &)
        {
            return "500 MH/s";
        }
        static inline std::string hashShort(double hs) { return formatHashrate(hs); }
        // True Solo En El Primer Frame Tras Entrar En Esta Pantalla ( hasChangedScreen )
        static inline bool entered(ScreenContext &c)
        {
            static int lastIdx = -1;
            static double lastT = -1;
            bool e = (c.screenIndex != lastIdx) || (c.timeSec < lastT);
            lastIdx = c.screenIndex;
            lastT = c.timeSec;
            return e;
        }
        static inline std::string formatoPrecio(double p)
        {
            if (p <= 0)
                return "---";
            char b[32];
            if (p >= 1000)
                snprintf(b, sizeof b, "%.0f", p);
            else if (p >= 100)
                snprintf(b, sizeof b, "%.1f", p);
            else if (p >= 10)
                snprintf(b, sizeof b, "%.2f", p);
            else if (p >= 1)
                snprintf(b, sizeof b, "%.3f", p);
            else
                snprintf(b, sizeof b, "%.4f", p);
            return b;
        }
        static inline void bottomBar(ScreenContext &c)
        {
            if (c.cfg.pool == "tn.vkbit.com")
            {
                c.gfx.fillRect(0, 170, 320, 70, c565(0x03E0));      // TFT_DARKGREEN
                c.gfx.text(50, 185, "TESTNET", 48, palette::WHITE); // FF24
                return;
            }
            drawImage(c.gfx, Img::BottomPool, 0, 170);
            std::vector<std::pair<std::string, double>> prices;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                prices = c.data.prices;
            }
            // Tendencia Del Firmware: Contra El Precio Anterior Recibido, No Contra 24h
            static double prevPrecio[18] = {0};
            static int tendencia[18] = {0};
            for (int i = 0; i < 18 && i < (int)prices.size(); i++)
            {
                double nuevo = prices[i].second;
                if (nuevo > 0 && prevPrecio[i] > 0 && nuevo != prevPrecio[i])
                {
                    tendencia[i] = nuevo > prevPrecio[i] ? 1 : -1;
                    prevPrecio[i] = nuevo;
                }
                else if (nuevo > 0 && prevPrecio[i] == 0)
                {
                    prevPrecio[i] = nuevo;
                }
            }
            static const int BARRA_CX[3] = {54, 159, 266};
            static const int BARRA_FILA_Y[2] = {190, 204};
            static const char *BARRA_PIE[3] = {"opensea.io/m8ax", " youtube.com/m8ax", "\\\\\\ By M8AX ///"};
            int pagina = int(c.timeSec / 60.0) % 3;
            for (int colI = 0; colI < 3; colI++)
            {
                int ox = BARRA_CX[colI] - 54;
                for (int fila = 0; fila < 2; fila++)
                {
                    int idx = pagina * 6 + colI * 2 + fila;
                    std::string sym = idx < (int)prices.size() ? prices[idx].first : "---";
                    double precio = idx < (int)prices.size() ? prices[idx].second : 0;
                    int tend = idx < 18 ? tendencia[idx] : 0;
                    int y = BARRA_FILA_Y[fila];
                    int xl = ox + 54 - 46, xr = ox + 54 + 46;
                    // Simbolo, Precio Y USDT A Tam 9, Todos Igual. Antes Cada Uno Iba A Su Tamano
                    // Y Se Pisaban. En 106 px De Recuadro, Lo Peor Es Simbolo De 4 Letras + Precio
                    // De 6 Caracteres + USDT: A Tam 9 Son Unos 24 + 30 + 24 = 78 px Y Cabe En Los
                    // 88 px Utiles. A Tam 10/11 No Cabia.
                    c.gfx.text(xl, y + 1, sym, 9, c565(0xFFE0));       // TFT_YELLOW
                    c.gfx.text(xr, y + 1, "USDT", 9, c565(0x07FF), 2); // TFT_CYAN
                    Color pc = tend > 0 ? c565(0x07E0) : (tend < 0 ? c565(0xFC00) : palette::WHITE);
                    c.gfx.text(ox + 54, y + 1, formatoPrecio(precio), 9, pc, 1);
                }
                // Colors[] Del Firmware, Fijo Por Recuadro Y Minuto Para Que No Parpadee
                static const uint16_t cols[] = {0xFFFF, 0xF800, 0x07E0, 0x001F, 0xFFE0, 0x07FF,
                                                0xF81F, 0xFDA0, 0xB7E0, 0xFE19, 0x915C, 0x867D,
                                                0x04FF, 0xFEA0, 0xF810};
                Color pie = c565(cols[(colI + int(c.timeSec / 60.0) * 3) % 15]);
                c.gfx.textFit(ox + 54, 219, BARRA_PIE[colI], 10, pie, 1, 104);
            }
        }

    }
}