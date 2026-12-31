// M8AX - Pantallas 0 A 9, Como En Mi Firmware ( Esp23_2432s028r.cpp )
// Mismos Textos, Coordenadas Y Colores. La Barra De Abajo Es printPoolData,
// Aqui Scr::bottomBar, Y En Este Bloque Va En Las Diez Pantallas.
// Fuentes: render.setFontSize(N) = N px; Font1 Tam1=8, Tam2=16, Tam3=24;
// Font2 Tam1=16, Tam2=32; FSSB9 ~16 px; FF23 ~32 px; FF24 Tam2 ~60 px.
// En PC La Fuente Es Segoe UI Bold, No La De La CYD. Se Nota En Los Rellenos.
#include "screens_common.hpp"
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <random>
#include <string>
#include <vector>

namespace m8ax
{
    namespace
    {

        constexpr uint16_t C_BLACK = 0x0000, C_WHITE = 0xFFFF, C_RED = 0xF800,
                           C_GREEN = 0x07E0, C_BLUE = 0x001F, C_YELLOW = 0xFFE0,
                           C_CYAN = 0x07FF, C_MAGENTA = 0xF81F, C_ORANGE = 0xFDA0,
                           C_GREENYELLOW = 0xB7E0, C_PINK = 0xFE19, C_VIOLET = 0x915C,
                           C_SKYBLUE = 0x867D, C_GOLD = 0xFEA0, C_DARKGREY = 0x7BEF,
                           C_LIGHTGREY = 0xD69A, C_TRANSPARENT = 0x0120;
        // Colors[] De Mi Firmware, Para Los Colores Al Azar
        const uint16_t COLORS[] = {C_WHITE, C_RED, C_GREEN, C_BLUE, C_YELLOW, C_CYAN,
                                   C_MAGENTA, C_ORANGE, C_GREENYELLOW, C_PINK,
                                   C_VIOLET, C_SKYBLUE, 0x04FF, C_GOLD, 0xF810};
        constexpr int NCOLORS = int(sizeof(COLORS) / sizeof(COLORS[0]));

        // Color "Aleatorio" De Mi Firmware: En El PC Se Fija Por Segundo Para
        // Que No Parpadee A Cada Frame, Que Eso Marea. En La CYD Cambia Al
        // Repintar El Campo Y Ya Esta.
        uint16_t colorAzar(int semilla)
        {
            uint32_t s = uint32_t(std::time(nullptr)) * 2654435761u +
                         uint32_t(semilla) * 40503u;
            s ^= s >> 13;
            s *= 0x5bd1e995u;
            s ^= s >> 15;
            return COLORS[s % NCOLORS];
        }

        std::string fmt(const char *f, ...)
        {
            char b[160];
            va_list ap;
            va_start(ap, f);
            vsnprintf(b, sizeof b, f, ap);
            va_end(ap);
            return b;
        }

        // suffix_string() De utils.cpp, El Del bestDiff, Tal Cual
        std::string suffixString(double val)
        {
            const double kilo = 1e3, mega = 1e6, giga = 1e9, tera = 1e12,
                         peta = 1e15, exa = 1e18, minDiff = 0.001;
            char suffix[2] = {0, 0};
            double dval;
            if (val >= exa)
            {
                val /= peta;
                dval = val / kilo;
                suffix[0] = 'E';
                if (dval > 999.99)
                    dval = 999.99;
            }
            else if (val >= peta)
            {
                val /= tera;
                dval = val / kilo;
                suffix[0] = 'P';
            }
            else if (val >= tera)
            {
                val /= giga;
                dval = val / kilo;
                suffix[0] = 'T';
            }
            else if (val >= giga)
            {
                val /= mega;
                dval = val / kilo;
                suffix[0] = 'G';
            }
            else if (val >= mega)
            {
                val /= kilo;
                dval = val / kilo;
                suffix[0] = 'M';
            }
            else if (val >= kilo)
            {
                dval = val / kilo;
                suffix[0] = 'K';
            }
            else
            {
                dval = val;
                if (dval < minDiff)
                    dval = 0.0;
            }
            int frac = 3;
            if (suffix[0])
            {
                if (dval > 99.999)
                    frac = 1;
                else if (dval > 9.999)
                    frac = 2;
            }
            else
            {
                if (dval > 99.999)
                    frac = 2;
                else if (dval > 9.999)
                    frac = 3;
                else
                    frac = 4;
            }
            return fmt("%.*f%s", frac, dval, suffix);
        }

        // Tiempo Minando: "0d 01:23:45". En Mi Firmware La "d" Iba Impresa En La
        // Imagen MinerScreen. En PC La Pongo En El Texto Y Borro La Impresa,
        // Que Si No Salen Dos.
        std::string timeMining(ScreenContext &c)
        {
            int64_t tm = nowEpoch() - c.stats.startEpoch.load();
            if (tm < 0)
                tm = 0;
            int secs = int(tm % 60);
            tm /= 60;
            int mins = int(tm % 60);
            tm /= 60;
            int hours = int(tm % 24);
            int days = int(tm / 24);
            return fmt("%dd %02d:%02d:%02d", days, hours, mins, secs);
        }

        // Borra La "d" Impresa En MinerScreen ( x=212..218, Y=111..119 ). Solo Sus
        // Pixeles Claros ( Suma RGB > 120; El Fondo Suma <= 100 ), Interpolando
        // Entre El Fondo De Izquierda Y Derecha, Como fixPrintedUnit.
        void tapaDImpresa(ScreenContext &c)
        {
            const int x = 210, y = 109, w = 11, h = 13, MARGEN = 8;
            auto suma = [](uint32_t p)
            {
                return int((p >> 16) & 0xFF) + int((p >> 8) & 0xFF) + int(p & 0xFF);
            };
            for (int yy = y; yy < y + h; yy++)
            {
                uint32_t fila[w + 2 * MARGEN];
                for (int i = 0; i < w + 2 * MARGEN; i++)
                    fila[i] = c.gfx.getPixel(x - MARGEN + i, yy);
                for (int i = MARGEN; i < MARGEN + w; i++)
                {
                    if (suma(fila[i]) <= 120)
                        continue; // Esto Es Fondo: No Tocar
                    int l = i - 1;
                    while (l >= 0 && suma(fila[l]) > 120)
                        l--;
                    int r = i + 1;
                    while (r < w + 2 * MARGEN && suma(fila[r]) > 120)
                        r++;
                    Color p = palette::BLACK;
                    if (l >= 0 && r < w + 2 * MARGEN)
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
                    else if (l >= 0 || r < w + 2 * MARGEN)
                    {
                        uint32_t q = fila[l >= 0 ? l : r];
                        p = col(uint8_t(q >> 16), uint8_t(q >> 8), uint8_t(q));
                    }
                    c.gfx.pixel(x - MARGEN + i, yy, p);
                }
            }
        }

        bool esBisiesto(int anio)
        {
            return (anio % 4 == 0 && anio % 100 != 0) || (anio % 400 == 0);
        }

        void barra(ScreenContext &c, int x0, int x1, int y, long pintada, int semilla)
        {
            int total = x1 - x0;
            if (pintada < 0)
                pintada = 0;
            if (pintada > total)
                pintada = total;
            int p = int(pintada);
            c.gfx.fillRect(x0, y - 1, p + 1, 1, c565(C_DARKGREY));
            c.gfx.fillRect(x0, y, p + 1, 1, c565(colorAzar(semilla)));
            c.gfx.fillRect(x0, y + 1, p + 1, 1, c565(C_DARKGREY));
            if (p < total)
                c.gfx.fillRect(x0 + p + 1, y - 1, total - p, 3, c565(C_DARKGREY));
        }

        void barraGruesa(ScreenContext &c, int x0, int x1, int y, long pintada, int semilla)
        {
            int total = x1 - x0;
            if (pintada < 0)
                pintada = 0;
            if (pintada > total)
                pintada = total;
            int p = int(pintada);
            if (p > 0)
                c.gfx.fillRect(x0, y - 1, p, 4, c565(colorAzar(semilla)));
            c.gfx.fillRect(x0 + p, y - 1, total + 1 - p, 4, c565(C_DARKGREY));
        }

        void m8Barra3(ScreenContext &c, int x, int y, int total, int llena, uint16_t color)
        {
            if (llena < 0)
                llena = 0;
            if (llena > total)
                llena = total;
            c.gfx.fillRect(x, y - 1, total + 1, 1, c565(C_DARKGREY));
            c.gfx.fillRect(x, y + 1, total + 1, 1, c565(C_DARKGREY));
            c.gfx.fillRect(x, y, llena + 1, 1, c565(color));
            if (total - llena > 0)
                c.gfx.fillRect(x + llena + 1, y, total - llena, 1, c565(C_DARKGREY));
        }
        void m8BarraR(ScreenContext &c, int x, int y, int w, int h, int llena, uint16_t color)
        {
            if (llena < 0)
                llena = 0;
            if (llena > w)
                llena = w;
            if (llena > 0)
                c.gfx.fillRect(x, y, llena, h, c565(color));
            if (w - llena > 0)
                c.gfx.fillRect(x + llena, y, w - llena, h, c565(C_DARKGREY));
        }

        uint16_t mezcla565(uint16_t a, uint16_t b, int t)
        { // T=0 Sale A, T=255 Sale B
            int ra = (a >> 11) & 31, ga = (a >> 5) & 63, ba = a & 31;
            int rb = (b >> 11) & 31, gb = (b >> 5) & 63, bb = b & 31;
            int r = ra + ((rb - ra) * t) / 255;
            int g = ga + ((gb - ga) * t) / 255;
            int bl = ba + ((bb - ba) * t) / 255;
            return uint16_t((r << 11) | (g << 5) | bl);
        }

