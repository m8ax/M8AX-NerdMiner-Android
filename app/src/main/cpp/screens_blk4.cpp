// M8AX - Pantallas 40 A 50, Como En Mi Firmware ( Esp23_2432s028r.cpp )
// 40 Dado/Moneda, 41 Notas, 42 Calculadora, 43 Simon, 44 Conecta 4,
// 45 QR, 46 Cine MSX, 47 Simulaciones ( En screens.cpp ), 48 Gracias,
// 49 Mensaje, 50 SOS.
// Coordenadas, Colores, Textos Y Logica Como Los Tenia. Lo Que Se Tocaba
// Con El Dedo Ahora Va Con Raton Y Teclado. Se Repinta Todo Cada Frame;
// El Estado Avanza Con c.timeSec Y Los Sorteos Salen 1 vez/s, Como En
// La CYD. Si Salen Cada Frame, No Paran De Cambiar.
#include "screens_common.hpp"
#include "leds.hpp"
#ifndef _WIN32
#include "android_bridge.hpp" // La MAC En Vivo, La De Telegram
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <string>
#include <vector>

namespace m8ax
{
    namespace
    {

        constexpr uint16_t kBlack = 0x0000, kWhite = 0xFFFF, kRed = 0xF800,
                           kGreen = 0x07E0, kBlue = 0x001F, kCyan = 0x07FF,
                           kMagenta = 0xF81F, kYellow = 0xFFE0, kOrange = 0xFDA0,
                           kGreenYellow = 0xB7E0, kPink = 0xFE19, kViolet = 0x915C,
                           kSkyBlue = 0x867D, kGold = 0xFEA0, kDarkCyan = 0x03EF,
                           kDarkGrey = 0x7BEF, kLightGrey = 0xD69A;
        constexpr uint16_t kColors[15] = {kWhite, kRed, kGreen, kBlue, kYellow, kCyan,
                                          kMagenta, kOrange, kGreenYellow, kPink,
                                          kViolet, kSkyBlue, 0x04FF, kGold, 0xF810};

        int rnd(int n)
        { // esp_random() % N
            static std::mt19937 rng{uint32_t(std::chrono::steady_clock::now()
                                                 .time_since_epoch()
                                                 .count()) ^
                                    uint32_t(std::random_device{}())};
            return int(rng() % uint32_t(n));
        }
        uint32_t rnd32()
        {
            static std::mt19937 rng{uint32_t(std::chrono::steady_clock::now()
                                                 .time_since_epoch()
                                                 .count()) ^
                                    0x9E3779B9u};
            return rng();
        }

        // Texto Con Datum TFT, Como Siempre: TL ( x,Y Esquina ), MC ( Centro ),
        // TR ( x Borde Derecho ), TC ( x Centro, Y Arriba ). Size En px:
        // Font1 Tam1=8, Tam2=16, Tam3=24; Font2 Tam1=16 ( El Alto De La
        // Fuente 2 De TFT_eSPI ).
        void txtTL(ScreenContext &c, int x, int y, const std::string &s, int size,
                   uint16_t colr)
        {
            c.gfx.text(x, y, s, size, c565(colr), 0);
        }
        void txtMC(ScreenContext &c, int cx, int cy, const std::string &s, int size,
                   uint16_t colr)
        {
            // Ojo Al Centrar En Vertical: Con Segoe La Caja Lleva Aire Por Encima De
            // La Mayuscula ( Base A ~1,08*Size, Mayuscula ~0,70*Size ). Si Centras
            // La Caja, La Letra Queda ~0,23*Size Baja. La Subo Eso Y Queda En Cy.
            int subida = int(size * 0.23f + 0.5f);
            c.gfx.text(cx, cy - size / 2 - subida, s, size, c565(colr), 1);
        }
        void txtTR(ScreenContext &c, int x, int y, const std::string &s, int size,
                   uint16_t colr)
        {
            c.gfx.text(x, y, s, size, c565(colr), 2);
        }
        void txtTC(ScreenContext &c, int cx, int y, const std::string &s, int size,
                   uint16_t colr)
        {
            c.gfx.text(cx, y, s, size, c565(colr), 1);
        }

