// M8AX - Pantallas 10 A 19, Como En Mi Firmware ( Esp23_2432s028r.cpp:
// RelojDeNumeros, M8axScreen7, M8axScreen1, M8axScreen2, MegaNerd,
// M8axScreen5, M8axScreen6, Precios, Banner, Primos ).
// Font1: Tam1=8px, Tam2=16px, Tam3=24px, Tam5=40px. Aqui Se Redibuja
// Todo Cada Frame; Lo Que En La CYD Se Repintaba De Vez En Cuando Va En
// Static ( Noticias, Frase, Calendario, Banner, Primos, Tendencia ).
#include "screens_common.hpp"
#include "telegram.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <climits>
#include <cmath>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <vector>

namespace m8ax
{
    namespace
    {

        constexpr uint16_t TFT_BLACK = 0x0000, TFT_WHITE = 0xFFFF, TFT_RED = 0xF800,
                           TFT_GREEN = 0x07E0, TFT_BLUE = 0x001F, TFT_YELLOW = 0xFFE0,
                           TFT_CYAN = 0x07FF, TFT_MAGENTA = 0xF81F, TFT_ORANGE = 0xFDA0,
                           TFT_GREENYELLOW = 0xB7E0, TFT_PINK = 0xFC9F,
                           TFT_VIOLET = 0x915C, TFT_SKYBLUE = 0x867D, TFT_GOLD = 0xFEA0,
                           TFT_LIGHTGREY = 0xD69A, TFT_SILVER = 0xC618,
                           TFT_DARKCYAN = 0x03EF, TFT_TRANSPARENT = 0x0120;
        constexpr uint16_t COLORS[15] = {TFT_WHITE, TFT_RED, TFT_GREEN, TFT_BLUE,
                                         TFT_YELLOW, TFT_CYAN, TFT_MAGENTA, TFT_ORANGE,
                                         TFT_GREENYELLOW, TFT_PINK, TFT_VIOLET,
                                         TFT_SKYBLUE, 0x04FF, TFT_GOLD, 0xF810};

        // Aleatorio Tipo esp_random(): La Semilla Cambia Cada Segundo. Si Cambia
        // Cada Frame, Los Colores Parpadean Sin Parar.
        struct Rng
        {
            uint32_t s;
            explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
            uint32_t next()
            {
                s ^= s << 13;
                s ^= s >> 17;
                s ^= s << 5;
                return s;
            }
            int below(int n) { return int(next() % uint32_t(n)); }
            uint16_t color() { return COLORS[below(15)]; }
        };
        uint32_t runSalt()
        {
            static uint32_t salt = std::random_device{}();
            return salt;
        }
        Rng rngSecond(ScreenContext &c, uint32_t salt)
        {
            uint32_t sec = uint32_t(c.timeSec < 0 ? 0 : c.timeSec);
            return Rng(runSalt() ^ (sec * 2654435761u) ^ (salt * 40503u));
        }

        // tft.print Con Font1: textSize T -> 8*T px, Como En La CYD
        void txt(ScreenContext &c, int x, int y, const std::string &s, int t,
                 uint16_t col, int align = 0)
        {
            c.gfx.text(x, y, s, 8 * t, c565(col), align);
        }
        // tft.print Parte Las Lineas Al Llegar Al Borde. En PC Mido El Ancho Real
        // De La Fuente, Que Es Mas Estrecha Que Font1: Cabe En Menos Lineas Y No
        // Se Sale. Parte Por Palabras, Que Cortar Una Palabra Queda Fatal.
        void txtWrap(ScreenContext &c, int x, int y, const std::string &s, int t,
                     uint16_t col)
        {
            const int lh = 8 * t, size = 8 * t;
            int cx = x, cy = y;
            size_t i = 0;
            while (i < s.size())
            {
                if (s[i] == '\n')
                {
                    i++;
                    cx = 0;
                    cy += lh;
                    continue;
                }
                if (s[i] == ' ' && cx == 0)
                {
                    i++;
                    continue;
                }
                // El Mayor Trozo Que Cabe En Lo Que Queda De Linea
                size_t j = i;
                while (j < s.size() && s[j] != '\n' &&
                       c.gfx.textWidth(s.substr(i, j - i + 1), size) <= 320 - cx)
                    j++;
                if (j == i)
                    j = i + 1; // Un Caracter Siempre, Aunque No Quepa, O Nos Quedamos Aqui
                // Si Corta En Mitad De Una Palabra, Retrocede Al Ultimo Espacio
                if (j < s.size() && s[j] != '\n' && s[j] != ' ')
                {
                    size_t sp = s.rfind(' ', j - 1);
                    if (sp != std::string::npos && sp > i)
                        j = sp;
                }
                txt(c, cx, cy, s.substr(i, j - i), t, col);
                i = j;
                if (i < s.size() && s[i] != '\n')
                {
                    cx = 0;
                    cy += lh;
                }
            }
        }