        // Preciob(): "%D$", O "---$" Si Aun No Hay Precio Que Poner
        std::string precioBtc(ScreenContext &c)
        {
            double p;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                p = c.data.btcUsd;
            }
            if (p <= 0)
                return "---$";
            return fmt("%d$", int(p));
        }
        // Alturabloque: La Altura, O "---" Mientras No Se Sabe
        std::string alturaBloque(ScreenContext &c)
        {
            int64_t h;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                h = c.data.blockHeight;
            }
            if (h <= 0)
                return "---";
            return fmt("%lld", (long long)h);
        }

        // Escala Fija 0..500 MH/s En Barras, Graficas Y Aguja. Si La Escala Se
        // Mueve, No Hay Quien Compare Nada. Si Pasa De 500, Barra A Tope Y El
        // Numero Pone El Hashrate Real.
        double hashFrac500(ScreenContext &c)
        {
            return std::clamp(c.stats.hashrate.load() / 500000000.0, 0.0, 1.0);
        }

        // RAM Libre De Windows, En El Hueco Del Heap Del ESP32 ( P1 ). La Deja
        // NetDataService En AppState::ramLibreMB Cada ~10 s. Si Vale 0 O No Hay
        // State, La Leo Con leerRamLibreMB() Y Listo.
        std::string ramLibreTxt(ScreenContext &c)
        {
            uint64_t mb = c.state ? c.state->ramLibreMB.load() : 0;
            if (mb == 0)
                mb = leerRamLibreMB();
            if (mb == 0)
                return "RAM libre ---";
            return mb >= 1024 ? fmt("RAM libre %.1fGB", mb / 1024.0)
                              : fmt("RAM libre %lluMB", (unsigned long long)mb);
        }

        // ============================ M8AX - PANTALLA 0: MINERO ============================
        void pantalla0(ScreenContext &c)
        {
            if (c.cfg.walletIsExample())
            {
                // Sin Configurar No Pinto Sobre La Imagen Setup, Que No Se Leia. Fondo
                // Negro Y Aviso Claro: Editar config.ini.
                c.gfx.fillRect(0, 0, FB_W, FB_H, palette::BLACK);
                c.gfx.text(160, 40, "WALLET SIN CONFIGURAR", 24, c565(C_YELLOW), 1);
                c.gfx.text(160, 85, "Toca El Botón Config", 16, palette::WHITE, 1);
                c.gfx.text(160, 107, "Y Pon Tu Wallet", 16, palette::WHITE, 1);
                c.gfx.text(160, 132, "O Edita El config.ini", 16, palette::WHITE, 1);
                c.gfx.text(160, 165, "Sin Tu Wallet No Se Mina Para Ti.", 16, palette::WHITE, 1);
                return;
            }
            std::tm ti = scr::localNow();
            int anio = ti.tm_year + 1900, horita = ti.tm_hour,
                minutitos = ti.tm_min, segundos = ti.tm_sec;
            int diaSemana = ti.tm_wday == 0 ? 7 : ti.tm_wday;
            int segundosDelDia = horita * 3600 + minutitos * 60 + segundos;
            uint32_t segundosDelAno = uint32_t(ti.tm_yday) * 86400 + segundosDelDia;
            uint32_t segundosTotalesDelAno = esBisiesto(anio) ? 366 * 86400 : 365 * 86400;

            drawImage(c.gfx, Img::Miner, 0, 0);
            scr::bottomBar(c);

            // Campo( F_MINER, x, Y, W, H, Txt, Tam, Col, Modo )
            uint64_t totalHashes = c.stats.totalHashes.load();
            c.gfx.text(190 + 84 - 1, 143, fmt("%llu", (unsigned long long)(totalHashes / 1000000)),
                       14, c565(C_BLACK), 2);
            c.gfx.text(188, 21, fmt("%llu", (unsigned long long)c.stats.templates.load()),
                       16, c565(0xDEDB));
            c.gfx.text(188, 48, suffixString(c.stats.bestDifficulty.load()), 16, c565(0xDEDB));
            // completedShares (188,74) Izq Tam18 0xDEDB: 32-Bit Shares
            // Aceptados, Como En Mi Firmware, No Los Shares De Pool Enviados,
            // Que Esos Son Otra Cuenta
            c.gfx.text(188, 74, fmt("%llu", (unsigned long long)c.stats.shares32bit.load()),
                       18, c565(0xDEDB));
            // timeMining Der Tam12 0xDEDB, A La Altura Del Reloj Impreso. Con Segoe,
            // Tam12 En Y=106 Deja El Glifo En Y=111..119, Como El Icono Y La "d"
            // ( Y=109..119 ). Formato "0d 01:23:45", Derecha En x=310. Empieza Hacia
            // x=245, Asi Que x=170..240, Y=105..120 Queda Libre Para Los LEDs.
            tapaDImpresa(c); // La "d" Ya Va En El Texto, Fuera La Impresa
            c.gfx.text(190 + 121 - 1, 106, timeMining(c), 12, c565(0xDEDB), 2);
            // Valids Cen Tam24, 0xF00F Si Es 0 Y Verde Si Hay Bloque. Centrado Debajo
            // De "VALID BLOCKS": El Rectangulo De Puntos De MinerScreen Es
            // x=268..312, Centro x=290.
            uint64_t valids = c.stats.valids.load();
            c.gfx.text(290, 56, fmt("%llu", (unsigned long long)valids), 24,
                       c565(valids == 0 ? 0xF00F : C_GREEN), 1);
            // Cabecera (190,1,98,20): Dia + Hora HH:MM. En PC No Hay Temp De CPU,
            // Asi Que Pongo Lun/Mar/Mie/Jue/Vie/Sab/Dom En Vez De "---".
            static const char *const DIA_SEM[7] = {"Dom", "Lun", "Mar", "Mie",
                                                   "Jue", "Vie", "Sab"};
            // Dia De La Semana 7 px Mas A La Derecha, Que Pegado Quedaba Feo
            c.gfx.text(190 + 49 + 7, 1, DIA_SEM[ti.tm_wday], 10, c565(C_BLACK), 2);
            c.gfx.text(190 + 96, 1, fmt("%02d:%02d", horita, minutitos), 10, c565(C_BLACK), 2);
            c.gfx.text(0 + 122 - 1, 116, scr::hashOrig(c), 30, c565(C_BLACK), 2);
            // El KH/s Impreso En MinerScreen: Glifo x=135..161, Y=145..153.
            // Hay Que Taparlo Bien, Que En El PC Ya No Son KH/s
            scr::fixPrintedUnit(c, 133, 143, 31, 13, 135, 141, col(190, 20, 55));

            // Texto Rotando En (20,105): Pool / Heap / Firma, Font1 Tam1 Y
            // Color Al Azar, Como En Mi Firmware
            {
                char txt[32];
                int xTxt;
                int ciclo = segundos % 20;
                // poolCorto: Sin Prefijos Y Maximo 15 Caracteres, Que No Cabe Mas
                const char *p = c.cfg.pool.c_str();
                static const char *const prefijos[] = {"stratum+tcp://", "pool.", "web.", "eu.", "stratum."};
                for (int i = 0; i < 5; i++)
                    if (std::strncmp(p, prefijos[i], std::strlen(prefijos[i])) == 0)
                        p += std::strlen(prefijos[i]);
                char poolCorto[16];
                std::snprintf(poolCorto, sizeof poolCorto, "%s", p);
                if (ciclo < 5 && poolCorto[0] != 0)
                {
                    std::snprintf(txt, sizeof txt, "%s", poolCorto);
                    xTxt = 69 - int(std::strlen(txt)) * 3 - 20;
                }
                else if (ciclo >= 10 && ciclo < 15)
                {
                    // Donde Mi Firmware Pone El Heap Del ESP32, En El PC Va La
                    // RAM Libre De Windows. Mismo Hueco, Otro Dato
                    std::snprintf(txt, sizeof txt, "%s", ramLibreTxt(c).c_str());
                    xTxt = 69 - int(std::strlen(txt)) * 3 - 20;
                }
                else
                {
                    std::snprintf(txt, sizeof txt, "%s",
                                  (segundos % 2 == 0) ? "- EHD-MDDD -" : "- MvIiIaX -");
                    xTxt = 33 - 20;
                }
                c.gfx.text(20 + xTxt, 105 + 2, txt, 8, c565(colorAzar(90)));
            }

            barra(c, 155, 310, 104, long(310 - 155) * segundosDelDia / 86400, 0);
            barra(c, 155, 310, 124, long(310 - 155) * segundos / 59, 1);
            barra(c, 3, 167, 161, long(167 - 3) * diaSemana / 7, 2);
            barra(c, 173, 316, 137, long((316 - 173) * hashFrac500(c)), 3);
            barra(c, 110, 212, 11, long(212 - 110) * minutitos / 59, 4);
            barra(c, 184, 316, 165,
                  long(316 - 184) * long(segundosDelAno / 60) / long(segundosTotalesDelAno / 60), 5);
        }

        // ============================ M8AX - PANTALLA 1: PRECIO BTC ============================
        void pantalla1(ScreenContext &c)
        {
            std::tm ti = scr::localNow();
            int segundosDelDia = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
            drawImage(c.gfx, Img::Price, 0, 0);
            scr::bottomBar(c);
            c.gfx.text(95, 130, scr::hashOrig(c), 23, c565(C_BLACK), 2);
            // El KH/s Impreso En priceScreen: Glifo x=102..128, Y=149..157.
            // Ojo Con El Rectangulo De Tapado, Que El De Antes Se Comia El
            // Poligono Azul De La Derecha
            scr::fixPrintedUnit(c, 100, 147, 31, 13, 102, 146, col(190, 20, 55));
            c.gfx.text(170 + 85 - 1, 139, alturaBloque(c), 18, c565(C_WHITE), 2);
            // La Fecha En Su Zona, 20 px Mas A La Izquierda ( 249 -> 229 )
            c.gfx.text(229, -2, fmt("%02d/%02d/%04d", ti.tm_mday, ti.tm_mon + 1, ti.tm_year + 1900),
                       16, c565(C_BLACK), 1);
            // Precio Y Hora FF23 Blanco, Centrados. La Zona Es Y=35..115 ( Entre La
            // Barra De Segundos Y La Del Dia ). Con Segoe, Tam32 En Y=33 Y Y=71 Deja
            // El Bloque En Y=45..105: 10 px Arriba Y 10 Abajo. Antes Iba 10 px Mas
            // Bajo Y Se Notaba.
            c.gfx.text(130, 33, precioBtc(c), 32, c565(C_WHITE));
            c.gfx.text(130, 71, fmt("%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec),
                       32, c565(C_WHITE));
            barraGruesa(c, 124, 312, 117, long(312 - 124) * segundosDelDia / 86400, 0);
            barraGruesa(c, 124, 312, 32, long(312 - 124) * ti.tm_sec / 59, 1);
        }

        // ============================ M8AX - PANTALLA 2: RELOJ MINERO ============================
        void pantalla2(ScreenContext &c)
        {
            std::tm ti = scr::localNow();
            int anio = ti.tm_year + 1900;
            int segundosDelDia = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
            uint32_t segundosDelAno = uint32_t(ti.tm_yday) * 86400 + segundosDelDia;
            uint32_t segundosTotalesDelAno = esBisiesto(anio) ? 366 * 86400 : 365 * 86400;
            drawImage(c.gfx, Img::MinerClock, 0, 0);
            scr::bottomBar(c);
            c.gfx.text(95, 130, scr::hashOrig(c), 23, c565(C_BLACK), 2);
            // El KH/s Impreso En minerClockScreen: Glifo x=102..128,
            // Y=149..157. El Rectangulo De Antes Tapaba El Poligono Amarillo
            // De La Derecha, Cuidado
            scr::fixPrintedUnit(c, 100, 147, 31, 13, 102, 146, col(150, 30, 205));
            c.gfx.text(170 + 85 - 1, 139, alturaBloque(c), 18, c565(C_BLACK), 2);
            // Precio FSSB9 Negro Centrado En La Barra Gris ( x=165..319, Centro x=242,
            // Y=0..21 ): Y=-1, 5 px Mas Abajo Que Antes, En El Centro De La Barra.
            c.gfx.text(242, -1, precioBtc(c), 16, c565(C_BLACK), 1);
            c.gfx.text(145, 36, fmt("%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec),
                       32, c565(C_WHITE));
            c.gfx.text(125, 74, fmt("%02d/%02d/%04d", ti.tm_mday, ti.tm_mon + 1, anio),
                       32, c565(C_WHITE));
            barraGruesa(c, 124, 312, 117,
                        long(312 - 124) * long(segundosDelAno / 60) / long(segundosTotalesDelAno / 60), 0);
            barraGruesa(c, 124, 312, 32, long(312 - 124) * ti.tm_sec / 59, 1);
        }

        // ============================ M8AX - PANTALLA 3: GRAFICA BTC 24H ============================
        // Las Constantes BTCG_* De Mi Firmware, Las Mismas
        constexpr int BTCG_PX = 38, BTCG_PW = 280, BTCG_PY = 22, BTCG_PH = 110;
        constexpr uint16_t BTCG_C_VERDE = 0x5FEA, BTCG_C_ROJO = 0xFA28,
                           BTCG_C_AMBAR = 0xFD20, BTCG_C_GRIDH = 0x0140,
                           BTCG_C_GRIDV = 0x0260, BTCG_C_GRIS = 0x7BEF;

        int btcgFila(double v, double lo, double hi)
        {
            int y = int(std::lround((BTCG_PH - 1) - (v - lo) / (hi - lo) * (BTCG_PH - 1)));
            return y < 0 ? 0 : (y > BTCG_PH - 1 ? BTCG_PH - 1 : y);
        }

        void pantalla3(ScreenContext &c)
        {
            std::vector<double> velas;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                velas = c.data.btcHistory24h;
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(C_BLACK));

            // Cabecera 5 px Mas Arriba, Que Quedaba Pegada A La Linea ( Y=19 ). Con
            // Segoe, Tam16 En Y=-3 Deja El Glifo En Y=3..14, Dentro De Y=0..18.
            // La Unidad Tam8 Baja Igual: Y=9 -> Y=4.
            auto cabecera = [&](const std::string &precio, uint16_t col)
            {
                c.gfx.text(4, -3, "BTC 24H", 16, c565(C_CYAN));
                c.gfx.text(316, -3, precio, 16, c565(col), 2);
                c.gfx.fillRect(0, 19, 320, 1, c565(0x0410));
                // btcgHash: El Hashrate Tras "BTC 24H" ( x=94 ), Verde Tam2
                // Con La Unidad En Tam1, Como En Mi Firmware
                std::string h = scr::hashOrig(c);
                c.gfx.text(94, -3, h, 16, c565(C_GREEN));
                c.gfx.text(94 + c.gfx.textWidth(h, 16) + 2, 4, scr::hashUnit(c), 8,
                           c565(BTCG_C_GRIS));
            };

            int n = int(velas.size());
            if (n < 2)
            {
                cabecera("---", BTCG_C_GRIS);
                // btcgMensaje: Centrado En ( 160, BTCG_PY+BTCG_PH/2 ), Tam2 Ambar
                c.gfx.text(160, BTCG_PY + BTCG_PH / 2 - 8, "SIN DATOS DE BINANCE", 16,
                           c565(BTCG_C_AMBAR), 1);
                scr::bottomBar(c);
                return;
            }

            double dmin = velas[0], dmax = velas[0];
            for (int i = 1; i < n; i++)
            {
                if (velas[i] < dmin)
                    dmin = velas[i];
                if (velas[i] > dmax)
                    dmax = velas[i];
            }
            bool sube = velas[n - 1] >= velas[0];
            double lo = dmin, hi = dmax;
            if (hi - lo < 20)
            {
                double m = (lo + hi) / 2;
                lo = m - 10;
                hi = m + 10;
            }
            double margen = (hi - lo) * 0.08;
            lo -= margen;
            hi += margen;
            if (lo < 0)
                lo = 0;
            static const double pasos[] = {10, 20, 25, 50, 100, 200, 250, 500, 1000,
                                           2000, 2500, 5000, 10000, 20000, 50000};
            double paso = 50000;
            for (double p : pasos)
                if ((hi - lo) / p <= 5)
                {
                    paso = p;
                    break;
                }
            double gv[8];
            int gy[8], ng = 0;
            for (double g = std::ceil(lo / paso) * paso; g <= hi && ng < 8; g += paso)
            {
                gv[ng] = g;
                gy[ng] = btcgFila(g, lo, hi);
                ng++;
            }
            int Y[BTCG_PW];
            for (int col = 0; col < BTCG_PW; col++)
            {
                double pos = double(col) * (n - 1) / (BTCG_PW - 1);
                int i = int(pos);
                if (i >= n - 1)
                    i = n - 2;
                double f = pos - i;
                Y[col] = btcgFila(velas[i] + (velas[i + 1] - velas[i]) * f, lo, hi);
            }
            int yUlt = btcgFila(velas[n - 1], lo, hi);

            // btcgPintaCol(), Columna A Columna, Sin Prisa Pero Sin Pausa
            const uint16_t core = sube ? BTCG_C_VERDE : BTCG_C_ROJO;
            const uint16_t A = sube ? 0x03A0 : 0x4800, B = sube ? 0x0240 : 0x3000,
                           Cc = sube ? 0x0120 : 0x1800;
            for (int col = 0; col < BTCG_PW; col++)
            {
                uint16_t px[BTCG_PH];
                const int yc = Y[col];
                for (int i = 0; i < BTCG_PH; i++)
                    px[i] = 0x0000;
                for (int i = yc; i < BTCG_PH; i++)
                    px[i] = (i - yc < 8) ? A : ((i - yc < 28) ? B : Cc);
                if ((col % 3) == 0)
                    for (int g = 0; g < ng; g++)
                        px[gy[g]] = BTCG_C_GRIDH;
                for (int k = 0; k < 4; k++) // Una Raya Cada 6 H ( 96 Velas De 15 Min )
                    if (col == (k * 24 * (BTCG_PW - 1)) / (96 - 1))
                        for (int i = 0; i < BTCG_PH; i += 3)
                            px[i] = BTCG_C_GRIDV;
                if ((col % 6) < 3)
                    px[yUlt] = mezcla565(core, 0x0000, 140);
                int y0 = yc, y1 = yc;
                if (col > 0)
                    y0 = (Y[col - 1] + yc) / 2;
                if (col < BTCG_PW - 1)
                    y1 = (yc + Y[col + 1]) / 2;
                int a = std::min(y0, y1), b = std::max(y0, y1);
                if (yc < a)
                    a = yc;
                if (yc > b)
                    b = yc;
                uint16_t brillo = mezcla565(core, 0x0000, 170);
                for (int i = a - 1; i <= b + 1; i++)
                    if (i >= 0 && i < BTCG_PH)
                        px[i] = (i >= a && i <= b) ? core : brillo;
                if (col >= BTCG_PW - 6)
                {
                    int dx = col - (BTCG_PW - 1);
                    for (int i = yUlt - 4; i <= yUlt + 4; i++)
                        if (i >= 0 && i < BTCG_PH && dx * dx + (i - yUlt) * (i - yUlt) <= 9)
                            px[i] = 0xFFFF;
                }
                for (int i = 0; i < BTCG_PH; i++)
                    c.gfx.pixel(BTCG_PX + col, BTCG_PY + i, c565(px[i]));
            }

            for (int g = 0; g < ng; g++)
                c.gfx.text(BTCG_PX - 2, BTCG_PY + gy[g] - 4,
                           fmt("%d", int(gv[g] + 0.5)), 8, c565(BTCG_C_GRIS), 2);
            const int yT = BTCG_PY + BTCG_PH + 1;
            c.gfx.text(BTCG_PX, yT, "-24h", 8, c565(BTCG_C_GRIS));
            c.gfx.text(BTCG_PX + (BTCG_PW / 2) - 12, yT, "-12h", 8, c565(BTCG_C_GRIS));
            c.gfx.text(BTCG_PX + BTCG_PW, yT, "AHORA", 8, c565(BTCG_C_GRIS), 2);

            double ult = velas[n - 1];
            cabecera(fmt("$%d", int(ult + 0.5)), core);
            double var = velas[0] > 0 ? (ult - velas[0]) * 100.0 / velas[0] : 0;
            c.gfx.text(4, 153, fmt("24H %+.2f%%", var), 16, c565(core));
            c.gfx.text(316, 153, fmt("%.1fk-%.1fk", dmin / 1000.0, dmax / 1000.0), 16,
                       c565(C_WHITE), 2);
            scr::bottomBar(c);
        }

        // ============================ M8AX - PANTALLA 4: HALVING + FUEGOS ============================
        constexpr int M45_CIELO_Y0 = 74, M45_CIELO_Y1 = 148;
        constexpr int M45_MAX_PART = 90, M45_MAX_COH = 4;
        const uint16_t M45_PAL[] = {C_RED, C_GREEN, C_YELLOW, C_CYAN, C_MAGENTA,
                                    C_ORANGE, C_WHITE, C_GOLD, C_SKYBLUE, C_PINK};
        constexpr int M45_NPAL = int(sizeof(M45_PAL) / sizeof(M45_PAL[0]));

        struct M45Part
        {
            float x = 0, y = 0, vx = 0, vy = 0;
            int vida = 0;
            uint16_t col = 0;
        };
        struct M45Cohete
        {
            float x = 0, y = 0, vy = 0;
            int objetivoY = 0;
            uint16_t col = 0;
            int forma = 0;
            bool activo = false;
        };

        uint16_t m45Fade(uint16_t col, int v)
        {
            uint16_t r = uint16_t((((col >> 11) & 31) * v) >> 8);
            uint16_t g = uint16_t((((col >> 5) & 63) * v) >> 8);
            uint16_t b = uint16_t(((col & 31) * v) >> 8);
            return uint16_t((r << 11) | (g << 5) | b);
        }

        void pantalla4(ScreenContext &c, bool entered, double dt)
        {
            static M45Part parts[M45_MAX_PART];
            static M45Cohete cohs[M45_MAX_COH];
            static std::mt19937 rng{12345};
            static uint64_t shAnt = 0, vaAnt = 0;
            static int pend = 0, pendForma = 0;
            static double ultPend = -1, proxAmbiente = 0, acum = 0;
            auto rnd = [&]()
            { return (rng() & 0xFFFF) / 65535.0f; };

            if (entered)
            {
                for (auto &p : parts)
                    p = M45Part{};
                for (auto &h : cohs)
                    h = M45Cohete{};
                pend = 0;
                acum = 0;
                ultPend = -1;
                proxAmbiente = c.timeSec;
                shAnt = c.stats.shares32bit.load();
                vaAnt = c.stats.valids.load();
                rng.seed(uint32_t(std::time(nullptr)) ^ 0x9e3779b9u);
            }

            // Eventos: Share Nuevo = 3 Cohetes. Bloque Valido = 12 Cohetes
            // Con Corazones, Que Eso Si Que Es Para Celebrarlo
            uint64_t sh = c.stats.shares32bit.load(), va = c.stats.valids.load();
            if (va != vaAnt)
            {
                vaAnt = va;
                shAnt = sh;
                pend += 12;
                pendForma = 2;
            }
            else if (sh != shAnt)
            {
                shAnt = sh;
                pend += 3;
                pendForma = 255;
            }

            auto lanzar = [&](int forma, uint16_t col)
            {
                for (auto &h : cohs)
                    if (!h.activo)
                    {
                        h.x = 40 + rnd() * 240;
                        h.y = M45_CIELO_Y1 - 6;
                        h.vy = -(1.8f + rnd() * 0.6f);
                        h.objetivoY = 104 + int(rnd() * 16);
                        h.col = col;
                        h.forma = forma;
                        h.activo = true;
                        return true;
                    }
                return false;
            };
            auto explotar = [&](float x, float y, uint16_t col, int forma)
            {
                // Al Explotar El Cohete, Un LED Al Azar 60 ms, Como En Mi Firmware
                // ( M45Paso Devuelve Exploto ). En PC El Minimo Que Se Ve Son 90 ms.
                // Esto Faltaba Y Los LEDs No Hacian Nada.
                int cual = int(rng() % 3);
                gameLedFlash(cual == 0, cual == 1, cual == 2, 60);
                int n = (forma == 0) ? 34 : 30;
                for (int k = 0; k < n; k++)
                {
                    M45Part *p = nullptr;
                    for (auto &q : parts)
                        if (q.vida == 0)
                        {
                            p = &q;
                            break;
                        }
                    if (!p)
                        return;
                    float ang = k * 6.2831853f / n, vx, vy;
                    uint16_t pc = col;
                    if (forma == 0)
                    {
                        float v = 0.4f + rnd() * 1.0f, a = rnd() * 6.2831853f;
                        vx = std::cos(a) * v;
                        vy = std::sin(a) * v;
                    }
                    else if (forma == 1)
                    {
                        vx = std::cos(ang) * 1.2f;
                        vy = std::sin(ang) * 1.2f;
                        if (k & 1)
                            pc = C_WHITE;
                    }
                    else
                    {
                        float s = std::sin(ang);
                        float hx = 16.0f * s * s * s;
                        float hy = -(13.0f * std::cos(ang) - 5.0f * std::cos(2 * ang) -
                                     2.0f * std::cos(3 * ang) - std::cos(4 * ang));
                        vx = hx * 0.07f;
                        vy = hy * 0.07f;
                    }
                    p->x = x;
                    p->y = y;
                    p->vx = vx;
                    p->vy = vy;
                    p->vida = 255;
                    p->col = pc;
                }
            };

            // Fisica A Pasos De 25 ms ( M45_FRAME_MS ), Como En Mi Firmware
            acum += dt;
            if (acum > 0.25)
                acum = 0.25;
            while (acum >= 0.025)
            {
                acum -= 0.025;
                if (pend > 0)
                {
                    if (c.timeSec - ultPend >= 0.220)
                    {
                        int f = (pendForma == 255) ? int(rng() % 3) : pendForma;
                        if (f == 2 && pendForma == 255)
                            f = 1;
                        uint16_t col = (f == 2) ? ((rng() & 1) ? C_RED : C_PINK)
                                                : M45_PAL[rng() % M45_NPAL];
                        if (lanzar(f, col))
                        {
                            pend--;
                            ultPend = c.timeSec;
                        }
                    }
                }
                else if (c.timeSec >= proxAmbiente)
                {
                    int r = int(rng() % 10);
                    int f = (r < 5) ? 0 : ((r < 8) ? 1 : 2);
                    uint16_t col = (f == 2) ? ((rng() & 1) ? C_RED : C_PINK)
                                            : M45_PAL[rng() % M45_NPAL];
                    lanzar(f, col);
                    proxAmbiente = c.timeSec + 1.2 + (rng() % 1800) / 1000.0;
                }
                for (auto &h : cohs)
                {
                    if (!h.activo)
                        continue;
                    h.y += h.vy;
                    if (h.y <= h.objetivoY)
                    {
                        explotar(h.x, h.y, h.col, h.forma);
                        h.activo = false;
                    }
                }
                for (auto &p : parts)
                {
                    if (p.vida == 0)
                        continue;
                    p.vx *= 0.96f;
                    p.vy = p.vy * 0.96f + 0.025f;
                    p.x += p.vx;
                    p.y += p.vy;
                    if (p.vida <= 3 || p.x < 0 || p.x > 317 ||
                        p.y < M45_CIELO_Y0 || p.y > M45_CIELO_Y1 - 2)
                    {
                        p.vida = 0;
                        continue;
                    }
                    p.vida -= 3;
                }
            }

            c.gfx.fillRect(0, 0, 320, 170, c565(C_BLACK));

            int64_t altura;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                altura = c.data.blockHeight;
            }
            std::string t2, t3, t4, izq;
            int px = 0;
            if (altura > 0)
            {
                const long HALVING = 210000L;
                long hechos = long(altura % HALVING);
                long faltan = HALVING - hechos;
                long dias = faltan / 144;
                float pct = hechos * 100.0f / HALVING;
                int epocas = int(altura / HALVING);
                float premio = 50.0f;
                for (int i = 0; i < epocas && i < 33; i++)
                    premio /= 2;
                std::time_t est = std::time(nullptr) + std::time_t(faltan) * 600;
                std::tm th{};
#ifdef _WIN32
                localtime_s(&th, &est);
#else
                localtime_r(&est, &th);
#endif
                t2 = fmt("Bloque %lld", (long long)altura);
                t3 = fmt("Faltan %ld Bloques - %ld Dias", faltan, dias);
                t4 = fmt("Halving: %02d/%02d/%04d | %g > %g BTC", th.tm_mday,
                         th.tm_mon + 1, th.tm_year + 1900, premio, premio / 2);
                izq = fmt("HALVING %.1f%%", pct);
                px = int(pct * 310.0f / 100.0f);
            }
            else
            {
                t2 = "Bloque ---";
                t3 = "Esperando La Altura De Bloque...";
                t4 = " ";
                izq = "HALVING --";
            }
            c.gfx.text(160, 2, "HALVING BITCOIN", 16, c565(C_GOLD), 1);
            c.gfx.text(160, 21, t2, 16, c565(C_WHITE), 1);
            c.gfx.text(160, 39, t3, 8, c565(C_CYAN), 1);
            c.gfx.text(160, 50, t4, 8, c565(C_ORANGE), 1);
            if (px < 0)
                px = 0;
            if (px > 310)
                px = 310;
            c.gfx.rect(4, 60, 312, 9, c565(C_WHITE));
            if (px > 0)
                c.gfx.fillRect(5, 61, px, 7, c565(C_GOLD));
            c.gfx.fillRect(5 + px, 61, 310 - px, 7, c565(C_DARKGREY));
            c.gfx.text(4, 153, izq, 16, c565(C_WHITE));
            c.gfx.text(316, 153, scr::hashOrig(c) + " " + scr::hashUnit(c), 16,
                       c565(C_WHITE), 2);

            for (auto &h : cohs)
                if (h.activo)
                {
                    c.gfx.fillRect(int(h.x), int(h.y), 2, 3, c565(C_WHITE));
                    c.gfx.fillRect(int(h.x), int(h.y) + 4, 2, 2, c565(m45Fade(h.col, 140)));
                }
            for (auto &p : parts)
                if (p.vida > 0)
                {
                    uint16_t col = m45Fade(p.col, p.vida);
                    if (p.vida > 110)
                        c.gfx.fillRect(int(p.x), int(p.y), 2, 2, c565(col));
                    else
                        c.gfx.pixel(int(p.x), int(p.y), c565(col));
                }
            scr::bottomBar(c);
        }

        // ============================ M8AX - LUNA Y SOL (Meeus, Del Firmware) ============================
        constexpr double DEG2RAD = 3.14159265358979323846 / 180.0;
        struct M8AXTermLR
        {
            int8_t d, m, mp, f;
            int32_t l; // En 0,000001 Grados, Asi De Fino Va Meeus
            int32_t r; // En 0,001 Km
        };
        static const M8AXTermLR M8AX_LR[60] = {
            {0, 0, 1, 0, 6288774, -20905355}, {2, 0, -1, 0, 1274027, -3699111}, {2, 0, 0, 0, 658314, -2955968}, {0, 0, 2, 0, 213618, -569925}, {0, 1, 0, 0, -185116, 48888}, {0, 0, 0, 2, -114332, -3149}, {2, 0, -2, 0, 58793, 246158}, {2, -1, -1, 0, 57066, -152138}, {2, 0, 1, 0, 53322, -170733}, {2, -1, 0, 0, 45758, -204586}, {0, 1, -1, 0, -40923, -129620}, {1, 0, 0, 0, -34720, 108743}, {0, 1, 1, 0, -30383, 104755}, {2, 0, 0, -2, 15327, 10321}, {0, 0, 1, 2, -12528, 0}, {0, 0, 1, -2, 10980, 79661}, {4, 0, -1, 0, 10675, -34782}, {0, 0, 3, 0, 10034, -23210}, {4, 0, -2, 0, 8548, -21636}, {2, 1, -1, 0, -7888, 24208}, {2, 1, 0, 0, -6766, 30824}, {1, 0, -1, 0, -5163, -8379}, {1, 1, 0, 0, 4987, -16675}, {2, -1, 1, 0, 4036, -12831}, {2, 0, 2, 0, 3994, -10445}, {4, 0, 0, 0, 3861, -11650}, {2, 0, -3, 0, 3665, 14403}, {0, 1, -2, 0, -2689, -7003}, {2, 0, -1, 2, -2602, 0}, {2, -1, -2, 0, 2390, 10056}, {1, 0, 1, 0, -2348, 6322}, {2, -2, 0, 0, 2236, -9884}, {0, 1, 2, 0, -2120, 5751}, {0, 2, 0, 0, -2069, 0}, {2, -2, -1, 0, 2048, -4950}, {2, 0, 1, -2, -1773, 4130}, {2, 0, 0, 2, -1595, 0}, {4, -1, -1, 0, 1215, -3958}, {0, 0, 2, 2, -1110, 0}, {3, 0, -1, 0, -892, 3258}, {2, 1, 1, 0, -810, 2616}, {4, -1, -2, 0, 759, -1897}, {0, 2, -1, 0, -713, -2117}, {2, 2, -1, 0, -700, 2354}, {2, 1, -2, 0, 691, 0}, {2, -1, 0, -2, 596, 0}, {4, 0, 1, 0, 549, -1423}, {0, 0, 4, 0, 537, -1117}, {4, -1, 0, 0, 520, -1571}, {1, 0, -2, 0, -487, -1739}, {2, 1, 0, -2, -399, 0}, {0, 0, 2, -2, -381, -4421}, {1, 1, 1, 0, 351, 0}, {3, 0, -2, 0, -340, 0}, {4, 0, -3, 0, 330, 0}, {2, -1, 2, 0, 327, 0}, {0, 2, 1, 0, -323, 1165}, {1, 1, -1, 0, 299, 0}, {2, 0, 3, 0, 294, 0}, {2, 0, -1, -2, 0, 8752}};
        struct M8AXTermB
        {
            int8_t d, m, mp, f;
            int32_t b; // En 0,000001 Grados
        };
        static const M8AXTermB M8AX_B[60] = {
            {0, 0, 0, 1, 5128122}, {0, 0, 1, 1, 280602}, {0, 0, 1, -1, 277693}, {2, 0, 0, -1, 173237}, {2, 0, -1, 1, 55413}, {2, 0, -1, -1, 46271}, {2, 0, 0, 1, 32573}, {0, 0, 2, 1, 17198}, {2, 0, 1, -1, 9266}, {0, 0, 2, -1, 8822}, {2, -1, 0, -1, 8216}, {2, 0, -2, -1, 4324}, {2, 0, 1, 1, 4200}, {2, 1, 0, -1, -3359}, {2, -1, -1, 1, 2463}, {2, -1, 0, 1, 2211}, {2, -1, -1, -1, 2065}, {0, 1, -1, -1, -1870}, {4, 0, -1, -1, 1828}, {0, 1, 0, 1, -1794}, {0, 0, 0, 3, -1749}, {0, 1, -1, 1, -1565}, {1, 0, 0, 1, -1491}, {0, 1, 1, 1, -1475}, {0, 1, 1, -1, -1410}, {0, 1, 0, -1, -1344}, {1, 0, 0, -1, -1335}, {0, 0, 3, 1, 1107}, {4, 0, 0, -1, 1021}, {4, 0, -1, 1, 833}, {0, 0, 1, -3, 777}, {4, 0, -2, 1, 671}, {2, 0, 0, -3, 607}, {2, 0, 2, -1, 596}, {2, -1, 1, -1, 491}, {2, 0, -2, 1, -451}, {0, 0, 3, -1, 439}, {2, 0, 2, 1, 422}, {2, 0, -3, -1, 421}, {2, 1, -1, 1, -366}, {2, 1, 0, 1, -351}, {4, 0, 0, 1, 331}, {2, -1, 1, 1, 315}, {2, -2, 0, -1, 302}, {0, 0, 1, 3, -283}, {2, 1, 1, -1, -229}, {1, 1, 0, -1, 223}, {1, 1, 0, 1, 223}, {0, 1, -2, -1, -220}, {2, 1, -1, -1, -220}, {1, 0, 1, 1, -185}, {2, -1, -2, -1, 181}, {0, 1, 2, 1, -177}, {4, 0, -2, -1, 176}, {4, -1, -1, -1, 166}, {1, 0, 1, -1, -164}, {4, 0, 1, -1, 132}, {1, 0, -1, -1, -119}, {4, -1, 0, -1, 115}, {2, -2, 0, 1, 107}};

        // M8AX - Luna: Longitud ( Grados, Equinoccio Medio De La Fecha ),
        // Latitud ( Grados ) Y Distancia ( Km ) Para Un Instante Dado.
        // Meeus Manda, Yo Solo Copio Sus Numeros.

        void lunaPos(double jde, double &lon, double &lat, double &dist)
        {
            const double T = (jde - 2451545.0) / 36525.0;
            const double Lp = 218.3164477 + (481267.88123421 + (-0.0015786 + (1.0 / 538841.0 - T / 65194000.0) * T) * T) * T;
            const double D = 297.8501921 + (445267.1114034 + (-0.0018819 + (1.0 / 545868.0 - T / 113065000.0) * T) * T) * T;
            const double M = 357.5291092 + (35999.0502909 + (-0.0001536 + T / 24490000.0) * T) * T;
            const double Mp = 134.9633964 + (477198.8675055 + (0.0087414 + (1.0 / 69699.9 + T / 14712000.0) * T) * T) * T;
            const double F = 93.2720950 + (483202.0175233 + (-0.0036539 + (-1.0 / 3526000.0 + T / 863310000.0) * T) * T) * T;
            const double A1 = std::fmod(119.75 + 131.849 * T, 360.0) * DEG2RAD;
            const double A2 = std::fmod(53.09 + 479264.290 * T, 360.0) * DEG2RAD;
            const double A3 = std::fmod(313.45 + 481266.484 * T, 360.0) * DEG2RAD;
            const double E = 1.0 + (-0.002516 - 0.0000074 * T) * T;
            const double E2 = E * E;
            const double Lr = std::fmod(Lp, 360.0) * DEG2RAD;
            const double Dr = std::fmod(D, 360.0) * DEG2RAD;
            const double Mr = std::fmod(M, 360.0) * DEG2RAD;
            const double Mpr = std::fmod(Mp, 360.0) * DEG2RAD;
            const double Fr = std::fmod(F, 360.0) * DEG2RAD;
            double sl = 0.0, sr = 0.0, sb = 0.0;
            for (int i = 0; i < 60; i++)
            {
                const M8AXTermLR &t = M8AX_LR[i];
                const double arg = t.d * Dr + t.m * Mr + t.mp * Mpr + t.f * Fr;
                const double fe = (t.m == 0) ? 1.0 : ((t.m == 1 || t.m == -1) ? E : E2);
                sl += t.l * fe * std::sin(arg);
                sr += t.r * fe * std::cos(arg);
            }
            for (int i = 0; i < 60; i++)
            {
                const M8AXTermB &t = M8AX_B[i];
                const double arg = t.d * Dr + t.m * Mr + t.mp * Mpr + t.f * Fr;
                const double fe = (t.m == 0) ? 1.0 : ((t.m == 1 || t.m == -1) ? E : E2);
                sb += t.b * fe * std::sin(arg);
            }
            sl += 3958.0 * std::sin(A1) + 1962.0 * std::sin(Lr - Fr) + 318.0 * std::sin(A2);
            sb += -2235.0 * std::sin(Lr) + 382.0 * std::sin(A3) + 175.0 * std::sin(A1 - Fr) +
                  175.0 * std::sin(A1 + Fr) + 127.0 * std::sin(Lr - Mpr) - 115.0 * std::sin(Lr + Mpr);
            lon = std::fmod(Lp + sl / 1000000.0, 360.0);
            if (lon < 0)
                lon += 360.0;
            lat = sb / 1000000.0;
            dist = 385000.56 + sr / 1000.0;
        }

        void solPos(double jde, double &lon, double &distUA)
        {
            const double T = (jde - 2451545.0) / 36525.0;
            const double L0 = std::fmod(280.46646 + T * (36000.76983 + T * 0.0003032), 360.0);
            const double M = 357.52911 + T * (35999.05029 - 0.0001537 * T);
            const double e = 0.016708634 - T * (0.000042037 + 0.0000001267 * T);
            const double Mr = std::fmod(M, 360.0) * DEG2RAD;
            const double C = (1.914602 - T * (0.004817 + 0.000014 * T)) * std::sin(Mr) +
                             (0.019993 - 0.000101 * T) * std::sin(2.0 * Mr) +
                             0.000289 * std::sin(3.0 * Mr);
            lon = std::fmod(L0 + C, 360.0);
            if (lon < 0)
                lon += 360.0;
            distUA = 1.000001018 * (1.0 - e * e) / (1.0 + e * std::cos(Mr + C * DEG2RAD));
        }

        double jdeUtc(double utc)
        {
            const double jd = utc / 86400.0 + 2440587.5;
            const double y = 2000.0 + (jd - 2451545.0) / 365.2425;
            double dT;
            if (y < 2050.0)
            {
                const double t = y - 2000.0;
                dT = 62.92 + 0.32217 * t + 0.005589 * t * t;
            }
            else
            {
                const double u = (y - 1820.0) / 100.0;
                dT = -20.0 + 32.0 * u * u - (y < 2150.0 ? 0.5628 * (2150.0 - y) : 0.0);
            }
            return jd + dT / 86400.0;
        }

        // percentLit De 0 A 1 Y Elongacion En Grados ( M8axFaseLunaJDE )
        void faseLunaJDE(double jde, double &elong, double &percentLit)
        {
            double lm, bm, dm, ls, R;
            lunaPos(jde, lm, bm, dm);
            solPos(jde, ls, R);
            ls -= 0.0056916 / R;
            double dl = std::fmod(lm - ls, 360.0);
            if (dl < 0)
                dl += 360.0;
            double cpsi = std::cos(bm * DEG2RAD) * std::cos(dl * DEG2RAD);
            if (cpsi > 1.0)
                cpsi = 1.0;
            if (cpsi < -1.0)
                cpsi = -1.0;
            const double psi = std::acos(cpsi);
            const double Rkm = 149597870.7 * R;
            const double i = std::atan2(Rkm * std::sin(psi), dm - Rkm * cpsi);
            elong = dl;
            percentLit = (1.0 + std::cos(i)) / 2.0;
        }

        // wxAscii(): UTF-8 A ASCII En Mayusculas, Que La Fuente No Tiene
        // Acentos Y Saldrian Cosas Raras
        std::string wxAscii(const std::string &src)
        {
            static const char up[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs";
            static const char lo[] = "aaaaaaaceeeeiiiidnooooo/ouuuuyty";
            std::string dst;
            for (size_t i = 0; i < src.size(); i++)
            {
                uint8_t ch = uint8_t(src[i]);
                if (ch == 0xC3 && i + 1 < src.size())
                {
                    uint8_t d = uint8_t(src[++i]);
                    ch = (d >= 0x80 && d <= 0x9F) ? uint8_t(up[d - 0x80])
                                                  : ((d >= 0xA0 && d <= 0xBF) ? uint8_t(lo[d - 0xA0]) : uint8_t('?'));
                }
                else if (ch >= 0x80)
                    continue;
                dst += char(std::toupper(ch));
            }
            return dst;
        }

        // ============================ M8AX - PANTALLA 5: TIEMPO ============================
        int wxKind(int code)
        {
            if (code == 0)
                return 0;
            if (code <= 2)
                return 1;
            if (code == 3)
                return 2;
            if (code == 45 || code == 48)
                return 3;
            if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82))
                return 4;
            if ((code >= 71 && code <= 77) || code == 85 || code == 86)
                return 5;
            if (code >= 95)
                return 6;
            return 2;
        }
        const char *wxTxt(int code)
        {
            switch (code)
            {
            case 0:
                return "DESPEJADO";
            case 1:
                return "POCO NUBOSO";
            case 2:
                return "PARC. NUBOSO";
            case 3:
                return "NUBLADO";
            case 45:
            case 48:
                return "NIEBLA";
            case 51:
            case 53:
            case 55:
                return "LLOVIZNA";
            case 56:
            case 57:
                return "LLOV. HELADA";
            case 61:
                return "LLUVIA DEBIL";
            case 63:
                return "LLUVIA";
            case 65:
                return "LLUVIA FUERTE";
            case 66:
            case 67:
                return "LLUVIA HELADA";
            case 71:
                return "NIEVE DEBIL";
            case 73:
                return "NIEVE";
            case 75:
                return "NIEVE FUERTE";
            case 77:
                return "GRANIZO FINO";
            case 80:
                return "CHUBASCOS";
            case 81:
            case 82:
                return "CHUBASC FUERT";
            case 85:
            case 86:
                return "CHUBASC NIEVE";
            case 95:
                return "TORMENTA";
            case 96:
            case 99:
                return "TORM+GRANIZO";
            }
            return "---";
        }
        void wxNube(ScreenContext &c, int x, int y, uint16_t col)
        {
            c.gfx.fillCircle(x + 14, y + 30, 8, c565(col));
            c.gfx.fillCircle(x + 25, y + 24, 11, c565(col));
            c.gfx.fillCircle(x + 36, y + 31, 7, c565(col));
            c.gfx.fillRect(x + 14, y + 31, 22, 8, c565(col));
        }
        void wxIcono(ScreenContext &c, int x, int y, int kind, bool dia)
        {
            c.gfx.fillRect(x, y, 50, 48, c565(C_BLACK));
            switch (kind)
            {
            case 0:
                if (dia)
                {
                    c.gfx.fillCircle(x + 24, y + 24, 10, c565(C_YELLOW));
                    for (int k = 0; k < 8; k++)
                    {
                        float a = k * 0.785398f;
                        c.gfx.line(x + 24 + int(15 * std::cos(a)), y + 24 + int(15 * std::sin(a)),
                                   x + 24 + int(21 * std::cos(a)), y + 24 + int(21 * std::sin(a)),
                                   c565(C_YELLOW));
                    }
                }
                else
                {
                    c.gfx.fillCircle(x + 24, y + 24, 13, c565(C_LIGHTGREY));
                    c.gfx.fillCircle(x + 31, y + 18, 11, c565(C_BLACK));
                }
                break;
            case 1:
                if (dia)
                    c.gfx.fillCircle(x + 17, y + 15, 9, c565(C_YELLOW));
                else
                {
                    c.gfx.fillCircle(x + 17, y + 15, 9, c565(C_LIGHTGREY));
                    c.gfx.fillCircle(x + 22, y + 11, 8, c565(C_BLACK));
                }
                wxNube(c, x + 4, y + 8, C_WHITE);
                break;
            case 2:
                wxNube(c, x, y + 4, C_LIGHTGREY);
                break;
            case 3:
                wxNube(c, x, y - 4, C_LIGHTGREY);
                for (int i = 0; i < 3; i++)
                    c.gfx.fillRect(x + 6 + (i % 2) * 4, y + 36 + i * 4, 32, 1, c565(C_LIGHTGREY));
                break;
            case 4:
                wxNube(c, x, y - 4, C_LIGHTGREY);
                for (int i = 0; i < 3; i++)
                    c.gfx.line(x + 15 + i * 10, y + 37, x + 12 + i * 10, y + 46, c565(C_CYAN));
                break;
            case 5:
                wxNube(c, x, y - 4, C_LIGHTGREY);
                for (int i = 0; i < 3; i++)
                    c.gfx.fillCircle(x + 14 + i * 10, y + 41 + (i % 2) * 4, 2, c565(C_WHITE));
                break;
            default:
                wxNube(c, x, y - 6, C_DARKGREY);
                c.gfx.fillTriangle(x + 28, y + 28, x + 19, y + 40, x + 26, y + 40, c565(C_YELLOW));
                c.gfx.fillTriangle(x + 26, y + 40, x + 22, y + 47, x + 32, y + 33, c565(C_YELLOW));
                break;
            }
        }
        uint16_t wxColorT(double t)
        {
            if (t < 5)
                return C_CYAN;
            if (t < 12)
                return C_SKYBLUE;
            if (t < 20)
                return C_GREENYELLOW;
            if (t < 28)
                return C_YELLOW;
            if (t < 35)
                return C_ORANGE;
            return C_RED;
        }
        const char *wxFase(double p, bool crece)
        {
            if (p < 2.0)
                return "NUEVA";
            if (p >= 98.0)
                return "LLENA";
            if (p >= 45.0 && p <= 55.0)
                return crece ? "CUARTO CREC." : "CUARTO MENG.";
            if (p < 45.0)
                return crece ? "CRECIENTE" : "MENGUANTE";
            return crece ? "GIB.CRECIENTE" : "GIB.MENGUANTE";
        }

        void pantalla5(ScreenContext &c)
        {
            // Copia De Los Datos Bajo Mutex, Que Luego Vienen Los Sustos
            std::string city, sunrise, sunset;
            std::vector<std::string> forecast;
            double temp, hum, pres, wind, uv;
            double sens, nubes, vientoDir, racha, lluviaMm;
            int code;
            bool ok, online;
            int64_t wxEpoch = 0;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                city = c.data.city;
                sunrise = c.data.sunrise;
                sunset = c.data.sunset;
                forecast = c.data.forecast;
                temp = c.data.temperature;
                hum = c.data.humidity;
                pres = c.data.pressure;
                wind = c.data.wind;
                uv = c.data.uv;
                sens = c.data.apparentTemperature;
                nubes = c.data.cloudCover;
                vientoDir = c.data.windDirection;
                racha = c.data.windGusts;
                lluviaMm = c.data.precipitation;
                code = c.data.weatherCode;
                ok = c.data.weatherOk;
                online = c.data.online;
                wxEpoch = c.data.weatherUpdatedEpoch;
            }
            std::tm ti = scr::localNow();

            c.gfx.fillRect(0, 0, 320, 170, c565(C_BLACK));
            c.gfx.fillRect(0, 17, 320, 1, c565(C_DARKGREY));
            c.gfx.fillRect(0, 155, 320, 1, c565(C_DARKGREY));
            c.gfx.fillRect(162, 18, 1, 137, c565(C_DARKGREY));

            // La Localidad En Grande ( Tam20, Y=-6, Glifo ~Y=1..15 En Y=0..17 ).
            // Luego Sol, antiguedad/open-Meteo Y La Hora Hasta Arriba ( Y=-4 ).
            std::string ciudad = ok ? wxAscii(city) : "BUSCANDO...";
            c.gfx.textFit(2, -6, ciudad.substr(0, 10), 20, c565(C_YELLOW), 0, 118);
            c.gfx.text(124, 0, ok && !sunrise.empty() ? fmt("SOL^%s v%s", sunrise.c_str(), sunset.c_str()) : "SOL^--:-- v--:--",
                       8, c565(C_GOLD));
            // La Hora Real De La Ultima Actualizacion Del Tiempo, Que Quiero
            // Saber Si El Dato Es De Ahora O De Hace Tres Horas
            std::string actTxt = "ACT --:--";
            if (wxEpoch > 0)
            {
                std::time_t te = std::time_t(wxEpoch);
                std::tm ta{};
#ifdef _WIN32
                localtime_s(&ta, &te);
#else
                localtime_r(&te, &ta);
#endif
                actTxt = fmt("ACT %02d:%02d", ta.tm_hour, ta.tm_min);
            }
            c.gfx.text(126, 8, ((ti.tm_sec / 5) % 2) ? "OPEN-METEO.COM" : actTxt,
                       8, c565(C_DARKGREY));
            c.gfx.text(318, -4, fmt("%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec),
                       16, c565(C_WHITE), 2);

            if (!ok)
            {
                c.gfx.text(2, 30, online ? "SIN DATOS DEL TIEMPO" : "SIN WIFI",
                           8, c565(C_ORANGE));
            }
            else
            {
                // Dia/noche Segun La salida/puesta Del Sol, Que En El PC No
                // Viene is_day Y Hay Que Apanarse
                bool dia = true;
                if (sunrise.size() >= 5 && sunset.size() >= 5)
                {
                    char ahora[6];
                    std::snprintf(ahora, sizeof ahora, "%02d:%02d", ti.tm_hour, ti.tm_min);
                    dia = ahora >= sunrise && ahora < sunset;
                }
                wxIcono(c, 2, 18, wxKind(code), dia);
                c.gfx.text(52, 22, fmt("%.1fC", temp), 24, c565(wxColorT(temp)));
                c.gfx.text(52, 49, fmt("HUM %d%%", int(hum + 0.5)), 16, c565(C_CYAN));
                c.gfx.text(2, 66, wxTxt(code), 16, c565(C_YELLOW));

                double hr = hum > 0 ? hum : 1;
                double g = std::log(hr / 100.0) + 17.62 * temp / (243.12 + temp);
                double rocio = 243.12 * g / (17.62 - g);
                // Sensacion/nubes/racha/direccion/lluvia Ya Vienen En MarketData
                // ( apparentTemperature/cloudCover/windGusts/windDirection/precipitation,
                // -1 = Sin Dato ). Cada Trozo Sale Solo Si Hay Dato. Sin "---" Sueltos.
                c.gfx.text(2, 84,
                           sens != -1 ? fmt("SENS %.1fC  PRES %.0fhPa", sens, pres)
                                      : fmt("PRES %.0f hPa", pres),
                           8, c565(C_WHITE));
                c.gfx.text(2, 94,
                           nubes >= 0 ? fmt("ROCIO %.1fC  NUBES %.0f%%", rocio, nubes)
                                      : fmt("ROCIO %.1fC", rocio),
                           8, c565(C_WHITE));
                {
                    static const char *const rumbos[8] = {"N", "NE", "E", "SE",
                                                          "S", "SO", "O", "NO"};
                    std::string v = fmt("VIENTO %.0f", wind);
                    if (racha >= 0)
                        v += fmt(" R%.0f", racha);
                    v += " km/h";
                    if (vientoDir >= 0)
                        v += " " + std::string(rumbos[int((vientoDir + 22.5) / 45.0) % 8]);
                    c.gfx.text(2, 104, v, 8, c565(C_GREENYELLOW));
                }

                // Prevision De 3 Dias: Se Parsean Las Lineas Del Servicio PC
                // ( "Hoy      12.3 /  25.6 C   Lluvia  10%": Min / Max / Pp )
                struct DiaF
                {
                    bool hay = false;
                    int tmax = 0, tmin = 0, pp = 0;
                };
                DiaF dias[3];
                for (int i = 0; i < 3 && i < int(forecast.size()); i++)
                {
                    double mn, mx, pp;
                    const char *s = forecast[i].c_str();
                    // Saltar La Etiqueta Inicial Y Leer Los Tres Numeros
                    while (*s && !(std::isdigit((unsigned char)*s) || *s == '-'))
                        s++;
                    char *e1, *e2, *e3;
                    mn = std::strtod(s, &e1);
                    while (*e1 && !(std::isdigit((unsigned char)*e1) || *e1 == '-'))
                        e1++;
                    mx = std::strtod(e1, &e2);
                    while (*e2 && !(std::isdigit((unsigned char)*e2) || *e2 == '-'))
                        e2++;
                    pp = std::strtod(e2, &e3);
                    if (e1 != s && e2 != e1)
                    {
                        dias[i].hay = true;
                        dias[i].tmin = int(std::lround(mn));
                        dias[i].tmax = int(std::lround(mx));
                        dias[i].pp = int(std::lround(pp));
                    }
                }
                // Lluvia: Mm De La Ultima Hora + % De Hoy, Si Hay Datos. Si No, Solo El
                // UV. Nada De "LLUVIA ---Mm".
                {
                    std::string l = "LLUVIA";
                    if (lluviaMm >= 0)
                        l += fmt(" %.1fmm", lluviaMm);
                    if (dias[0].hay)
                        l += fmt(" %d%%", dias[0].pp);
                    if (lluviaMm < 0 && !dias[0].hay)
                        l.clear();
                    else
                        l += "  ";
                    l += fmt("UV %.1f", uv);
                    c.gfx.text(2, 114, l, 8, c565(uv >= 6 ? C_ORANGE : C_CYAN));
                }
                static const char *nombres[] = {"DOM", "LUN", "MAR", "MIE", "JUE", "VIE", "SAB"};
                for (int i = 0; i < 3; i++)
                {
                    if (!dias[i].hay)
                        continue;
                    const char *nom = i == 0 ? "HOY" : nombres[(ti.tm_wday + i) % 7];
                    std::string b = fmt("%s %d/%dC LL:%d%%", nom, dias[i].tmax,
                                        dias[i].tmin, dias[i].pp);
                    if (int(b.size()) * 6 > 104)
                        b = fmt("%s %d/%d %d%%", nom, dias[i].tmax, dias[i].tmin, dias[i].pp);
                    c.gfx.text(2 + i * 106, 160, b, 8,
                               c565(dias[i].pp >= 50 ? C_CYAN : C_WHITE));
                }
            }

            // La Luna ( dibujarPorcentajeLunar Con Colors[14]=0xF810 Y Fondo
            // 0x0120, Como En Mi Firmware )
            {
                double utc = double(std::time(nullptr));
                double elong, pl1, elong2, pl2;
                faseLunaJDE(jdeUtc(utc), elong, pl1);
                faseLunaJDE(jdeUtc(utc + 3600), elong2, pl2);
                double pl = pl1 * 100.0;
                bool crece = pl2 > pl1;
                const int cx = 16, cy = 139, radio = 14;
                double pct = pl < 0 ? 0 : (pl > 100 ? 100 : pl);
                int limiteX = int(cx + (pct / 100.0) * (2 * radio) - radio);
                c.gfx.fillCircle(cx, cy, radio, c565(C_TRANSPARENT));
                for (int x = -radio; x <= radio; x++)
                    for (int y = -radio; y <= radio; y++)
                        if (x * x + y * y <= radio * radio && cx + x <= limiteX)
                            c.gfx.pixel(cx + x, cy + y, c565(0xF810));
                c.gfx.text(36, 125, fmt("LUNA %s", wxFase(pl, crece)), 8, c565(C_SKYBLUE));
                c.gfx.text(36, 136, fmt("%.3f%%", pl), 16, c565(C_WHITE));
            }

            // Columna Del Minero. En PC En MH/s, Que KH/s Se Queda Corto Enseguida
            double hash = scr::khs(c);
            uint16_t chash = hashFrac500(c) > 0.9 ? C_GREEN
                                                  : (hash > 0 ? C_YELLOW : C_RED);
            std::string hashTxt = hash <= 999.99 ? fmt("%.1f", hash) : scr::hashOrig(c);
            c.gfx.textFit(166, 20, hashTxt, 24, c565(chash), 0, 100);
            c.gfx.text(318, 28, scr::hashUnit(c), 16, c565(C_WHITE), 2);

            double maxHs = std::max(c.stats.hashrateMax.load(),
                                    c.stats.hashrate.load());
            double minHs = c.stats.hashrateMin.load();
            if (minHs > c.stats.hashrate.load() && c.stats.hashrate.load() > 0)
                minHs = c.stats.hashrate.load();
            c.gfx.textFit(166, 48,
                          fmt("MAX %s  MIN %s", scr::hashShort(maxHs).c_str(),
                              minHs > 0 ? scr::hashShort(minHs).c_str() : "--"),
                          8, c565(C_WHITE), 0, 152);

            // Historial Del PC ( 1 muestra/s ): Se Toman 77 Muestras Cada 8 s,
            // Como El wxHist De Mi Firmware ( 77 x 8 s = Unos 10 Min )
            std::vector<double> hist;
            {
                std::lock_guard<std::mutex> lk(c.stats.historyMutex);
                hist = c.stats.hashrateHistory;
            }
            std::vector<double> muestras; // H/s, De La Mas Vieja A La Nueva
            for (int i = 76; i >= 0; i--)
            {
                long idx = long(hist.size()) - 1 - long(i) * 8;
                if (idx >= 0)
                    muestras.push_back(hist[size_t(idx)]);
            }
            int count = int(muestras.size());
            double lo = 0, hi = 0, avg = 0;
            if (count)
            {
                lo = hi = muestras[0];
                double s = 0;
                for (double v : muestras)
                {
                    lo = std::min(lo, v);
                    hi = std::max(hi, v);
                    s += v;
                }
                avg = s / count;
            }
            if (count)
                c.gfx.textFit(166, 58,
                              fmt("MEDIA %s (%dm)", scr::hashShort(avg).c_str(),
                                  count * 8 / 60),
                              8, c565(C_WHITE), 0, 152);
            else
                c.gfx.text(166, 58, "MEDIA --", 8, c565(C_WHITE));
            c.gfx.text(166, 68,
                       fmt("SHARES %.8s  VALIDOS %.5s",
                           fmt("%llu", (unsigned long long)c.stats.shares32bit.load()).c_str(),
                           fmt("%llu", (unsigned long long)c.stats.valids.load()).c_str()),
                       8, c565(C_CYAN));
            c.gfx.text(166, 78, fmt("MEJOR DIF %.14s", suffixString(c.stats.bestDifficulty.load()).c_str()),
                       8, c565(C_GOLD));
            {
                // Total De Hashes En La Unidad Que Toque ( KH/MH/GH/TH ), Que
                // El Numero Crece Y Hay Que Seguirle El Ritmo
                uint64_t tot = c.stats.totalHashes.load();
                const char *uni = "KH";
                uint64_t div = 1000;
                if (tot >= 1000000000000ULL)
                {
                    uni = "TH";
                    div = 1000000000000ULL;
                }
                else if (tot >= 1000000000ULL)
                {
                    uni = "GH";
                    div = 1000000000ULL;
                }
                else if (tot >= 1000000ULL)
                {
                    uni = "MH";
                    div = 1000000ULL;
                }
                c.gfx.text(166, 88,
                           fmt("TOTAL %.14s %s",
                               fmt("%llu", (unsigned long long)(tot / div)).c_str(), uni),
                           8, c565(C_WHITE));
            }
            // Sin Temperatura CPU Del ESP32 En El PC: Solo Plantillas, Y Sin
            // "---" Ocupando Sitio Para Nada
            c.gfx.text(166, 98,
                       fmt("PLANT %.6s",
                           fmt("%llu", (unsigned long long)c.stats.templates.load()).c_str()),
                       8, c565(C_ORANGE));
            c.gfx.text(166, 108, fmt("TIEMPO %.16s", timeMining(c).c_str()), 8,
                       c565(C_GREENYELLOW));
            if (count)
                c.gfx.textFit(166, 118,
                              fmt("ULT %dm ^%s v%s", (count * 8 + 59) / 60,
                                  scr::hashShort(hi).c_str(),
                                  scr::hashShort(lo).c_str()),
                              8, c565(C_SKYBLUE), 0, 152);
            else
                c.gfx.text(166, 118, "RECOGIENDO HASHRATE...", 8, c565(C_SKYBLUE));
            if (count)
            {
                // Barras Con Escala Fija 0..500 MH/s. Antes Subia Y Bajaba Con Las
                // Muestras Y Mareaba.
                double full = 500000000.0;
                for (int i = 0; i < count; i++)
                {
                    double v = muestras[i];
                    double frac = std::clamp(v / full, 0.0, 1.0);
                    int h = 2 + int(frac * 22);
                    int x = 166 + (77 - count + i) * 2;
                    uint16_t col = (i == count - 1) ? C_WHITE : (v >= avg ? C_GREEN : C_YELLOW);
                    c.gfx.fillRect(x, 154 - h, 2, h, c565(col));
                }
            }
            scr::bottomBar(c);
        }

        // ============================ M8AX - PANTALLA 6: ASTRONOMIA ============================
        constexpr int AST_R = 44, AST_CX = 55, AST_CY = 70;

        void astEcl2Eq(double lon, double lat, double jde, double &ra, double &dec)
        {
            const double T = (jde - 2451545.0) / 36525.0;
            const double eps = (23.439291 - 0.0130042 * T) * DEG2RAD;
            const double l = lon * DEG2RAD, b = lat * DEG2RAD;
            ra = std::atan2(std::sin(l) * std::cos(eps) - std::tan(b) * std::sin(eps),
                            std::cos(l)) /
                 DEG2RAD;
            if (ra < 0)
                ra += 360.0;
            dec = std::asin(std::sin(b) * std::cos(eps) +
                            std::cos(b) * std::sin(eps) * std::sin(l)) /
                  DEG2RAD;
        }

        double astElong(double jde)
        {
            double lm, bm, dm, ls, R;
            lunaPos(jde, lm, bm, dm);
            solPos(jde, ls, R);
            ls -= 0.0056916 / R;
            double d = std::fmod(lm - ls, 360.0);
            if (d < 0)
                d += 360.0;
            return d;
        }
        double astFaseT(double t, double objetivo)
        {
            for (int i = 0; i < 8; i++)
            {
                double e = astElong(jdeUtc(t)) - objetivo;
                while (e > 180.0)
                    e -= 360.0;
                while (e < -180.0)
                    e += 360.0;
                t -= e / 12.1907 * 86400.0;
            }
            return t;
        }

        // M8AX - Libracion Optica De Meeus, Capitulo 53, Mas El Angulo De
        // Posicion pa Del Eje Lunar ( Como astLibracion En Mi Firmware; El pa
        // Es El Que Orienta Los Mares, Que Si No Salen Girados )
        void astLibracion(double jde, double lon, double lat, double ra,
                          double &l, double &b, double &pa)
        {
            const double T = (jde - 2451545.0) / 36525.0;
            const double I = 1.54242 * DEG2RAD;
            const double Om = 125.0445479 - 1934.1362891 * T + 0.0020754 * T * T +
                              T * T * T / 467441.0 - T * T * T * T / 60616000.0;
            const double F = std::fmod(93.2720950 + 483202.0175233 * T - 0.0036539 * T * T -
                                           T * T * T / 3526000.0 + T * T * T * T / 863310000.0,
                                       360.0);
            const double W = (lon - Om) * DEG2RAD, be = lat * DEG2RAD;
            const double A = std::atan2(std::sin(W) * std::cos(be) * std::cos(I) -
                                            std::sin(be) * std::sin(I),
                                        std::cos(W) * std::cos(be)) /
                             DEG2RAD;
            l = std::fmod(A - F + 540.0, 360.0) - 180.0;
            double sb = -std::sin(W) * std::cos(be) * std::sin(I) - std::sin(be) * std::cos(I);
            if (sb > 1.0)
                sb = 1.0;
            if (sb < -1.0)
                sb = -1.0;
            b = std::asin(sb) / DEG2RAD;
            const double V = Om * DEG2RAD;
            const double eps = (23.439291 - 0.0130042 * T) * DEG2RAD;
            const double X = std::sin(I) * std::sin(V);
            const double Y = std::sin(I) * std::cos(V) * std::cos(eps) -
                             std::cos(I) * std::sin(eps);
            double sp = std::sqrt(X * X + Y * Y) *
                        std::cos(ra * DEG2RAD - std::atan2(X, Y)) /
                        std::cos(b * DEG2RAD);
            if (sp > 1.0)
                sp = 1.0;
            if (sp < -1.0)
                sp = -1.0;
            pa = std::asin(sp) / DEG2RAD;
        }

        // Altura/azimut Desde El Lugar ( astAltAz De Mi Firmware; Lon + Al Este )
        void astAltAz(double utc, double ra, double dec, double la, double lo,
                      double &alt, double &az)
        {
            const double jdu = utc / 86400.0 + 2440587.5;
            const double T = (jdu - 2451545.0) / 36525.0;
            double gmst = std::fmod(280.46061837 +
                                        360.98564736629 * (jdu - 2451545.0) +
                                        0.000387933 * T * T,
                                    360.0);
            if (gmst < 0)
                gmst += 360.0;
            const double H = (gmst + lo - ra) * DEG2RAD;
            const double p = la * DEG2RAD, d = dec * DEG2RAD;
            double sa = std::sin(p) * std::sin(d) +
                        std::cos(p) * std::cos(d) * std::cos(H);
            sa = std::clamp(sa, -1.0, 1.0);
            alt = std::asin(sa) / DEG2RAD;
            az = std::fmod(std::atan2(std::sin(H),
                                      std::cos(H) * std::sin(p) -
                                          std::tan(d) * std::cos(p)) /
                                   DEG2RAD +
                               180.0,
                           360.0);
            if (az < 0)
                az += 360.0;
        }
        // Rumbo Con El Que Se Ve El Punto 2 Desde El 1 ( astRumbo De Mi Firmware )
        double astRumbo(double h1, double z1, double h2, double z2)
        {
            const double a = h1 * DEG2RAD, b = h2 * DEG2RAD,
                         dz = (z2 - z1) * DEG2RAD;
            return std::atan2(std::sin(dz) * std::cos(b),
                              std::cos(a) * std::sin(b) -
                                  std::sin(a) * std::cos(b) * std::cos(dz)) /
                   DEG2RAD;
        }
        double astNorm360(double a)
        {
            a = std::fmod(a, 360.0);
            return a < 0 ? a + 360.0 : a;
        }
        const char *astPunto(double az)
        {
            static const char *const p[8] = {"N", "NE", "E", "SE",
                                             "S", "SO", "O", "NO"};
            return p[int((az + 22.5) / 45.0) % 8];
        }
        // Salida/puesta/culminacion En Las 24 H Desde ini ( astEventos:
        // Muestreo Cada 30 Min Y Refinado Por Biseccion, Como En Mi Firmware,
        // Que A Ojo No Salen Las Horas )
        struct AstRS
        {
            double sale = 0, pone = 0, cul = 0;
            int azS = 0, azP = 0, altC = 0;
        };
        double astFnLuna(double utc, double la, double lo, double &alt, double &az)
        {
            double lon, lat, dist, ra, dec;
            lunaPos(jdeUtc(utc), lon, lat, dist);
            astEcl2Eq(lon, lat, jdeUtc(utc), ra, dec);
            astAltAz(utc, ra, dec, la, lo, alt, az);
            return alt - (0.7275 * std::asin(6378.14 / dist) / DEG2RAD - 0.5667);
        }
        double astFnSol(double utc, double la, double lo, double &alt, double &az)
        {
            double ls, R, ra, dec;
            solPos(jdeUtc(utc), ls, R);
            astEcl2Eq(ls, 0.0, jdeUtc(utc), ra, dec);
            astAltAz(utc, ra, dec, la, lo, alt, az);
            return alt + 0.8333;
        }
        typedef double (*AstFn)(double, double, double, double &, double &);
        double astRefina(AstFn fn, double ta, double tb, double fa, double la,
                         double lo, double &az)
        {
            double alt;
            for (int k = 0; k < 7; k++)
            {
                const double tm = 0.5 * (ta + tb);
                const double fm = fn(tm, la, lo, alt, az);
                if ((fm < 0) == (fa < 0))
                {
                    ta = tm;
                    fa = fm;
                }
                else
                    tb = tm;
            }
            const double tm = 0.5 * (ta + tb);
            fn(tm, la, lo, alt, az);
            return tm;
        }
        void astEventos(AstFn fn, double ini, double la, double lo, AstRS &o,
                        bool conCul)
        {
            o = AstRS{};
            const double paso = 1800.0;
            double alt, az;
            double f0 = fn(ini, la, lo, alt, az);
            double t0 = ini, aPP = -999.0, aP = alt;
            for (int i = 1; i <= 48; i++)
            {
                const double t1 = ini + i * paso;
                const double f1 = fn(t1, la, lo, alt, az);
                const double aC = alt;
                if (f0 < 0 && f1 >= 0 && !o.sale)
                {
                    double a;
                    o.sale = astRefina(fn, t0, t1, f0, la, lo, a);
                    o.azS = int(std::lround(a));
                }
                else if (f0 >= 0 && f1 < 0 && !o.pone)
                {
                    double a;
                    o.pone = astRefina(fn, t0, t1, f0, la, lo, a);
                    o.azP = int(std::lround(a));
                }
                if (conCul && !o.cul && i >= 2 && aP > aPP && aP >= aC)
                {
                    const double den = aPP - 2.0 * aP + aC;
                    const double off = den != 0.0 ? 0.5 * (aPP - aC) / den : 0.0;
                    o.cul = ini + (i - 1) * paso + off * paso;
                    o.altC = int(std::lround(
                        den != 0.0 ? aP - (aC - aPP) * (aC - aPP) / (8.0 * den) : aP));
                }
                aPP = aP;
                aP = aC;
                f0 = f1;
                t0 = t1;
            }
        }
        // Hora De Un Evento: Con El Offset UTC De ipwho.is ( obtenHoraPorIP
        // De Mi Firmware, Settings.Timezone ) Si Ya Llego. Si No, La Hora De
        // Windows, Que Algo Hay Que Poner.
        int astUtcOff = 999;
        std::string astHM(double utc)
        {
            if (utc <= 0)
                return "--:--";
            if (astUtcOff != 999)
            {
                std::time_t t = std::time_t(utc) + astUtcOff * 3600;
                std::tm tm{};
#ifdef _WIN32
                gmtime_s(&tm, &t);
#else
                gmtime_r(&t, &tm);
#endif
                return fmt("%02d:%02d", tm.tm_hour, tm.tm_min);
            }
            std::time_t t = std::time_t(utc);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &t);
