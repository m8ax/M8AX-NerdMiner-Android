// M8AX - Mi recopilaTelegram() Del Firmware Tal Cual, Con Los Datos De Android
#include "telegram.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <random>

namespace m8ax
{

    static const char *LINEA =
        "------------------------------------------------------------------------------------------------\n";
    static const char *URLS[6] = {
        "YT - https://youtube.com/m8ax",
        "OS - https://opensea.io/es/m8ax",
        "OC - https://oncyber.io/m8ax",
        "FW - https://m8ax.github.io/MvIiIaX-NerdMiner_V2-DeV",
        "OD - https://odysee.com/@m8ax",
        "GH - https://github.com/m8ax"};

    int clampTelegramMinutes(int m) { return std::clamp(m, 5, 1440); }

    std::string telegramMinutesText(int m)
    {
        if (m < 60)
            return std::to_string(m) + " MIN";
        std::string t = std::to_string(m / 60) + "H";
        if (m % 60)
            t += std::to_string(m % 60);
        return t;
    }

    std::string romanNumerals(int num)
    {
        if (num == 0)
            return "CERO";
        static const int values[] = {1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1};
        static const char *romans[] = {"M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"};
        std::string r;
        for (int i = 0; i < 13; i++)
            while (num >= values[i])
            {
                r += romans[i];
                num -= values[i];
            }
        return r;
    }

    // Como Mi factorize() Del Firmware: "5 * 19", Exponentes "2e3" Y
    // "( PRIMO )" Si Es Primo. Antes Aqui Salia Con x Y Repetido.
    std::string factorizeText(uint32_t n)
    {
        if (n < 2)
            return std::to_string(n) + " ( SIN FACTORES )";
        std::string r;
        uint32_t x = n;
        int factores = 0;
        for (uint32_t p = 2; uint64_t(p) * p <= x; p += (p == 2 ? 1 : 2))
        {
            if (x % p != 0)
                continue;
            int e = 0;
            while (x % p == 0)
            {
                x /= p;
                e++;
            }
            if (!r.empty())
                r += " * ";
            r += std::to_string(p);
            if (e > 1)
                r += "e" + std::to_string(e);
            factores++;
        }
        if (x > 1)
        {
            if (!r.empty())
                r += " * ";
            r += std::to_string(x);
            factores++;
        }
        if (factores == 1 && x == n)
            r += " ( PRIMO )";
        return r;
    }

    static std::tm localTm(int64_t epoch)
    {
        std::time_t t = std::time_t(epoch);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        return tm;
    }

    static int isoWeek(const std::tm &tm)
    {
        char b[8];
        std::strftime(b, sizeof b, "%V", &tm);
        return std::atoi(b);
    }

    static std::string lunaTexto(int64_t epoch)
    {
        char b[32];
        snprintf(b, sizeof b, "Luna Ilu. Al - %.3f%%",
                 lunaPorcentajeExacto(epoch));
        return b;
    }

    // Como Mi quitarAcentos() Del Firmware: La Ciudad Sin Acentos.
    static std::string quitarAcentos(std::string s)
    {
        static const char *de[] = {"\xC3\xA1", "\xC3\xA9", "\xC3\xAD", "\xC3\xB3",
                                   "\xC3\xBA", "\xC3\x81", "\xC3\x89", "\xC3\x8D",
                                   "\xC3\x93", "\xC3\x9A", "\xC3\xB1", "\xC3\x91"};
        static const char *a[] = {"a", "e", "i", "o", "u", "A", "E", "I", "O", "U", "n", "N"};
        for (int i = 0; i < 12; i++)
        {
            size_t p = 0;
            while ((p = s.find(de[i], p)) != std::string::npos)
            {
                s.replace(p, 2, a[i]);
                p++;
            }
        }
        return s;
    }