        // Cabecera De Los Juegos: [<] [>] ................ [LUZ]
        // ( Notas/Calculadora/Simon/Conecta 4 ). LUZ Va En x=256..317, Y=1..18
        // Y El Hueco De Los LEDs Queda A Su Izquierda, x~217..252, Y~5..15
        // ( Centros 222/234/246, Cy=10 ). Ahi No Dibujo Nada.
        void headerButtons(ScreenContext &c)
        {
            c.gfx.fillRoundRect(2, 1, 44, 18, 4, c565(0x0416));
            txtMC(c, 24, 10, "<", 16, kWhite);
            c.gfx.fillRoundRect(50, 1, 44, 18, 4, c565(0x0416));
            txtMC(c, 72, 10, ">", 16, kWhite);
            c.gfx.fillRoundRect(256, 1, 62, 18, 4, c565(0x4208));
            txtMC(c, 287, 10, "LUZ", 16, kWhite);
        }
        void goScreen(ScreenContext &c, int idx)
        {
            if (c.state)
                c.state->screen = ((idx % SCREEN_COUNT) + SCREEN_COUNT) % SCREEN_COUNT;
        }
        void toggleLuz(ScreenContext &c)
        { // Esp32_2432S028R_AlternateScreenState()
            if (c.state)
                c.state->screenOn = !c.state->screenOn.load();
        }
        // Clic En La Cabecera De Los Juegos ( Y < yLim ): < Anterior, >
        // Siguiente Y LUZ Apaga O Enciende. True Si El Clic Era De Ahi.
        bool headerClick(ScreenContext &c, int yLim)
        {
            if (!c.input.clicked || c.input.clickY >= yLim)
                return false;
            if (c.input.clickX < 48)
            {
                goScreen(c, c.screenIndex - 1);
                return true;
            }
            if (c.input.clickX < 96)
            {
                goScreen(c, c.screenIndex + 1);
                return true;
            }
            if (c.input.clickX >= 250)
            {
                toggleLuz(c);
                return true;
            }
            return false;
        }
        // C4Cab(): Hora A La Izquierda, Hashrate A La Derecha ( Simon Y Conecta
        // 4 ). El Hashrate Acaba En x=212, Antes 250, Para Dejar Libre El Hueco
        // De Los LEDs ( x~217..252 ). Hora x=102..~137, Hashrate x~164..212,
        // Y=7, Tam 8, Unidad Con hashUnit.
        void cabHoraHash(ScreenContext &c)
        {
            auto tm = scr::localNow();
            char hora[16];
            snprintf(hora, sizeof hora, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
            txtTL(c, 102, 7, hora, 8, kWhite);
            txtTR(c, 212, 7, scr::hashOrig(c) + " " + scr::hashUnit(c), 8, kCyan);
        }

        // El Cartel De "No Toques" Del Cine/SOS, Al Tocar Abajo En El Centro ( 1 s )
        double g_cartelUntil = -1;
        int g_cartelScreen = -1;
        bool g_cartelIngles = false;
        uint16_t g_cartelColor = kWhite;
        bool cartelActivo(ScreenContext &c)
        {
            return g_cartelScreen == c.screenIndex && c.timeSec < g_cartelUntil;
        }
        void cartelLanza(ScreenContext &c)
        {
            g_cartelScreen = c.screenIndex;
            g_cartelUntil = c.timeSec + 1.0; // Delay(1000) Del Firmware
            g_cartelIngles = rnd(2) != 0;
            g_cartelColor = kColors[rnd(15)];
        }
        void cartelPinta(ScreenContext &c)
        {
            c.gfx.fillRect(0, 0, FB_W, FB_H, c565(kBlack));
            if (g_cartelIngles)
            {
                txtMC(c, 160, 84, "Don't Touch!", 24, g_cartelColor);
                txtMC(c, 160, 132, "Why Are You", 24, g_cartelColor);
                txtMC(c, 160, 162, "Touching?", 24, g_cartelColor);
            }
            else
            {
                txtMC(c, 160, 96, "\xC2\xA1No Toques!", 24, g_cartelColor);
                txtMC(c, 160, 144, "\xC2\xBFPor Qu\xC3\xA9 Tocas?", 24, g_cartelColor);
            }
        }
        // Tocar En Cine/SOS: Centro-Abajo, Cartel; Esquina De Arriba A La
        // Derecha, LUZ; Mitad Derecha, Siguiente; Mitad Izquierda, Anterior.
        void cineSosClick(ScreenContext &c)
        {
            if (!c.input.clicked || cartelActivo(c))
                return;
            int x = c.input.clickX, y = c.input.clickY;
            if (x > 109 && x < 211 && y > 185 && y < 241)
                cartelLanza(c);
            else if (x > 235 && y > 0 && y < 16)
                toggleLuz(c);
            else
                goScreen(c, c.screenIndex + (x > 160 ? 1 : -1));
        }

        // ---------------------------------------------------------------- 40: Dado Y Moneda
        std::string capitalizar(std::string p)
        {
            if (!p.empty())
                p[0] = char(std::toupper((unsigned char)p[0]));
            return p;
        }
        std::string numeroAEscrito(int num, bool esDecimal = false)
        {
            if (num < 0 || num > 9999)
                return "Numero Fuera De Rango";
            static const char *unidades[] = {"cero", "uno", "dos", "tres", "cuatro",
                                             "cinco", "seis", "siete", "ocho", "nueve"};
            static const char *especiales[] = {"Diez", "Once", "Doce", "Trece", "Catorce",
                                               "Quince", "Dieciseis", "Diecisiete",
                                               "Dieciocho", "Diecinueve"};
            static const char *decenas[] = {"", "", "Veinte", "Treinta", "Cuarenta",
                                            "Cincuenta", "Sesenta", "Setenta", "Ochenta",
                                            "Noventa"};
            static const char *centenas[] = {"", "Ciento", "Doscientos", "Trescientos",
                                             "Cuatrocientos", "Quinientos", "Seiscientos",
                                             "Setecientos", "Ochocientos", "Novecientos"};
            if (num == 100)
                return "Cien";
            if (num == 0)
                return "Cero";
            std::string r;
            if (esDecimal && num < 10)
                r += "Cero ";
            if (num >= 1000)
            {
                if (num / 1000 == 1)
                    r += "Mil";
                else
                    r += capitalizar(unidades[num / 1000]) + " Mil";
                num %= 1000;
                if (num > 0)
                    r += " ";
            }
            if (num >= 100)
            {
                r += (num == 100) ? "Cien" : capitalizar(centenas[num / 100]);
                num %= 100;
                if (num > 0)
                    r += " ";
            }
            if (num >= 10 && num <= 19)
            {
                r += capitalizar(especiales[num - 10]);
            }
            else
            {
                if (num >= 20)
                {
                    if (num == 20)
                        r += "Veinte";
                    else if (num < 30)
                    {
                        r += "Veinti";
                        if (num % 10 > 0)
                            r += unidades[num % 10];
                    }
                    else
                    {
                        r += capitalizar(decenas[num / 10]);
                        if (num % 10 > 0)
                            r += " Y " + capitalizar(unidades[num % 10]);
                    }
                }
                else if (num > 0)
                {
                    r += capitalizar(unidades[num]);
                }
            }
            return r;
        }

        void dibujarDado(ScreenContext &c, int numero, int x, int y)
        {
            c.gfx.rect(x - 30, y - 30, 60, 60, c565(kWhite));
            const int r = 5;
            auto punto = [&](int px, int py)
            { c.gfx.fillCircle(px, py, r, c565(kWhite)); };
            switch (numero)
            {
            case 1:
                punto(x, y);
                break;
            case 2:
                punto(x - 15, y - 15);
                punto(x + 15, y + 15);
                break;
            case 3:
                punto(x, y);
                punto(x - 15, y - 15);
                punto(x + 15, y + 15);
                break;
            case 4:
                punto(x - 15, y - 15);
                punto(x + 15, y - 15);
                punto(x - 15, y + 15);
                punto(x + 15, y + 15);
                break;
            case 5:
                punto(x, y);
                punto(x - 15, y - 15);
                punto(x + 15, y - 15);
                punto(x - 15, y + 15);
                punto(x + 15, y + 15);
                break;
            case 6:
                punto(x - 15, y - 15);
                punto(x + 15, y - 15);
                punto(x - 15, y);
                punto(x + 15, y);
                punto(x - 15, y + 15);
                punto(x + 15, y + 15);
                break;
            }
        }
        void dibujarMoneda(ScreenContext &c, int moneda, int x, int y)
        {
            c.gfx.drawCircle(x, y, 45, c565(kWhite));
            // Letra Tam7 ( 56 px ) En El Centro Del Circulo: C Verde, X Roja.
            // Align=1 Centra El Ancho Real En x. En Vertical, Con Segoe La
            // Mayuscula Va Baja En Su Caja, Asi Que El Borde Va A Y - 41 Y El Centro
            // De La Letra Cae En El Centro Del Circulo. Antes Y - 21 Y Quedaba
            // Pegada Abajo.
            const char *letra = moneda == 0 ? "C" : "X";
            c.gfx.text(x, y - 41, letra, 56, c565(moneda == 0 ? kGreen : kRed), 1);
        }

        void draw40(ScreenContext &c, bool entered)
        {
            static int fondoDado = 0, ultCambio = -1, dado = 1, moneda = 0;
            static double lastRoll = -1;
            auto tm = scr::localNow();
            int segundo = tm.tm_sec;
            if (entered)
            {
                fondoDado = 0;
                dado = rnd(6) + 1;
                moneda = rnd(2);
                lastRoll = c.timeSec;
            }
            // Cada 30 s (Segundo % 30 == 0) Un Fondo Al Azar Entre Los Cuatro
            if (segundo % 30 == 0)
            {
                if (segundo != ultCambio)
                {
                    fondoDado = rnd(4);
                    ultCambio = segundo;
                }
            }
            else
                ultCambio = -1;
            // En La CYD Esta Pantalla Entra 1 vez/s Y El Dado Y La Moneda Se
            // Sortean En Cada Entrada. Aqui Igual: Un Sorteo Por Segundo.
            if (c.timeSec - lastRoll >= 1.0)
            {
                dado = rnd(6) + 1;
                moneda = rnd(2);
                lastRoll = c.timeSec;
            }
            static const Img fondos[4] = {Img::ImagenM8AX, Img::RelojLunar,
                                          Img::Quote1, Img::Quote2};
            // Ningun Fondo Lleva El KH/s Impreso ( ImagenM8AX/RelojLunar Solo Llevan
            // El M8AX, Quote1/Quote2 Son Fotos ). Numero Y Unidad Van En Vivo Sobre
            // La Imagen. No Hay KH/s Viejo Que Tapar.
            drawImage(c.gfx, fondos[fondoDado], 0, 0);
            scr::bottomBar(c); // printPoolData()

            char horaStr[16], buf[64];
            snprintf(horaStr, sizeof horaStr, "%02d:%02d:%02d",
                     tm.tm_hour, tm.tm_min, tm.tm_sec);
            snprintf(buf, sizeof buf, "DADO - %d", dado);
            txtTL(c, 108, 88, buf, 8, kWhite);
            txtTL(c, 108, 99, std::string("MONEDA - ") + (moneda == 0 ? "CARA" : "CRUZ"),
                  8, kWhite);
            txtTL(c, 108, 110, horaStr, 8, kWhite);
            // Sin Linea TEMP: En PC No Hay Temperatura Del Chip Y Salia
            // "TEMP - -4 G". Fuera.
            txtTL(c, 46, 4, "EL DADO Y LA MONEDA", 16, kWhite);
            txtTL(c, 46, 27, "DE LA SUERTE", 16, kWhite);

            dibujarDado(c, dado, 60, 85);
            dibujarMoneda(c, moneda, 250, 80);

            // Hashrate En Letras ( Fuente 2 Tam1 = 16 px ), En (0,130).
            // TFT_eSPI Partia La Linea Al Llegar Al Borde Derecho; Aqui Igual.
            std::string cadena = scr::hashOrig(c);
            size_t punto = cadena.find('.');
            int parteEntera = std::atoi(cadena.c_str());
            std::string decimales = punto == std::string::npos ? "" : cadena.substr(punto + 1);
            int parteDecimal = std::atoi(decimales.c_str());
            if (decimales.size() == 1)
                parteDecimal *= 10;
            std::string letras = numeroAEscrito(parteEntera, false) + " Con " +
                                 numeroAEscrito(parteDecimal, true) + " " +
                                 scr::hashUnit(c) + ".";
            {
                int x = 0, y = 130;
                std::string linea;
                for (char ch : letras)
                {
                    if (x + c.gfx.textWidth(linea + ch, 16) > FB_W && !linea.empty())
                    {
                        txtTL(c, 0, y, linea, 16, kWhite);
                        y += 16;
                        linea.clear();
                    }
                    linea += ch;
                }
                if (!linea.empty())
                    txtTL(c, 0, y, linea, 16, kWhite);
            }
            txtTL(c, 115, 50, cadena, 16, kWhite);
            txtTL(c, 114, 69, " " + scr::hashUnit(c), 16, kWhite);
        }

        // ---------------------------------------------------------------- 41: Notas
        // Bloc De Notas Con El Teclado Siempre A La Vista. En PC Se Pulsa Con
        // El Raton Y Tambien Se Escribe Con El Teclado De Verdad ( Typed Y
        // Backspace ). La Nota Va A Notas.txt Junto Al config.ini; En La CYD
        // Iba A La NVS.
        constexpr int NTA_MAX = 1000, NTA_COLS = 52, NTA_ROWS = 8;
        constexpr int NTA_TX = 4, NTA_TY = 25, NTA_LH = 9, NTA_KY = 100, NTA_KH = 28;
        constexpr uint16_t NTA_C_TEC = 0x31A6, NTA_C_NUM = 0x2965, NTA_C_FN = 0x0416,
                           NTA_C_DEL = 0xB000, NTA_C_ENT = 0x07E0;
        enum
        {
            NTA_MAY = 256,
            NTA_SIM,
            NTA_IZQ,
            NTA_DER,
            NTA_ARR,
            NTA_ABA
        };
        static const char NTA_L0[4][11] = {"1234567890", "qwertyuiop", "asdfghjkl-",
                                           "zxcvbnm,.\b"};
        static const char NTA_L1[4][11] = {"1234567890", "!\"#$%&/()=", "?'+-*:;_@~",
                                           "<>[]{}\\^|\b"};
        struct NtaTec
        {
            int16_t x, w, code;
        };
        static const NtaTec NTA_B[8] = {{0, 32, NTA_MAY}, {32, 32, NTA_SIM}, {64, 28, NTA_IZQ}, {92, 28, NTA_DER}, {120, 28, NTA_ARR}, {148, 28, NTA_ABA}, {176, 96, 32}, {272, 48, 10}};
        struct NtaEstado
        {
            bool init = false, mayus = false, sim = false, dirty = false, cursor = true;
            int estado = 0; // 0 Guardado, 1 Sin Guardar, 2 Error
            int pos = 0, top = 0;
            double tCambio = 0, borraT = -1, curT = 0;
            int heldId = -1;
            double heldDesde = 0, ultRep = 0;
            std::string txt, filePath;
        };
        static NtaEstado nta;

        static std::string ntaRuta(ScreenContext &c)
        {
            std::string p = c.cfg.path;
            size_t slash = p.find_last_of("\\/");
            return (slash == std::string::npos ? std::string() : p.substr(0, slash + 1)) +
                   "Notas.txt";
        }
        static void ntaGuarda()
        {
            std::ofstream f(nta.filePath, std::ios::binary | std::ios::trunc);
            if (!f)
            {
                nta.estado = 2;
                return;
            }
            f << nta.txt;
            f.close();
            if (!f)
            {
                nta.estado = 2;
                return;
            }
            nta.estado = 0;
            nta.dirty = false;
        }
        static void ntaCarga(ScreenContext &c)
        {
            nta.filePath = ntaRuta(c);
            nta.txt.clear();
            nta.pos = nta.top = 0;
            std::ifstream f(nta.filePath, std::ios::binary);
            if (f)
            {
                std::string s((std::istreambuf_iterator<char>(f)),
                              std::istreambuf_iterator<char>());
                if ((int)s.size() > NTA_MAX)
                    s.resize(NTA_MAX);
                nta.txt = s;
                nta.pos = int(nta.txt.size());
                nta.estado = 0;
            }
            else
            {
                nta.estado = 0; // Sin Fichero Todavia: Nota Vacia, Como NVS Vacia
            }
            nta.dirty = false;
        }
        // Donde Empieza Cada Linea Que Se Ve ( 52 Columnas, Salto Con '\N' )
        static std::vector<int> ntaLineas()
        {
            std::vector<int> ini{0};
            int col = 0;
            for (int i = 0; i < (int)nta.txt.size(); i++)
            {
                if (nta.txt[i] == '\n')
                {
                    ini.push_back(i + 1);
                    col = 0;
                }
                else if (++col >= NTA_COLS)
                {
                    ini.push_back(i + 1);
                    col = 0;
                }
            }
            return ini;
        }
        static void ntaPosAFila(const std::vector<int> &ini, int pos, int &f, int &col)
        {
            f = 0;
            for (int k = (int)ini.size() - 1; k >= 0; k--)
                if (ini[k] <= pos)
                {
                    f = k;
                    break;
                }
            col = pos - ini[f];
        }
        static int ntaLongLinea(int iniPos)
        {
            int j = iniPos, m = 0;
            while (j < (int)nta.txt.size() && nta.txt[j] != '\n' && m < NTA_COLS)
            {
                j++;
                m++;
            }
            return m;
        }
        static int ntaCodigoDe(int r, int i)
        {
            if (r < 4)
            {
                const char (*L)[11] = nta.sim ? NTA_L1 : NTA_L0;
                char cc = L[r][i];
                if (!nta.sim && nta.mayus && cc >= 'a' && cc <= 'z')
                    cc -= 32;
                return (unsigned char)cc;
            }
            return NTA_B[i].code;
        }
        static bool ntaLocaliza(int x, int y, int &r, int &i)
        {
            if (y < NTA_KY || y >= NTA_KY + 5 * NTA_KH)
                return false;
            r = (y - NTA_KY) / NTA_KH;
            if (r < 4)
            {
                i = std::clamp(x / 32, 0, 9);
                return true;
            }
            for (i = 0; i < 8; i++)
                if (x >= NTA_B[i].x && x < NTA_B[i].x + NTA_B[i].w)
                    return true;
            i = 7;
            return true;
        }
        // Devuelve: 0 Texto Cambiado, 1 Lleno, 2 Cambio El Teclado, 3 Solo Cursor
        static int ntaPulsa(int code)
        {
            switch (code)
            {
            case NTA_MAY:
                nta.mayus = !nta.mayus;
                return 2;
            case NTA_SIM:
                nta.sim = !nta.sim;
                return 2;
            case NTA_IZQ:
                if (nta.pos > 0)
                    nta.pos--;
                return 3;
            case NTA_DER:
                if (nta.pos < (int)nta.txt.size())
                    nta.pos++;
                return 3;
            case NTA_ARR:
            case NTA_ABA:
            {
                auto ini = ntaLineas();
                int f, col;
                ntaPosAFila(ini, nta.pos, f, col);
                int nf = code == NTA_ARR ? f - 1 : f + 1;
                if (nf >= 0 && nf < (int)ini.size())
                {
                    int ll = ntaLongLinea(ini[nf]);
                    nta.pos = ini[nf] + std::min(col, ll);
                }
                return 3;
            }
            case 8:
                if (nta.pos > 0)
                {
                    nta.txt.erase(size_t(nta.pos - 1), 1);
                    nta.pos--;
                }
                return 0;
            default:
                if ((int)nta.txt.size() >= NTA_MAX)
                    return 1;
                nta.txt.insert(size_t(nta.pos), 1, char(code));
                nta.pos++;
                return 0;
            }
        }
        static void ntaTecla(ScreenContext &c, int r, int i)
        {
            int res = ntaPulsa(ntaCodigoDe(r, i));
            gameLedFlash(true, false, false, res == 1 ? 120 : 20); // Tecla Roja; Texto Lleno, Larga
            if (res == 0)
            {
                nta.dirty = true;
                nta.estado = 1;
                nta.tCambio = c.timeSec;
            }
            nta.cursor = true;
            nta.curT = c.timeSec;
        }
        static void ntaDibujaTecla(ScreenContext &c, int r, int i, bool pulsada)
        {
            int code = ntaCodigoDe(r, i);
            int x = r < 4 ? i * 32 : NTA_B[i].x;
            int w = r < 4 ? 32 : NTA_B[i].w;
            int y = NTA_KY + r * NTA_KH;
            uint16_t bg = NTA_C_TEC, fg = kWhite;
            if (r == 0)
                bg = NTA_C_NUM;
            if (code == 8)
                bg = NTA_C_DEL;
            else if (r == 4)
            {
                if (code == NTA_MAY)
                {
                    bg = nta.mayus ? kYellow : NTA_C_FN;
                    fg = nta.mayus ? kBlack : kWhite;
                }
                else if (code == NTA_SIM)
                {
                    bg = nta.sim ? kOrange : NTA_C_FN;
                    fg = nta.sim ? kBlack : kWhite;
                }
                else if (code == 10)
                {
                    bg = NTA_C_ENT;
                    fg = kBlack;
                }
                else if (code != 32)
                    bg = NTA_C_FN;
            }
            if (pulsada)
            {
                bg = kWhite;
                fg = kBlack;
            }
            c.gfx.fillRect(x, y, w, NTA_KH, c565(kBlack));
            c.gfx.fillRoundRect(x + 1, y + 1, w - 2, NTA_KH - 2, 5, c565(bg));
            int cx = x + w / 2, cy = y + NTA_KH / 2;
            if (code >= NTA_IZQ && code <= NTA_ABA)
            {
                if (code == NTA_IZQ)
                    c.gfx.fillTriangle(cx + 6, cy - 7, cx + 6, cy + 7, cx - 6, cy, c565(fg));
                else if (code == NTA_DER)
                    c.gfx.fillTriangle(cx - 6, cy - 7, cx - 6, cy + 7, cx + 6, cy, c565(fg));
                else if (code == NTA_ARR)
                    c.gfx.fillTriangle(cx - 7, cy + 5, cx + 7, cy + 5, cx, cy - 6, c565(fg));
                else
                    c.gfx.fillTriangle(cx - 7, cy - 5, cx + 7, cy - 5, cx, cy + 6, c565(fg));
                return;
            }
            const char *lab;
            char single[2] = {char(code), 0};
            int tam = 8;
            if (code == 8)
                lab = "DEL";
            else if (code == NTA_MAY)
                lab = "MAY";
            else if (code == NTA_SIM)
                lab = nta.sim ? "abc" : "SIM";
            else if (code == 10)
                lab = "ENT";
            else if (code == 32)
                lab = "ESPACIO";
            else
            {
                lab = single;
                tam = 16;
            }
            txtMC(c, cx, cy, lab, tam, fg);
        }

        void draw41(ScreenContext &c, bool /*Entered*/)
        {
            if (!nta.init)
            {
                nta = NtaEstado{};
                nta.init = true;
                ntaCarga(c);
            }
            if (c.input.typed == '\r')
                ntaTecla(c, 4, 7); // ENTER
            else if (c.input.typed >= 32 && c.input.typed < 127)
            {
                int res = ntaPulsa((unsigned char)c.input.typed);
                gameLedFlash(true, false, false, res == 1 ? 120 : 20);
                if (res == 0)
                {
                    nta.dirty = true;
                    nta.estado = 1;
                    nta.tCambio = c.timeSec;
                }
                nta.cursor = true;
                nta.curT = c.timeSec;
            }
            if (c.input.backspace)
            {
                int res = ntaPulsa(8);
                gameLedFlash(true, false, false, res == 1 ? 120 : 20);
                if (res == 0)
                {
                    nta.dirty = true;
                    nta.estado = 1;
                    nta.tCambio = c.timeSec;
                }
                nta.cursor = true;
                nta.curT = c.timeSec;
            }
            if (c.input.clicked)
            {
                int x = c.input.clickX, y = c.input.clickY;
                int r, i;
                bool sobre = ntaLocaliza(x, y, r, i);
                nta.heldId = sobre ? r * 16 + i : -1;
                nta.heldDesde = nta.ultRep = c.timeSec;
                if (y < 21)
                {
                    if (x < 48)
                        goScreen(c, c.screenIndex - 1);
                    else if (x < 96)
                        goScreen(c, c.screenIndex + 1);
                    else if (x >= 98 && x < 170)
                    { // BORRAR: Dos Veces En 3 s
                        if (nta.borraT >= 0 && c.timeSec - nta.borraT < 3.0)
                        {
                            nta.txt.clear();
                            nta.pos = nta.top = 0;
                            nta.dirty = true;
                            nta.estado = 1;
                            nta.tCambio = c.timeSec;
                            nta.borraT = -1;
                        }
                        else
                            nta.borraT = c.timeSec;
                    }
                    else if (x >= 250)
                        toggleLuz(c);
                }
                else if (y < NTA_KY)
                {
                    // Tocar En El Texto: El Cursor Salta Ahi
                    if (y >= 24 && y < NTA_TY + NTA_ROWS * NTA_LH)
                    {
                        auto ini = ntaLineas();
                        int fila = std::clamp(nta.top + (y - NTA_TY) / NTA_LH, 0,
                                              (int)ini.size() - 1);
                        int col = std::max(0, (x - NTA_TX) / 6);
                        int ll = ntaLongLinea(ini[fila]);
                        nta.pos = ini[fila] + std::min(col, ll);
                        nta.cursor = true;
                        nta.curT = c.timeSec;
                    }
                }
                else if (sobre)
                    ntaTecla(c, r, i);
            }
            // DEL Y Cursores Se Repiten Si Se Mantiene El Raton Pulsado
            if (c.input.mouseDown && nta.heldId >= 0)
            {
                int r, i;
                if (ntaLocaliza(c.input.mouseX, c.input.mouseY, r, i) &&
                    r * 16 + i == nta.heldId &&
                    c.timeSec - nta.heldDesde > 0.450 && c.timeSec - nta.ultRep > 0.080)
                {
                    int code = ntaCodigoDe(r, i);
                    if (code == 8 || (code >= NTA_IZQ && code <= NTA_ABA))
                    {
                        nta.ultRep = c.timeSec;
                        ntaTecla(c, r, i);
                    }
                }
            }
            else
                nta.heldId = -1;
            if (nta.borraT >= 0 && c.timeSec - nta.borraT >= 3.0)
                nta.borraT = -1;
            if (c.timeSec - nta.curT >= 0.5)
            { // Cursor Parpadeando
                nta.curT = c.timeSec;
                nta.cursor = !nta.cursor;
            }
            if (nta.dirty && c.timeSec - nta.tCambio > 3.0)
                ntaGuarda();

            c.gfx.fillRect(0, 0, FB_W, FB_H, c565(kBlack));
            headerButtons(c);
            bool seguro = nta.borraT >= 0;
            c.gfx.fillRoundRect(98, 1, 70, 18, 4, c565(seguro ? kRed : NTA_C_DEL));
            txtMC(c, 133, 10, seguro ? "SEGURO?" : "BORRAR", 8, kWhite);
            char buf[32];
            snprintf(buf, sizeof buf, "%d/%d", int(nta.txt.size()), NTA_MAX);
            // Tam 7, Antes 8: Asi "SIN GUARDAR" Acaba En x~214 Y Deja Libre El
            // Hueco De Los LEDs A La Izquierda De LUZ ( x~217..252, Ver headerButtons )
            txtTL(c, 172, 2, buf, 7, kWhite);
            const char *est = nta.estado == 0   ? "GUARDADO"
                              : nta.estado == 1 ? "SIN GUARDAR"
                                                : "ERROR NVS";
            txtTL(c, 172, 12, est, 7,
                  nta.estado == 0 ? kGreen : nta.estado == 1 ? kOrange
                                                             : kRed);
            c.gfx.rect(0, 22, 320, 78, c565(kDarkCyan));

            auto ini = ntaLineas();
            int ntaN = int(ini.size());
            int f, col;
            ntaPosAFila(ini, nta.pos, f, col);
            if (f < nta.top)
                nta.top = f;
            else if (f >= nta.top + NTA_ROWS)
                nta.top = f - NTA_ROWS + 1;
            if (nta.top < 0)
                nta.top = 0;
            for (int r = 0; r < NTA_ROWS; r++)
            {
                int k = nta.top + r;
                if (k >= ntaN)
                    break;
                int m = 0;
                for (int j = ini[k];
                     j < (int)nta.txt.size() && m < NTA_COLS && nta.txt[j] != '\n'; j++, m++)
                    // Rejilla Original De 6 px Por Caracter
                    txtTL(c, NTA_TX + m * 6, NTA_TY + r * NTA_LH,
                          std::string(1, nta.txt[j]), 8, kWhite);
            }
            if (ntaN > NTA_ROWS)
            {
                int h = std::max(6, 74 * NTA_ROWS / ntaN);
                int y = 24 + (74 - h) * nta.top / (ntaN - NTA_ROWS);
                c.gfx.fillRect(316, y, 3, h, c565(kDarkGrey));
            }
            {
                int r = f - nta.top;
                if (r >= 0 && r < NTA_ROWS)
                {
                    int cc = std::min(col, NTA_COLS - 1);
                    int x = NTA_TX + cc * 6, y = NTA_TY + r * NTA_LH;
                    char ch = (nta.pos < (int)nta.txt.size() && nta.txt[nta.pos] != '\n')
                                  ? nta.txt[nta.pos]
                                  : ' ';
                    c.gfx.fillRect(x, y, 6, 8, c565(nta.cursor ? kWhite : kBlack));
                    txtTL(c, x, y, std::string(1, ch), 8, nta.cursor ? kBlack : kWhite);
                }
            }
            int pr = -1, pi = -1;
            bool pulsada = c.input.mouseDown &&
                           ntaLocaliza(c.input.mouseX, c.input.mouseY, pr, pi);
            for (int r = 0; r < 4; r++)
                for (int i = 0; i < 10; i++)
                    ntaDibujaTecla(c, r, i, pulsada && pr == r && pi == i);
            for (int i = 0; i < 8; i++)
                ntaDibujaTecla(c, 4, i, pulsada && pr == 4 && pi == i);
        }

        // ---------------------------------------------------------------- 42: Calculadora
        // Cuentas Con Enteros: + - * / ^ % ( ) Sqrt( ) Y ANS. El Resultado Va
        // En Gris Mientras Escribes Y En Verde Al Pulsar =. La Cuenta Se Queda
        // Aunque Salgas Y Vuelvas.
        constexpr int CAL_MAXLEN = 60, CAL_KY = 78, CAL_KW = 64, CAL_KH = 32;
        constexpr uint16_t CAL_C_NUM = 0x2965, CAL_C_OP = 0xFD20, CAL_C_FN = 0x0416,
                           CAL_C_CLR = 0xF800, CAL_C_EQ = 0x07E0;
        struct CalEstado
        {
            bool done = false, err = false;
            std::string expr, ans;
        };
        static CalEstado calS;
        struct CalTecla
        {
            const char *lab, *ins;
            uint16_t bg, fg;
        };
        static const CalTecla CAL_T[5][5] = {
            {{"C", "C", CAL_C_CLR, kWhite}, {"DEL", "DEL", CAL_C_FN, kWhite}, {"(", "(", CAL_C_FN, kWhite}, {")", ")", CAL_C_FN, kWhite}, {"/", "/", CAL_C_OP, kBlack}},
            {{"7", "7", CAL_C_NUM, kWhite}, {"8", "8", CAL_C_NUM, kWhite}, {"9", "9", CAL_C_NUM, kWhite}, {"x^2", "^2", CAL_C_FN, kWhite}, {"x", "*", CAL_C_OP, kBlack}},
            {{"4", "4", CAL_C_NUM, kWhite}, {"5", "5", CAL_C_NUM, kWhite}, {"6", "6", CAL_C_NUM, kWhite}, {"sqrt", "sqrt(", CAL_C_FN, kWhite}, {"-", "-", CAL_C_OP, kBlack}},
            {{"1", "1", CAL_C_NUM, kWhite}, {"2", "2", CAL_C_NUM, kWhite}, {"3", "3", CAL_C_NUM, kWhite}, {"%", "%", CAL_C_FN, kWhite}, {"+", "+", CAL_C_OP, kBlack}},
            {{"^", "^", CAL_C_FN, kWhite}, {"0", "0", CAL_C_NUM, kWhite}, {".", ".", CAL_C_NUM, kWhite}, {"ANS", "ANS", CAL_C_FN, kWhite}, {"=", "=", CAL_C_EQ, kBlack}}};

        // El Que Hace La Cuenta: + - * / ^ % ( ) Sqrt( ) Y Menos Unario, Como En Mi Firmware
        struct CalParser
        {
            const char *p;
            bool err = false;
            double expr()
            {
                double v = ter();
                while (*p == '+' || *p == '-')
                {
                    char o = *p++;
                    double w = ter();
                    v = o == '+' ? v + w : v - w;
                }
                return v;
            }
            double ter()
            {
                double v = una();
                while (*p == '*' || *p == '/')
                {
                    char o = *p++;
                    double w = una();
                    if (o == '*')
                        v *= w;
                    else
                    {
                        if (w == 0)
                        {
                            err = true;
                            return 0;
                        }
                        v /= w;
                    }
                }
                return v;
            }
            double una()
            {
                if (*p == '-')
                {
                    p++;
                    return -una();
                }
                if (*p == '+')
                {
                    p++;
                    return una();
                }
                return pot();
            }
            double pot()
            {
                double b = post();
                if (*p == '^')
                {
                    p++;
                    return std::pow(b, una());
                }
                return b;
            }
            double post()
            {
                double v = pri();
                while (*p == '%')
                {
                    p++;
                    v /= 100.0;
                }
                return v;
            }
            double pri()
            {
                if (*p == '(')
                {
                    p++;
                    double v = expr();
                    if (*p == ')')
                        p++;
                    else if (*p)
                        err = true; // Si Se Acaba, El Parentesis Se Cierra Solo
                    return v;
                }
                if (!std::strncmp(p, "sqrt(", 5))
                {
                    p += 5;
                    double v = expr();
                    if (*p == ')')
                        p++;
                    else if (*p)
                        err = true;
                    if (v < 0)
                        err = true;
                    return err ? 0 : std::sqrt(v);
                }
                if ((*p >= '0' && *p <= '9') || *p == '.')
                {
                    char *e;
                    double v = std::strtod(p, &e);
                    if (e == p)
                    {
                        err = true;
                        return 0;
                    }
                    p = e;
                    return v;
                }
                err = true;
                return 0;
            }
        };
        static bool calEval(const std::string &s, double &out)
        {
            if (s.empty())
                return false;
            CalParser ps{s.c_str()};
            double v = ps.expr();
            if (ps.err || *ps.p || std::isnan(v) || std::isinf(v))
                return false;
            out = v;
            return true;
        }
        static std::string calFmt(double v)
        {
            if (std::fabs(v) < 1e-12)
                v = 0;
            char b[32];
            snprintf(b, sizeof b, "%.10g", v);
            return b;
        }
        static void calBorra()
        {
            calS.expr.clear();
            calS.done = calS.err = false;
        }
        // Devuelve 0 Tecla Normal, 1 Resultado Bueno, 2 Error
        static int calPulsa(const char *insIn)
        {
            std::string ins = insIn;
            if (ins == "C")
            {
                calBorra();
                return 0;
            }
            if (ins == "DEL")
            {
                if (calS.done || calS.err)
                    calBorra();
                else if (calS.expr.size() >= 5 &&
                         calS.expr.compare(calS.expr.size() - 5, 5, "sqrt(") == 0)
                    calS.expr.resize(calS.expr.size() - 5);
                else if (!calS.expr.empty())
                    calS.expr.pop_back();
                return 0;
            }
            if (ins == "=")
            {
                double v;
                if (calS.expr.empty())
                    return 0;
                if (calEval(calS.expr, v))
                {
                    calS.ans = calFmt(v);
                    calS.done = true;
                    calS.err = false;
                    return 1;
                }
                calS.err = true;
                calS.done = false;
                return 2;
            }
            bool esAns = ins == "ANS";
            if (esAns)
            {
                if (calS.ans.empty())
                    return 0;
                ins = calS.ans;
            }
            if (calS.err)
                calBorra();
            if (calS.done)
            {
                bool esOp = ins[0] == '+' || ins[0] == '-' || ins[0] == '*' ||
                            ins[0] == '/' || ins[0] == '^' || ins[0] == '%';
                calS.expr = (!esAns && esOp) ? calS.ans : "";
                calS.done = false;
            }
            if (ins == ".")
            {
                bool hay = false;
                for (int i = int(calS.expr.size()) - 1;
                     i >= 0 && ((calS.expr[i] >= '0' && calS.expr[i] <= '9') ||
                                calS.expr[i] == '.');
                     i--)
                    if (calS.expr[i] == '.')
                        hay = true;
                if (hay)
                    return 0;
                if (calS.expr.empty() ||
                    !(calS.expr.back() >= '0' && calS.expr.back() <= '9'))
                    ins = "0.";
            }
            if (int(calS.expr.size() + ins.size()) > CAL_MAXLEN)
                return 0;
            calS.expr += ins;
            return 0;
        }

        void draw42(ScreenContext &c, bool /*Entered*/)
        {
            if (c.input.clicked && !headerClick(c, 20))
            {
                int x = c.input.clickX, y = c.input.clickY;
                if (x >= 0 && y >= CAL_KY && y < CAL_KY + 5 * CAL_KH)
                {
                    int col = std::min(x / CAL_KW, 4);
                    int r = (y - CAL_KY) / CAL_KH;
                    int res = calPulsa(CAL_T[r][col].ins);
                    // Tecla Rojo Corto (35), Resultado Verde (180), Error Rojo Largo (180)
                    if (res == 1)
                        gameLedFlash(false, true, false, 180);
                    else
                        gameLedFlash(true, false, false, res == 2 ? 180 : 35);
                }
            }
            c.gfx.fillRect(0, 0, FB_W, FB_H, c565(kBlack));
            headerButtons(c);
            // Hashrate Centrado En x=175, Acaba En x~197: El Hueco De Los LEDs x~217..252 Queda Libre
            txtTC(c, 175, 7, scr::hashOrig(c) + " " + scr::hashUnit(c), 8, kCyan);
            c.gfx.rect(0, 22, 320, 52, c565(kDarkCyan));
            std::string vis = calS.expr.size() > 25
                                  ? calS.expr.substr(calS.expr.size() - 25)
                                  : calS.expr;
            c.gfx.textFit(314, 26, vis, 16, c565(kWhite), 2, 308); // Que Quepa Siempre
            std::string res;
            uint16_t colRes = kWhite;
            double v;
            if (calS.err)
            {
                res = "ERROR";
                colRes = kRed;
            }
            else if (calS.done)
            {
                res = calS.ans;
                colRes = kGreen;
            }
            else if (calS.expr.empty())
            {
                res = "0";
                colRes = 0x4208;
            }
            else if (calEval(calS.expr, v))
            {
                res = calFmt(v);
                colRes = 0xBDF7;
            }
            c.gfx.textFit(314, 46, res, res.size() <= 16 ? 24 : 16, c565(colRes), 2, 308);
            for (int r = 0; r < 5; r++)
                for (int col = 0; col < 5; col++)
                {
                    const CalTecla &k = CAL_T[r][col];
                    int x = col * CAL_KW, y = CAL_KY + r * CAL_KH;
                    bool pulsada = c.input.mouseDown &&
                                   c.input.mouseX >= x && c.input.mouseX < x + CAL_KW &&
                                   c.input.mouseY >= y && c.input.mouseY < y + CAL_KH;
                    uint16_t bg = pulsada ? kWhite : k.bg;
                    uint16_t fg = pulsada ? kBlack : k.fg;
                    c.gfx.fillRoundRect(x + 2, y + 2, CAL_KW - 4, CAL_KH - 4, 6, c565(bg));
                    txtMC(c, x + CAL_KW / 2, y + CAL_KH / 2, k.lab,
                          std::strlen(k.lab) == 1 ? 24 : 16, fg);
                }
        }

        // ---------------------------------------------------------------- 43: Simon
        constexpr int SMN_MAX = 100, SMN_W = 110, SMN_H = 106, SMN_PX = 230, SMN_PW = 88;
        enum
        {
            SMN_PARADO,
            SMN_PAUSA,
            SMN_MUESTRA,
            SMN_TURNO,
            SMN_BIEN,
            SMN_FIN
        };
        struct SmnEstado
        {
            int fase = SMN_PARADO, largo = 0, paso = 0, record = 0;
            int motivo = 0;   // 0 Fallo, 1 Sin Tiempo, 2 Completado
            int correcto = 0; // El Color Que Tocaba, Para Ensenarlo Al Fallar
            int luz = 0;      // 0 Ninguno, 1-4 Color Encendido
            int parpadeos = 0;
            double t = 0;
            uint8_t sec[SMN_MAX] = {0};
        };
        static SmnEstado smn;
        //                                    Verde   Rojo    Amarillo Azul
        static const uint16_t SMN_OFF[4] = {0x0320, 0x6800, 0x7BC0, 0x000E};
        static const uint16_t SMN_ON[4] = {0x07E0, 0xF800, 0xFFE0, 0x3CDF};

        static void smnSiguiente(ScreenContext &c)
        {
            smn.sec[smn.largo++] = uint8_t(rnd(4));
            smn.paso = 0;
            smn.fase = SMN_PAUSA;
            smn.t = c.timeSec;
        }
        static void smnTermina(ScreenContext &c, int motivo)
        {
            // Perfecto: Verde 600 ms; Fallo O Sin Tiempo: Rojo 400 ms
            if (motivo == 2)
                gameLedFlash(false, true, false, 600);
            else
                gameLedFlash(true, false, false, 400);
            smn.luz = 0;
            smn.fase = SMN_FIN;
            smn.motivo = motivo;
            smn.parpadeos = motivo == 2 ? 6 : 0;
            smn.t = c.timeSec;
        }
        static void smnPulsa(ScreenContext &c, int p)
        {
            if (smn.fase != SMN_TURNO)
                return;
            if (p != smn.sec[smn.paso])
            {
                smn.correcto = smn.sec[smn.paso];
                smnTermina(c, 0);
                return;
            }
            smn.luz = p + 1;
            smn.t = c.timeSec;
            if (++smn.paso < smn.largo)
                return;
            if (smn.largo > smn.record)
                smn.record = smn.largo;
            if (smn.largo >= SMN_MAX)
                smnTermina(c, 2);
            else
                smn.fase = SMN_BIEN;
        }
        static void smnAvanza(ScreenContext &c)
        {
            double dt = c.timeSec - smn.t;
            double on = (smn.largo <= 5 ? 420 : smn.largo <= 12 ? 320
                                                                : 230) /
                        1000.0;
            double off = on / 3 + 0.040;
            switch (smn.fase)
            {
            case SMN_PAUSA:
                if (dt >= 0.800)
                {
                    smn.fase = SMN_MUESTRA;
                    smn.paso = 0;
                    smn.luz = smn.sec[0] + 1;
                    smn.t = c.timeSec;
                }
                break;
            case SMN_MUESTRA:
                if (smn.luz && dt >= on)
                {
                    smn.luz = 0;
                    smn.paso++;
                    smn.t = c.timeSec;
                }
                else if (!smn.luz && dt >= off)
                {
                    if (smn.paso < smn.largo)
                        smn.luz = smn.sec[smn.paso] + 1;
                    else
                    {
                        smn.paso = 0;
                        smn.fase = SMN_TURNO;
                    }
                    smn.t = c.timeSec;
                }
                break;
            case SMN_TURNO:
                if (smn.luz && dt >= 0.250)
                    smn.luz = 0;
                if (dt >= 10.0)
                { // SMN_TIEMPO: 10 s Para Cada Color
                    smn.correcto = smn.sec[smn.paso];
                    smnTermina(c, 1);
                }
                break;
            case SMN_BIEN:
                if (dt >= 0.350)
                {
                    smn.luz = 0;
                    smnSiguiente(c);
                }
                break;
            case SMN_FIN: // Parpadea Tres Veces El Color Que Tocaba
                if (smn.parpadeos < 6 && dt >= 0.280)
                {
                    smn.luz = (smn.parpadeos & 1) ? 0 : smn.correcto + 1;
                    smn.parpadeos++;
                    smn.t = c.timeSec;
                }
                break;
            default:
                break;
            }
        }

        void draw43(ScreenContext &c, bool entered)
        {
            if (entered)
            {
                // Si Volvemos Con Una Partida A Medias, Se Ensena Otra Vez La Secuencia
                if (smn.fase == SMN_BIEN)
                {
                    smn.sec[smn.largo++] = uint8_t(rnd(4));
                    smn.fase = SMN_PAUSA;
                }
                else if (smn.fase == SMN_MUESTRA || smn.fase == SMN_TURNO)
                    smn.fase = SMN_PAUSA;
                smn.paso = 0;
                smn.parpadeos = 6;
                smn.luz = 0;
                smn.t = c.timeSec;
            }
            if (c.input.clicked && !headerClick(c, 21) && c.input.clickY >= 21)
            {
                int x = c.input.clickX, y = c.input.clickY;
                if (x >= SMN_PX - 2)
                {
                    if (y >= 188)
                    { // JUGAR
                        smn.luz = 0;
                        smn.largo = 0;
                        smnSiguiente(c);
                    }
                }
                else
                {
                    smnPulsa(c, (x >= 114 ? 1 : 0) + (y >= 130 ? 2 : 0));
                }
            }
            smnAvanza(c);
            { // smnLed(): LED Del Color Del Boton Encendido; Al Apagar, Fuera
                static int luzAntes = 0;
                if (smn.luz)
                {
                    int p = smn.luz - 1;
                    gameLedSet(p == 1 || p == 2, p == 0 || p == 2, p == 3);
                }
                else if (luzAntes && smn.fase != SMN_FIN)
                    gameLedOff();
                luzAntes = smn.luz;
            }

            c.gfx.fillRect(0, 0, FB_W, FB_H, c565(kBlack));
            headerButtons(c);
            cabHoraHash(c);
            for (int p = 0; p < 4; p++)
            {
                int x = 2 + (p & 1) * (SMN_W + 4);
                int y = 23 + (p >> 1) * (SMN_H + 3);
                bool enc = smn.luz == p + 1;
                c.gfx.fillRoundRect(x, y, SMN_W, SMN_H, 14,
                                    c565(enc ? SMN_ON[p] : SMN_OFF[p]));
                c.gfx.drawRoundRect(x, y, SMN_W, SMN_H, 14,
                                    c565(enc ? kWhite : kDarkGrey));
                if (enc)
                    c.gfx.drawRoundRect(x + 1, y + 1, SMN_W - 2, SMN_H - 2, 13,
                                        c565(kWhite));
            }
            int pcx = SMN_PX + SMN_PW / 2;
            txtMC(c, pcx, 32, "SIMON", 16, kMagenta);
            txtMC(c, pcx, 50, "Nivel", 8, kLightGrey);
            txtMC(c, pcx, 70, std::to_string(smn.largo), 24, kWhite);
            txtMC(c, pcx, 102, "Record", 8, kLightGrey);
            txtMC(c, pcx, 122, std::to_string(smn.record), 24, kYellow);
            std::string l1 = "Pulsa", l2 = "JUGAR";
            uint16_t colr = kCyan;
            char buf[32];
            if (smn.fase == SMN_PAUSA || smn.fase == SMN_MUESTRA)
            {
                l1 = "Atento...";
                l2 = "Mira";
                colr = kYellow;
            }
            else if (smn.fase == SMN_TURNO)
            {
                snprintf(buf, sizeof buf, "%d de %d", smn.paso, smn.largo);
                l1 = "Tu Turno";
                l2 = buf;
                colr = kGreen;
            }
            else if (smn.fase == SMN_BIEN)
            {
                l1 = "Muy Bien!";
                l2 = "";
                colr = kGreen;
            }
            else if (smn.fase == SMN_FIN)
            {
                l1 = smn.motivo == 0   ? "Fallaste!"
                     : smn.motivo == 1 ? "Sin Tiempo!"
                                       : "Perfecto!";
                l2 = "Pulsa JUGAR";
                colr = smn.motivo == 2 ? kGreen : kRed;
            }
            txtMC(c, pcx, 154, l1, 8, colr);
            txtMC(c, pcx, 170, l2, 8, colr);
            c.gfx.fillRoundRect(SMN_PX, 190, SMN_PW, 46, 8, c565(0x0416));
            txtMC(c, pcx, 213, "JUGAR", 16, kWhite);
        }

        // ---------------------------------------------------------------- 44: Conecta 4
        // Tu Con Las Rojas Contra La CPU Con Las Amarillas. Minimax Con Poda
        // Alfa-Beta Sobre Bitboards, Como Lo Tenia. La Partida Sigue Donde La
        // Dejaste, No Se Pierde Por Salir.
        constexpr int C4_CS = 30, C4_X0 = 4, C4_Y0 = 24, C4_PX = 222, C4_PW = 96;
        constexpr uint16_t C4_AZUL = 0x0016, C4_MARCO = 0x041F;
        struct C4Estado
        {
            bool init = false;
            int turno = 0; // 0 = Tu, 1 = CPU
            int fin = 0;   // 0 Jugando, 1 Ganas Tu, 2 Gana La CPU, 3 Tablas
            int nivel = 1; // 0 Facil, 1 Normal, 2 Dificil
            int empieza = 1;
            int jugadas = 0;
            int marc[3] = {0, 0, 0};
            uint64_t fich[2] = {0, 0};
            uint64_t cuatro = 0;
            // Animacion De Caida (En La CYD Es Bloqueante, 20 ms Por Fila)
            bool anim = false;
            int animCol = 0, animRFin = 0, animQuien = 1;
            double animT0 = 0;
            double cpuAt = -1; // Cuando Mueve La CPU, Que Piensa 450 ms Como Minimo
        };
        static C4Estado c4;

        constexpr int C4_GANA = 100000, C4_INF = 1000000;
        static uint32_t c4Nodos;
        static int64_t c4LimiteMs;
        static bool c4Corte;
        static const uint8_t C4_ORDEN[7] = {3, 2, 4, 1, 5, 0, 6};
        static int64_t ahoraMs()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
        }
        static inline uint64_t c4Fondo(int col) { return 1ULL << (col * 7); }
        static inline uint64_t c4Col(int col) { return 0x3FULL << (col * 7); }
        static bool c4Cuatro(uint64_t p)
        {
            uint64_t m = p & (p >> 7);
            if (m & (m >> 14))
                return true;
            m = p & (p >> 6);
            if (m & (m >> 12))
                return true;
            m = p & (p >> 8);
            if (m & (m >> 16))
                return true;
            m = p & (p >> 1);
            return (m & (m >> 2)) != 0;
        }
        static uint64_t c4Linea(uint64_t p)
        {
            static const uint8_t D[4] = {1, 6, 7, 8};
            uint64_t r = 0;
            for (int i = 0; i < 4; i++)
            {
                int d = D[i];
                uint64_t m = p & (p >> d) & (p >> (2 * d)) & (p >> (3 * d));
                r |= m | (m << d) | (m << (2 * d)) | (m << (3 * d));
            }
            return r;
        }
        // M8AX - Contar Bits Y Buscar El Primer 1 A Mano, Sin __builtin_*, Que En
        // Visual Studio No Existe ( Error C3861 ). Para El Conecta 4 Sobran.
        static int c4Popcount(uint64_t x)
        {
            x = x - ((x >> 1) & 0x5555555555555555ULL);
            x = (x & 0x3333333333333333ULL) + ((x >> 2) & 0x3333333333333333ULL);
            x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
            return int((x * 0x0101010101010101ULL) >> 56);
        }
        static int c4Ctz(uint64_t x)
        { // Posicion Del Primer 1; Si No Hay, 64
            int n = 0;
            while (x && !(x & 1ULL))
            {
                x >>= 1;
                n++;
            }
            return x ? n : 64;
        }
        static int c4Treses(uint64_t p, uint64_t libre)
        {
            static const uint8_t D[4] = {1, 6, 7, 8};
            int n = 0;
            for (int i = 0; i < 4; i++)
            {
                int d = D[i];
                uint64_t p1 = p >> d, p2 = p >> (2 * d), p3 = p >> (3 * d);
                uint64_t l1 = libre >> d, l2 = libre >> (2 * d), l3 = libre >> (3 * d);
                n += c4Popcount((p & p1 & p2 & l3) | (libre & p1 & p2 & p3) |
                                (p & l1 & p2 & p3) | (p & p1 & l2 & p3));
            }
            return n;
        }
        static int c4Eval(uint64_t yo, uint64_t todo)
        {
            uint64_t el = yo ^ todo;
            uint64_t libre = 0;
            for (int col = 0; col < 7; col++)
                libre |= c4Col(col);
            libre &= ~todo;
            int s = 24 * (c4Treses(yo, libre) - c4Treses(el, libre));
            s += 3 * (c4Popcount(yo & c4Col(3)) -
                      c4Popcount(el & c4Col(3)));
            s += c4Popcount(yo & (c4Col(2) | c4Col(4))) -
                 c4Popcount(el & (c4Col(2) | c4Col(4)));
            return s;
        }
        static int c4Neg(uint64_t pos, uint64_t todo, int prof, int alfa, int beta,
                         int ply)
        {
            if ((++c4Nodos & 511) == 0 && ahoraMs() > c4LimiteMs)
                c4Corte = true;
            if (c4Corte)
                return 0;
            if (prof <= 0)
                return c4Eval(pos, todo);
            uint64_t el = pos ^ todo;
            uint64_t nb[7], forzada = 0;
            int n = 0, nf = 0;
            for (int i = 0; i < 7; i++)
            {
                int col = C4_ORDEN[i];
                if (todo & (1ULL << (col * 7 + 5)))
                    continue;
                uint64_t b = (todo + c4Fondo(col)) & c4Col(col);
                if (c4Cuatro(pos | b))
                    return C4_GANA - ply;
                if (c4Cuatro(el | b))
                {
                    forzada = b;
                    nf++;
                }
                nb[n++] = b;
            }
            if (n == 0)
                return 0;
            if (nf >= 2)
                return -(C4_GANA - ply - 1);
            if (nf == 1)
            {
                nb[0] = forzada;
                n = 1;
            }
            int mejor = -C4_INF;
            for (int i = 0; i < n; i++)
            {
                int v = -c4Neg(el, todo | nb[i], prof - 1, -beta, -alfa, ply + 1);
                if (c4Corte)
                    return 0;
                if (v > mejor)
                {
                    mejor = v;
                    if (v > alfa)
                    {
                        alfa = v;
                        if (alfa >= beta)
                            break;
                    }
                }
            }
            return mejor;
        }
        // La Columna Que Juega La CPU. Nivel 0 Facil, 1 Normal, 2 Dificil
        static int c4Piensa(uint64_t yo, uint64_t el, int nivel)
        {
            static const uint8_t PROF[3] = {2, 5, 14};
            static const uint16_t MS[3] = {120, 600, 1500};
            uint64_t todo = yo | el;
            int libres[7], nl = 0;
            for (int i = 0; i < 7; i++)
                if (!(todo & (1ULL << (C4_ORDEN[i] * 7 + 5))))
                    libres[nl++] = C4_ORDEN[i];
            if (nl <= 1)
                return nl ? libres[0] : 3;
            if (nivel == 0 && rnd(4) == 0)
                return libres[rnd(nl)];
            c4LimiteMs = ahoraMs() + MS[nivel];
            c4Nodos = 0;
            c4Corte = false;
            int mejor = libres[0];
            for (int prof = 1; prof <= PROF[nivel]; prof++)
            {
                int ord[7], no = 0;
                ord[no++] = mejor;
                for (int i = 0; i < nl; i++)
                    if (libres[i] != mejor)
                        ord[no++] = libres[i];
                int mc = -1, mv = -C4_INF, alfa = -C4_INF;
                for (int k = 0; k < no; k++)
                {
                    int col = ord[k];
                    uint64_t b = (todo + c4Fondo(col)) & c4Col(col);
                    if (c4Cuatro(yo | b))
                        return col;
                    int v = -c4Neg(el, todo | b, prof - 1, -C4_INF, -alfa, 1);
                    if (c4Corte)
                        break;
                    if (v > mv)
                    {
                        mv = v;
                        mc = col;
                        if (v > alfa)
                            alfa = v;
                    }
                }
                if (c4Corte)
                    break;
                mejor = mc;
                if (mv >= C4_GANA - 100 || mv <= -C4_GANA + 100)
                    break;
            }
            return mejor;
        }
        static void c4Nueva()
        {
            c4.fich[0] = c4.fich[1] = 0;
            c4.cuatro = 0;
            c4.fin = 0;
            c4.jugadas = 0;
            c4.empieza ^= 1;
            c4.turno = c4.empieza;
            c4.anim = false;
            c4.cpuAt = -1;
        }
        // Aplica La Jugada Cuando La Ficha Ya Ha Caido ( Quien: 1 = Tu, 2 = CPU )
        static void c4Aplica(ScreenContext &c, int col, int quien)
        {
            uint64_t todo = c4.fich[0] | c4.fich[1];
            uint64_t nb = (todo + c4Fondo(col)) & c4Col(col);
            c4.fich[quien - 1] |= nb;
            c4.jugadas++;
            if (c4Cuatro(c4.fich[quien - 1]))
            {
                c4.fin = quien;
                // Ganas: Verde 400; Gana La CPU: Rojo 400
                if (quien == 1)
                    gameLedFlash(false, true, false, 400);
                else
                    gameLedFlash(true, false, false, 400);
                c4.cuatro = c4Linea(c4.fich[quien - 1]);
                if (c4.marc[quien - 1] < 999)
                    c4.marc[quien - 1]++;
            }
            else if (c4.jugadas >= 42)
            {
                c4.fin = 3;
                gameLedFlash(true, true, true, 300); // Empate: Blanco
                if (c4.marc[2] < 999)
                    c4.marc[2]++;
            }
            else
            {
                c4.turno = quien == 1 ? 1 : 0;
                if (c4.turno == 1)
                    c4.cpuAt = c.timeSec + 0.450; // Que Piense Un Poco, No Al Instante
            }
        }
        static void c4Suelta(ScreenContext &c, int col, int quien)
        {
            // Ficha Tuya: Rojo 30 ms; Ficha De La CPU: Azul 30 ms
            if (quien == 1)
                gameLedFlash(true, false, false, 30);
            else
                gameLedFlash(false, false, true, 30);
            uint64_t todo = c4.fich[0] | c4.fich[1];
            uint64_t nb = (todo + c4Fondo(col)) & c4Col(col);
            c4.animCol = col;
            c4.animRFin = c4Ctz(nb) - col * 7;
            c4.animQuien = quien;
            c4.animT0 = c.timeSec;
            c4.anim = true;
        }
        static int c4Dueno(int col, int r)
        {
            uint64_t b = 1ULL << (col * 7 + r);
            if (c4.fich[0] & b)
                return 1;
            if (c4.fich[1] & b)
                return 2;
            return 0;
        }
        static void c4Celda(ScreenContext &c, int col, int r, int quien, bool resalta)
        {
            int x = C4_X0 + col * C4_CS, y = C4_Y0 + (5 - r) * C4_CS;
            int cx = x + C4_CS / 2, cy = y + C4_CS / 2;
            c.gfx.fillRect(x, y, C4_CS, C4_CS, c565(C4_AZUL));
            if (quien == 0)
            {
                c.gfx.fillCircle(cx, cy, 12, c565(kBlack));
                return;
            }
            uint16_t colr = quien == 1 ? kRed : kYellow;
            uint16_t borde = quien == 1 ? 0xA000 : 0xBD80;
            c.gfx.fillCircle(cx, cy, 12, c565(borde));
            c.gfx.fillCircle(cx, cy, 10, c565(colr));
            c.gfx.fillCircle(cx - 3, cy - 3, 3, c565(quien == 1 ? 0xFC10 : 0xFFF0));
            if (resalta)
            {
                c.gfx.drawCircle(cx, cy, 13, c565(kWhite));
                c.gfx.drawCircle(cx, cy, 14, c565(kWhite));
            }
        }