        std::string fmt(const char *f, ...)
        {
            char b[256];
            va_list ap;
            va_start(ap, f);
            vsnprintf(b, sizeof b, f, ap);
            va_end(ap);
            return b;
        }
        std::string fechaStr(const std::tm &tm)
        {
            return fmt("%02d/%02d/%04d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
        }
        std::string horaStr(const std::tm &tm)
        { // mineria.currentTime = HH:MM, Como En Mi Firmware
            return fmt("%02d:%02d", tm.tm_hour, tm.tm_min);
        }
        const char *diaSemana3(const std::tm &tm)
        { // obtenerDiaSemana() De Mi Firmware
            static const char *d[7] = {"Dom", "Lun", "Mar", "Mie", "Jue", "Vie", "Sab"};
            return d[tm.tm_wday];
        }
        const char *nombreMes(int mes)
        { // obtenerNombreMes() De Mi Firmware
            static const char *m[13] = {"Mes Invalido", "Enero", "Febrero", "Marzo",
                                        "Abril", "Mayo", "Junio", "Julio", "Agosto",
                                        "Septiembre", "Octubre", "Noviembre", "Diciembre"};
            return (mes >= 1 && mes <= 12) ? m[mes] : m[0];
        }
        // numeroAEscrito() Para Un Digito, En Mayusculas ( RelojDeNumeros )
        std::string digitoEscrito(int d)
        {
            static const char *u[10] = {"CERO", "UNO", "DOS", "TRES", "CUATRO",
                                        "CINCO", "SEIS", "SIETE", "OCHO", "NUEVE"};
            return u[d >= 0 && d <= 9 ? d : 0];
        }
        // quitarAcentos() De Mi Firmware ( UTF-8 ), Que La Fuente No Los Tiene
        std::string quitarAcentos(std::string s)
        {
            static const std::pair<const char *, const char *> rep[] = {
                {"á", "a"}, {"é", "e"}, {"í", "i"}, {"ó", "o"}, {"ú", "u"}, {"Á", "A"}, {"É", "E"}, {"Í", "I"}, {"Ó", "O"}, {"Ú", "U"}, {"ñ", "n"}, {"Ñ", "N"}, {"¿", ""}, {"¡", ""}};
            for (auto &r : rep)
            {
                size_t p = 0, n = strlen(r.first);
                while ((p = s.find(r.first, p)) != std::string::npos)
                {
                    s.replace(p, n, r.second);
                    p += strlen(r.second);
                }
            }
            return s;
        }
        void barra3(ScreenContext &c, int x, int y, int total, int llena,
                    uint16_t pista, uint16_t color)
        {
            llena = std::clamp(llena, 0, total);
            c.gfx.fillRect(x, y - 1, total + 1, 1, c565(pista));
            c.gfx.fillRect(x, y + 1, total + 1, 1, c565(pista));
            c.gfx.fillRect(x, y, llena + 1, 1, c565(color));
            if (total - llena > 0)
                c.gfx.fillRect(x + llena + 1, y, total - llena, 1, c565(pista));
        }
        void barraR(ScreenContext &c, int x, int y, int w, int h, int llena,
                    uint16_t pista, uint16_t color)
        {
            llena = std::clamp(llena, 0, w);
            if (llena > 0)
                c.gfx.fillRect(x, y, llena, h, c565(color));
            if (w - llena > 0)
                c.gfx.fillRect(x + llena, y, w - llena, h, c565(pista));
        }
        // % Iluminado De La Luna, El Exacto De Mi Firmware. El Mismo
        // Numero Que En Telegram Y Que En La Pantalla De Astronomia.
        double lunaPorcentaje()
        {
            return lunaPorcentajeExacto(int64_t(std::time(nullptr)));
        }
        // Factorize() De Mi Firmware ( MegaNerd ), A Factorizar Se Ha Dicho
        std::string factorize(uint32_t number)
        {
            if (number < 2)
                return number == 0 ? "0 ( SIN FACTORES )" : "1 ( SIN FACTORES )";
            uint32_t factors[16];
            uint8_t exponents[16];
            uint8_t count = 0;
            if (number % 2 == 0)
            {
                factors[count] = 2;
                exponents[count] = 0;
                while (number % 2 == 0)
                {
                    number >>= 1;
                    exponents[count]++;
                }
                count++;
            }
            uint32_t sqrtNum = uint32_t(std::sqrt(double(number)));
            for (uint32_t d = 3; d <= sqrtNum; d += 2)
            {
                if (number % d == 0)
                {
                    factors[count] = d;
                    exponents[count] = 0;
                    while (number % d == 0)
                    {
                        number /= d;
                        exponents[count]++;
                    }
                    count++;
                    sqrtNum = uint32_t(std::sqrt(double(number)));
                }
            }
            if (number > 1)
            {
                factors[count] = number;
                exponents[count] = 1;
                count++;
            }
            std::string r;
            for (uint8_t i = 0; i < count; i++)
            {
                if (i > 0)
                    r += " * ";
                r += exponents[i] == 1 ? fmt("%u", factors[i])
                                       : fmt("%ue%u", factors[i], exponents[i]);
            }
            if (count == 1 && exponents[0] == 1)
                r += " ( PRIMO )";
            return r;
        }

        double hashFrac500(ScreenContext &c)
        {
            return std::clamp(c.stats.hashrate.load() / 500000000.0, 0.0, 1.0);
        }

        // ================= M8AX - 10 - RelojDeNumeros =================
        void scr10(ScreenContext &c)
        {
            auto tm = scr::localNow();
            // ImagenM8AX No Lleva KH/s Impreso ( Mirado En El Asset 320x170 ). El
            // Hashrate De Abajo Es Texto Sobre La Imagen, Asi Que No Hay Nada Que
            // Tapar.
            drawImage(c.gfx, Img::ImagenM8AX, 0, 0);
            scr::bottomBar(c);
            Rng rng = rngSecond(c, 10);
            auto palabra = [&](int x, int y, int d)
            {
                txt(c, x, y, digitoEscrito(d), 3, rng.color());
            };
            palabra(3, 2, tm.tm_hour / 10);
            palabra(133, 2, tm.tm_hour % 10);
            palabra(3, 77, tm.tm_min / 10);
            palabra(133, 77, tm.tm_min % 10);
            // Segundos 20 px Mas Arriba ( Y=148 -> 128 ), Tam32. textFit A 118 px Para
            // Que "CUATRO" No Pise La Columna De La Derecha ( x=250 ).
            c.gfx.textFit(3, 128, digitoEscrito(tm.tm_sec / 10), 32,
                          c565(rng.color()), 0, 118);
            c.gfx.textFit(133, 128, digitoEscrito(tm.tm_sec % 10), 32,
                          c565(rng.color()), 0, 118);
            uint64_t valids = c.stats.valids.load();
            txt(c, 250, 2, fmt("d %d", tm.tm_mday), 1, rng.color());
            txt(c, 250, 16, fmt("m %d", tm.tm_mon + 1), 1, rng.color());
            txt(c, 250, 30, fmt("a %d", tm.tm_year + 1900), 1, rng.color());
            txt(c, 250, 44, diaSemana3(tm), 1, rng.color());
            txt(c, 250, 58, scr::hashOrig(c) + " " + scr::hashUnit(c), 1, rng.color());
            txt(c, 250, 72, valids > 0 ? "ERES RICO" : "NO RICO", 1, rng.color());
            txt(c, 250, 93, "V.BLOCKS", 1, rng.color());
            txt(c, 260, 109, fmt("%llu", (unsigned long long)valids), 5, rng.color());
            // Sin "T ---G" Bajo El 0 De Valid Blocks: En PC No Hay Temperatura Del
            // ESP32. Barra De Hashrate Con Escala Fija 0..500 MH/s.
            std::string escala = "500 MH/s";
            txt(c, 5, 50, "0 " + escala.substr(escala.find(' ') + 1) + " ", 1,
                rng.color());
            uint16_t colBarra = rng.color();
            txt(c, 243, 50, escala, 1, colBarra, 2);
            int pintada = int(237.0 * hashFrac500(c));
            barraR(c, 5, 43 - 2, 238, 5, pintada, TFT_BLACK, colBarra);
            txt(c, 5, 124, "0 Horas", 1, rng.color());
            colBarra = rng.color();
            txt(c, 192, 124, "24 Horas", 1, colBarra);
            int segDia = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec;
            barraR(c, 4, 117 - 2, 239, 5, 238 * segDia / 86400, TFT_BLACK, colBarra);
        }

        // ================= M8AX - QR Version 3, ECC L ( dibujaQR ) =================
        // Mi Firmware Usa La Libreria Qrcode ( Ricmoo ), Version 3 Y ECC Bajo:
        // 29x29 Modulos, Bloque De 98/29=3 px. Aqui Genero El Mismo QR ( Modo
        // Byte ) Y Elijo La Mascara Por Penalizacion, Como Manda La Norma.
        struct Qr
        {
            static constexpr int N = 29;
            bool m[N][N] = {};
            bool fn[N][N] = {};
            void setFn(int x, int y, bool v)
            {
                if (x >= 0 && x < N && y >= 0 && y < N)
                {
                    m[y][x] = v;
                    fn[y][x] = true;
                }
            }
            void finder(int x, int y)
            {
                for (int dy = -1; dy <= 7; dy++)
                    for (int dx = -1; dx <= 7; dx++)
                    {
                        int xx = x + dx, yy = y + dy;
                        bool v = (dx >= 0 && dx <= 6 && (dy == 0 || dy == 6)) ||
                                 (dy >= 0 && dy <= 6 && (dx == 0 || dx == 6)) ||
                                 (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4);
                        setFn(xx, yy, v);
                    }
            }
            void functionPatterns()
            {
                for (int i = 0; i < N; i++)
                {
                    setFn(6, i, i % 2 == 0);
                    setFn(i, 6, i % 2 == 0);
                }
                finder(0, 0);
                finder(N - 7, 0);
                finder(0, N - 7);
                // Alineacion Version 3: Centros 6 Y 22, Sin Pisar Los Finders
                const int centros[2] = {6, 22};
                for (int cy : centros)
                    for (int cx : centros)
                    {
                        if ((cx == 6 && cy == 6) || (cx == 6 && cy == 22) ||
                            (cx == 22 && cy == 6))
                            continue;
                        for (int dy = -2; dy <= 2; dy++)
                            for (int dx = -2; dx <= 2; dx++)
                                setFn(cx + dx, cy + dy,
                                      std::max(std::abs(dx), std::abs(dy)) != 1);
                    }
                drawFormat(0); // Reserva Las Celdas De Formato, Luego Se Rellenan
            }
            void drawFormat(int mask)
            {
                int data = (1 << 3) | mask; // ECC L = 01, Como En Mi Firmware
                int rem = data;
                for (int i = 0; i < 10; i++)
                    rem = (rem << 1) ^ ((rem >> 9) * 0x537);
                int bits = ((data << 10) | rem) ^ 0x5412;
                auto bit = [&](int i)
                { return ((bits >> i) & 1) != 0; };
                for (int i = 0; i <= 5; i++)
                    setFn(8, i, bit(i));
                setFn(8, 7, bit(6));
                setFn(8, 8, bit(7));
                setFn(7, 8, bit(8));
                for (int i = 9; i < 15; i++)
                    setFn(14 - i, 8, bit(i));
                for (int i = 0; i < 8; i++)
                    setFn(N - 1 - i, 8, bit(i));
                for (int i = 8; i < 15; i++)
                    setFn(8, N - 15 + i, bit(i));
                setFn(8, N - 8, true); // El Modulo Oscuro, Que Siempre Va Ahi
            }
            static bool maskBit(int mask, int x, int y)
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
            }
            int penalty() const
            {
                int pen = 0, black = 0;
                // Reglas De Rachas Y Patron Tipo Finder, Por Filas Y Columnas.
                // La Norma Del QR Es Asi De Entretenida
                for (int horiz = 0; horiz < 2; horiz++)
                    for (int i = 0; i < N; i++)
                    {
                        int runColor = -1, runLen = 0;
                        int hist[7] = {};
                        auto pushHist = [&](int len)
                        {
                            if (hist[0] == 0)
                                len += N; // Borde Claro Virtual, Como Dice La Norma
                            memmove(&hist[1], &hist[0], 6 * sizeof(int));
                            hist[0] = len;
                        };
                        auto finderPen = [&]()
                        {
                            int n = hist[1];
                            bool core = n > 0 && hist[2] == n && hist[3] == n * 3 &&
                                        hist[4] == n && hist[5] == n;
                            return (core && hist[0] >= n * 4 && hist[6] >= n) ||
                                   (core && hist[6] >= n * 4 && hist[0] >= n);
                        };
                        for (int j = 0; j < N; j++)
                        {
                            bool v = horiz ? m[i][j] : m[j][i];
                            if (horiz && v)
                                black++;
                            if (int(v) == runColor)
                            {
                                runLen++;
                                if (runLen == 5)
                                    pen += 3;
                                else if (runLen > 5)
                                    pen += 1;
                            }
                            else
                            {
                                pushHist(runLen);
                                if (!v && finderPen())
                                    pen += 40;
                                runColor = int(v);
                                runLen = 1;
                            }
                        }
                        if (finderPen())
                            pen += 40;
                        pushHist(runLen);
                        if (finderPen())
                            pen += 40;
                    }
                for (int y = 0; y < N - 1; y++)
                    for (int x = 0; x < N - 1; x++)
                        if (m[y][x] == m[y][x + 1] && m[y][x] == m[y + 1][x] &&
                            m[y][x] == m[y + 1][x + 1])
                            pen += 3;
                int total = N * N;
                int k = int(std::ceil(std::abs(black * 20 - total * 10) / double(total))) - 1;
                if (k > 0)
                    pen += k * 10;
                return pen;
            }
            void encode(const std::string &data)
            {
                // Codewords De Datos: Version 3-L = 55, ECC = 15, Total 70
                std::vector<int> bits;
                auto push = [&](int val, int n)
                {
                    for (int i = n - 1; i >= 0; i--)
                        bits.push_back((val >> i) & 1);
                };
                push(0b0100, 4); // Modo Byte, Como El Original
                push(int(data.size()), 8);
                for (unsigned char ch : data)
                    push(ch, 8);
                int cap = 55 * 8;
                push(0, std::min(4, cap - int(bits.size())));
                while (bits.size() % 8)
                    bits.push_back(0);
                for (int pad = 0xEC; int(bits.size()) < cap; pad ^= 0xEC ^ 0x11)
                    push(pad, 8);
                uint8_t cw[70] = {};
                for (int i = 0; i < 55; i++)
                    for (int j = 0; j < 8; j++)
                        cw[i] = uint8_t((cw[i] << 1) | bits[i * 8 + j]);
                // Reed-Solomon Sobre GF(256), Polinomio 0x11D. A Corregir Errores
                auto gfMul = [](uint8_t a, uint8_t b)
                {
                    int r = 0;
                    for (int i = 7; i >= 0; i--)
                    {
                        r = (r << 1) ^ ((r >> 7) * 0x11D);
                        if ((b >> i) & 1)
                            r ^= a;
                    }
                    return uint8_t(r);
                };
                uint8_t divisor[15] = {};
                divisor[14] = 1;
                uint8_t root = 1;
                for (int i = 0; i < 15; i++)
                {
                    for (int j = 0; j < 15; j++)
                    {
                        divisor[j] = gfMul(divisor[j], root);
                        if (j + 1 < 15)
                            divisor[j] ^= divisor[j + 1];
                    }
                    root = gfMul(root, 0x02);
                }
                uint8_t rem[15] = {};
                for (int i = 0; i < 55; i++)
                {
                    uint8_t factor = cw[i] ^ rem[0];
                    memmove(&rem[0], &rem[1], 14);
                    rem[14] = 0;
                    for (int j = 0; j < 15; j++)
                        rem[j] ^= gfMul(divisor[j], factor);
                }
                memcpy(&cw[55], rem, 15);
                // Colocar Los Bits ( 70 Codewords + 7 Bits De Resto ) En Zigzag,
                // Que Es Como Se Rellena Un QR
                functionPatterns();
                int i = 0, totalBits = 70 * 8 + 7;
                for (int right = N - 1; right >= 1; right -= 2)
                {
                    if (right == 6)
                        right = 5;
                    for (int vert = 0; vert < N; vert++)
                        for (int j = 0; j < 2; j++)
                        {
                            int x = right - j;
                            bool upward = ((right + 1) & 2) == 0;
                            int y = upward ? N - 1 - vert : vert;
                            if (!fn[y][x] && i < totalBits)
                            {
                                m[y][x] = i < 70 * 8 &&
                                          ((cw[i >> 3] >> (7 - (i & 7))) & 1);
                                i++;
                            }
                        }
                }
                // La Mejor Mascara, Por Penalizacion. La Que Menos Castigue
                int bestMask = 0, bestPen = INT_MAX;
                bool saved[N][N];
                memcpy(saved, m, sizeof m);
                for (int mask = 0; mask < 8; mask++)
                {
                    memcpy(m, saved, sizeof m);
                    for (int y = 0; y < N; y++)
                        for (int x = 0; x < N; x++)
                            if (!fn[y][x] && maskBit(mask, x, y))
                                m[y][x] = !m[y][x];
                    drawFormat(mask);
                    int p = penalty();
                    if (p < bestPen)
                    {
                        bestPen = p;
                        bestMask = mask;
                    }
                }
                memcpy(m, saved, sizeof m);
                for (int y = 0; y < N; y++)
                    for (int x = 0; x < N; x++)
                        if (!fn[y][x] && maskBit(bestMask, x, y))
                            m[y][x] = !m[y][x];
                drawFormat(bestMask);
            }
        };
        void dibujaQR(ScreenContext &c, const std::string &data, int xPos, int yPos,
                      int qrSize, uint16_t color)
        {
            Qr qr;
            qr.encode(data);
            int block = qrSize / Qr::N; // 98/29 = 3, Como En Mi Firmware
            for (int y = 0; y < Qr::N; y++)
                for (int x = 0; x < Qr::N; x++)
                    if (qr.m[y][x])
                        c.gfx.fillRect(xPos + x * block, yPos + y * block, block, block,
                                       c565(color));
        }