#else
            localtime_r(&t, &tm);
#endif
            return fmt("%02d:%02d", tm.tm_hour, tm.tm_min);
        }

        const char *astFaseNombre(double e)
        {
            static const char *const n[8] = {"LUNA NUEVA", "CRECIENTE", "CUARTO CRECIENTE",
                                             "GIBOSA CRECIENTE", "LUNA LLENA",
                                             "GIBOSA MENGUANTE", "CUARTO MENGUANTE", "MENGUANTE"};
            return n[int((e + 22.5) / 45.0) % 8];
        }

        std::string astFecha(double utc)
        {
            if (utc <= 0)
                return "--/-- --:--";
            std::time_t t = std::time_t(utc);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &t);
#else
            localtime_r(&t, &tm);
#endif
            return fmt("%02d/%02d %02d:%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_hour, tm.tm_min);
        }

        // astDibujaLuna(): Pixel A Pixel, Con Su Terminador Curvo, Sus Mares
        // Y Su Limbo. Como En La CYD, Sin Atajos
        void astDibujaLuna(ScreenContext &c, double frac, bool crece,
                           double rotL, double rotS, double libL, double libB)
        {
            static const int8_t MAR[8][3] = {{-60, -8, 24}, {-30, -48, 20}, {20, -42, 13}, {38, -10, 14}, {70, -24, 8}, {62, 18, 10}, {-22, 40, 14}, {-52, 38, 9}};
            const int R = AST_R;
            const double cf = 1.0 - 2.0 * frac;
            const double sL = std::sin(rotL * DEG2RAD), cL = std::cos(rotL * DEG2RAD);
            const double sS = std::sin(rotS * DEG2RAD), cS = std::cos(rotS * DEG2RAD);
            double mx[8], my[8];
            const double lL = libL * DEG2RAD, sB = std::sin(libB * DEG2RAD),
                         cB = std::cos(libB * DEG2RAD);
            for (int k = 0; k < 8; k++)
            {
                const double x0 = MAR[k][0] / 100.0, y0 = -MAR[k][1] / 100.0;
                const double lon = std::atan2(x0, std::sqrt(std::max(0.0, 1.0 - x0 * x0 - y0 * y0)));
                const double lat = std::asin(y0);
                const double cl = std::cos(lat), sl = std::sin(lat), dl = lon - lL;
                mx[k] = cl * std::sin(dl);
                my[k] = -(cB * sl - sB * cl * std::cos(dl));
                if (sB * sl + cB * cl * std::cos(dl) < 0.0)
                    mx[k] = 9.0;
            }
            for (int dy = -R; dy <= R; dy++)
            {
                for (int dx = -R; dx <= R; dx++)
                {
                    Color pxcol = c565(C_BLACK);
                    const int rr = dx * dx + dy * dy;
                    if (rr <= R * R)
                    {
                        const double xs = dx * cS + dy * sS;
                        const double ys = dy * cS - dx * sS;
                        const double xt = cf * std::sqrt(std::max(0.0, double(R * R) - ys * ys));
                        const double s = crece ? (xs - xt) : (-xt - xs);
                        double luz = s <= 0.0 ? 0.0 : (s >= 3.0 ? 1.0 : s / 3.0);
                        if (cf < -0.99)
                            luz = 1.0;
                        double mar = 0.0;
                        const double nx = (dx * cL + dy * sL) / R, ny = (dy * cL - dx * sL) / R;
                        for (int k = 0; k < 8; k++)
                        {
                            const double ddx = nx - mx[k], ddy = ny - my[k];
                            const double rad = MAR[k][2] / 100.0;
                            const double d2 = ddx * ddx + ddy * ddy;
                            if (d2 < rad * rad)
                            {
                                double m = (1.0 - std::sqrt(d2) / rad) * 4.0;
                                if (m > 1.0)
                                    m = 1.0;
                                if (m > mar)
                                    mar = m;
                            }
                        }
                        const double g = 238.0 - 45.0 * (double(rr) / double(R * R)) - 75.0 * mar;
                        pxcol = col(uint8_t(g * luz + 14.0 * (1.0 - luz)),
                                    uint8_t(g * 0.97 * luz + 17.0 * (1.0 - luz)),
                                    uint8_t(g * 0.88 * luz + 27.0 * (1.0 - luz)));
                    }
                    c.gfx.pixel(AST_CX + dx, AST_CY + dy, pxcol);
                }
            }
        }

        void pantalla6(ScreenContext &c)
        {
            std::string city, sunrise, sunset;
            bool geoOk;
            double lat, lon;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                city = c.data.city;
                sunrise = c.data.sunrise;
                sunset = c.data.sunset;
                // Geolocalizacion Por IP + Open-Meteo, Como En Mi Firmware
                // ( wxGeo/wxLat/wxLon ). Nada De OpenWeather, Que El Tiempo De
                // Mi Casa Es El De Mi Casa, No El De China
                geoOk = c.data.geoOk;
                lat = c.data.latitude;
                lon = c.data.longitude;
                astUtcOff = c.data.utcOffsetHours;
            }
            std::tm ti = scr::localNow();
            double utc = double(std::time(nullptr));

            // Calculos Con cache De 5 s ( Como AST_CALC_MS/AST_FASES_MS ), Que
            // La Luna No Se Mueve Tan Rapido Como Para Recalcular A Cada Frame
            struct AstCache
            {
                double tCalc = -1e9;
                double elong, pl, dist, lon, lat, ra, dec, edad, libL, libB;
                double alt = 0, az = 0, rotL = 0, rotS = 0;
                bool crece;
                double fase[4];
                // Eventos Del Dia Local. Se Recalculan Si Cambia El Dia O El
                // Lugar, Que Si Te Mueves La Luna Se Ve Distinta
                AstRS lunaEv, solEv;
                int evDia = -1;
                double evLat = 999, evLon = 999;
            };
            static AstCache ast;
            if (c.timeSec - ast.tCalc >= 5.0 || c.timeSec < ast.tCalc)
            {
                ast.tCalc = c.timeSec;
                double jde = jdeUtc(utc);
                double percentLit;
                faseLunaJDE(jde, ast.elong, percentLit);
                ast.pl = percentLit * 100.0;
                ast.crece = ast.elong < 180.0;
                lunaPos(jde, ast.lon, ast.lat, ast.dist);
                astEcl2Eq(ast.lon, ast.lat, jde, ast.ra, ast.dec);
                double pa;
                astLibracion(jde, ast.lon, ast.lat, ast.ra, ast.libL, ast.libB, pa);
                // Con Lugar: ALT/AZ Reales Y La Luna Como Se Ve Desde Casa
                // ( astCalcVivo De Mi Firmware ). Sin Lugar: Derecha, Como En Un Atlas,
                // Y "SIN LUGAR". No Me Invento Coordenadas.
                ast.alt = ast.az = ast.rotL = ast.rotS = 0;
                if (geoOk)
                {
                    double a, z;
                    astAltAz(utc, ast.ra, ast.dec, lat, lon, a, z);
                    const double aGeo = a;
                    a -= std::asin(6378.14 / ast.dist) / DEG2RAD *
                         std::cos(a * DEG2RAD); // Paralaje, Que La Luna Esta Cerca Y Se Nota
                    ast.alt = a;
                    ast.az = z;
                    double ls, R, rs, ds, hs, zs, hp, zp;
                    solPos(jde, ls, R);
                    ls -= 0.0056916 / R;
                    astEcl2Eq(ls, 0.0, jde, rs, ds);
                    astAltAz(utc, rs, ds, lat, lon, hs, zs);
                    const double dd = 0.5 * DEG2RAD, th = pa * DEG2RAD,
                                 de = ast.dec * DEG2RAD;
                    const double dpol = std::asin(std::sin(de) * std::cos(dd) +
                                                  std::cos(de) * std::sin(dd) *
                                                      std::cos(th));
                    const double rpol =
                        ast.ra + std::atan2(std::sin(th) * std::sin(dd) *
                                                std::cos(de),
                                            std::cos(dd) -
                                                std::sin(de) * std::sin(dpol)) /
                                     DEG2RAD;
                    astAltAz(utc, rpol, dpol / DEG2RAD, lat, lon, hp, zp);
                    ast.rotL = astNorm360(astRumbo(aGeo, z, hp, zp));
                    ast.rotS = astNorm360(astRumbo(a, z, hs, zs) -
                                          (ast.crece ? 90.0 : -90.0));
                    // Salida/puesta/culminacion Del Dia Local, Cada 5 s Como En Mi Firmware
                    // ( AST_EVENTOS_MS = 5000 ). ini Es El Inicio UTC Del Dia Local, Igual
                    // Que El Original. Sin Cache Por Dia: Si Cambia El Lugar, Sale Bien Al
                    // Momento.
                    {
                        double ini;
                        if (astUtcOff != 999)
                        {
                            // astIniDia(epochLocal) De Mi Firmware, Tal Cual
                            double loc = utc + astUtcOff * 3600.0;
                            ini = double(int64_t(loc / 86400.0) * 86400) -
                                  astUtcOff * 3600.0;
                        }
                        else
                        {
                            ini = utc - (ti.tm_hour * 3600 + ti.tm_min * 60 +
                                         ti.tm_sec);
                        }
                        astEventos(astFnLuna, ini, lat, lon, ast.lunaEv, true);
                        astEventos(astFnSol, ini, lat, lon, ast.solEv, false);
                    }
                }
                double d = astElong(jde);
                double nuevaPrev = 0;
                for (int k = 0; k < 4; k++)
                {
                    double falta = k * 90.0 - d;
                    while (falta <= 0.0)
                        falta += 360.0;
                    ast.fase[k] = astFaseT(utc + falta / 12.1907 * 86400.0, k * 90.0);
                }
                nuevaPrev = astFaseT(utc - d / 12.1907 * 86400.0, 0.0);
                ast.edad = nuevaPrev > 0 ? (utc - nuevaPrev) / 86400.0
                                         : d / 360.0 * 29.530588853;
            }

            c.gfx.fillRect(0, 0, 320, 170, c565(C_BLACK));
            c.gfx.fillRect(0, 17, 320, 1, c565(C_DARKGREY));
            c.gfx.fillRect(0, 155, 320, 1, c565(C_DARKGREY));
            c.gfx.fillRect(112, 18, 1, 137, c565(C_DARKGREY));

            // Cabecera Como En Mi Firmware: Ciudad Y Coordenadas Si Hay
            // Lugar. "BUSCANDO..."/"SIN LUGAR" Solo Si De Verdad No Hay
            // Geolocalizacion, No Por Defecto
            std::string ciudad = geoOk ? wxAscii(city) : "BUSCANDO...";
            c.gfx.text(2, -4, ciudad.substr(0, 10), 16, c565(C_YELLOW));
            c.gfx.text(124, 0, "LUNA ASTRONOMIA", 8, c565(C_GOLD));
            c.gfx.text(126, 8,
                       geoOk ? fmt("%.2f %.2f", lat, lon) : std::string("SIN LUGAR"),
                       8, c565(C_DARKGREY));
            c.gfx.text(318, -4, fmt("%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec),
                       16, c565(C_WHITE), 2);

            // La Luna Inclinada Como Se Ve Desde El Lugar ( rotL/rotS De Mi
            // Firmware ), Que Desde Cada Sitio Se Ve A Su Manera
            astDibujaLuna(c, ast.pl / 100.0, ast.crece, ast.rotL, ast.rotS,
                          ast.libL, ast.libB);
            c.gfx.text(2, 118, astFaseNombre(ast.elong), 8, c565(C_SKYBLUE));
            c.gfx.text(2, 128, fmt("%.3f%%", ast.pl), 16, c565(C_WHITE));
            c.gfx.text(2, 146, fmt("EDAD %.2f DIAS", ast.edad), 8, c565(C_ORANGE));

            auto dato = [&](int y, uint16_t col, const std::string &s)
            {
                c.gfx.text(116, y, s, 8, c565(col));
            };
            dato(20, C_WHITE, fmt("ELONGACION %.2f", ast.elong));
            dato(30, ast.dist < 370000.0 ? C_ORANGE : C_WHITE,
                 fmt("DIST %.0f KM %s", ast.dist,
                     ast.dist < 370000.0 ? "(CERCA)" : (ast.dist > 400000.0 ? "(LEJOS)" : "")));
            dato(40, C_WHITE, fmt("TAM %.2f'  PARAL %.3f", 2.0 * std::asin(1737.4 / ast.dist) / DEG2RAD * 60.0, std::asin(6378.14 / ast.dist) / DEG2RAD));
            int raM = int(ast.ra / 15.0 * 60.0 + 0.5);
            dato(50, C_WHITE, fmt("RA %02dh%02dm  DEC %+.2f", (raM / 60) % 24, raM % 60, ast.dec));
            dato(60, C_WHITE, fmt("ECL LON %.2f LAT %+.2f", ast.lon, ast.lat));
            if (geoOk)
            {
                dato(70, ast.alt > 0 ? C_GREEN : C_DARKGREY,
                     fmt("ALT %+.1f  AZ %.0f %s", ast.alt, ast.az,
                         astPunto(ast.az)));
                dato(80, C_YELLOW,
                     ast.lunaEv.sale
                         ? fmt("LUNA SALE %s  AZ %03d", astHM(ast.lunaEv.sale).c_str(),
                               ast.lunaEv.azS)
                         : std::string("LUNA SALE --:--  AZ ---"));
                dato(90, C_ORANGE,
                     ast.lunaEv.pone
                         ? fmt("LUNA PONE %s  AZ %03d", astHM(ast.lunaEv.pone).c_str(),
                               ast.lunaEv.azP)
                         : std::string("LUNA PONE --:--  AZ ---"));
                dato(100, C_CYAN,
                     ast.lunaEv.cul
                         ? fmt("CULMINA %s  ALT %d", astHM(ast.lunaEv.cul).c_str(),
                               ast.lunaEv.altC)
                         : std::string("CULMINA --:--  ALT --"));
                dato(110, C_GOLD,
                     fmt("SOL SALE %s  PONE %s", astHM(ast.solEv.sale).c_str(),
                         astHM(ast.solEv.pone).c_str()));
            }
            else
            {
                // Sin Lugar: Los Mismos Placeholders Que Pone Mi Firmware
                // Cuando No Hay wxGeoOk
                dato(70, C_DARKGREY, "ALT/AZ: SIN LUGAR");
                dato(80, C_YELLOW, "LUNA SALE --:--  AZ ---");
                dato(90, C_ORANGE, "LUNA PONE --:--  AZ ---");
                dato(100, C_CYAN, "CULMINA --:--  ALT --");
                dato(110, C_GOLD, fmt("SOL SALE %s  PONE %s", sunrise.size() >= 5 ? sunrise.c_str() : "--:--", sunset.size() >= 5 ? sunset.c_str() : "--:--"));
            }
            dato(120, C_SKYBLUE, fmt("NUEVA  %s", astFecha(ast.fase[0]).c_str()));
            dato(130, C_WHITE, fmt("LLENA  %s", astFecha(ast.fase[2]).c_str()));
            if (geoOk && ast.solEv.sale && ast.solEv.pone &&
                ast.solEv.pone > ast.solEv.sale)
            {
                int m = int((ast.solEv.pone - ast.solEv.sale) / 60);
                dato(140, C_GREENYELLOW, fmt("DIA SOLAR %dh%02dm", m / 60, m % 60));
            }
            else if (sunrise.size() >= 5 && sunset.size() >= 5)
            {
                int sale = std::atoi(sunrise.c_str()) * 60 + std::atoi(sunrise.c_str() + 3);
                int pone = std::atoi(sunset.c_str()) * 60 + std::atoi(sunset.c_str() + 3);
                int m = pone - sale;
                if (m > 0)
                    dato(140, C_GREENYELLOW, fmt("DIA SOLAR %dh%02dm", m / 60, m % 60));
                else
                    dato(140, C_GREENYELLOW, "DIA SOLAR --");
            }
            else
            {
                dato(140, C_GREENYELLOW, "DIA SOLAR --");
            }
            c.gfx.text(2, 159,
                       fmt("C.CREC %s  C.MENG %s", astFecha(ast.fase[1]).c_str(),
                           astFecha(ast.fase[3]).c_str()),
                       8, c565(C_SKYBLUE));
            // astPintaHash: Abajo A La Derecha, Verde Tam1, Discreto
            c.gfx.text(318, 159, scr::hashOrig(c) + " " + scr::hashUnit(c), 8,
                       c565(C_GREEN), 2);
            scr::bottomBar(c);
        }

        // ============================ M8AX - PANTALLA 7: ECG HASHRATE ============================
        constexpr int ECG_N = 294, ECG_PX = 26, ECG_PY = 20, ECG_PH = 124, ECG_COLA = 8;
        // M8AX - En Mi Firmware El Umbral Es 900 KH/s Y BPM = KH/s * 0.07
        // ( Tope 220 ). En PC No Vale: Uso La Mediana Del Historial. Estable
        // Salen ~65 BPM Y RITMO SINUSAL. Si Cae Bajo El 85% De La Mediana,
        // Arritmia. Eje Fijo 0..500 MH/s.
        constexpr uint16_t ECG_C_VERDE = 0x5FEA, ECG_C_ROJO = 0xFA28,
                           ECG_C_AMBAR = 0xFD20, ECG_C_GRIDH = 0x01A0,
                           ECG_C_GRIDV = 0x0260, ECG_C_ZONA = 0x1800, ECG_C_GRIS = 0x7BEF;

        int ecgFila(double v, double lo, double hi)
        {
            int y = int(std::lround((ECG_PH - 1) - (v - lo) / (hi - lo) * (ECG_PH - 1)));
            return y < 0 ? 0 : (y > ECG_PH - 1 ? ECG_PH - 1 : y);
        }

        void pantalla7(ScreenContext &c, bool entered, double dt)
        {
            static double ecgSw = 0;  // Columna Del Barrido ( Negativo = Pausa )
            static double beatT0 = 0; // Inicio De La Fase Del Latido
            if (entered)
            {
                ecgSw = 0;
                beatT0 = c.timeSec;
            }
            ecgSw += dt * (3.0 / 0.025); // ECG_SWEEP_PASO px Cada ECG_SWEEP_MS, Como En La CYD
            if (ecgSw > ECG_N + ECG_COLA)
                ecgSw = -20;
            int sw = int(ecgSw);

            double hash = scr::khs(c);
            // La Referencia Es La Mediana De Los Ultimos 30 Min. Antes Era El 90%
            // Del Maximo Y Un Pico Dejaba 24 MH/s En "47 BPM ARRITMIA". El Minero
            // Iba Bien Y El ECG Decia Que No.
            double refHs = c.stats.hashrate.load();
            {
                std::vector<double> h;
                {
                    std::lock_guard<std::mutex> lk(c.stats.historyMutex);
                    h = c.stats.hashrateHistory;
                }
                std::vector<double> v;
                for (double x : h)
                    if (x > 0)
                        v.push_back(x);
                if (v.size() >= 30)
                {
                    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
                    refHs = v[v.size() / 2];
                }
            }
            double ratio = refHs > 0 ? c.stats.hashrate.load() / refHs : 0;
            const double ECG_UMBRAL = 0.85 * refHs / 1000000.0;
            int clase = (hash > 0 && ratio >= 0.85) ? 2 : (hash > 0 ? 1 : 0);
            // ecgLedMask(): Sinusal Verde 120 ms/s; Arritmia Rojo Lub-Dub
            // ( 70 ms + 170-240 ms ); Asistolia Rojo Fijo, Mal Asunto. El Azul
            // Siempre Apagado En Esta Pantalla.
            {
                int fase = int(c.timeSec * 1000.0) % 1000;
                bool r = clase == 0 || (clase == 1 && (fase < 70 || (fase >= 170 && fase < 240)));
                bool g = clase == 2 && fase < 120;
                gameLedSet(r, g, false);
            }
            uint16_t colEstado = clase == 2 ? ECG_C_VERDE : ECG_C_ROJO;
            int bpm = 0;
            if (hash > 0)
            {
                bpm = int(65.0 * ratio + 0.5); // Lo Normal: 65 BPM Y Sinusal
                bpm = bpm < 30 ? 30 : (bpm > 110 ? 110 : bpm);
            }
            bool beat = false;
            if (bpm > 0)
            {
                double per = 60.0 / bpm;
                double ph = std::fmod(c.timeSec - beatT0, per);
                if (ph < 0)
                    ph += per;
                beat = ph < 0.100 || (ph >= 0.170 && ph < 0.240);
            }

            // Muestras: Historial Del PC A 1/s, Una Por Columna Cada 6.122 s
            // ( 30 Min En Total En Pantalla )
            std::vector<double> hist;
            {
                std::lock_guard<std::mutex> lk(c.stats.historyMutex);
                hist = c.stats.hashrateHistory;
            }
            double muestra[ECG_N];
            int count = 0;
            for (int col = 0; col < ECG_N; col++)
            {
                double ago = (ECG_N - 1 - col) * 6.122;
                long idx = long(hist.size()) - 1 - long(std::lround(ago));
                if (idx >= 0)
                {
                    muestra[col] = hist[size_t(idx)] / 1000000.0;
                    count++;
                }
                else
                    muestra[col] = -1;
            }

            double dmin = 1e9, dmax = -1e9;
            for (int col = 0; col < ECG_N; col++)
            {
                if (muestra[col] < 0)
                    continue;
                dmin = std::min(dmin, muestra[col]);
                dmax = std::max(dmax, muestra[col]);
            }
            bool hay = dmax >= 0;
            double ecgMin = hay ? dmin : 0, ecgMax = hay ? dmax : 0;
            (void)dmin;
            (void)dmax;
            // Escala Fija 0..500 MH/s. Si Un PC Pasa De 500, La Linea Queda A Tope
            // ( Clamp De ecgFila ).
            double lo = 0.0, hi = 500.0;
            double paso = 100.0; // Rejilla 0,100,...,500 Y No Se Mueve
            double gv[10];
            int gy[10], ng = 0;
            for (double g = lo; g <= hi + 0.01 && ng < 10; g += paso)
            {
                gv[ng] = g;
                gy[ng] = ecgFila(g, lo, hi);
                ng++;
            }
            int yUmb = ecgFila(ECG_UMBRAL, lo, hi);
            int Y[ECG_N];
            bool okCol[ECG_N];
            for (int col = 0; col < ECG_N; col++)
            {
                Y[col] = muestra[col] >= 0 ? ecgFila(muestra[col], lo, hi) : -1;
                okCol[col] = muestra[col] >= ECG_UMBRAL;
            }

            c.gfx.fillRect(0, 0, 320, 170, c565(C_BLACK));

            for (int col = 0; col < ECG_N; col++)
            {
                uint16_t px[ECG_PH];
                const int yc = Y[col];
                const int dist = sw - col;
                for (int i = 0; i < ECG_PH; i++)
                    px[i] = (dist >= 0 && dist <= 1) ? 0x0220
                                                     : ((i > yUmb) ? ECG_C_ZONA : 0x0000);
                if (yc >= 0)
                {
                    uint16_t A = okCol[col] ? 0x03A0 : 0x4800;
                    uint16_t B = okCol[col] ? 0x0240 : 0x3000;
                    uint16_t Cc = okCol[col] ? 0x0120 : 0x1800;
                    for (int i = yc; i < ECG_PH; i++)
                        px[i] = (i - yc < 8) ? A : ((i - yc < 28) ? B : Cc);
                }
                if ((col % 3) == 0)
                    for (int g = 0; g < ng; g++)
                        px[gy[g]] = ECG_C_GRIDH;
                if ((col % 49) == 0)
                    for (int i = 0; i < ECG_PH; i += 3)
                        px[i] = ECG_C_GRIDV;
                if ((col % 6) < 3)
                    px[yUmb] = ECG_C_AMBAR;
                if (yc >= 0)
                {
                    int y0 = yc, y1 = yc;
                    if (col > 0 && Y[col - 1] >= 0)
                        y0 = (Y[col - 1] + yc) / 2;
                    if (col < ECG_N - 1 && Y[col + 1] >= 0)
                        y1 = (yc + Y[col + 1]) / 2;
                    int a = std::min(y0, y1), b = std::max(y0, y1);
                    if (yc < a)
                        a = yc;
                    if (yc > b)
                        b = yc;
                    uint16_t core = okCol[col] ? ECG_C_VERDE : ECG_C_ROJO;
                    int hl = (dist >= 0 && dist <= ECG_COLA) ? ECG_COLA - dist : 0;
                    if (hl)
                        core = mezcla565(core, 0xFFFF, hl * 28);
                    uint16_t brillo = mezcla565(core, 0x0000, 170);
                    if (hl >= 3)
                    {
                        a--;
                        b++;
                    }
                    for (int i = a - 1; i <= b + 1; i++)
                        if (i >= 0 && i < ECG_PH)
                            px[i] = (i >= a && i <= b) ? core : brillo;
                }
                const int hy = Y[ECG_N - 1];
                if (hy >= 0 && col >= ECG_N - 7)
                {
                    const int R = beat ? 4 : 2;
                    const int dx = col - (ECG_N - 1);
                    uint16_t halo = mezcla565(okCol[ECG_N - 1] ? ECG_C_VERDE : ECG_C_ROJO,
                                              0x0000, 110);
                    for (int i = hy - 6; i <= hy + 6; i++)
                    {
                        if (i < 0 || i >= ECG_PH)
                            continue;
                        int d2 = dx * dx + (i - hy) * (i - hy);
                        if (d2 <= R * R)
                            px[i] = 0xFFFF;
                        else if (beat && d2 <= (R + 2) * (R + 2))
                            px[i] = halo;
                    }
                }
                for (int i = 0; i < ECG_PH; i++)
                    c.gfx.pixel(ECG_PX + col, ECG_PY + i, c565(px[i]));
            }

            // ecgEjes() En MH/s ( Con Decimales Si La Escala Es De KH/s )
            auto ejeTxt = [&](double v)
            {
                return paso >= 1.0 ? fmt("%.0f", v) : fmt("%.2f", v);
            };
            for (int g = 0; g < ng; g++)
            {
                int y = ECG_PY + gy[g];
                if (std::abs(y - (ECG_PY + yUmb)) < 8)
                    continue;
                c.gfx.text(ECG_PX - 1, y - 4, ejeTxt(gv[g]), 8,
                           c565(ECG_C_GRIS), 2);
            }
            c.gfx.text(ECG_PX - 1, ECG_PY + yUmb - 4, ejeTxt(ECG_UMBRAL), 8,
                       c565(ECG_C_AMBAR), 2);
            const int yT = ECG_PY + ECG_PH + 1;
            c.gfx.text(ECG_PX, yT, "-30m", 8, c565(ECG_C_GRIS));
            c.gfx.text(ECG_PX + (ECG_N / 2) - 12, yT, "-15m", 8, c565(ECG_C_GRIS));
            if (count > 0)
            {
                std::string mn = "MIN " + scr::hashShort(ecgMin * 1000000.0);
                c.gfx.text(319, yT, mn, 8, c565(ECG_C_ROJO), 2);
                int w = c.gfx.textWidth(mn, 8) + 8;
                c.gfx.text(319 - w, yT,
                           "MAX " + scr::hashShort(ecgMax * 1000000.0), 8,
                           c565(ECG_C_VERDE), 2);
            }
            else
            {
                c.gfx.text(ECG_PX + ECG_N / 2, ECG_PY + ECG_PH / 2 - 4,
                           "ESPERANDO HASHRATE...", 8, c565(ECG_C_AMBAR), 1);
            }

            // ecgCabecera() + Corazon: Los BPM Arriba A La Derecha, A La
            // Misma Altura Y Tamano Que El Titulo, Que Antes Iban A Su Bola
            c.gfx.text(2, 0, "ECG HASHRATE 30M", 13, c565(C_CYAN));
            c.gfx.text(316, 0, fmt("%d BPM", bpm), 13, c565(colEstado), 2);
            c.gfx.fillRect(0, 19, 320, 1, c565(0x0410));
            {
                const int cx = 214, r = beat ? 5 : 4, base = 6 + (r >> 1);
                uint16_t col = bpm > 0 ? 0xF800 : 0x4208;
                c.gfx.fillCircle(cx - r, 6, r, c565(col));
                c.gfx.fillCircle(cx + r, 6, r, c565(col));
                c.gfx.fillTriangle(cx - 2 * r, base, cx + 2 * r, base, cx, base + 2 * r,
                                   c565(col));
            }
            c.gfx.text(4, 153,
                       clase == 2 ? "RITMO SINUSAL" : (clase == 1 ? "ARRITMIA!" : "ASISTOLIA!!"),
                       16, c565(colEstado));
            c.gfx.text(316, 153, scr::hashOrig(c) + " " + scr::hashUnit(c), 16,
                       c565(C_WHITE), 2);
            scr::bottomBar(c);
        }

        // ============================ M8AX - PANTALLA 8: GRAN HASH ============================
        void pantalla8(ScreenContext &c)
        {
            std::tm ti = scr::localNow();
            int anio = ti.tm_year + 1900;
            int segundosDelDia = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
            uint32_t segundosDelAno = uint32_t(ti.tm_yday) * 86400 + segundosDelDia;
            uint32_t segundosTotalesDelAno = esBisiesto(anio) ? 366 * 86400 : 365 * 86400;
            std::string varDia, varSem;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                varDia = c.data.variationDay;
                varSem = c.data.variationWeek;
            }

            drawImage(c.gfx, Img::Quote2, 0, 0);
            scr::bottomBar(c);

            // Hashrate FF24 Tam2 Centrado Y Subido: Numero En Y=40 ( Antes 55, Glifo
            // ~Y=62..103 ), Unidad En Y=76, Con La Base Alineada Con El Numero.
            {
                std::string h8 = scr::hashOrig(c);
                std::string u8 = scr::hashUnit(c);
                uint16_t colH8 = colorAzar(80);
                // Encoger Hasta Que Numero + Unidad Quepan Con Margen. Antes x0 Se
                // Clavaba En 2 Y El Ultimo Digito Salia Cortado. Base En Y=100
                // ( 60 En Y=40, Unidad 24 En Y=76 ).
                int sz = 60, szU = 24, wNum = 0, wUni = 0;
                for (; sz > 20; sz--)
                {
                    szU = sz * 24 / 60;
                    wNum = c.gfx.textWidth(h8, sz);
                    wUni = c.gfx.textWidth(u8, szU);
                    if (wNum + 4 + wUni <= 312)
                        break;
                }
                int x0 = (320 - (wNum + 4 + wUni)) / 2;
                if (x0 < 4)
                    x0 = 4;
                c.gfx.text(x0, 100 - sz, h8, sz, c565(colH8));
                c.gfx.text(x0 + wNum + 4, 100 - szU, u8, szU, c565(colH8));
            }
            // Hora - Fecha Font2 Tam2 En Y=-3. Antes Llegaba Hasta x=320 Y El Ultimo
            // Digito Salia Cortado. Ahora Encoge Hasta Caber En 298 px ( 10..308 ).
            uint16_t col = colorAzar(81);
            c.gfx.textFit(10, -3,
                          fmt("%02d:%02d:%02d - %02d/%02d/%04d", ti.tm_hour, ti.tm_min,
                              ti.tm_sec, ti.tm_mday, ti.tm_mon + 1, anio),
                          32, c565(col), 0, 298);
            // Precio Font2 Tam2 Centrado En ( 160,130 ). Antes En ( 107,138 ),
            // A La Izquierda Y Pisando La Barra De Abajo.
            c.gfx.text(160, 130, precioBtc(c), 32, c565(col), 1);
            // Etiquetas Font1 Tam1 En Y=125, Donde Empieza Su Barra: Dia x=1
            // ( Barra 1..72 ), Hash x=84 ( 84..216 ), Semana x=228 ( 228..316 ).
            c.gfx.text(1, 125, "PRECIO 1 DIA", 8, c565(col));
            c.gfx.text(228, 125, "PRECIO 1 SEMANA", 8, c565(col));
            c.gfx.text(23, 149, varDia, 8, c565(col));
            c.gfx.text(255, 149, varSem, 8, c565(col));
            c.gfx.text(84, 125, "BARRA DE HASH/S 0-500 MH", 8, c565(col));

            m8Barra3(c, 228, 135, 316 - 228, (316 - 228) * segundosDelDia / 86400,
                     colorAzar(82));
            m8Barra3(c, 1, 135, 72 - 1, (72 - 1) * ti.tm_sec / 59, colorAzar(83));
            m8BarraR(c, 10, 35 - 1, 308 - 10 + 1, 7,
                     int((308 - 10) * (segundosDelAno / 60) / (segundosTotalesDelAno / 60)),
                     colorAzar(84));
            int longitud = int((216 - 84) * hashFrac500(c));
            m8Barra3(c, 84, 135, 216 - 84, longitud, colorAzar(85));
        }

        // ============================ M8AX - PANTALLA 9: HASH GIGANTE ============================
        const uint8_t HASHG_FONT[10][5] = {
            {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
            {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
            {0x72, 0x49, 0x49, 0x49, 0x46}, // 2
            {0x21, 0x41, 0x49, 0x4D, 0x33}, // 3
            {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
            {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
            {0x3C, 0x4A, 0x49, 0x49, 0x31}, // 6
            {0x41, 0x21, 0x11, 0x09, 0x07}, // 7
            {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
            {0x46, 0x49, 0x49, 0x29, 0x1E}  // 9
        };
        const uint16_t HASHG_COLORES[8] = {C_RED, C_GREEN, C_CYAN, C_YELLOW,
                                           C_MAGENTA, C_ORANGE, C_WHITE, C_SKYBLUE};

        void pantalla9(ScreenContext &c)
        {
            scr::bottomBar(c);
            // Color Nuevo Cada Segundo ( hashgColor De Mi Firmware )
            static long long hashgSeg = -1;
            static int hashgColor = 0;
            long long seg = (long long)std::time(nullptr);
            if (seg != hashgSeg)
            {
                if (hashgSeg != -1)
                    hashgColor = (hashgColor + 1) % 8;
                hashgSeg = seg;
            }
            // Entero Sin Decimales, Maximo 4 Digitos. Si Pasa De 9999 KH/s, Subo De
            // Unidad ( MH/s... ). Gigante, Pero Que Quepa.
            double v = scr::khs(c);
            const char *unidad = "KH/s";
            if (v > 9999)
            {
                v /= 1000.0;
                unidad = "MH/s";
            }
            if (v > 9999)
            {
                v /= 1000.0;
                unidad = "GH/s";
            }
            int hr = int(v);
            if (hr < 0)
                hr = 0;
            if (hr > 9999)
                hr = 9999;
            std::string txt = hr > 999 ? fmt("%d", hr) : fmt("%03d", hr);
            int n = int(txt.size());
            const int S = (n > 3) ? 13 : 18; // HASHG_S De Mi Firmware
            int ancho = (n * 6 - 1) * S;
            int x0 = (320 - ancho) / 2;
            int y0 = (170 - 7 * S) / 2;

            c.gfx.fillRect(0, 0, 320, 170, c565(C_BLACK));
            c.gfx.text(316, 152, unidad, 14, c565(C_LIGHTGREY), 2);
            uint16_t color = HASHG_COLORES[hashgColor];
            for (int d = 0; d < n; d++)
            {
                int g = txt[d] - '0';
                int xd = x0 + d * 6 * S;
                for (int f = 0; f < 7; f++)
                {
                    int k = 0;
                    while (k < 5)
                    {
                        if (!(HASHG_FONT[g][k] & (1 << f)))
                        {
                            k++;
                            continue;
                        }
                        int ini = k;
                        while (k < 5 && (HASHG_FONT[g][k] & (1 << f)))
                            k++;
                        c.gfx.fillRect(xd + ini * S, y0 + f * S, (k - ini) * S, S,
                                       c565(color));
                    }
                }
            }
        }

    } // Namespace

    bool drawBlk0(ScreenContext &c)
    {
        if (c.screenIndex < 0 || c.screenIndex > 9)
            return false;
        bool entered = scr::entered(c);
        static double lastT = -1;
        double dt = (entered || lastT < 0) ? 0.0 : c.timeSec - lastT;
        if (dt < 0)
            dt = 0;
        lastT = c.timeSec;
        switch (c.screenIndex)
        {
        case 0:
            pantalla0(c);
            break;
        case 1:
            pantalla1(c);
            break;
        case 2:
            pantalla2(c);
            break;
        case 3:
            pantalla3(c);
            break;
        case 4:
            pantalla4(c, entered, dt);
            break;
        case 5:
            pantalla5(c);
            break;
        case 6:
            pantalla6(c);
            break;
        case 7:
            pantalla7(c, entered, dt);
            break;
        case 8:
            pantalla8(c);
            break;
        case 9:
            pantalla9(c);
            break;
        }
        return true;
    }

} // Namespace M8ax