        void draw44(ScreenContext &c, bool entered)
        {
            if (!c4.init)
            {
                c4 = C4Estado{};
                c4.init = true;
                c4.nivel = 1;
                c4.empieza = 1; // C4Nueva Lo Da La Vuelta Y Abres Tu
                c4Nueva();
            }
            if (entered)
            {
                if (c4.anim)
                { // La Ficha Termina De Caer Al Volver
                    c4.anim = false;
                    c4Aplica(c, c4.animCol, c4.animQuien);
                }
                c4.cpuAt = -1; // La CPU Vuelve A Pensar Su Rato Al Entrar
            }
            // Animacion De Caida: 20 ms Por Fila Desde Arriba
            int animR = -1;
            if (c4.anim)
            {
                int paso = int((c.timeSec - c4.animT0) / 0.020);
                animR = 5 - paso;
                if (animR <= c4.animRFin)
                {
                    c4.anim = false;
                    animR = -1;
                    c4Aplica(c, c4.animCol, c4.animQuien);
                }
            }
            bool cpuTurno = !c4.fin && c4.turno == 1 && !c4.anim;
            if (c.input.clicked && !headerClick(c, 20) && !c4.anim && !cpuTurno)
            {
                int x = c.input.clickX, y = c.input.clickY;
                if (x >= C4_PX && y >= 140 && y < 168)
                {
                    c4.nivel = (c4.nivel + 1) % 3;
                }
                else if (x >= C4_PX && y >= 170 && y < 200)
                {
                    c4Nueva();
                }
                else if (x >= C4_X0 && x < C4_X0 + 7 * C4_CS &&
                         y >= C4_Y0 && y < C4_Y0 + 6 * C4_CS + 8)
                {
                    if (c4.fin)
                        c4Nueva();
                    else if (c4.turno == 0)
                    {
                        int col = (x - C4_X0) / C4_CS;
                        if (!((c4.fich[0] | c4.fich[1]) & (1ULL << (col * 7 + 5))))
                            c4Suelta(c, col, 1);
                        else
                            gameLedFlash(true, false, false, 120); // Columna Llena
                    }
                }
            }
            if (!c4.fin && c4.turno == 1 && !c4.anim)
            {
                if (c4.cpuAt < 0)
                    c4.cpuAt = c.timeSec + 0.450;
                if (c.timeSec >= c4.cpuAt)
                {
                    int col = c4Piensa(c4.fich[1], c4.fich[0], c4.nivel);
                    c4.cpuAt = -1;
                    c4Suelta(c, col, 2);
                    animR = 5;
                }
            }

            c.gfx.fillRect(0, 0, FB_W, FB_H, c565(kBlack));
            headerButtons(c);
            cabHoraHash(c);
            c.gfx.fillRect(C4_X0 - 3, C4_Y0 - 3, 7 * C4_CS + 6, 6 * C4_CS + 6,
                           c565(C4_MARCO));
            bool parp = (c4.fin == 1 || c4.fin == 2) &&
                        (int(c.timeSec / 0.350) % 2 == 0); // Linea Ganadora
            for (int col = 0; col < 7; col++)
                for (int r = 0; r < 6; r++)
                {
                    bool res = parp && (c4.cuatro & (1ULL << (col * 7 + r)));
                    c4Celda(c, col, r, c4Dueno(col, r), res);
                }
            if (c4.anim && animR >= 0)
                c4Celda(c, c4.animCol, animR, c4.animQuien, false);
            c.gfx.fillCircle(C4_PX + 10, 33, 8, c565(kRed));
            c.gfx.fillCircle(C4_PX + 10, 83, 8, c565(kYellow));
            txtTL(c, C4_PX + 26, 26, "Tu", 16, kWhite);
            txtTL(c, C4_PX + 26, 76, "CPU", 16, kWhite);
            txtTL(c, C4_PX + 6, 44, std::to_string(c4.marc[0]), 24, kWhite);
            txtTL(c, C4_PX + 6, 94, std::to_string(c4.marc[1]), 24, kWhite);
            txtTL(c, C4_PX + 6, 126, "Tablas: " + std::to_string(c4.marc[2]), 8, kWhite);
            static const char *const NIVEL_N[3] = {"Facil", "Normal", "Dificil"};
            static const uint16_t NIVEL_C[3] = {0x03E0, 0xFD20, 0xB000};
            c.gfx.fillRoundRect(C4_PX, 140, C4_PW, 26, 5, c565(NIVEL_C[c4.nivel]));
            txtMC(c, C4_PX + C4_PW / 2, 153, NIVEL_N[c4.nivel], 16, kWhite);
            c.gfx.fillRoundRect(C4_PX, 172, C4_PW, 26, 5, c565(0x0416));
            txtMC(c, C4_PX + C4_PW / 2, 185, "Nueva", 16, kWhite);
            const char *msg;
            uint16_t msgCol;
            if (c4.fin == 1)
            {
                msg = "Has Ganado! Toca Nueva";
                msgCol = kGreen;
            }
            else if (c4.fin == 2)
            {
                msg = "Gana La CPU! Toca Nueva";
                msgCol = kRed;
            }
            else if (c4.fin == 3)
            {
                msg = "Empate! Toca Nueva";
                msgCol = kWhite;
            }
            else if (c4.turno == 0)
            {
                msg = "Tu Turno: Elige Columna";
                msgCol = kCyan;
            }
            else
            {
                msg = "La CPU Piensa...";
                msgCol = kYellow;
            }
            txtMC(c, 160, 226, msg, 16, msgCol);
        }
        // M8AX - Codificador QR ( Modo Byte, ECC L, Versiones 1-10 ), Como El
        // qrcode_initText De Mi Firmware, Que Para Mi Direccion Usaba La
        // Version 3. Devuelve Los Modulos En 0/1.
        struct QrCode
        {
            int size = 0;
            std::vector<uint8_t> mod;
        }; // Mod[Y*Size+x]