        // ================= M8AX - 11 - M8axScreen7 (QR + Frases BTC) =================
        const char *FRASES_BTC[100] = {
            "Por Muchas Vueltas Que Demos, Siempre Tendremos El Culo Atras...",
            "El Futuro No Esta Establecido, No Hay Destino, Solo Existe El Que Nosotros Hacemos...",
            "Oro Digital: Minado Con Codigo, Asegurado Con Blockchain...",
            "Quien Controla El Dinero, Controla La Sociedad. Bitcoin Le Devuelve El Poder A La Gente.",
            "No Confies, Verifica. La Cadena De Bloques No Miente, Pero Los Gobiernos Si.",
            "El Dinero Fuerte Crea Civilizaciones Fuertes; La Inflacion Es El Impuesto De Los Tiranos.",
            "El Oro Fue Dinero Durante Siglos, Bitcoin Lo Es En La Era Digital.",
            "Las Reglas Del Sistema Financiero Tradicional Benefician A Pocos; Bitcoin Cambia El Juego.",
            "El Tiempo Es La Moneda Mas Valiosa. Bitcoin Es La Unica Que No Se Devalua.",
            "Los Bancos Imprimen Dinero Sin Control, Bitcoin Solo 21 Millones. Haz Los Calculos.",
            "Blockchain No Duerme, No Cierra, No Pide Permiso.",
            "Si Tu Dinero No Es Tuyo, Es Del Banco.",
            "Bitcoin No Se Quema, No Se Devalua, No Se Congela.",
            "Los Billeteros Pierden Llaves, Bitcoin No Pierde Valor.",
            "Fiat Es Promesa, Bitcoin Es Codigo.",
            "Las Ballenas Compran En La Caida, Los Novatos Venden.",
            "Bitcoin Es Paciencia, No Loteria.",
            "El Precio Sube Y Baja, Pero Bitcoin Se Queda.",
            "Si No Controlas Tus Llaves, No Controlas Tu Dinero.",
            "El Dinero Bueno Expulsa Al Malo, Bitcoin Gana.",
            "Bitcoin No Pide Permiso, Se Usa.",
            "Las Reglas De Bitcoin Son Claras, Las Del Banco Cambian Diario.",
            "Si Puedes Imprimirlo, No Es Escaso.",
            "Tu Banco Puede Cerrar, Tu Wallet No.",
            "El Mercado Es Volatil, Pero La Inflacion Es Segura.",
            "Minar Es Convertir Electricidad En Dinero.",
            "Blockchain No Pregunta Quien Eres, Solo Si Tienes La Llave.",
            "El Futuro Financiero Es Descentralizado.",
            "Bitcoin No Es Anonimo, Pero Es Libre.",
            "El Primer Bitcoin Que Compras Es El Mas Dificil.",
            "Tu Abuela No Entiende Bitcoin, Pero Tampoco Entiende SWIFT.",
            "El Dinero Facil Se Imprime, Bitcoin Se Gana.",
            "El Verdadero Hodler No Se Preocupa Por La Caida.",
            "Bitcoin No Te Hace Rico Rapido, Pero Te Protege De Hacerte Pobre.",
            "Si La Luz Se Apaga, El Efectivo No Funciona; Bitcoin Si.",
            "Los Bancos Se Rescatan, Los Bitcoiners Se Adaptan.",
            "La Revolucion No Sera Televisada, Sera Minada.",
            "Bitcoin No Se Imprime, Se Descubre.",
            "La Verdad Es Inmutable, Como La Blockchain.",
            "Bitcoin No Es Para Todos, Solo Para Quienes Lo Entienden.",
            "Tu Banco Te Cobra Por Guardar Tu Dinero, Bitcoin No.",
            "Las Transacciones Son Baratas Hasta Que El Banco Cobra Comision.",
            "Bitcoin No Tiene Fronteras, Pero Los Bancos Si.",
            "No Es Demasiado Tarde, Solo Es Mas Caro Que Ayer.",
            "Bitcoin No Necesita Rescates, Solo Tiempo.",
            "El Precio No Es Importante, La Adopcion Lo Es.",
            "El Efecto Red Hace Bitcoin Mas Fuerte Cada Dia.",
            "El Dinero Centralizado Es Herramienta De Control.",
            "Bitcoin Es Un Experimento Que Funciona.",
            "No Es Magia, Es Matematica.",
            "No Matter How Many Laps We Take, We Will Always Have Our Backside Behind Us...",
            "The Future Is Not Set, There Is No Fate, Only What We Make For Ourselves...",
            "Digital Gold: Mined With Code, Secured By Blockchain...",
            "Whoever Controls Money Controls Society. Bitcoin Gives The Power Back To The People.",
            "Dont Trust, Verify. The Blockchain Does Not Lie, But Governments Do.",
            "Strong Money Builds Strong Civilizations; Inflation Is The Tax Of Tyrants.",
            "Gold Was Money For Centuries, Bitcoin Is Money In The Digital Age.",
            "The Rules Of The Traditional Financial System Benefit A Few; Bitcoin Changes The Game.",
            "Time Is The Most Valuable Currency. Bitcoin Is The Only One That Does Not Lose Value.",
            "Banks Print Money Without Control, Bitcoin Only 21 Million. Do The Math.",
            "Blockchain Never Sleeps, Never Closes, Never Asks Permission.",
            "If Your Money Is Not Yours, It Belongs To The Bank.",
            "Bitcoin Cannot Be Burned, Devalued Or Frozen.",
            "Wallets Can Lose Keys, Bitcoin Never Loses Value.",
            "Fiat Is A Promise, Bitcoin Is Code.",
            "Whales Buy The Dip, Rookies Sell.",
            "Bitcoin Is Patience, Not A Lottery.",
            "The Price Goes Up And Down, But Bitcoin Stays.",
            "If You Dont Control Your Keys, You Dont Control Your Money.",
            "Good Money Drives Out Bad, Bitcoin Wins.",
            "Bitcoin Does Not Ask Permission, It Is Simply Used.",
            "Bitcoins Rules Are Clear, The Banks Change Daily.",
            "If You Can Print It, It Is Not Scarce.",
            "Your Bank Can Close, Your Wallet Cannot.",
            "The Market Is Volatile, But Inflation Is Certain.",
            "Mining Is Turning Electricity Into Money.",
            "Blockchain Does Not Ask Who You Are, Only If You Have The Key.",
            "The Financial Future Is Decentralized.",
            "Bitcoin Is Not Anonymous, But It Is Free.",
            "The First Bitcoin You Buy Is The Hardest One.",
            "Your Grandma Does Not Understand Bitcoin, But She Does Not Understand SWIFT Either.",
            "Easy Money Gets Printed, Bitcoin Gets Earned.",
            "A True Hodler Does Not Worry About The Dip.",
            "Bitcoin Wont Make You Rich Quick, But It Protects You From Getting Poor.",
            "If The Power Goes Out, Cash Does Not Work; Bitcoin Does.",
            "Banks Get Bailed Out, Bitcoiners Adapt.",
            "The Revolution Will Not Be Televised, It Will Be Mined.",
            "Bitcoin Is Not Printed, It Is Discovered.",
            "Truth Is Immutable, Just Like The Blockchain.",
            "Bitcoin Is Not For Everyone, Only For Those Who Understand It.",
            "Your Bank Charges You To Hold Your Money, Bitcoin Does Not.",
            "Transactions Are Cheap Until The Bank Charges A Fee.",
            "Bitcoin Has No Borders, But Banks Do.",
            "It Is Not Too Late, It Is Just More Expensive Than Yesterday.",
            "Bitcoin Needs No Bailouts, Only Time.",
            "The Price Is Not Important, Adoption Is.",
            "The Network Effect Makes Bitcoin Stronger Every Day.",
            "Centralized Money Is A Tool Of Control.",
            "Bitcoin Is An Experiment That Works.",
            "It Is Not Magic, It Is Math.",
        };
        void scr11(ScreenContext &c)
        {
            auto tm = scr::localNow();
            c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK));
            scr::bottomBar(c);
            static const uint16_t colorss[6] = {TFT_WHITE, TFT_YELLOW, TFT_CYAN,
                                                TFT_GREENYELLOW, TFT_LIGHTGREY, TFT_SILVER};
            Rng rng = rngSecond(c, 11);
            dibujaQR(c, std::to_string(tm.tm_hour), 0, 0, 98, colorss[rng.below(6)]);
            dibujaQR(c, std::to_string(tm.tm_min), 115, 0, 98, colorss[rng.below(6)]);
            dibujaQR(c, std::to_string(tm.tm_sec), 228, 0, 98, colorss[rng.below(6)]);
            // Los ":" En El Centro Entre Cada Dos QR: Huecos x=87..115 ( Centro 101 )
            // Y x=202..228 ( Centro 215 ), QR Y=0..87 ( Centro 43 ). Con Segoe Tam40,
            // El Glifo ":" Va ~Y=29..57 A Y=14. Antes x=100/215, Y=30, Sin Centrar.
            txt(c, 101, 14, ":", 5, rng.color(), 1);
            // El Ultimo ":" Tambien Cambia De Color Como El Primero. El
            // Original Lo Dejaba En TFT_WHITE Y Quedaba Desparejado
            txt(c, 215, 14, ":", 5, rng.color(), 1);
            int numero = 1 + rng.below(100); // Random(1,101): Frase Nueva En Cada Llamada
            txtWrap(c, 3, 92, FRASES_BTC[numero - 1], 2, TFT_WHITE);
            txt(c, 128, 160, scr::hashOrig(c) + " " + scr::hashUnit(c), 1, TFT_WHITE);
        }

        // ================= M8AX - 12 - M8axScreen1 (Datos Minero) =================
        // relojAnalogicoM8AX() De Mi Firmware
        void relojAnalogico(ScreenContext &c, int hours, int minutes, int seconds,
                            Rng &rng, uint16_t &colorIndex)
        {
            const int centerX = 160, centerY = 85;
            const int clockRadius = int(std::min(320, 170) * 0.45); // 76, Como En La CYD
            auto drawHand = [&](float angle, int length, uint16_t color, int width)
            {
                int endX = int(centerX + length * std::cos(angle));
                int endY = int(centerY + length * std::sin(angle));
                if (width > 1)
                {
                    float perp = angle + float(3.141592653589793) / 2;
                    float dx = (width / 2) * std::cos(perp);
                    float dy = (width / 2) * std::sin(perp);
                    c.gfx.fillTriangle(int(centerX + dx), int(centerY + dy),
                                       int(centerX - dx), int(centerY - dy),
                                       int(endX - dx), int(endY - dy), c565(color));
                    c.gfx.fillTriangle(int(centerX + dx), int(centerY + dy),
                                       int(endX - dx), int(endY - dy),
                                       int(endX + dx), int(endY + dy), c565(color));
                }
                else
                {
                    c.gfx.line(centerX, centerY, endX, endY, c565(color));
                }
            };
            c.gfx.drawCircle(centerX, centerY, clockRadius, c565(rng.color()));
            colorIndex = rng.color();
            c.gfx.drawCircle(centerX, centerY, int(clockRadius * 0.4), c565(colorIndex));
            for (int i = 0; i < 12; i++)
            {
                float angle = i * float(3.141592653589793) / 6;
                int mark = (i % 3 == 0) ? 12 : 8;
                c.gfx.line(int(centerX + (clockRadius - mark) * std::cos(angle)),
                           int(centerY + (clockRadius - mark) * std::sin(angle)),
                           int(centerX + clockRadius * std::cos(angle)),
                           int(centerY + clockRadius * std::sin(angle)), c565(TFT_WHITE));
            }
            for (int i = 0; i < 60; i++)
            {
                if (i % 5 == 0)
                    continue;
                float angle = i * float(3.141592653589793) / 30;
                c.gfx.pixel(int(centerX + (clockRadius - 5) * std::cos(angle)),
                            int(centerY + (clockRadius - 5) * std::sin(angle)),
                            c565(TFT_WHITE));
            }
            for (int i = 0; i < 24; i++)
            {
                float angle = i * float(3.141592653589793) / 12;
                if (i % 6 == 0)
                    c.gfx.line(int(centerX + (clockRadius * 0.4 - 6) * std::cos(angle)),
                               int(centerY + (clockRadius * 0.4 - 6) * std::sin(angle)),
                               int(centerX + clockRadius * 0.4 * std::cos(angle)),
                               int(centerY + clockRadius * 0.4 * std::sin(angle)),
                               c565(TFT_CYAN));
                else
                    c.gfx.pixel(int(centerX + (clockRadius * 0.4 - 4) * std::cos(angle)),
                                int(centerY + (clockRadius * 0.4 - 4) * std::sin(angle)),
                                c565(TFT_CYAN));
            }
            float hourAngle = (hours % 12 + minutes / 60.0f) * float(3.141592653589793) / 6 - float(3.141592653589793) / 2;
            float minuteAngle = (minutes + seconds / 60.0f) * float(3.141592653589793) / 30 - float(3.141592653589793) / 2;
            float secondAngle = seconds * float(3.141592653589793) / 30 - float(3.141592653589793) / 2;
            float hour24Angle = hours * float(3.141592653589793) / 12 - float(3.141592653589793) / 2;
            drawHand(hour24Angle, int(clockRadius * 0.35), TFT_CYAN, 3);
            drawHand(hourAngle, int(clockRadius * 0.5), TFT_WHITE, 5);
            drawHand(minuteAngle, int(clockRadius * 0.7), TFT_WHITE, 3);
            drawHand(secondAngle, int(clockRadius * 0.85), TFT_RED, 1);
            c.gfx.fillCircle(centerX, centerY, 5, c565(TFT_RED));
        }
        // M8Luna(): Parte Iluminada A La Izquierda Y El Resto En
        // TFT_TRANSPARENT, Que Se Vea El Fondo
        void luna(ScreenContext &c, int cx, int cy, int r, double porcentaje,
                  uint16_t color)
        {
            porcentaje = std::clamp(porcentaje, 0.0, 100.0);
            const int limiteX = int(cx + (porcentaje / 100.0) * (2 * r) - r);
            for (int y = -r; y <= r; y++)
            {
                int dx = 0;
                while ((dx + 1) * (dx + 1) + y * y <= r * r)
                    dx++;
                while (dx > 0 && dx * dx + y * y > r * r)
                    dx--;
                const int a = cx - dx, b = cx + dx;
                const int lb = std::min(b, limiteX);
                if (lb >= a)
                    c.gfx.fillRect(a, cy + y, lb - a + 1, 1, c565(color));
                const int ua = std::max(a, limiteX + 1);
                if (b >= ua)
                    c.gfx.fillRect(ua, cy + y, b - ua + 1, 1, c565(TFT_TRANSPARENT));
            }
        }
        void scr12(ScreenContext &c)
        {
            auto tm = scr::localNow();
            c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK));
            scr::bottomBar(c);
            Rng rng = rngSecond(c, 12);
            uint16_t colorIndex = rng.color(); // Sorteo Previo A relojAnalogicoM8AX, El Orden Importa
            relojAnalogico(c, tm.tm_hour, tm.tm_min, tm.tm_sec, rng, colorIndex);
            uint16_t col = colorIndex;
            txt(c, 4, 42, std::to_string(tm.tm_mday), 3, col);
            txt(c, 4, 74, std::string(nombreMes(tm.tm_mon + 1)).substr(0, 3), 3, col);
            txt(c, 4, 106, diaSemana3(tm), 3, col);
            txt(c, 4, 138, std::to_string(tm.tm_year + 1900), 3, col);
            txt(c, 230, 150, scr::hashOrig(c), 2, col);
            txt(c, 250, 126, scr::hashUnit(c), 2, col);
            // Sin RSSI "---dB" Ni El "---" De Debajo: En El PC No Hay
            // WiFi.RSSI() Y El De Debajo No Era Nada. Fuera Los Dos.
            uint64_t valids = c.stats.valids.load();
            txt(c, 4, 5, valids == 0 ? "MvIiIaX - M8AX - NR" : "MvIiIaX - M8AX - SR", 1, col);
            std::string city;
            double temp = 0;
            bool weatherOk = false;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                city = c.data.city;
                temp = c.data.temperature;
                weatherOk = c.data.weatherOk;
            }
            double porc = lunaPorcentaje();
            std::string porcTxt = fmt("%.3f%%", porc);
            if (weatherOk)
            {
                txt(c, 4, 17, quitarAcentos(city), 1, col);
                txt(c, 4, 27, fmt("%+dC", int(std::lround(temp))), 1, col);
            }
            else
            {
                txt(c, 4, 17, "Quien Sabe Donde", 1, col);
                txt(c, 4, 27, "xxC", 1, col);
            }
            txt(c, 38, 27, porcTxt, 1, col);
            txt(c, 215, 5, "youtube.com/m8ax", 1, col);
            txt(c, 215, 15, "paypal.me/m8ax/5", 1, col);
            // Hueco Libre De La Derecha: Ahi Pongo Los Datos Del Minero Que Faltaban,
            // A La Derecha Del Reloj ( Borde x=236 ), Sin Taparlo.
            txt(c, 316, 42, "Shares 32-Bit", 1, col, 2);
            // Valores En El Mismo Color Aleatorio Compartido Que Las
            // Etiquetas. Ojo, Es En ESTA Pantalla, La Del Reloj Analogico, No
            // En La De La Aguja, Que Ya Se Lio Una Vez
            txt(c, 316, 52, fmt("%llu", (unsigned long long)c.stats.shares32bit.load()), 1, col, 2);
            txt(c, 316, 67, "Validos", 1, col, 2);
            txt(c, 316, 77, fmt("%llu", (unsigned long long)valids), 1, col, 2);
            txt(c, 316, 92, "Plantillas", 1, col, 2);
            txt(c, 316, 102, fmt("%llu", (unsigned long long)c.stats.templates.load()), 1, col, 2); // Plantillas Tambien En El Color De La Pantalla, No En Blanco
            luna(c, 61, 57, 16, porc, col);
            int segDia = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec;
            barra3(c, 1, 1, 319, 319 * segDia / 86400, TFT_DARKCYAN, col);
        }

        // ================= M8AX - 13 - M8axScreen2 (Calendario) =================
        int calcularPrimerDia(int dia, int mes, int anio)
        { // Zeller, Tal Cual Lo Tengo En Mi Firmware
            if (mes == 1)
            {
                mes = 13;
                anio--;
            }
            if (mes == 2)
            {
                mes = 14;
                anio--;
            }
            int q = dia, m = mes, k = anio % 100, j = anio / 100;
            int h = (q + (13 * (m + 1)) / 5 + k + k / 4 + j / 4 + 5 * j) % 7;
            return (h + 5) % 7; // 0 = Lunes En La Tabla LUN..DOM, Que La Semana Empieza El Lunes
        }
        void scr13(ScreenContext &c, bool entered)
        {
            // El Original Repinta El Calendario Cada >4 Llamadas ( ~5 s )
            // Sobre M8AXQuote1; Entre Tanto Solo Se Actualiza La Barra
            // Inferior. El Calendario No Cambia Tan Rapido, Digo Yo
            struct Estado
            {
                double next = -1;
                std::tm tm{};
                uint16_t col = TFT_WHITE;
            };
            static Estado st;
            if (entered || c.timeSec >= st.next)
            {
                st.tm = scr::localNow();
                Rng rng(uint32_t(runSalt() ^ uint32_t(c.timeSec * 1000)));
                st.col = rng.color();
                st.next = c.timeSec + 5;
            }
            // Quote1 No Lleva KH/s Impreso. El Hashrate Va En Vivo: Si Lo Cacheo, Se
            // Queda El KH/s Viejo Hasta 5 s Despues De Pasar A MH/s.
            drawImage(c.gfx, Img::Quote1, 0, 0);
            scr::bottomBar(c);
            const std::tm &tm = st.tm;
            int dia = tm.tm_mday, mes = tm.tm_mon + 1, anio = tm.tm_year + 1900;
            int primerDia = calcularPrimerDia(1, mes, anio);
            static const char *diasSemana[7] = {"LUN", "MAR", "MIE", "JUE",
                                                "VIE", "SAB", "DOM"};
            int diasDelMes = 31;
            if (mes == 4 || mes == 6 || mes == 9 || mes == 11)
                diasDelMes = 30;
            if (mes == 2)
                diasDelMes = ((anio % 4 == 0 && anio % 100 != 0) || anio % 400 == 0) ? 29 : 28;
            for (int i = 0; i < 7; i++)
                c.gfx.text(20 + i * 40, 9, diasSemana[i], 9, c565(TFT_WHITE));
            int x = primerDia * 40, y = 30;
            for (int i = 1; i <= diasDelMes; i++)
            {
                int diaDeLaSemana = (primerDia + i - 1) % 7;
                if (i == dia)
                    txt(c, 20 + x, y, std::to_string(i), 2, TFT_YELLOW);
                else if (diaDeLaSemana == 5 || diaDeLaSemana == 6)
                    c.gfx.text(20 + x, y, std::to_string(i), 9, c565(TFT_ORANGE));
                else
                    c.gfx.text(20 + x, y, std::to_string(i), 9, c565(TFT_WHITE));
                x += 40;
                if (x >= 7 * 40)
                {
                    x = 0;
                    y += 20;
                }
            }
            txt(c, 5, 145, std::string(nombreMes(mes)) + " " + std::to_string(anio), 3, st.col);
            // Hueco Negro Bajo El Calendario: Semana Del Ano Y Dia Del Ano, Que El
            // Original No Pone Aqui. A La Derecha, Sin Pisar La Hora ( x=290 ) Ni El
            // Hashrate ( Y=158 ).
            {
                int semana = (tm.tm_yday - ((tm.tm_wday + 6) % 7) + 10) / 7;
                if (semana < 1)
                    semana = 52;
                if (semana > 53)
                    semana = 1;
                txt(c, 282, 132, fmt("Semana %d", semana), 1, st.col, 2);
                txt(c, 282, 143, fmt("Dia %d Del Ano", tm.tm_yday + 1), 1, st.col, 2);
            }
            txt(c, 290, 11, std::to_string(tm.tm_hour / 10), 3, st.col);
            txt(c, 290, 41, std::to_string(tm.tm_hour % 10), 3, st.col);
            txt(c, 290, 71, "-", 3, st.col);
            txt(c, 290, 101, std::to_string(tm.tm_min / 10), 3, st.col);
            txt(c, 290, 131, std::to_string(tm.tm_min % 10), 3, st.col);
            txt(c, 316, 158, scr::hashOrig(c) + " " + scr::hashUnit(c), 1, st.col, 2);
        }

        // ================= M8AX - 14 - MegaNerd =================
        // dibujaAnalogKH(): Aguja Con Escala Fija 0..500 MH/s. Etiquetas Del
        // Dial: 500/125/250/375 MH/s, Fijas.
        void analogKH(ScreenContext &c, double khs, Rng &rng, uint16_t &colorI)
        {
            const int centerX = 160, centerY = 85, radius = 60;
            double escalaVal = 500.0; // Fondo De Escala Fijo, En MH/s, Y Punto
            auto etiquetaDial = [&](double f)
            {
                double v = escalaVal * f;
                return v >= 100.0 ? fmt("%.0f", v) : fmt("%.1f", v);
            };
            c.gfx.drawCircle(centerX, centerY, radius, c565(TFT_WHITE));
            for (int i = 0; i < 360; i += 15)
            {
                float angle = (i - 90) * float(3.141592653589793) / 180.0f;
                int outerX = int(centerX + radius * std::cos(angle));
                int outerY = int(centerY + radius * std::sin(angle));
                int inner = (i % 90 == 0) ? radius - 10 : radius - 5;
                c.gfx.line(int(centerX + inner * std::cos(angle)),
                           int(centerY + inner * std::sin(angle)), outerX, outerY,
                           c565(TFT_WHITE));
                if (i % 90 == 0)
                {
                    int textX = int(centerX + (radius - 20) * std::cos(angle));
                    int textY = int(centerY + (radius - 20) * std::sin(angle));
                    std::string lab = etiquetaDial(i == 0 ? 1.0 : i / 360.0);
                    txt(c, textX, textY - 4, lab, 1, TFT_WHITE, 1);
                }
            }
            if (khs == 0)
                return;
            float angle = -90.0f + float(hashFrac500(c)) * 360.0f;
            float rad = angle * float(3.141592653589793) / 180.0f;
            c.gfx.line(centerX, centerY, int(centerX + radius * std::cos(rad)),
                       int(centerY + radius * std::sin(rad)), c565(TFT_GREENYELLOW));
            colorI = rng.color();
            txt(c, 160, 96, scr::hashOrig(c), 1, colorI, 1);
            txt(c, 160, 105, scr::hashUnit(c), 1, colorI, 1);
        }
        void scr14(ScreenContext &c)
        {
            auto tm = scr::localNow();
            // RelojLunar No Lleva KH/s Impreso, Solo El M8AX De La Luna. Numero Y
            // Unidad Del Dial Son Texto ( analogKH ) Sobre La Imagen.
            drawImage(c.gfx, Img::RelojLunar, 0, 0);
            scr::bottomBar(c);
            Rng rng = rngSecond(c, 14);
            uint16_t colorI = rng.color(); // Sorteo Inicial De La Pantalla, Como En Mi Firmware
            double hashRa = scr::khs(c);
            analogKH(c, hashRa, rng, colorI);
            uint32_t rnd = rng.next(); // El esp_random() A Factorizar, Nuevo En Cada Llamada
            txt(c, 4, 154, fmt("%u - ", rnd) + factorize(rnd), 1, TFT_WHITE);
            colorI = rng.color();
            txt(c, 4, 144, "Factorizacion Nerd", 1, colorI);
            uint64_t valids = c.stats.valids.load();
            txt(c, 2, 6,
                horaStr(tm) + " - " + fechaStr(tm) + " - " + scr::hashOrig(c) + " " +
                    scr::hashUnit(c) + " -" + (valids == 0 ? " NO RICO" : " SI RICO"),
                1, TFT_WHITE);
            auto etiqueta = [&](int x, int y, const char *s)
            { txt(c, x, y, s, 1, colorI); };
            auto valor = [&](int x, int y, const std::string &s)
            { txt(c, x, y, s, 1, TFT_WHITE); };
            etiqueta(4, 23, "... DATOS NERD I ...");
            etiqueta(4, 40, "Hashes/Seg");
            valor(4, 50, fmt("%llu", (unsigned long long)uint64_t(hashRa * 1000)));
            etiqueta(4, 65, "+-/Ops_Simp/Seg");
            valor(4, 75, fmt("%llu", (unsigned long long)(uint64_t(hashRa * 1000) * 5300ULL)));
            etiqueta(4, 90, "GH/Dia");
            valor(4, 100, fmt("%.3f", hashRa * 86400.0 / 1000000.0));
            etiqueta(4, 115, "GOPS");
            valor(4, 125, fmt("%.2f", (hashRa * 1000) * 5300 / 1e9));
            etiqueta(65, 115, "MH/s");
            valor(65, 125, fmt("%.2f", hashRa / 1000));
            etiqueta(193, 23, "... DATOS NERD II ...");
            etiqueta(230, 40, "MOPS");
            valor(230, 50, fmt("%8.6f", (hashRa * 1000) * 5300 / 1000000));
            etiqueta(230, 65, "TOPS");
            valor(230, 75, fmt("%8.6f", (hashRa * 1000) * 5300 / 1e12));
            // Datos Del Minero A La Derecha Del Todo, Alineados En x=316. En x=193
            // Tapaban Medio Reloj; El Dial Llega A x=220 Y Asi Empiezan Hacia
            // x=232, Fuera Del Reloj.
            txt(c, 316, 86, "... DATOS NERD III ...", 1, colorI, 2);
            txt(c, 316, 98, "Shares 32-Bit", 1, colorI, 2);
            // En La Aguja Los Valores Van En BLANCO, Como Estaban. El Color
            // Aleatorio Es Solo En El Reloj Analogico; Aqui Se Aplico Una Vez
            // Por Error Y Quedaba Mal. Que No Se Repita.
            txt(c, 316, 107, fmt("%llu", (unsigned long long)c.stats.shares32bit.load()), 1, TFT_WHITE, 2);
            txt(c, 316, 116, "Validos", 1, colorI, 2);
            txt(c, 316, 125, fmt("%llu", (unsigned long long)valids), 1, TFT_WHITE, 2);
            txt(c, 208, 138, "HMS", 1, TFT_WHITE);
            txt(c, 153, 68, diaSemana3(tm), 1, colorI);
            barra3(c, 230, 147, 80, 80 * tm.tm_sec / 59, TFT_BLACK, TFT_WHITE);
            barra3(c, 230, 135, 80, 80 * tm.tm_hour / 23, TFT_BLACK, TFT_WHITE);
            barra3(c, 230, 141, 80, 80 * tm.tm_min / 59, TFT_BLACK, TFT_WHITE);
        }

        // ================= M8AX - 15 - M8axScreen5 (Noticias) =================
        // Donde Queda Cada Noticia En Pantalla Y Su Enlace: Al
        // Pincharla, Java La Abre En El Navegador.
        struct ZonaNoticia
        {
            int y0, y1;
            std::string enlace;
        };
        std::mutex g_noticiasMu;
        std::vector<ZonaNoticia> g_zonasNoticias;
        // Parte Un Titular En Lineas Igual Que txtWrap, Para Saber
        // Las Lineas Que Ocupa Cada Noticia Y Poder Pincharla.
        std::vector<std::string> parteLineas(ScreenContext &c,
                                             const std::string &s, int x0)
        {
            std::vector<std::string> lineas;
            int cx = x0;
            size_t i = 0;
            while (i < s.size())
            {
                if (s[i] == ' ' && cx == 0)
                {
                    i++;
                    continue;
                }
                size_t j = i;
                while (j < s.size() &&
                       c.gfx.textWidth(s.substr(i, j - i + 1), 8) <= 320 - cx)
                    j++;
                if (j == i)
                    j = i + 1;
                if (j < s.size() && s[j] != ' ')
                {
                    size_t sp = s.rfind(' ', j - 1);
                    if (sp != std::string::npos && sp > i)
                        j = sp;
                }
                lineas.push_back(s.substr(i, j - i));
                i = j;
                cx = 0;
            }
            if (lineas.empty())
                lineas.push_back("");
            return lineas;
        }
        void scr15(ScreenContext &c, bool entered)
        {
            // obtenerNoticias() + Cabecera/pie Solo Al Entrar Y Cada >60 Llamadas,
            // Como En Mi Firmware. Los Titulares Vienen De Los 9 Feeds De
            // Cointelegraph ( NetDataService::fetchNews() ). Antes Habia Un Solo Feed
            // De CoinDesk Sin Reintentos Y Si Fallaba, News Se Quedaba Vacio. Ahora
            // Rotan De 5 En 5 Cada 61 s.
            struct Estado
            {
                double next = -1;
                int num = 0;
                size_t offset = 0;
                std::string cuerpo, cabPre, cabPost, pie;
                std::vector<std::string> titulos, enlaces;
                uint16_t col = TFT_WHITE;
            };
            static Estado st;
            if (entered || c.timeSec >= st.next)
            {
                auto tm = scr::localNow();
                st.num++;
                st.next = c.timeSec + 61;
                std::vector<std::string> news, links;
                {
                    std::lock_guard<std::mutex> lk(c.data.mutex);
                    news = c.data.news;
                    links = c.data.newsLinks;
                }
                st.titulos.clear();
                st.enlaces.clear();
                if (news.empty())
                {
                    st.cuerpo = "POR MUCHAS VUELTAS QUE DEMOS, SIEMPRE TENDREMOS EL CULO ATRAS...";
                }
                else
                {
                    for (int i = 0; i < 5; i++)
                    {
                        size_t k = (st.offset + i) % news.size();
                        st.titulos.push_back(quitarAcentos(
                            std::to_string(i + 1) + ". " + news[k]));
                        st.enlaces.push_back(k < links.size() ? links[k] : "");
                    }
                    st.offset = (st.offset + 5) % news.size();
                }
                // Las Zonas De Cada Noticia, Con Las Mismas Lineas
                // Que Se Dibujan Abajo: Lo Que Pinchas Es Lo Que Ves.
                {
                    std::vector<ZonaNoticia> zonas;
                    int y = 26;
                    for (size_t i = 0; i < st.titulos.size(); i++)
                    {
                        int n = int(parteLineas(c, st.titulos[i],
                                                i == 0 ? 1 : 0)
                                        .size());
                        int y1 = y + n * 8 + (i + 1 < st.titulos.size() ? 8 : 0);
                        if (y < 170 && !st.enlaces[i].empty())
                            zonas.push_back({y, std::min(y1, 170),
                                             st.enlaces[i]});
                        y = y1;
                    }
                    std::lock_guard<std::mutex> lk(g_noticiasMu);
                    g_zonasNoticias = zonas;
                }
                Rng rng(uint32_t(runSalt() ^ uint32_t(c.timeSec * 1000) ^ 15u));
                st.col = rng.color();
                uint64_t valids = c.stats.valids.load();
                // La Cabecera Se Cachea 61 s, El Hashrate No. Si Se Cachea, Al Pasar A
                // MH/s Seguiria Poniendo El KH/s Viejo Hasta 61 s.
                st.cabPre = horaStr(tm) + " - " + fechaStr(tm) + " - ";
                // Sin Grados En Las Dos Pantallas Que Los Ponian ( Noticias Y
                // Frases ), Que En El PC No Hay Sensor Que Valga
                st.cabPost = " -" +
                             std::string(valids == 0 ? " NO RICO" : " SI RICO");
                st.pie = "M8AX-Noticias Num-" + std::to_string(st.num);
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK));
            scr::bottomBar(c);
            if (st.titulos.empty())
                txtWrap(c, 1, 26, st.cuerpo, 1, st.col);
            else
            {
                int y = 26;
                for (size_t i = 0; i < st.titulos.size(); i++)
                {
                    auto lineas = parteLineas(c, st.titulos[i],
                                              i == 0 ? 1 : 0);
                    for (size_t j = 0; j < lineas.size(); j++)
                    {
                        txt(c, i == 0 && j == 0 ? 1 : 0, y, lineas[j], 1,
                            st.col);
                        y += 8;
                    }
                    y += 8; // La Linea En Blanco Entre Noticias
                }
            }
            txt(c, 112, 160, st.pie, 1, TFT_WHITE);
            c.gfx.line(0, 20, 320, 20, c565(st.col));
            txt(c, 1, 6,
                st.cabPre + scr::hashOrig(c) + " " + scr::hashUnit(c) + st.cabPost,
                1, TFT_WHITE);
        }

        // ================= M8AX - 16 - M8axScreen6 (Frases) =================
        void scr16(ScreenContext &c, bool entered)
        {
            // getQuote() Pide La Frase A dummyjson.com ( NetDataService, En
            // data.quote ). El Lema Con "ERROR..." Solo Sale Si No Hay Cita, Como En
            // Mi Firmware. displayQuote() + Cabecera/pie Al Entrar Y Cada >10
            // Llamadas.
            struct Estado
            {
                double next = -1;
                int num = 0;
                std::string quote, cabPre, cabPost, pie;
                uint16_t col = TFT_WHITE;
            };
            static Estado st;
            if (entered || c.timeSec >= st.next)
            {
                auto tm = scr::localNow();
                st.num++;
                st.next = c.timeSec + 11;
                {
                    std::lock_guard<std::mutex> lk(c.data.mutex);
                    st.quote = c.data.quote;
                }
                if (st.quote.empty())
                    st.quote = "ERROR AL OBTENER LA CITA... Mi Lema Es - ( ... Por "
                               "Muchas Vueltas Que Demos, Siempre Tendremos El "
                               "Culo Atras ... )\n\n- M8AX";
                Rng rng(uint32_t(runSalt() ^ uint32_t(c.timeSec * 1000) ^ 16u));
                st.col = rng.color();
                uint64_t valids = c.stats.valids.load();
                // Igual Que En Noticias: Cabecera Cacheada 11 s Y Hashrate En
                // Vivo, Para No Quedarse En El KH/s Viejo Al Pasar A MH/s
                st.cabPre = horaStr(tm) + " - " + fechaStr(tm) + " - ";
                st.cabPost = " -" +
                             std::string(valids == 0 ? " NO RICO" : " SI RICO");
                st.pie = "M8AX-Frase Num-" + std::to_string(st.num);
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK));
            scr::bottomBar(c);
            // displayQuote(): Linea En Y=20 Y Texto En ( 0,28 ), Con El Tamano
            // Segun La Longitud, Que Las Frases Largas Tienen Que Caber
            c.gfx.line(0, 20, 320, 20, c565(st.col));
            txtWrap(c, 0, 28, quitarAcentos(st.quote),
                    st.quote.size() <= 200 ? 2 : 1, st.col);
            txt(c, 112, 160, st.pie, 1, TFT_WHITE);
            txt(c, 1, 6,
                st.cabPre + scr::hashOrig(c) + " " + scr::hashUnit(c) + st.cabPost,
                1, TFT_WHITE);
        }

        // ================= M8AX - 17 - Precios =================
        void scr17(ScreenContext &c)
        {
            static const char *SIMBOLOS[18] = {"BTC", "ETH", "XRP", "ADA", "SOL", "BNB",
                                               "DOGE", "TRX", "AVAX", "LINK", "SUI", "DOT",
                                               "LTC", "BCH", "XLM", "UNI", "NEAR", "ATOM"};
            std::vector<std::pair<std::string, double>> prices;
            {
                std::lock_guard<std::mutex> lk(c.data.mutex);
                prices = c.data.prices;
            }
            double precio[18] = {};
            bool ok = false;
            for (int i = 0; i < 18 && i < int(prices.size()); i++)
            {
                precio[i] = prices[i].second;
                if (precio[i] > 0)
                    ok = true;
            }
            static double prev[18] = {};
            static int tend[18] = {};
            for (int i = 0; i < 18; i++)
            {
                if (precio[i] > 0 && prev[i] > 0 && precio[i] != prev[i])
                    tend[i] = precio[i] > prev[i] ? 1 : -1;
                if (precio[i] > 0)
                    prev[i] = precio[i];
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK));
            // prcCelda(): 3 Columnas x 6 Filas, Celdas 104x22 En ( 2,18 ) Con
            // Paso 106x24, Como En Mi Firmware
            for (int i = 0; i < 18; i++)
            {
                int x = 2 + (i % 3) * 106, y = 18 + (i / 3) * 24, cy = y + 11;
                uint16_t colorT = tend[i] > 0 ? 0x07E0 : (tend[i] < 0 ? 0xFC00 : 0x4208);
                c.gfx.fillRoundRect(x, y, 104, 22, 4, c565(0x10A2));
                c.gfx.drawRoundRect(x, y, 104, 22, 4, c565(colorT));
                // Nombre Mas Pequeno Para Que No Solape El Precio, Que Se
                // Solapaban: Simbolo A 13 En Su Hueco Y Precio A 15 Encogiendo
                // Si Hace Falta
                c.gfx.textFit(x + 5, cy - 7, SIMBOLOS[i], 13, c565(TFT_CYAN), 0, 34);
                c.gfx.textFit(x + 104 - 15, cy - 8, scr::formatoPrecio(precio[i]), 15,
                              c565(precio[i] > 0 ? TFT_WHITE : 0x8410), 2, 52);
                int fx = x + 104 - 9;
                if (tend[i] > 0)
                    c.gfx.fillTriangle(fx - 4, cy + 3, fx + 4, cy + 3, fx, cy - 4, c565(0x07E0));
                else if (tend[i] < 0)
                    c.gfx.fillTriangle(fx - 4, cy - 3, fx + 4, cy - 3, fx, cy + 4, c565(0xFC00));
            }
            // Cabecera Hasta Arriba: Titulo/hashrate En Y=-2, Linea En Y=16, Celdas
            // Desde Y=18. La Hora Tam11 Centrada En x=172, En Y=1 ( Antes Y=-4,
            // Pegada Arriba ). Los LEDs Van Arriba, A La Derecha De La Hora.
            std::string tit = ok ? "PRECIOS CRIPTO" : "ESPERANDO PRECIOS...";
            c.gfx.textFit(2, -2, tit, 14, c565(ok ? 0xFEA0 : TFT_ORANGE), 0, 118);
            auto tm = scr::localNow();
            c.gfx.text(172, 1,
                       fmt("%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec), 11,
                       c565(TFT_WHITE), 1);
            c.gfx.textFit(318, -2, scr::hashOrig(c) + " " + scr::hashUnit(c), 14,
                          c565(TFT_GREEN), 2, 82);
            c.gfx.fillRect(0, 16, 320, 1, c565(0x4208));
            scr::bottomBar(c);
        }

        // ================= M8AX - 18 - Banner =================
        // BAN_FONT De Mi Firmware: Letras 5x7, Bit 0 = Fila De Arriba
        const uint8_t BAN_FONT[][6] = {
            {' ', 0x00, 0x00, 0x00, 0x00, 0x00}, {'-', 0x08, 0x08, 0x08, 0x08, 0x08}, {'.', 0x00, 0x60, 0x60, 0x00, 0x00}, {'/', 0x20, 0x10, 0x08, 0x04, 0x02}, {'0', 0x3E, 0x51, 0x49, 0x45, 0x3E}, {'1', 0x00, 0x42, 0x7F, 0x40, 0x00}, {'2', 0x72, 0x49, 0x49, 0x49, 0x46}, {'3', 0x21, 0x41, 0x49, 0x4D, 0x33}, {'4', 0x18, 0x14, 0x12, 0x7F, 0x10}, {'5', 0x27, 0x45, 0x45, 0x45, 0x39}, {'6', 0x3C, 0x4A, 0x49, 0x49, 0x31}, {'7', 0x41, 0x21, 0x11, 0x09, 0x07}, {'8', 0x36, 0x49, 0x49, 0x49, 0x36}, {'9', 0x46, 0x49, 0x49, 0x29, 0x1E}, {':', 0x00, 0x36, 0x36, 0x00, 0x00}, {'A', 0x7C, 0x12, 0x11, 0x12, 0x7C}, {'H', 0x7F, 0x08, 0x08, 0x08, 0x7F}, {'K', 0x7F, 0x08, 0x14, 0x22, 0x41}, {'M', 0x7F, 0x02, 0x0C, 0x02, 0x7F}, {'X', 0x63, 0x14, 0x08, 0x14, 0x63}, {'B', 0x7F, 0x49, 0x49, 0x49, 0x36}, {'C', 0x3E, 0x41, 0x41, 0x41, 0x22}, {'D', 0x7F, 0x41, 0x41, 0x22, 0x1C}, {'E', 0x7F, 0x49, 0x49, 0x49, 0x41}, {'G', 0x3E, 0x41, 0x49, 0x49, 0x7A}, {'I', 0x00, 0x41, 0x7F, 0x41, 0x00}, {'J', 0x20, 0x40, 0x41, 0x3F, 0x01}, {'L', 0x7F, 0x40, 0x40, 0x40, 0x40}, {'N', 0x7F, 0x04, 0x08, 0x10, 0x7F}, {'O', 0x3E, 0x41, 0x41, 0x41, 0x3E}, {'R', 0x7F, 0x09, 0x19, 0x29, 0x46}, {'S', 0x46, 0x49, 0x49, 0x49, 0x31}, {'T', 0x01, 0x01, 0x7F, 0x01, 0x01}, {'U', 0x3F, 0x40, 0x40, 0x40, 0x3F}, {'V', 0x1F, 0x20, 0x40, 0x20, 0x1F}, {'P', 0x7F, 0x09, 0x09, 0x09, 0x06}, {'Y', 0x07, 0x08, 0x70, 0x08, 0x07}, {'s', 0x48, 0x54, 0x54, 0x54, 0x24}};
        uint8_t banColumna(const std::string &msg, int col)
        {
            if (col < 0 || col >= int(msg.size()) * 6 || col % 6 == 5)
                return 0;
            char ch = msg[col / 6];
            for (auto &g : BAN_FONT)
                if (g[0] == uint8_t(ch))
                    return g[1 + col % 6];
            return 0;
        }
        void scr18(ScreenContext &c, bool entered, double dt)
        {
            static const uint16_t BAN_COLORS[8] = {TFT_RED, TFT_GREEN, TFT_CYAN,
                                                   TFT_YELLOW, TFT_MAGENTA, TFT_ORANGE,
                                                   TFT_WHITE, TFT_SKYBLUE};
            static const char *DIAS[7] = {"DOMINGO", "LUNES", "MARTES", "MIERCOLES",
                                          "JUEVES", "VIERNES", "SABADO"};
            static const char *SIMBOLOS[18] = {"BTC", "ETH", "XRP", "ADA", "SOL", "BNB",
                                               "DOGE", "TRX", "AVAX", "LINK", "SUI", "DOT",
                                               "LTC", "BCH", "XLM", "UNI", "NEAR", "ATOM"};
            struct Estado
            {
                std::string msg;
                std::string unidad;
                double x = 320;
                int color = 0, grupo = 0;
                bool init = false;
            };
            static Estado st;
            auto mensaje = [&](bool reiniciaX = true) { // banMensaje() De Mi Firmware
                auto tm = scr::localNow();
                st.msg = fmt("M8AX - %02d/%02d/%04d - %s - %02d:%02d:%02d", tm.tm_mday,
                             tm.tm_mon + 1, tm.tm_year + 1900, DIAS[tm.tm_wday],
                             tm.tm_hour, tm.tm_min, tm.tm_sec);
                st.unidad = scr::hashUnit(c);
                if (st.grupo == 0) // BAN_HASH_TODOS 0: El Hashrate Solo En La 1a Tanda
                    st.msg += " - " + scr::hashOrig(c) + " " + st.unidad;
                std::vector<std::pair<std::string, double>> prices;
                {
                    std::lock_guard<std::mutex> lk(c.data.mutex);
                    prices = c.data.prices;
                }
                for (int k = st.grupo * 6; k < st.grupo * 6 + 6 && k < 18; k++)
                {
                    double p = k < int(prices.size()) ? prices[k].second : 0;
                    st.msg += " - " + std::string(SIMBOLOS[k]) + " " +
                              scr::formatoPrecio(p) + " USDT";
                }
                if (reiniciaX)
                    st.x = 320;
            };
            if (entered || !st.init)
            { // Al Salir Se Libera banM: Al Volver, Empieza De Cero
                st.init = true;
                st.grupo = 0;
                Rng rng(uint32_t(runSalt() ^ uint32_t(c.timeSec * 1000) ^ 18u));
                st.color = rng.below(8);
                mensaje();
            }
            else
            {
                // Si Pasa De KH/s A MH/s A Mitad De Tanda, Reconstruyo El Mensaje Con La
                // Unidad Nueva Sin Reiniciar El Scroll. Antes Se Quedaba El KH/s Viejo
                // Toda La Tanda, ~30 s.
                if (st.grupo == 0 && st.unidad != scr::hashUnit(c))
                    mensaje(false);
                st.x -= 500.0 * dt; // BAN_PXS De Mi Firmware, A Esa Velocidad Va El Banner
                if (st.x + int(st.msg.size()) * 6 * 24 <= 0)
                {
                    st.color = (st.color + 1) % 8;
                    st.grupo = (st.grupo + 1) % 3;
                    mensaje();
                }
            }
            // banLed(): R, G, B De Uno En Uno Cada BAN_LED_MS ( 150 ms ), Fijo
            {
                int k = int(c.timeSec * 1000.0 / 150.0) % 3;
                gameLedSet(k == 0, k == 1, k == 2);
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK));
            scr::bottomBar(c);
            // BAN_S 24, BAN_Y = (170-7*24)/2 = 1, Centrado A La Fuerza
            int x0 = int(std::lround(st.x));
            for (int col = 0; col < int(st.msg.size()) * 6; col++)
            {
                int px = x0 + col * 24;
                if (px + 24 <= 0 || px >= 320)
                    continue;
                uint8_t bits = banColumna(st.msg, col);
                for (int f = 0; f < 7; f++)
                    if (bits & (1 << f))
                        c.gfx.fillRect(px, 1 + f * 24, 24, 24, c565(BAN_COLORS[st.color]));
            }
        }

        // ================= M8AX - 19 - Primos =================
        constexpr uint64_t PM_MAXPRIMO = 18446744073709551557ULL;
        uint64_t pmMulMod(uint64_t a, uint64_t b, uint64_t m)
        {
            if (m <= 0xFFFFFFFFULL)
                return (a % m) * (b % m) % m;
            uint64_t r = 0;
            a %= m;
            while (b)
            {
                if (b & 1)
                    r = (r >= m - a) ? r - (m - a) : r + a;
                a = (a >= m - a) ? a - (m - a) : a + a;
                b >>= 1;
            }
            return r;
        }
        uint64_t pmPowMod(uint64_t a, uint64_t e, uint64_t m)
        {
            uint64_t r = 1;
            a %= m;
            while (e)
            {
                if (e & 1)
                    r = pmMulMod(r, a, m);
                a = pmMulMod(a, a, m);
                e >>= 1;
            }
            return r;
        }
        bool pmEsPrimo(uint64_t n)
        { // Miller-Rabin Con Las 12 Primeras Bases, Que No Se Escape Ninguno
            static const uint8_t sp[12] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
            if (n < 2)
                return false;
            for (int i = 0; i < 12; i++)
            {
                if (n == sp[i])
                    return true;
                if (n % sp[i] == 0)
                    return false;
            }
            if (n < 1369)
                return true;
            uint64_t d = n - 1;
            int s = 0;
            while (!(d & 1))
            {
                d >>= 1;
                s++;
            }
            for (int i = 0; i < 12; i++)
            {
                uint64_t x = pmPowMod(sp[i], d, n);
                if (x == 1 || x == n - 1)
                    continue;
                bool compuesto = true;
                for (int r = 1; r < s; r++)
                {
                    x = pmMulMod(x, x, n);
                    if (x == n - 1)
                    {
                        compuesto = false;
                        break;
                    }
                }
                if (compuesto)
                    return false;
            }
            return true;
        }
        uint64_t pmSiguiente(uint64_t n)
        {
            if (n <= 2)
                return 2;
            if (!(n & 1))
                n++;
            while (n <= PM_MAXPRIMO)
            {
                if (pmEsPrimo(n))
                    return n;
                if (n > PM_MAXPRIMO - 2)
                    break;
                n += 2;
            }
            return 0;
        }
        void scr19(ScreenContext &c, bool entered, double dt)
        {
            // El Estado Sigue Donde Se Quedo Al Volver A La Pantalla ( pm.init ),
            // Que Los Primos No Empiezan De Cero Cada Vez Que Miras
            struct Estado
            {
                bool init = false;
                int fase = 0; // 0 Contando, 2 Enseñando El Mayor Primo
                uint64_t actual = 2, hist[4] = {};
                int nHist = 0;
                uint32_t k = 1;
                uint32_t cuentaVel = 0, velMostrada = 0;
                double velDesde = 0, acum = 0;
            };
            static Estado st;
            if (!st.init)
            {
                st.init = true;
                st.velDesde = c.timeSec;
            }
            if (entered)
            {
                st.cuentaVel = 0;
                st.velDesde = c.timeSec;
            }
            // Sin El Delay(5) Del ESP32: Primos Con Presupuesto De CPU
            // Por Frame, A Lo Que De La CPU De Android
            if (st.fase != 2 && dt > 0)
            {
                auto t0 = std::chrono::steady_clock::now();
                for (int i = 0; i < 20000 && st.fase != 2; i++)
                {
                    if (i > 0 && (i & 63) == 0 &&
                        std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now() - t0)
                                .count() >= 4000)
                        break;
                    for (int j = 3; j > 0; j--)
                        st.hist[j] = st.hist[j - 1];
                    st.hist[0] = st.actual;
                    if (st.nHist < 4)
                        st.nHist++;
                    uint64_t p = pmSiguiente(st.actual + 1);
                    if (p == 0)
                    {
                        st.fase = 2;
                        break;
                    }
                    st.actual = p;
                    st.k++;
                    st.cuentaVel++;
                }
            }
            // En Mi Firmware Primos No Toca Los LEDs. Aqui Destello Corto Rotando
            // R/G/B Cada 300 ms Mientras Salen Primos.
            {
                static double ledDesde = 0;
                static int ledK = 0;
                if (st.fase != 2 && c.timeSec - ledDesde >= 0.3)
                {
                    ledDesde = c.timeSec;
                    ledK = (ledK + 1) % 3;
                    gameLedFlash(ledK == 0, ledK == 1, ledK == 2, 90);
                }
            }
            if (c.timeSec - st.velDesde >= 1.0)
            {
                st.velMostrada = st.cuentaVel;
                st.cuentaVel = 0;
                st.velDesde = c.timeSec;
            }
            c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK));
            scr::bottomBar(c);
            // pmPintaPila(): Los Anteriores Cada Vez Mas Apagados, Centrados
            // ( TC_DATUM ), Como En Mi Firmware
            static const int ys[4] = {56, 44, 36, 28};
            static const int tam[4] = {2, 1, 1, 1};
            static const uint16_t cl[4] = {0xBDF7, 0x8410, 0x4A69, 0x2965};
            for (int i = 0; i < 4; i++)
                if (i < st.nHist)
                    txt(c, 160, ys[i], fmt("%llu", (unsigned long long)st.hist[i]),
                        tam[i], cl[i], 1);
            static const uint8_t PM_SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66,
                                               0x6D, 0x7D, 0x07, 0x7F, 0x6F};
            static const uint16_t PM_COL[7] = {0x07FF, 0x07E0, 0xFFE0, 0xFD20,
                                               0xF81F, 0xF800, 0x041F};
            std::string s = fmt("%llu", (unsigned long long)st.actual);
            int n = int(s.size());
            int p = std::min(316 / n, 32);
            int gap = std::max(p / 5, 2);
            int w = p - gap;
            int t = std::max(w / 6, 2);
            int hv = (w * 9 / 5 - 3 * t) / 2;
            int h = 3 * t + 2 * hv;
            int x0 = (320 - (n * p - gap)) / 2;
            int y0 = 76 + (54 - h) / 2;
            uint16_t colNum = st.fase == 2 ? 0xFFE0 : PM_COL[(n - 1) % 7];
            for (int i = 0; i < n; i++)
            {
                int dx = x0 + i * p;
                uint8_t m = PM_SEG[s[i] - '0'];
                if (m & 0x01)
                    c.gfx.fillRect(dx + t, y0, w - 2 * t, t, c565(colNum));
                if (m & 0x02)
                    c.gfx.fillRect(dx + w - t, y0 + t, t, hv, c565(colNum));
                if (m & 0x04)
                    c.gfx.fillRect(dx + w - t, y0 + 2 * t + hv, t, hv, c565(colNum));
                if (m & 0x08)
                    c.gfx.fillRect(dx + t, y0 + 2 * t + 2 * hv, w - 2 * t, t, c565(colNum));
                if (m & 0x10)
                    c.gfx.fillRect(dx, y0 + 2 * t + hv, t, hv, c565(colNum));
                if (m & 0x20)
                    c.gfx.fillRect(dx, y0 + t, t, hv, c565(colNum));
                if (m & 0x40)
                    c.gfx.fillRect(dx + t, y0 + t + hv, w - 2 * t, t, c565(colNum));
            }
            txt(c, 160, 136,
                st.fase == 2 ? "MAYOR PRIMO DE 64 BITS"
                             : fmt("PRIMO N. %llu", (unsigned long long)st.k),
                1, st.fase == 2 ? 0x07E0 : 0xBDF7, 1);
            txt(c, 316, 136, fmt("%u PRIMOS/SEG", st.velMostrada), 1, 0x07E0, 2);
            c.gfx.rect(10, 148, 300, 8, c565(0xBDF7));
            int bits = 0;
            for (uint64_t v = st.actual; v; v >>= 1)
                bits++;
            int ancho = 296 * bits / 64;
            c.gfx.fillRect(12, 150, ancho, 4, c565(st.fase == 2 ? 0x07E0 : 0x07FF));
            txt(c, 160, 160, "2^64-1 = 18446744073709551615", 1, 0x4A69, 1);
            // pmPintaHud(): Hora A La Izquierda, Hashrate A La Derecha, textSize 2.
            // La Hora A La Altura De Los LEDs ( Centro Y=10 ): Con Segoe Tam16 El
            // Glifo Va ~Y=5..16 A Y=-1. El Hashrate Sube Con Ella, En La Misma Fila.
            auto tm = scr::localNow();
            txt(c, 4, -1, fmt("%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec), 2, TFT_WHITE);
            txt(c, 316, -1, scr::hashOrig(c) + " " + scr::hashUnit(c), 2, TFT_WHITE, 2);
        }

    } // Namespace

    std::string noticiaEnlaceEn(int x, int y)
    {
        if (x < 0 || x >= 320)
            return "";
        std::lock_guard<std::mutex> lk(g_noticiasMu);
        for (const auto &z : g_zonasNoticias)
            if (y >= z.y0 && y < z.y1)
                return z.enlace;
        return "";
    }

    bool drawBlk1(ScreenContext &c)
    {
        if (c.screenIndex < 10 || c.screenIndex > 19)
            return false;
        bool entered = scr::entered(c);
        static double lastT = -1;
        double dt = (entered || lastT < 0) ? 0 : std::clamp(c.timeSec - lastT, 0.0, 0.25);
        lastT = c.timeSec;
        switch (c.screenIndex)
        {
        case 10:
            scr10(c);
            break;
        case 11:
            scr11(c);
            break;
        case 12:
            scr12(c);
            break;
        case 13:
            scr13(c, entered);
            break;
        case 14:
            scr14(c);
            break;
        case 15:
            scr15(c, entered);
            break;
        case 16:
            scr16(c, entered);
            break;
        case 17:
            scr17(c);
            break;
        case 18:
            scr18(c, entered, dt);
            break;
        case 19:
            scr19(c, entered, dt);
            break;
        }
        return true;
    }

} // Namespace M8ax