    // "Hace" Desde Que Compile, Como Mi convertirTiempo() Del Firmware.
    static std::string haceTexto(int64_t nowEpoch)
    {
        static const char *meses[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        std::tm tm{};
        char mes[4] = {0};
        int dia = 1, anio = 2026, hh = 0, mm = 0, ss = 0;
        std::sscanf(__DATE__, "%3s %d %d", mes, &dia, &anio);
        std::sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
        tm.tm_mday = dia;
        tm.tm_year = anio - 1900;
        tm.tm_hour = hh;
        tm.tm_min = mm;
        tm.tm_sec = ss;
        tm.tm_isdst = -1;
        for (int i = 0; i < 12; i++)
            if (std::string(mes) == meses[i])
                tm.tm_mon = i;
        int64_t compila = int64_t(std::mktime(&tm));
        int64_t seg = nowEpoch > compila ? nowEpoch - compila : 0;
        char b[48];
        snprintf(b, sizeof b, "%02lldd %02lldh %02lldm %02llds",
                 (long long)(seg / 86400), (long long)((seg / 3600) % 24),
                 (long long)((seg / 60) % 60), (long long)(seg % 60));
        return b;
    }

    static std::string formatoPrecio(double p)
    {
        if (p <= 0)
            return "---";
        char b[24];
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

    // bloqueCriptos(): 6 Columnas x 3 Filas, Centradas En 96 Caracteres
    static std::string bloqueCriptos(const TelegramData &d)
    {
        const int ANCHO = 96, COLS = 6, CELDA = ANCHO / COLS;
        int wSim = 0, wPre = 0;
        for (auto &c : d.cryptoPrices)
        {
            wSim = std::max(wSim, int(c.first.size()));
            wPre = std::max(wPre, int(formatoPrecio(c.second).size()));
        }
        int wCelda = wSim + 1 + wPre;
        if ((CELDA - wCelda) % 2)
        {
            wPre++;
            wCelda++;
        }
        int margen = std::max(0, (CELDA - wCelda) / 2);
        std::string r;
        std::string t = " M8AX - PRECIOS CRIPTO (USDT) - M8AX ";
        int izq = (ANCHO - int(t.size())) / 2;
        r += std::string(size_t(izq), '-') + t +
             std::string(size_t(ANCHO - izq - int(t.size())), '-') + "\n" + LINEA;
        for (int fila = 0; fila < 3; fila++)
        {
            for (int col = 0; col < COLS; col++)
            {
                size_t i = size_t(fila * COLS + col);
                std::string sim = i < d.cryptoPrices.size() ? d.cryptoPrices[i].first : "";
                std::string pre = i < d.cryptoPrices.size()
                                      ? formatoPrecio(d.cryptoPrices[i].second)
                                      : "---";
                r += std::string(size_t(margen), ' ');
                r += sim + std::string(size_t(std::max(0, wSim - int(sim.size()))), ' ');
                r += ' ';
                r += std::string(size_t(std::max(0, wPre - int(pre.size()))), ' ') + pre;
                r += std::string(size_t(margen), ' ');
            }
            r += '\n';
        }
        if (!d.cryptoOk)
            r += "\n  AVISO - Binance No Ha Contestado Desde Que Arrancó El Minero, Aún No Hay Precios\n";
        else if (d.cryptoStaleMinutes >= 10)
            r += "\n  AVISO - Binance No Contesta Desde Hace " +
                 std::to_string(d.cryptoStaleMinutes) +
                 " Min, Los Precios De Arriba Son De Entonces\n";
        return r;
    }

    // Juego De Las Cifras: 6 Numeros Del 1 Al 100, Objetivo Del 1 Al 1000 Y Busqueda Exacta
    struct CifPaso
    {
        int a, b, r;
        char op;
    };
    struct CifSolver
    {
        int target, bestVal, bestDiff;
        std::vector<CifPaso> bestSteps, steps;
        long nodes = 0;
        void search(std::vector<int> vals)
        {
            if (bestDiff == 0 || ++nodes > 400000)
                return;
            for (int v : vals)
            {
                int diff = std::abs(v - target);
                if (diff < bestDiff)
                {
                    bestDiff = diff;
                    bestVal = v;
                    bestSteps = steps;
                    if (diff == 0)
                        return;
                }
            }
            if (vals.size() < 2)
                return;
            for (size_t i = 0; i < vals.size(); i++)
                for (size_t j = i + 1; j < vals.size(); j++)
                {
                    int a = vals[i], b = vals[j];
                    std::vector<int> rest;
                    for (size_t k = 0; k < vals.size(); k++)
                        if (k != i && k != j)
                            rest.push_back(vals[k]);
                    struct Op
                    {
                        int r;
                        char op;
                        int x, y;
                    };
                    std::vector<Op> ops = {{a + b, '+', a, b}, {a * b, '*', a, b}};
                    if (a > b)
                        ops.push_back({a - b, '-', a, b});
                    if (b > a)
                        ops.push_back({b - a, '-', b, a});
                    if (b != 0 && a % b == 0)
                        ops.push_back({a / b, '/', a, b});
                    if (a != 0 && b % a == 0)
                        ops.push_back({b / a, '/', b, a});
                    for (auto &op : ops)
                    {
                        if (op.r <= 0)
                            continue;
                        steps.push_back({op.x, op.y, op.r, op.op});
                        rest.push_back(op.r);
                        search(rest);
                        rest.pop_back();
                        steps.pop_back();
                        if (bestDiff == 0)
                            return;
                    }
                }
        }
    };

    static std::string cifrasTelegram(TelegramData &d)
    {
        std::mt19937 rng(d.cifrasSeed);
        int nums[6];
        for (int &n : nums)
            n = 1 + int(rng() % 100);
        int target = 1 + int(rng() % 1000);
        CifSolver s;
        s.target = target;
        s.bestVal = nums[0];
        s.bestDiff = std::abs(nums[0] - target);
        s.search(std::vector<int>(nums, nums + 6));
        bool exacto = s.bestDiff == 0;
        d.cifrasGame++;
        if (exacto)
            d.cifrasHits++;
        else
            d.cifrasMisses++;
        int total = d.cifrasHits + d.cifrasMisses;
        char b[160];
        std::string res;
        snprintf(b, sizeof b, "... JUEGO %d DE LAS CIFRAS - ( 1 CADA %s ) ...\n",
                 d.cifrasGame, telegramMinutesText(d.telegramMinutes).c_str());
        res += b;
        res += "Números -> ";
        for (int i = 0; i < 6; i++)
        {
            res += std::to_string(nums[i]);
            if (i < 5)
                res += "  ";
        }
        res += "\nObjetivo -> " + std::to_string(target) + "\n";
        for (size_t k = 0; k < s.bestSteps.size(); k++)
        {
            auto &p = s.bestSteps[k];
            snprintf(b, sizeof b, "%d. %d %c %d = %d\n", int(k + 1), p.a,
                     p.op == '*' ? 'x' : p.op, p.b, p.r);
            res += b;
        }
        if (exacto)
            res += "¡ EXACTO !\n";
        else
        {
            snprintf(b, sizeof b, "No Exacto, Lo Más Cercano -> %d ( Dif %d )\n",
                     s.bestVal, s.bestDiff);
            res += b;
        }
        snprintf(b, sizeof b, "Aciertos -> %d ( %.1f%% )\n", d.cifrasHits,
                 total ? d.cifrasHits * 100.0 / total : 0.0);
        res += b;
        snprintf(b, sizeof b, "Fallos -> %d ( %.1f%% )", d.cifrasMisses,
                 total ? d.cifrasMisses * 100.0 / total : 0.0);
        res += b;
        return res;
    }

    std::string buildTelegramMessage(TelegramData &d)
    {
        std::tm tm = localTm(d.nowEpoch);
        char fecha[32], hora[32];
        snprintf(fecha, sizeof fecha, "%02d/%02d/%04d", tm.tm_mday, tm.tm_mon + 1,
                 tm.tm_year + 1900);
        snprintf(hora, sizeof hora, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
        static const char *diasem[] = {"Dom", "Lun", "Mar", "Mie", "Jue", "Vie", "Sab"};
        std::string s;
        s += LINEA;
        s += "----------------------- M8AX - NerdMinerV2PG" +
             (d.mac4.empty() ? std::string() : "-" + d.mac4) +
             " DATOS DE MINERÍA - M8AX ----------------------\n";
        s += "----------------------------------- " + std::string(fecha) + " " +
             diasem[tm.tm_wday] + " - " + hora +
             " ----------------------------------\n";
        s += LINEA;
        // F.C.FW: Fecha De Compilacion De Esta APK, El Equivalente En Android
        std::string num = d.messageNumber <= 3999
                              ? romanNumerals(d.messageNumber)
                              : std::to_string(d.messageNumber);
        s += "Mensaje Número - " + num + " | F.C.FW - " + __DATE__ + " A Las " +
             __TIME__ + " | Hace - " + haceTexto(d.nowEpoch) + "\n";
        // Sin Ciudad O Sin Temperatura, Como Mi Firmware: Las Dos Cosas
        // De Reserva, No Una Si Y Otra No.
        if (d.city.empty() || d.temperatureText.empty())
            s += "Quien Sabe Donde, xxC";
        else
            s += quitarAcentos(d.city) + ", " + d.temperatureText;
        if (!d.sunriseSunset.empty())
            s += " | " + d.sunriseSunset;
        s += " | UTC " + std::string(d.utcOffsetHours >= 0 ? "+" : "") +
             std::to_string(d.utcOffsetHours) + " | " + lunaTexto(d.nowEpoch) +
             " | Sem - " + romanNumerals(isoWeek(tm)) + "\n";
        int64_t dias = d.miningSeconds / 86400;
        char b[256];
        snprintf(b, sizeof b, "Tiempo Minando - %02lld Días %02lld:%02lld:%02lld\n",
                 (long long)dias, (long long)((d.miningSeconds / 3600) % 24),
                 (long long)((d.miningSeconds / 60) % 60),
                 (long long)(d.miningSeconds % 60));
        s += b;
        s += "HR Actual - " + d.hashrateText + " ( MAX - " + d.hashrateMaxText +
             " | MIN - " + d.hashrateMinText + " )\n";
        if (d.startEpoch > 0)
        {
            std::tm ta = localTm(d.startEpoch);
            snprintf(b, sizeof b, "Último Arranque - %02d/%02d/%04d - %02d:%02d:%02d\n",
                     ta.tm_mday, ta.tm_mon + 1, ta.tm_year + 1900, ta.tm_hour,
                     ta.tm_min, ta.tm_sec);
            s += b;
        }
        s += d.sdSpaceText + "\n";
        s += "Plantillas De Bloque - " + std::to_string(d.templates) + "\n";
        // Como Mi Firmware: 32 Bit / Enviados, Y Rechazados Con Su %
        s += "Shares 32 Bit/Enviados A La Pool - " +
             std::to_string(d.shares32bit) + "/" +
             std::to_string(d.sharesSent) + "\n";
        snprintf(b, sizeof b, "%.2f",
                 d.sharesSent ? 100.0 * double(d.sharesRejected) /
                                    double(d.sharesSent)
                              : 0.0);
        s += "Shares Rechazados - " + std::to_string(d.sharesRejected) +
             " - " + b + "%\n";
        s += "Mejor Dificultad Alcanzada - " + d.bestDiffText + "\n";
        snprintf(b, sizeof b, "Cómputo Total - %.0f KH - ( %.3f MH )\n",
                 d.totalKHashes, d.totalKHashes / 1000.0);
        s += b;
        s += "Pool De Minería - " + d.pool + "\n";
        s += "Puerto Del Pool - " + std::to_string(d.poolPort) + "\n";
        s += "Tu Wallet De BTC - " + d.wallet + "\n";
        s += "Nombre Del Worker - " + d.worker + "\n";
        s += "Precio De BTC - " + d.btcPriceText + " | Var. 1 Sem -> " +
             (d.variationWeek.empty() ? "ERROR" : d.variationWeek) +
             " | Var. 1 Día -> " +
             (d.variationDay.empty() ? "ERROR" : d.variationDay) + "\n";
        if (d.blockHeight > 0)
        {
            int64_t completados = d.blockHeight % 210000;
            int64_t restantes = 210000 - completados;
            double pct = completados * 100.0 / 210000.0;
            s += "Bloques Minados - " + std::to_string(d.blockHeight) + "\n";
            s += "Bloques Restantes Para Halving - " + std::to_string(restantes) + "\n";
            snprintf(b, sizeof b,
                     "Progreso Hacia El Halving - %lld Bloques | %.2f%% Completado\n",
                     (long long)completados, pct);
            s += b;
        }
        else
        {
            s += "Bloques Minados - ERROR | Halving - ERROR ( Sin Datos De Blockstream )\n";
        }
        s += "Tu IP - " + d.publicIp + "\n";
        s += d.wifiText + "\n";
        s += URLS[((d.urlIndex % 6) + 6) % 6];
        s += "\n";
        s += LINEA;
        s += bloqueCriptos(d);
        s += LINEA;
        s += d.blockMined ? "||| ¡ BLOQUE MINADO ! ¡ A COBRAR ! :) |||\n"
                          : "||| ¡ SIN PASTA, SIN GLORIA ! ¡ A SEGUIR CON LA HISTORIA ! |||\n";
        s += LINEA;
        s += "---------------------------------- M8AX - DATOS NERD - M8AX ------------------------------------\n";
        s += LINEA;
        s += "Factorización De Número - " + std::to_string(d.random1) + " -> " +
             factorizeText(d.random1) + "\n";
        s += "Factorización De Número - " + std::to_string(d.random2) + " -> " +
             factorizeText(d.random2) + "\n";
        s += "Factorización De Número - " + std::to_string(d.random3) + " -> " +
             factorizeText(d.random3);
        s += "\n";
        s += LINEA;
        s += cifrasTelegram(d);
        s += "\n";
        s += "------------------------------------------------------------------------------------------------\n"
             "                                       By M8AX Corp. " +
             romanNumerals(tm.tm_year + 1900);
        s += "\n------------------------------------------------------------------------------------------------";
        return s;
    }
}