        static uint8_t qrRsMul(uint8_t x, uint8_t y)
        {
            int z = 0;
            for (int i = 7; i >= 0; i--)
            {
                z = (z << 1) ^ ((z >> 7) * 0x11D);
                if (((y >> i) & 1) != 0)
                    z ^= x;
            }
            return uint8_t(z);
        }
        static std::vector<uint8_t> qrRsDivisor(int degree)
        {
            std::vector<uint8_t> result(size_t(degree), 0);
            result.back() = 1;
            int root = 1;
            for (int i = 0; i < degree; i++)
            {
                for (int j = 0; j < (int)result.size(); j++)
                {
                    result[j] = qrRsMul(result[j], uint8_t(root));
                    if (j + 1 < (int)result.size())
                        result[j] ^= result[j + 1];
                }
                root = qrRsMul(uint8_t(root), 0x02);
            }
            return result;
        }
        static std::vector<uint8_t> qrRsRemainder(const std::vector<uint8_t> &data,
                                                  const std::vector<uint8_t> &divisor)
        {
            std::vector<uint8_t> result(divisor.size(), 0);
            for (uint8_t b : data)
            {
                uint8_t factor = uint8_t(b ^ result[0]);
                result.erase(result.begin());
                result.push_back(0);
                for (size_t i = 0; i < divisor.size(); i++)
                    result[i] ^= qrRsMul(divisor[i], factor);
            }
            return result;
        }

        // Tablas ECC L ( Versiones 1..10 ): Codewords Totales, ECC Por Bloque Y Bloques
        static const int QR_TOTAL_CW[10] = {26, 44, 70, 100, 134, 172, 196, 242, 292, 346};
        static const int QR_ECC_BLK[10] = {7, 10, 15, 20, 26, 18, 20, 24, 30, 18};
        static const int QR_NUM_BLK[10] = {1, 1, 1, 1, 1, 2, 2, 2, 2, 4};

        static bool qrEncode(const std::string &text, QrCode &out)
        {
            int version = 0, dataCw = 0;
            for (int v = 1; v <= 10; v++)
            {
                int dcw = QR_TOTAL_CW[v - 1] - QR_ECC_BLK[v - 1] * QR_NUM_BLK[v - 1];
                int lenBits = v < 10 ? 8 : 16;
                if (4 + lenBits + int(text.size()) * 8 <= dcw * 8)
                {
                    version = v;
                    dataCw = dcw;
                    break;
                }
            }
            if (!version)
                return false;

            // Bits De Datos: Modo Byte (0100) + Longitud + Bytes + Terminador + Relleno
            std::vector<bool> bits;
            auto putBits = [&](uint32_t val, int n)
            {
                for (int i = n - 1; i >= 0; i--)
                    bits.push_back(((val >> i) & 1) != 0);
            };
            putBits(0x4, 4);
            putBits(uint32_t(text.size()), version < 10 ? 8 : 16);
            for (unsigned char ch : text)
                putBits(ch, 8);
            int capBits = dataCw * 8;
            for (int i = 0; i < 4 && (int)bits.size() < capBits; i++)
                bits.push_back(false);
            while (bits.size() % 8 != 0)
                bits.push_back(false);
            for (uint32_t pad = 0xEC; (int)bits.size() < capBits; pad ^= 0xEC ^ 0x11)
                putBits(pad, 8);
            std::vector<uint8_t> data(size_t(dataCw), 0);
            for (size_t i = 0; i < bits.size(); i++)
                if (bits[i])
                    data[i >> 3] |= uint8_t(0x80 >> (i & 7));

            int numBlk = QR_NUM_BLK[version - 1], eccLen = QR_ECC_BLK[version - 1];
            int totalCw = QR_TOTAL_CW[version - 1];
            int numShort = numBlk - totalCw % numBlk;
            int shortLen = totalCw / numBlk;
            std::vector<uint8_t> divisor = qrRsDivisor(eccLen);
            std::vector<std::vector<uint8_t>> blocks;
            size_t k = 0;
            for (int i = 0; i < numBlk; i++)
            {
                int datLen = shortLen - eccLen + (i >= numShort ? 1 : 0);
                std::vector<uint8_t> blk(data.begin() + k, data.begin() + k + datLen);
                k += size_t(datLen);
                std::vector<uint8_t> ecc = qrRsRemainder(blk, divisor);
                if (i < numShort)
                    blk.push_back(0); // Relleno Que El Entrelazado Salta
                blk.insert(blk.end(), ecc.begin(), ecc.end());
                blocks.push_back(blk);
            }
            std::vector<uint8_t> all;
            for (size_t i = 0; i < blocks.back().size(); i++)
                for (int j = 0; j < numBlk; j++)
                    if (i != size_t(shortLen - eccLen) || j >= numShort)
                        all.push_back(blocks[j][i]);

            int size = version * 4 + 17;
            std::vector<int8_t> mod(size_t(size * size), -1); // -1 Libre, 0 Claro, 1 Oscuro
            auto setF = [&](int x, int y, bool dark)
            {
                if (0 <= x && x < size && 0 <= y && y < size)
                    mod[size_t(y * size + x)] = dark ? 1 : 0;
            };
            for (int i = 0; i < size; i++)
            { // Temporizacion
                setF(6, i, i % 2 == 0);
                setF(i, 6, i % 2 == 0);
            }
            auto finder = [&](int cx, int cy)
            {
                for (int dy = -4; dy <= 4; dy++)
                    for (int dx = -4; dx <= 4; dx++)
                    {
                        int d = std::max(std::abs(dx), std::abs(dy));
                        setF(cx + dx, cy + dy, d != 2 && d != 4);
                    }
            };
            finder(3, 3);
            finder(size - 4, 3);
            finder(3, size - 4);
            static const int ALIGN[9][3] = {{6, 18, -1}, {6, 22, -1}, {6, 26, -1}, {6, 30, -1}, {6, 34, -1}, {6, 22, 38}, {6, 24, 42}, {6, 26, 46}, {6, 28, 50}};
            if (version >= 2)
            {
                const int *al = ALIGN[version - 2];
                int n = al[2] < 0 ? 2 : 3;
                for (int i = 0; i < n; i++)
                    for (int j = 0; j < n; j++)
                    {
                        if ((i == 0 && j == 0) || (i == 0 && j == n - 1) || (i == n - 1 && j == 0))
                            continue;
                        for (int dy = -2; dy <= 2; dy++)
                            for (int dx = -2; dx <= 2; dx++)
                                setF(al[j] + dx, al[i] + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
                    }
            }
            // Hueco Del Formato ( Y De La Version Si >= 7 ): Se Rellena Al Final, Tras La Mascara
            auto drawFormat = [&](int mask, std::vector<int8_t> &m)
            {
                int data5 = (1 << 3) | mask; // ECC L = 01
                int rem = data5;
                for (int i = 0; i < 10; i++)
                    rem = (rem << 1) ^ ((rem >> 9) * 0x537);
                int bits15 = ((data5 << 10) | rem) ^ 0x5412;
                auto get = [&](int i)
                { return ((bits15 >> i) & 1) != 0; };
                auto set = [&](int x, int y, bool d)
                { m[size_t(y * size + x)] = d ? 1 : 0; };
                for (int i = 0; i <= 5; i++)
                    set(8, i, get(i));
                set(8, 7, get(6));
                set(8, 8, get(7));
                set(7, 8, get(8));
                for (int i = 9; i < 15; i++)
                    set(14 - i, 8, get(i));
                for (int i = 0; i < 8; i++)
                    set(size - 1 - i, 8, get(i));
                for (int i = 8; i < 15; i++)
                    set(8, size - 15 + i, get(i));
                set(8, size - 8, true); // Modulo Oscuro
            };
            drawFormat(0, mod); // Reserva Con Mascara 0 (Se Repinta Con La Elegida)
            if (version >= 7)
            {
                int rem = version;
                for (int i = 0; i < 12; i++)
                    rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
                int bits18 = (version << 12) | rem;
                for (int i = 0; i < 18; i++)
                {
                    bool d = ((bits18 >> i) & 1) != 0;
                    setF(size - 11 + i % 3, i / 3, d);
                    setF(i / 3, size - 11 + i % 3, d);
                }
            }
            // Los Datos Van En Zigzag, Como Manda El QR
            size_t bitIdx = 0;
            for (int right = size - 1; right >= 1; right -= 2)
            {
                if (right == 6)
                    right = 5;
                for (int vert = 0; vert < size; vert++)
                {
                    for (int j = 0; j < 2; j++)
                    {
                        int x = right - j;
                        bool upward = ((right + 1) & 2) == 0;
                        int y = upward ? size - 1 - vert : vert;
                        if (mod[size_t(y * size + x)] < 0)
                        {
                            bool d = false;
                            if (bitIdx < all.size() * 8)
                                d = ((all[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1) != 0;
                            mod[size_t(y * size + x)] = d ? 1 : 0;
                            bitIdx++;
                        }
                    }
                }
            }
            // Mascaras: Se Prueba Cada Una Sobre Los Datos Y Se Queda La Que
            // Menos Penaliza, Que Son Las Reglas Del QR De Toda La Vida
            std::vector<int8_t> isFunc(size_t(size * size), 0);
            {
                // Vuelve A Sacar Que Modulos Son De Funcion, Dibujando En Vacio Otra Vez
                std::vector<int8_t> f(size_t(size * size), -1);
                auto setFF = [&](int x, int y)
                {
                    if (0 <= x && x < size && 0 <= y && y < size)
                        f[size_t(y * size + x)] = 1;
                };
                for (int i = 0; i < size; i++)
                {
                    setFF(6, i);
                    setFF(i, 6);
                }
                auto finderF = [&](int cx, int cy)
                {
                    for (int dy = -4; dy <= 4; dy++)
                        for (int dx = -4; dx <= 4; dx++)
                            setFF(cx + dx, cy + dy);
                };
                finderF(3, 3);
                finderF(size - 4, 3);
                finderF(3, size - 4);
                if (version >= 2)
                {
                    const int *al = ALIGN[version - 2];
                    int n = al[2] < 0 ? 2 : 3;
                    for (int i = 0; i < n; i++)
                        for (int j = 0; j < n; j++)
                        {
                            if ((i == 0 && j == 0) || (i == 0 && j == n - 1) || (i == n - 1 && j == 0))
                                continue;
                            for (int dy = -2; dy <= 2; dy++)
                                for (int dx = -2; dx <= 2; dx++)
                                    setFF(al[j] + dx, al[i] + dy);
                        }
                }
                for (int i = 0; i <= 5; i++)
                    setFF(8, i);
                setFF(8, 7);
                setFF(8, 8);
                setFF(7, 8);
                for (int i = 0; i < 6; i++)
                    setFF(i, 8);
                for (int i = 0; i < 8; i++)
                    setFF(size - 1 - i, 8);
                for (int i = 0; i < 7; i++)
                    setFF(8, size - 1 - i);
                setFF(8, size - 8);
                if (version >= 7)
                    for (int i = 0; i < 18; i++)
                    {
                        setFF(size - 11 + i % 3, i / 3);
                        setFF(i / 3, size - 11 + i % 3);
                    }
                for (size_t i = 0; i < f.size(); i++)
                    isFunc[i] = f[i] > 0 ? 1 : 0;
            }
            auto maskBit = [](int mask, int x, int y)
            {
                switch (mask)
                {
                case 0:
                    return (x + y) % 2 == 0;
                case 1:
                    return y % 2 == 0;
                case 2:
                    return x % 3 == 0;
                case 3:
                    return (x + y) % 3 == 0;
                case 4:
                    return (x / 3 + y / 2) % 2 == 0;
                case 5:
                    return (x * y) % 2 + (x * y) % 3 == 0;
                case 6:
                    return ((x * y) % 2 + (x * y) % 3) % 2 == 0;
                default:
                    return ((x + y) % 2 + (x * y) % 3) % 2 == 0;
                }
            };
            auto penalty = [&](const std::vector<int8_t> &m)
            {
                int score = 0;
                auto at = [&](int x, int y)
                { return m[size_t(y * size + x)]; };
                for (int y = 0; y < size; y++)
                { // Filas: Rachas Y Patron Buscador
                    int run = 1;
                    for (int x = 1; x <= size; x++)
                    {
                        if (x < size && at(x, y) == at(x - 1, y))
                            run++;
                        else
                        {
                            if (run >= 5)
                                score += 3 + (run - 5);
                            run = 1;
                        }
                    }
                }
                for (int x = 0; x < size; x++)
                {
                    int run = 1;
                    for (int y = 1; y <= size; y++)
                    {
                        if (y < size && at(x, y) == at(x, y - 1))
                            run++;
                        else
                        {
                            if (run >= 5)
                                score += 3 + (run - 5);
                            run = 1;
                        }
                    }
                }
                for (int y = 0; y + 1 < size; y++)
                    for (int x = 0; x + 1 < size; x++)
                        if (at(x, y) == at(x + 1, y) && at(x, y) == at(x, y + 1) &&
                            at(x, y) == at(x + 1, y + 1))
                            score += 3;
                static const int8_t PAT1[11] = {1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0};
                static const int8_t PAT2[11] = {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1};
                for (int y = 0; y < size; y++)
                    for (int x = 0; x + 11 <= size; x++)
                    {
                        bool m1 = true, m2 = true;
                        for (int i = 0; i < 11; i++)
                        {
                            if (at(x + i, y) != PAT1[i])
                                m1 = false;
                            if (at(x + i, y) != PAT2[i])
                                m2 = false;
                        }
                        if (m1 || m2)
                            score += 40;
                    }
                for (int x = 0; x < size; x++)
                    for (int y = 0; y + 11 <= size; y++)
                    {
                        bool m1 = true, m2 = true;
                        for (int i = 0; i < 11; i++)
                        {
                            if (at(x, y + i) != PAT1[i])
                                m1 = false;
                            if (at(x, y + i) != PAT2[i])
                                m2 = false;
                        }
                        if (m1 || m2)
                            score += 40;
                    }
                int dark = 0;
                for (int8_t v : m)
                    dark += v;
                int total = size * size;
                int k = int(std::ceil(std::abs(dark * 20 - total * 10) / double(total))) - 1;
                if (k > 0)
                    score += k * 10;
                return score;
            };
            int bestMask = 0, bestScore = -1;
            std::vector<int8_t> best;
            for (int mask = 0; mask < 8; mask++)
            {
                std::vector<int8_t> m = mod;
                for (int y = 0; y < size; y++)
                    for (int x = 0; x < size; x++)
                        if (!isFunc[size_t(y * size + x)] && maskBit(mask, x, y))
                            m[size_t(y * size + x)] ^= 1;
                drawFormat(mask, m);
                int s = penalty(m);
                if (bestScore < 0 || s < bestScore)
                {
                    bestScore = s;
                    bestMask = mask;
                    best = m;
                }
            }
            (void)bestMask;
            out.size = size;
            out.mod.assign(best.begin(), best.end());
            return true;
        }

        // ---------------------------------------------------------------- 45: QR Bitcoin
        // Fondo Negro ( En Mi Firmware Se Pinta M8AXRelojLunar Y Luego Se Tapa
        // Con Negro, Cosas Mias ) Y Barra De Criptos. Letras En Vertical De Un
        // Color Al Azar Cada Segundo Y El QR De Mi Direccion En El Centro,
        // 150x150 En (85,10).
        void draw45(ScreenContext &c, bool entered)
        {
            static int colorI = 0, colorQr = 0;
            static double lastRoll = -1;
            if (entered || c.timeSec - lastRoll >= 1.0)
            {
                colorI = rnd(15);
                colorQr = rnd(4);
                lastRoll = c.timeSec;
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(kBlack));
            scr::bottomBar(c); // printPoolData()
            uint16_t colr = kColors[colorI];
            static const struct
            {
                int x, y;
                char ch;
            } LETRAS[] = {
                {20, 1, 'D'}, {20, 30, 'O'}, {20, 60, 'N'}, {20, 90, 'A'}, {20, 120, 'M'}, {20, 149, 'E'}, {50, 1, 'B'}, {50, 26, 'I'}, {50, 51, 'T'}, {50, 76, 'C'}, {50, 101, 'O'}, {50, 126, 'I'}, {50, 151, 'N'}, {242, 20, 'S'}, {242, 55, 'I'}, {242, 106, 'T'}, {242, 131, 'E'}, {272, 1, 'M'}, {272, 26, 'O'}, {272, 51, 'L'}, {272, 76, 'A'}, {272, 126, 'M'}, {272, 151, 'I'}, {300, 1, 'T'}, {300, 26, 'R'}, {300, 51, 'A'}, {300, 76, 'B'}, {300, 101, 'A'}, {300, 126, 'J'}, {300, 151, 'O'}};
            // Mis Y De La CYD Llegan A 149/151, Pero Con Segoe La Base Va A
            // ~1,08*24 = 26 px Bajo La Y ( 175/177 ) Y Las Ultimas Letras Pisaban
            // La Barra De Precios ( Y=170 ). Subidas 9 px: La Primera Queda Arriba
            // ( Y=1 ) Y La Ultima Base En 166/168, Encima De La Barra.
            for (auto &l : LETRAS)
                txtTL(c, l.x, l.y - 9, std::string(1, l.ch), 24, colr);
            // Hashrate En (128,160) Tam 8, Acaba En x~172 Con "24.04 MH/s" Y En
            // ~176 Con "999.99 KH/s". Libre x~182..238, Y~158..170 Para Los LEDs,
            // Antes De Las Letras SITE ( x=242 ). Ahi No Dibujar Nada.
            txtTL(c, 128, 160, scr::hashOrig(c) + " " + scr::hashUnit(c), 8, colr);

            // Mi Direccion BTC De Donaciones, La De Mi Firmware ( Btcm8 En
            // Esp23_2432s028r.cpp ), Con El Mismo Formato "Bitcoin:<Dir>".
            // En El config No Se Pone Otra: Si Alguien Dona, Que Me Llegue A Mi.
            const std::string data =
                "bitcoin:bc1qljq00pm2plq2l9jxzdzt0xc8t79j9wcmu7r8em";
            static std::string qrCacheData;
            static QrCode qrCache;
            static bool qrCacheOk = false;
            if (data != qrCacheData)
            {
                qrCacheData = data;
                qrCacheOk = qrEncode(data, qrCache);
            }
            if (qrCacheOk)
            {
                static const uint16_t QR_COLS[4] = {kWhite, kYellow, kCyan, kGreenYellow};
                int block = 150 / qrCache.size; // Como Mi dibujaQR(): Bloque Entero
                int x0 = (320 - 150) / 2, y0 = (170 - 150) / 2;
                for (int y = 0; y < qrCache.size; y++)
                    for (int x = 0; x < qrCache.size; x++)
                        if (qrCache.mod[size_t(y * qrCache.size + x)])
                            c.gfx.fillRect(x0 + x * block, y0 + y * block, block, block,
                                           c565(QR_COLS[colorQr]));
                // Los Modulos Claros No Se Pintan, Fondo Transparente Como En La CYD
            }
        }

        // ---------------------------------------------------------------- 48: Gracias
        // Fondo Negro Y Barra, Textos De Un Color Al Azar, Lluvia De Puntos De
        // Colores ( Limite Al Azar ) Y El Hashrate Gigante Tam7 Encima.
        static inline uint32_t m8Xor(uint32_t &s)
        {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return s;
        }
        void draw48(ScreenContext &c, bool entered)
        {
            static int colorI = 0, limite = 0;
            static uint32_t sem = 1;
            static double lastRoll = -1;
            if (entered || c.timeSec - lastRoll >= 1.0)
            {
                int par = rnd(15);
                limite = par % 2 == 0 ? rnd(10377) : rnd(3750);
                colorI = rnd(15);
                sem = rnd32() | 1;
                lastRoll = c.timeSec;
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(kBlack));
            scr::bottomBar(c); // printPoolData()
            uint16_t colr = kColors[colorI];
            // Todo Centrado En x=160. Titulo Mas Grande ( 24 -> 40, Con textFit ) Y
            // Subido A Y=-4 Para Que La Base Quede Donde Estaba ( ~39 ), Sin Pegarse
            // Al Hashrate Gigante De Y=60.
            c.gfx.textFit(160, -4, "... GRACIAS ...", 40, c565(colr), 1, 316);
            txtTC(c, 160, 118, "https://youtube.com/m8ax", 16, colr);
            txtTC(c, 160, 145, "https://paypal.me/m8ax/5", 16, colr);
            // Puntos Al Azar Encima De Los Textos (Misma Semilla Todo El Segundo)
            uint32_t sb = sem;
            for (int i = 0; i < limite; i++)
            {
                uint32_t r1 = m8Xor(sb), r2 = m8Xor(sb), r3 = m8Xor(sb);
                int px = int(r1 % 320), py = int(r2 % 171);
                if (py < 170)
                    c.gfx.pixel(px, py, c565(kColors[r3 % 15]));
            }
            // Hashrate Grande Tam7 Sobre Los Puntos. En PC Con La Unidad Detras ( En
            // La CYD No La Ponia, Siempre Era KH/s ). Centrado En x=160 Y Encoge Si
            // No Cabe.
            {
                std::string h48 = scr::hashOrig(c);
                std::string u48 = scr::hashUnit(c);
                int tam = 56;
                while (tam > 24 &&
                       c.gfx.textWidth(h48, tam) + 4 + c.gfx.textWidth(u48, 24) > 316)
                    tam -= 4;
                int total = c.gfx.textWidth(h48, tam) + 4 + c.gfx.textWidth(u48, 24);
                int x0 = (320 - total) / 2;
                // Subido 12 px ( Y=60 -> 48 ): En El Centro Entre El Titulo Y Las Webs,
                // Sin Pisarlas
                txtTL(c, x0, 48, h48, tam, colr);
                txtTL(c, x0 + c.gfx.textWidth(h48, tam) + 4, 48 + 32, u48, 24, colr);
            }
        }

        // ---------------------------------------------------------------- 46: Cine MSX
        // "El Minero De M8AX", Mi Pelicula De 1 Minuto En Bucle, 160x112
        // Ampliada x2 Bajo La Cabecera ( fecha/hora Y Hashrate ). Mismos
        // Sprites, Glifos 3x5, Paleta MSX Y Guion Por Tiempos Que En La CYD;
        // Aqui Se Monta En Un Buffer 160x112 En Vez De Linea A Linea.
        constexpr int CINE_W = 160, CINE_H = 112, CINE_Y0 = 16;
        constexpr uint16_t CN_NEG = 0x0000, CN_VER = 0x2648, CN_VERC = 0x5EEF,
                           CN_AZU = 0x52BD, CN_AZUC = 0x7BBF, CN_ROJO = 0xD28A,
                           CN_ROJC = 0xFBCF, CN_CIAN = 0x475E, CN_AMA = 0xD60A,
                           CN_AMAC = 0xE670, CN_VERO = 0x2584, CN_MAG = 0xCAD7,
                           CN_GRIS = 0xCE59, CN_BLA = 0xFFFF, CN_PIEL = 0xFE52,
                           CN_MARR = 0x8A22, CN_NARA = 0xFC60, CN_NOCHE = 0x0009;
        static uint16_t cineBuf[CINE_W * CINE_H];
        static int cineOx = 0, cineOy = 0;
        static int64_t cineBlockHeight = 0;

        static const char *const CINE_CABEZA[9] = {
            "...hhhhhh...", "..hhhhhhhh..", "..hhsssssh..", "..hsssssss..", "..sskssks...",
            "..ssssssss..", "..ssssssss..", "...ssrrss...", "....ssss...."};
        static const char *const CINE_QUIETO[7] = {
            "..cccccccc..", ".cccccccccc.", ".sccccccccs.", ".s.cccccc.s.", "...nnnnnn...",
            "...nn..nn...", "..kkk..kkk.."};
        static const char *const CINE_ANDA1[7] = {
            "..cccccccc..", ".cccccccccc.", "sccccccccccs", "...cccccc...", "...nnnnnn...",
            "..nn....nn..", ".kkk....kkk."};
        static const char *const CINE_ANDA2[7] = {
            "..cccccccc..", "..cccccccc..", "..csccccsc..", "...cccccc...", "....nnnn....",
            "....nnnn....", "....kkkkk..."};
        static const char *const CINE_FIESTA[7] = {
            "cccccccccccc", "..cccccccc..", "..cccccccc..", "...cccccc...", "...nnnnnn...",
            "..nn....nn..", ".kk......kk."};
        static const char *const CINE_GATO[8] = {
            "o.o.......", "ooo.......", "kok.....o.", "ooo.....o.",
            ".ooooooo..", ".oooooooo.", ".oooooooo.", ".o.o..o.o."};
        static const char *const CINE_MONEDA[8] = {
            "..yyyy..", ".ykkkyy.", "yykyykyy", "yykkkyyy",
            "yykyykyy", "yykyykyy", ".ykkkyy.", "..yyyy.."};

        static void cineR(int x, int y, int w, int h, uint16_t colr)
        {
            x += cineOx;
            y += cineOy;
            int x0 = std::max(x, 0), y0 = std::max(y, 0);
            int x1 = std::min(x + w, CINE_W), y1 = std::min(y + h, CINE_H);
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++)
                    cineBuf[yy * CINE_W + xx] = colr;
        }
        static void cineS(const char *const *d, int filas, int x, int y, int esc,
                          bool flip, uint16_t camisa)
        {
            for (int f = 0; f < filas; f++)
            {
                const char *fila = d[f];
                int an = int(std::strlen(fila));
                for (int i = 0; i < an; i++)
                {
                    uint16_t colr;
                    switch (fila[flip ? an - 1 - i : i])
                    {
                    case 'h':
                        colr = CN_MARR;
                        break;
                    case 's':
                        colr = CN_PIEL;
                        break;
                    case 'k':
                        colr = CN_NEG;
                        break;
                    case 'r':
                        colr = CN_ROJO;
                        break;
                    case 'c':
                        colr = camisa;
                        break;
                    case 'n':
                        colr = CN_AZU;
                        break;
                    case 'o':
                        colr = CN_NARA;
                        break;
                    case 'y':
                        colr = CN_AMA;
                        break;
                    default:
                        continue;
                    }
                    cineR(x + i * esc, y + f * esc, esc, esc, colr);
                }
            }
        }
        // Letra 3x5: Cada Digito Octal Es Una Fila
        static uint16_t cineGlifo(char ch)
        {
            static const uint16_t L[26] = {025755, 065656, 034443, 065556, 074647, 074644,
                                           034553, 055755, 072227, 011152, 055655, 044447,
                                           057755, 065555, 025552, 065644, 025563, 065655,
                                           034216, 072222, 055557, 055552, 055775, 055255,
                                           055222, 071247};
            static const uint16_t N[10] = {075557, 026227, 061247, 061216, 055711,
                                           074616, 034652, 071222, 025252, 025316};
            if (ch >= 'A' && ch <= 'Z')
                return L[ch - 'A'];
            if (ch >= '0' && ch <= '9')
                return N[ch - '0'];
            switch (ch)
            {
            case '!':
                return 022202;
            case '?':
                return 061202;
            case '.':
                return 000002;
            case ',':
                return 000024;
            case ':':
                return 002020;
            case '-':
                return 000700;
            case '+':
                return 002720;
            case '~':
                return 070655; // N~ (Enie)
            }
            return 0;
        }
        static void cineTxt(const char *s, int x, int y, uint16_t colr, int esc)
        {
            for (; *s; s++, x += 4 * esc)
                for (int f = 0; f < 5; f++)
                {
                    int bits = (cineGlifo(*s) >> (3 * (4 - f))) & 7;
                    for (int i = 0; i < 3; i++)
                        if (bits & (4 >> i))
                            cineR(x + i * esc, y + f * esc, esc, esc, colr);
                }
        }
        static void cineCentro(const char *s, int y, uint16_t colr, int esc)
        {
            cineTxt(s, (CINE_W - (int(std::strlen(s)) * 4 - 1) * esc) / 2, y, colr, esc);
        }
        static void cineRotulo(const char *s, uint16_t colr)
        {
            cineR(0, 96, CINE_W, 16, CN_NEG);
            cineR(2, 97, CINE_W - 4, 1, CN_AZUC);
            cineR(2, 110, CINE_W - 4, 1, CN_AZUC);
            cineCentro(s, 101, colr, 1);
        }
        // M De 5 Columnas, Para Que En Grande Se Lea Bien
        static void cineM(int x, int y, int esc, uint16_t colr)
        {
            static const uint8_t M5[5] = {17, 27, 21, 17, 17};
            for (int f = 0; f < 5; f++)
                for (int i = 0; i < 5; i++)
                    if (M5[f] & (16 >> i))
                        cineR(x + i * esc, y + f * esc, esc, esc, colr);
        }
        // Premio Del Bloque En Satoshis: 50 BTC, Y A Partir Entre 2 Cada 210000 Bloques
        static uint64_t cinePremio()
        {
            long n;
            if (cineBlockHeight > 0)
                n = long(cineBlockHeight / 210000);
            else
                n = nowEpoch() < 1838000000LL ? 4 : 5;
            return n >= 33 ? 0 : (5000000000ULL >> n);
        }
        static void cineBoom(int y, uint16_t colr)
        {
            cineTxt("BOO", 17, y, colr, 6);
            cineM(89, y, 6, colr);
            cineTxt("!", 125, y, colr, 6);
        }
        static inline uint32_t cineAzar(uint32_t i) { return (i * 2654435761UL) >> 8; }
        static void cineEstrellas(uint32_t t, int alto)
        {
            for (int i = 0; i < 26; i++)
            {
                uint32_t a = cineAzar(i + 7);
                if (((t / 300) + i) % 7)
                    cineR(int(a % CINE_W), int((a >> 8) % uint32_t(alto)), 1, 1,
                          (i % 3) ? CN_BLA : CN_AMAC);
            }
        }
        // M8AX: Pose 0 Quieto, 1 Andando, 2 De Fiesta. Cara 0 Normal, 1 Dormido, 2 Boca Abierta
        static void cineTipo(int x, int y, int pose, uint32_t t, bool flip,
                             uint16_t camisa, int cara)
        {
            const char *const *cuerpo = CINE_QUIETO;
            if (pose == 1)
                cuerpo = ((t / 180) & 1) ? CINE_ANDA1 : CINE_ANDA2;
            if (pose == 2)
            {
                cuerpo = CINE_FIESTA;
                int sube = int((t / 200) & 1) * 4;
                cineR(x, y + 6 + sube, 2, 14 - sube, CN_PIEL); // Brazos Arriba
                cineR(x + 22, y + 10 - sube, 2, 10 + sube, CN_PIEL);
            }
            cineS(CINE_CABEZA, 9, x, y, 2, flip, camisa);
            cineS(cuerpo, 7, x, y + 18, 2, flip, camisa);
            int ox = flip ? 2 : 0;
            if (cara == 1)
            {
                cineR(x + 8 - ox, y + 8, 8, 2, CN_PIEL);
                cineR(x + 8 - ox, y + 9, 3, 1, CN_NEG);
                cineR(x + 14 - ox, y + 9, 3, 1, CN_NEG);
            }
            if (cara == 2)
                cineR(x + 10, y + 13, 4, 4, CN_NEG);
        }
        // El Minero: Una CYD Con Pantalla Y led (Estado 0 Apagado, 1 Minando, 2 Bloque)
        static void cineMinero(int x, int y, uint32_t t, int estado)
        {
            cineR(x, y, 22, 16, CN_AMA);
            cineR(x, y, 1, 1, CN_NEG);
            cineR(x + 21, y, 1, 1, CN_NEG);
            cineR(x, y + 15, 1, 1, CN_NEG);
            cineR(x + 21, y + 15, 1, 1, CN_NEG);
            cineR(x - 2, y + 6, 2, 4, CN_GRIS); // USB
            cineR(x + 2, y + 2, 18, 10, CN_NEG);
            if (estado == 1)
                for (int i = 0; i < 4; i++)
                    cineR(x + 3, y + 3 + i * 2, 3 + int(cineAzar(t / 180 + i) % 13), 1,
                          CN_VER);
            if (estado == 2)
            {
                cineR(x + 2, y + 2, 18, 10, ((t / 150) & 1) ? CN_VERC : CN_BLA);
                cineTxt("OK!", x + 6, y + 4, CN_NEG, 1);
            }
            if (estado)
                cineR(x + 17, y + 13, 2, 2, ((t / 400) & 1) ? CN_ROJC : CN_VERC);
        }
        // Habitacion: Pared, Ventana (Dia O Noche), Mesa Y Suelo
        static void cineCuarto(uint32_t t, bool noche)
        {
            cineR(0, 0, CINE_W, 92, noche ? 0x2109 : 0x9CD6);
            cineR(0, 92, CINE_W, 4, CN_MARR);
            cineR(10, 12, 40, 32, CN_BLA);
            cineR(12, 14, 36, 28, noche ? CN_NOCHE : CN_CIAN);
            if (noche)
            {
                cineR(38, 18, 6, 8, CN_AMAC);
                cineR(37, 19, 8, 6, CN_AMAC);
                cineR(17, 20, 1, 1, CN_BLA);
                cineR(27, 34, 1, 1, CN_BLA);
            }
            else
            {
                cineR(36, 18, 8, 8, CN_AMA);
                cineR(16 + int((t / 500) % 14), 30, 12, 4, CN_BLA);
            }
            cineR(29, 14, 2, 28, CN_BLA);
            cineR(98, 68, 52, 4, CN_NARA); // Mesa
            cineR(102, 72, 4, 20, CN_MARR);
            cineR(142, 72, 4, 20, CN_MARR);
        }
        static void cineCalle(uint32_t t, int scroll)
        {
            cineR(0, 0, CINE_W, 80, CN_CIAN);
            cineR(20 + int((t / 300) % 120), 8, 22, 5, CN_BLA);
            cineR(26 + int((t / 300) % 120), 5, 10, 3, CN_BLA);
            for (int i = 0; i < 6; i++)
            {
                int x = ((i * 36 - scroll) % 216 + 216) % 216 - 36;
                int h = 24 + int(cineAzar(i + 3) % 26);
                cineR(x, 80 - h, 30, h, (i & 1) ? CN_ROJO : CN_AZUC);
                for (int v = 0; v < 6; v++)
                    cineR(x + 5 + (v % 3) * 8, 84 - h + (v / 3) * 9, 4, 5, CN_AMAC);
            }
            cineR(0, 80, CINE_W, 12, CN_GRIS);
            cineR(0, 92, CINE_W, 4, CN_VERO);
        }
        // La Pelicula: T = Milisegundos Desde El Principio (0..59999)
        static void cineEscena(uint32_t t)
        {
            char b[44];
            if (t < 6000)
            { // TITULOS
                cineEstrellas(t, 96);
                cineCentro("M8AX PRESENTA", 8, CN_AZUC, 1);
                if (t > 800)
                {
                    cineTxt("EL", 24, 22, CN_AMA, 3);
                    cineM(60, 22, 3, CN_AMA);
                    cineTxt("INERO", 78, 22, CN_AMA, 3);
                }
                if (t > 1600)
                {
                    cineTxt("DE", 36, 42, CN_AMA, 3);
                    cineM(72, 42, 3, CN_AMA);
                    cineTxt("8AX", 90, 42, CN_AMA, 3);
                }
                if (t > 2600)
                    cineS(CINE_MONEDA, 8, 68, 66, 3, ((t / 300) & 1), 0);
                cineRotulo("UNA PELICULA DE ESPERAR MUCHO", CN_BLA);
            }
            else if (t < 14000)
            { // LA COMPRA
                uint32_t s = t - 6000;
                cineCalle(t, 0);
                cineR(100, 38, 50, 54, CN_MARR); // Puesto
                for (int i = 0; i < 7; i++)
                    cineR(96 + i * 8, 34, 8, 10, (i & 1) ? CN_BLA : CN_ROJO);
                cineTxt("MINEROS CYD", 103, 47, CN_AMAC, 1);
                cineTipo(116, 52, 0, t, true, CN_VERO, 0); // Vendedor
                cineR(98, 74, 54, 18, CN_NARA);
                int x = s < 2800 ? -24 + int(s * 94 / 2800) : 70;
                cineTipo(x, 60, s < 2800 ? 1 : 0, t, false, CN_ROJO, 0);
                if (s > 3000 && s < 4600)
                    cineS(CINE_MONEDA, 8, 90 + int((s - 3000) * 30 / 1600),
                          56 - int((s / 200) & 1) * 3, 1, false, 0);
                if (s > 4800)
                    cineMinero(s < 6200 ? 112 - int((s - 4800) * 42 / 1400) : 70, 58, t, 0);
                cineRotulo(s < 3000   ? "UN DIA, M8AX SE ANIMA..."
                           : s < 5800 ? "COMPRA UN MINERO CYD M8AX"
                                      : "Y SALE MAS CONTENTO QUE NADA!",
                           CN_BLA);
            }
            else if (t < 20000)
            { // A CASA Y ENCHUFAR
                uint32_t s = t - 14000;
                if (s < 3000)
                {
                    cineCalle(t, int(s / 30));
                    cineTipo(68, 60, 1, t, false, CN_ROJO, 0);
                    cineMinero(69, 43, t, 0);
                    cineRotulo("SE VA A CASA CONTENTISIMO", CN_BLA);
                }
                else
                {
                    cineCuarto(t, false);
                    cineTipo(68, 60, 0, t, false, CN_ROJO, 0);
                    cineR(122, 60, 2, 8, CN_NEG);
                    cineMinero(112, 52, t, s > 4200 ? 1 : 0);
                    cineRotulo(s > 4200 ? "Y A MINAR!" : "LO ENCHUFA...", CN_AMAC);
                }
            }
            else if (t < 28000)
            { // MIRA Y MIRA
                uint32_t s = t - 20000;
                cineCuarto(t, false);
                cineMinero(112, 52, t, 1);
                cineR(70, 68, 3, 24, CN_MARR); // Silla
                cineR(70, 84, 16, 3, CN_MARR);
                cineTipo(74, 60, 0, t, false, CN_ROJO, (s % 2200) > 2000 ? 1 : 0);
                cineR(72, 12, 17, 17, CN_BLA); // Reloj De Pared
                cineR(80, 20, 1, 1, CN_NEG);
                int p = int((s / 150) % 4);
                static const int8_t DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
                for (int i = 1; i < 7; i++)
                    cineR(80 + DX[p] * i, 20 + DY[p] * i, 1, 1, CN_NEG);
                cineRotulo(s < 2600   ? "LO MIRA..."
                           : s < 5200 ? "Y LO MIRA..."
                                      : "Y LO VUELVE A MIRAR...",
                           CN_BLA);
            }
            else if (t < 37000)
            { // PASAN LOS DIAS
                uint32_t s = t - 28000;
                int dia = 1 + int(uint64_t(s) * s / 222000UL);
                bool noche = (s / 600) & 1;
                cineCuarto(t, noche);
                cineMinero(112, 52, t, 1);
                cineTipo(74, 60, 0, t, false, CN_ROJO, s > 5000 ? 1 : 0);
                int barba = int(s / 1100); // La Barba Crece
                cineR(80, 74, 12, barba > 4 ? 4 : barba, CN_GRIS);
                if (barba > 4)
                    cineR(82, 78, 8, barba - 4, CN_GRIS);
                cineR(104, 10, 46, 24, CN_BLA); // Calendario
                cineR(104, 10, 46, 7, CN_ROJO);
                cineTxt("DIA", 121, 11, CN_BLA, 1);
                snprintf(b, sizeof b, "%d", dia);
                cineTxt(b, 127 - int(std::strlen(b)) * 4, 21, CN_NEG, 2);
                if (s > 6000) // Telarana
                    for (int i = 0; i < 18; i++)
                    {
                        cineR(159 - i, i, 1, 1, CN_BLA);
                        cineR(159 - i, 8, 1, 1, CN_GRIS);
                        cineR(150, i, 1, 1, CN_GRIS);
                    }
                cineRotulo(s < 3000   ? "Y NADA."
                           : s < 6000 ? "NADA DE NADA..."
                                      : "NI UN MISERO BLOQUE",
                           CN_BLA);
            }
            else if (t < 42500)
            { // LA NOCHE TRANQUILA
                uint32_t s = t - 37000;
                cineCuarto(t, true);
                cineMinero(112, 52, t, s > 4200 ? 2 : 1);
                cineTipo(74, 60, 0, t, false, CN_ROJO, s > 4700 ? 2 : 1);
                cineR(80, 74, 12, 4, CN_GRIS);
                cineR(82, 78, 8, 4, CN_GRIS);
                cineS(CINE_GATO, 8, 30, 76, 2, false, 0);
                if (s < 4600)
                {
                    for (int i = 0; i < 3; i++)
                    {
                        int f = int((s / 80 + i * 10) % 30);
                        cineTxt("Z", 96 + f / 3 + i * 2, 58 - f, CN_BLA, 1);
                    }
                }
                else
                    cineCentro("!!", 40, CN_AMA, 3);
                cineRotulo(s < 2500   ? "HASTA QUE UNA NOCHE..."
                           : s < 4200 ? "MIENTRAS RONCABA..."
                                      : "PIII! PIII! PIII!",
                           s < 4200 ? CN_BLA : CN_VERC);
            }
            else if (t < 47000)
            { // BOOM
                uint32_t s = t - 42500;
                cineR(0, 0, CINE_W, CINE_H,
                      (s < 600 && ((s / 100) & 1) == 0) ? CN_BLA : CN_NOCHE);
                for (int i = 0; i < 48; i++)
                { // Explosion De Chispas
                    static const int8_t VX[12] = {10, 9, 5, 0, -5, -9, -10, -9, -5, 0, 5, 9};
                    static const int8_t VY[12] = {0, 5, 9, 10, 9, 5, 0, -5, -9, -10, -9, -5};
                    int r = int(((s / 14) + i * 9) % 100);
                    cineR(80 + VX[i % 12] * r / 9, 40 + VY[i % 12] * r / 13, 3, 3,
                          (i % 3 == 0) ? CN_ROJC : (i % 3 == 1) ? CN_AMA
                                                                : CN_NARA);
                }
                cineBoom(22, CN_NEG);
                cineBoom(20, ((s / 200) & 1) ? CN_AMAC : CN_BLA);
                if (s > 1500)
                    cineCentro("BLOQUE VALIDO!", 64, CN_VERC, 2);
                if (s > 2600)
                {
                    uint64_t sats = cinePremio();
                    if (sats == 0)
                    {
                        cineCentro("SOLO COMISIONES!", 80, CN_AMA, 2);
                    }
                    else
                    {
                        int n = snprintf(b, sizeof b, "+%lu.%08lu",
                                         (unsigned long)(sats / 100000000ULL),
                                         (unsigned long)(sats % 100000000ULL));
                        while (b[n - 1] == '0')
                            n--;
                        if (b[n - 1] == '.')
                            n--;
                        std::strcpy(b + n, " BTC");
                        cineCentro(b, 80, CN_AMA, 2);
                    }
                }
                cineRotulo("EL MINERO LO HA CLAVADO!", CN_BLA);
            }
            else if (t < 55500)
            { // FIESTA
                uint32_t s = t - 47000;
                static const uint16_t LUZ[6] = {CN_MAG, CN_AZU, CN_VERO,
                                                CN_ROJO, CN_AMA, CN_CIAN};
                cineR(0, 0, CINE_W, 70, CN_NOCHE);
                for (int i = 0; i < 16; i++) // Pista De Baile
                    cineR((i % 8) * 20, 70 + (i / 8) * 13, 20, 13,
                          LUZ[(i + i / 8 + s / 250) % 6]);
                cineR(79, 0, 2, 6, CN_GRIS); // Bola De Discoteca
                cineR(73, 6, 14, 12, CN_GRIS);
                for (int i = 0; i < 6; i++)
                    cineR(74 + int(cineAzar(i + s / 150) % 12),
                          7 + int(cineAzar(i * 5 + s / 150) % 10), 2, 2, CN_BLA);
                cineCentro("FIESTA!", 26, LUZ[(s / 200) % 6], 4);
                int salto = int((s / 250) & 1) * 4;
                cineTipo(68, 58 - salto, 2, t, false, CN_ROJO, 2);
                cineTipo(22, 54 + salto, 2, t + 200, false, CN_AZUC, 0);
                cineTipo(114, 54 + salto, 2, t + 200, true, CN_VERC, 0);
                cineS(CINE_GATO, 8, 144, 78 - salto * 2, 1, true, 0);
                cineS(CINE_GATO, 8, 4, 70 + salto * 2, 2, false, 0);
                for (int i = 0; i < 40; i++)
                { // Confeti
                    uint32_t a = cineAzar(i + 11);
                    cineR(int((a + s / 90 * (i & 1)) % CINE_W),
                          int(((a >> 8) + s / (30 + i % 25)) % 96), 2, 2, LUZ[i % 6]);
                }
                cineRotulo(s < 4200 ? "M8AX ES EL REY DEL BARRIO!"
                                    : "HASTA EL GATO ES RICO!",
                           CN_AMAC);
            }
            else
            { // FINAL
                uint32_t s = t - 55500;
                cineEstrellas(t, 96);
                if (s < 2500)
                {
                    cineTipo(68, 46, 0, t, false, CN_AMA, 0);
                    cineR(72, 52, 16, 3, CN_NEG); // Gafas De Sol
                    cineMinero(96, 56, t, 1);
                    cineCentro("Y AL DIA SIGUIENTE...", 14, CN_BLA, 1);
                    cineRotulo("SE COMPRO OTRA CYD M8AX", CN_AMAC);
                }
                else
                {
                    cineCentro("FIN", 30, CN_AMA, 8);
                    cineRotulo("NO DEJES DE MINAR - BY M8AX", CN_BLA);
                }
            }
        }

        void draw46(ScreenContext &c, bool entered)
        {
            static double cineT0 = -1, cineVisto = -1;
            if (cineVisto < 0 || (entered && c.timeSec - cineVisto > 1.5))
                cineT0 = c.timeSec; // Al Entrar, La Pelicula Empieza Desde El Principio
            cineVisto = c.timeSec;
            cineSosClick(c);
            if (cartelActivo(c))
            {
                cartelPinta(c);
                return;
            }
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                cineBlockHeight = c.data.blockHeight;
            }

            c.gfx.fillRect(0, 0, 320, CINE_Y0, c565(kBlack));
            auto tm = scr::localNow();
            char hora[40];
            snprintf(hora, sizeof hora, "%02d/%02d/%04d  %02d:%02d:%02d",
                     tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900,
                     tm.tm_hour, tm.tm_min, tm.tm_sec);
            // Fecha Y Hora En (2,-5) Tam 16: Acaba En x~187. Hashrate A La Derecha,
            // Borde En x=318, Empieza Hacia x~230 Con "24.04 MH/s". Libre
            // x~192..227, Y~2..14 Para Los LEDs. Ahi No Dibujar Nada.
            // Y=-5, Antes 0: Con Segoe La Letra Va Baja En Su Caja Y A Y=0 Pisaba
            // El Primer Fotograma ( Y=16 ). A Y=-5 Va De Y~1 A Y~12, Dentro De La
            // Cabecera De 16 px.
            txtTL(c, 2, -5, hora, 16, kWhite);
            txtTR(c, 318, -5, scr::hashOrig(c) + " " + scr::hashUnit(c), 16, kGreen);

            // Fotograma Cada 90 ms Como En Mi Firmware, Unos 11 fps
            uint32_t t = uint32_t(std::fmod(c.timeSec - cineT0, 60.0) * 1000.0);
            t = (t / 90) * 90;
            // Fiesta Del BOOM ( 42,5-55,5 s ): Mascara De Color (t/200)%6+1 En
            // Los LEDs, Cambiando Cada 200 ms. El Resto Del Tiempo, Los LEDs De
            // Hashrate De Siempre.
            if (t >= 42500 && t < 55500)
            {
                int m = int((t / 200) % 6) + 1;
                gameLedFlashUntil(m & 1, m & 2, m & 4, gameLedNowMs() + 90);
            }
            std::memset(cineBuf, 0, sizeof cineBuf);
            cineOx = cineOy = 0;
            if (t >= 42500 && t < 44300)
            { // Temblor Del BOOM
                cineOx = int(cineAzar(t / 70) % 7) - 3;
                cineOy = int(cineAzar(t / 70 + 99) % 5) - 2;
            }
            cineEscena(t);
            // A Pantalla x2, Por Tramos Del Mismo Color
            for (int y = 0; y < CINE_H; y++)
            {
                int x = 0;
                while (x < CINE_W)
                {
                    uint16_t colr = cineBuf[y * CINE_W + x];
                    int x0 = x;
                    while (x < CINE_W && cineBuf[y * CINE_W + x] == colr)
                        x++;
                    c.gfx.fillRect(x0 * 2, CINE_Y0 + y * 2, (x - x0) * 2, 2, c565(colr));
                }
            }
        }

        // ---------------------------------------------------------------- 49: Mensaje
        // El Dibujo Que Llega De La Web, 160x120 Con Paleta De 16, A Pantalla
        // Completa x2. Si No Hay Mensaje, Mi Bloque De "Sin Mensaje".
        static const uint32_t M46_RGB[16] = {
            0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00, 0x00FFFF,
            0xFF00FF, 0xFF8000, 0xFF80C0, 0x8000FF, 0x804000, 0x808080, 0x80FF80,
            0x80C0FF, 0x000000};
        void draw49(ScreenContext &c, bool /*Entered*/)
        {
            bool hay = false;
            std::vector<uint8_t> px;
            uint32_t fondo = 0;
            if (c.state)
            {
                std::lock_guard<std::mutex> lk(c.state->msgMutex);
                hay = c.state->msgHay &&
                      c.state->msgPixels.size() ==
                          size_t(AppState::MSG_W * AppState::MSG_H);
                if (hay)
                {
                    px = c.state->msgPixels;
                    fondo = c.state->msgBackground;
                }
            }
            // Tocar El Mensaje Lo Borra Y Vuelve A La Pantalla En La Que Estabas
            if (hay && c.input.clicked && c.state)
            {
                int prev, prevAuto;
                {
                    std::lock_guard<std::mutex> lk(c.state->msgMutex);
                    c.state->msgHay = false;
                    prev = c.state->msgPrevScreen;
                    prevAuto = c.state->msgPrevAuto;
                }
                c.state->autoMode = prevAuto != 0;
                if (prev >= 0)
                    goScreen(c, prev);
            }
            if (!hay)
            {
                c.gfx.fillRect(0, 0, FB_W, FB_H, c565(kBlack));
                // Como En La CYD: Mi IP Local Con El Puerto Para Entrar Al
                // Servidor Web, La MAC Y Las Claves De La Web. La IP Local,
                // Nunca La Publica. Usuario Y Clave, Los Del config.ini.
                // Todo Centrado En x=160 Y En Vertical En Los
                // 240 px, Segun Las Lineas Que Salgan.
                std::string ip, mac;
                {
                    std::lock_guard<std::mutex> lk(c.data.mutex);
                    ip = c.data.localIp;
                    mac = c.data.mac;
                }
#ifndef _WIN32
                // La Misma MAC Que Telegram, En Vivo. Si La Entera
                // No Sale, Pongo Los Ultimos 4 Como Alli.
                if (mac.empty()) mac = androidMac();
                if (mac.empty()) mac = androidMac4();
#endif
                std::vector<std::pair<std::string, int>> lineas;
                lineas.push_back({"Sin Mensaje", 24});
                lineas.push_back({"Dibuja Uno En La Web", 16});
                // La IP Para Entrar Al Servidor Web Y La MAC, Como En
                // Mi Firmware. Si La MAC No Sale, No Pongo La Linea.
                lineas.push_back(
                    {"IP: " + (ip.empty()
                                   ? std::string("Sin WiFi")
                                   : c.cfg.webPort > 0
                                         ? ip + ":" +
                                               std::to_string(c.cfg.webPort)
                                         : ip),
                     16});
                if (!mac.empty())
                    lineas.push_back({"MAC: " + mac, 16});
                if (!c.cfg.webUser.empty())
                    lineas.push_back({"Usuario: " + c.cfg.webUser, 16});
                if (!c.cfg.webPassword.empty())
                    lineas.push_back({"Password: " + c.cfg.webPassword, 16});
                // Centros: 36 px Del Titulo A La Siguiente Linea, 24 px Entre Las Demas.
                // El Bloque Mide Del Primer Centro Al Ultimo, Mas Media Mayuscula Del
                // Titulo ( 8 ) Y Media De La Ultima ( 6 ).
                int span = 36 + 24 * (int(lineas.size()) - 2);
                int cy = (FB_H - (span + 14)) / 2 + 8;
                for (size_t i = 0; i < lineas.size(); i++)
                {
                    txtMC(c, 160, cy, lineas[i].first, lineas[i].second, kWhite);
                    cy += i == 0 ? 36 : 24;
                }
                return;
            }
            c.gfx.fillRect(0, 0, FB_W, FB_H,
                           col(uint8_t(fondo >> 16), uint8_t(fondo >> 8), uint8_t(fondo)));
            const int E = 320 / AppState::MSG_W; // Cada Punto = E x E De Pantalla
            for (int y = 0; y < AppState::MSG_H; y++)
            {
                int x = 0;
                while (x < AppState::MSG_W)
                {
                    uint8_t ci = px[size_t(y * AppState::MSG_W + x)] & 15;
                    if (!ci)
                    {
                        x++;
                        continue;
                    } // 0 = Vacio, Se Ve El Fondo
                    int x0 = x;
                    while (x < AppState::MSG_W &&
                           (px[size_t(y * AppState::MSG_W + x)] & 15) == ci)
                        x++;
                    uint32_t v = M46_RGB[ci];
                    c.gfx.fillRect(x0 * E, y * E, (x - x0) * E, E,
                                   col(uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)));
                }
            }
        }

        // ---------------------------------------------------------------- 50: SOS
        // S O S En Morse, Blanco Y Negro, Letras En El Color Contrario. Abajo,
        // Hora Y Fecha A La Izquierda Y Hashrate A La Derecha.
        // Tiempos De Mi Firmware: Punto 150 ms Blanco, Raya 450 ms, Pausa Entre
        // Destellos 150 ms Negro, Entre Letras 300 ms, Final 900 ms.
        // S: +150 -150 +150 -150 +150 -300
        // O: +450 -150 +450 -150 +450 -300
        // S: +150 -150 +150 -150 +150 -900
        // Una Vuelta: 4650 ms. faseMs = Fmod(c.timeSec * 1000, 4650), Sin
        // Empezar De Cero Al Entrar. Blanco En Tramo Positivo, Negro En
        // Negativo. Sin Pitidos, Solo Destella.
        static void sosLetra(ScreenContext &c, char ch, int x, int y, uint16_t colr)
        {
            c.gfx.fillRect(x, y, 64, 16, c565(colr));      // Arriba
            c.gfx.fillRect(x, y + 96, 64, 16, c565(colr)); // Abajo
            if (ch == 'O')
            {
                c.gfx.fillRect(x, y, 16, 112, c565(colr));      // Izquierda
                c.gfx.fillRect(x + 48, y, 16, 112, c565(colr)); // Derecha
            }
            else
            {                                                       // S
                c.gfx.fillRect(x, y, 16, 64, c565(colr));           // Izquierda, Arriba
                c.gfx.fillRect(x, y + 48, 64, 16, c565(colr));      // En Medio
                c.gfx.fillRect(x + 48, y + 48, 16, 64, c565(colr)); // Derecha, Abajo
            }
        }
        void draw50(ScreenContext &c, bool /*Entered*/)
        {
            cineSosClick(c);
            if (cartelActivo(c))
            {
                cartelPinta(c);
                return;
            }

            constexpr int SOS_PUNTO_MS = 150;    // Destello Blanco Corto
            constexpr int SOS_RAYA_MS = 450;     // Destello Blanco Largo (3 Puntos)
            constexpr int SOS_PAUSA_MS = 150;    // Negro Entre Destellos De Una Letra
            constexpr int SOS_LETRA_MS = 300;    // Negro Entre Letras
            constexpr int SOS_FIN_MS = 900;      // Negro Al Acabar, Antes De Repetir
            constexpr int SOS_PERIODO_MS = 4650; // Vuelta Completa
            static_assert(6 * SOS_PUNTO_MS + 3 * SOS_RAYA_MS + 6 * SOS_PAUSA_MS +
                                  2 * SOS_LETRA_MS + SOS_FIN_MS ==
                              SOS_PERIODO_MS,
                          "la secuencia SOS tiene que sumar el periodo");
            static const int16_t SOS_SEQ[] = {
                SOS_PUNTO_MS, -SOS_PAUSA_MS, SOS_PUNTO_MS, -SOS_PAUSA_MS,
                SOS_PUNTO_MS, -SOS_LETRA_MS, // S  . . .
                SOS_RAYA_MS, -SOS_PAUSA_MS, SOS_RAYA_MS, -SOS_PAUSA_MS,
                SOS_RAYA_MS, -SOS_LETRA_MS, // O  - - -
                SOS_PUNTO_MS, -SOS_PAUSA_MS, SOS_PUNTO_MS, -SOS_PAUSA_MS,
                SOS_PUNTO_MS, -SOS_FIN_MS}; // S  . . .
            // Fase Desde c.timeSec Tal Cual, Para Que Main La Pueda Sincronizar
            double t = std::fmod(c.timeSec * 1000.0, double(SOS_PERIODO_MS));
            if (t < 0)
                t += SOS_PERIODO_MS;
            bool encendido = false;
            for (int16_t d : SOS_SEQ)
            {
                if (t < std::abs(d))
                {
                    encendido = d > 0;
                    break;
                }
                t -= std::abs(d);
            }
            { // Los 3 LEDs Con El Destello Morse, Sin Pitido
                auto tmL = scr::localNow();
                uint8_t br = (tmL.tm_hour >= 20 || tmL.tm_hour < 8) ? 15 : 255;
                gameLedSet(encendido, encendido, encendido, br);
            }
            const int Y_BARRA = 192;
            uint16_t fondo = encendido ? kWhite : kBlack;
            uint16_t letras = encendido ? kBlack : kWhite;
            int y0 = (Y_BARRA - 112) / 2;
            c.gfx.fillRect(0, 0, 320, Y_BARRA, c565(fondo));
            sosLetra(c, 'S', 40, y0, letras);
            sosLetra(c, 'O', 128, y0, letras);
            sosLetra(c, 'S', 216, y0, letras);

            c.gfx.fillRect(0, Y_BARRA, 320, FB_H - Y_BARRA, c565(kBlack));
            auto tm = scr::localNow();
            char hora[16], fecha[16];
            snprintf(hora, sizeof hora, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
            snprintf(fecha, sizeof fecha, "%02d/%02d/%04d",
                     tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
            txtTL(c, 4, Y_BARRA + 3, hora, 24, kWhite);
            txtTL(c, 4, Y_BARRA + 30, fecha, 16, kWhite);
            std::string hash = scr::hashOrig(c);
            txtTR(c, 316, Y_BARRA + 3, hash, hash.size() > 8 ? 16 : 24, kWhite);
            txtTR(c, 316, Y_BARRA + 30, scr::hashUnit(c), 16, kWhite);
        }

    } // Namespace

    bool drawBlk4(ScreenContext &c)
    {
        if (c.screenIndex < 40 || c.screenIndex > 50 ||
            c.screenIndex == PANTALLA_SIMULACIONES)
            return false;
        bool ent = scr::entered(c);
        switch (c.screenIndex)
        {
        case 40:
            draw40(c, ent);
            break;
        case 41:
            draw41(c, ent);
            break;
        case 42:
            draw42(c, ent);
            break;
        case 43:
            draw43(c, ent);
            break;
        case 44:
            draw44(c, ent);
            break;
        case 45:
            draw45(c, ent);
            break;
        case 46:
            draw46(c, ent);
            break;
        case 48:
            draw48(c, ent);
            break;
        case 49:
            draw49(c, ent);
            break;
        case 50:
            draw50(c, ent);
            break;
        }
        return true;
    }

} // Namespace M8ax