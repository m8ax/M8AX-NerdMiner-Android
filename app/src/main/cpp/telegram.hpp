// M8AX - El Mensaje De Mi Firmware Tal Cual, Con Los Datos Del PC. Solo Envio, Sin Comandos.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace m8ax
{

    struct TelegramData
    {
        int64_t nowEpoch = 0; // Hora Local Ya Aplicada Al Formatear
        int messageNumber = 1;
        std::string mac4; // Ultimos 4 Hex De La MAC Real; Vacio Si Android La Oculta
        std::string city = "Quien Sabe Donde";
        std::string temperatureText; // Como En Mi Firmware, "+2\xC2\xB0C"; Vacio Si No Hay Clima
        std::string sunriseSunset;
        int utcOffsetHours = 0;
        int64_t miningSeconds = 0;
        std::string hashrateText;
        std::string hashrateMaxText, hashrateMinText;
        // Sin Temperatura De CPU: No Tengo Sensor Fiable Y No Me Lo Invento.
        std::string sdSpaceText;
        uint64_t templates = 0;
        // Mis Tres Contadores, Como En Mi Firmware
        uint64_t shares32bit = 0, sharesSent = 0, sharesRejected = 0;
        std::string bestDiffText = "0";
        double totalKHashes = 0;
        std::string pool;
        int poolPort = 0;
        std::string wallet;
        std::string worker; // Nombre Del Worker En La Pool
        std::string btcPriceText = "---$";
        std::string variationWeek, variationDay; // "1.23%" O Vacio, Que Sale ERROR
        int64_t blockHeight = 0;
        std::string publicIp = "ERROR";
        std::string wifiText;                                     // Linea RSSI Equivalente En Android
        std::vector<std::pair<std::string, double>> cryptoPrices; // 18, En El Orden Del Firmware
        bool cryptoOk = false;
        int cryptoStaleMinutes = -1; // -1 = Binance Nunca Contesto
        bool blockMined = false;
        int telegramMinutes = 120;
        int64_t startEpoch = 0;
        uint32_t random1 = 0, random2 = 0, random3 = 0;
        int urlIndex = 0;
        int cifrasGame = 0, cifrasHits = 0, cifrasMisses = 0;
        uint32_t cifrasSeed = 1;
    };


    // Mi Luna Exacta De Mi Firmware ( Meeus Completo ), La Misma En
    // Telegram Y En Las Pantallas. Nada De Aproximaciones, Que Luego
    // Cada Sitio Da Un Numero Distinto Y Eso No Puede Ser.
    namespace lunaExacta
    {
    static constexpr double LUNA_DEG2RAD = 3.14159265358979323846 / 180.0;
    struct M8AXTermLR
    {
        int8_t d, m, mp, f;
        int32_t l;     int32_t r; };
    static const M8AXTermLR M8AX_LR[60] = {
        {0, 0, 1, 0, 6288774, -20905355}, {2, 0, -1, 0, 1274027, -3699111}, {2, 0, 0, 0, 658314, -2955968}, {0, 0, 2, 0, 213618, -569925}, {0, 1, 0, 0, -185116, 48888}, {0, 0, 0, 2, -114332, -3149}, {2, 0, -2, 0, 58793, 246158}, {2, -1, -1, 0, 57066, -152138}, {2, 0, 1, 0, 53322, -170733}, {2, -1, 0, 0, 45758, -204586}, {0, 1, -1, 0, -40923, -129620}, {1, 0, 0, 0, -34720, 108743}, {0, 1, 1, 0, -30383, 104755}, {2, 0, 0, -2, 15327, 10321}, {0, 0, 1, 2, -12528, 0}, {0, 0, 1, -2, 10980, 79661}, {4, 0, -1, 0, 10675, -34782}, {0, 0, 3, 0, 10034, -23210}, {4, 0, -2, 0, 8548, -21636}, {2, 1, -1, 0, -7888, 24208}, {2, 1, 0, 0, -6766, 30824}, {1, 0, -1, 0, -5163, -8379}, {1, 1, 0, 0, 4987, -16675}, {2, -1, 1, 0, 4036, -12831}, {2, 0, 2, 0, 3994, -10445}, {4, 0, 0, 0, 3861, -11650}, {2, 0, -3, 0, 3665, 14403}, {0, 1, -2, 0, -2689, -7003}, {2, 0, -1, 2, -2602, 0}, {2, -1, -2, 0, 2390, 10056}, {1, 0, 1, 0, -2348, 6322}, {2, -2, 0, 0, 2236, -9884}, {0, 1, 2, 0, -2120, 5751}, {0, 2, 0, 0, -2069, 0}, {2, -2, -1, 0, 2048, -4950}, {2, 0, 1, -2, -1773, 4130}, {2, 0, 0, 2, -1595, 0}, {4, -1, -1, 0, 1215, -3958}, {0, 0, 2, 2, -1110, 0}, {3, 0, -1, 0, -892, 3258}, {2, 1, 1, 0, -810, 2616}, {4, -1, -2, 0, 759, -1897}, {0, 2, -1, 0, -713, -2117}, {2, 2, -1, 0, -700, 2354}, {2, 1, -2, 0, 691, 0}, {2, -1, 0, -2, 596, 0}, {4, 0, 1, 0, 549, -1423}, {0, 0, 4, 0, 537, -1117}, {4, -1, 0, 0, 520, -1571}, {1, 0, -2, 0, -487, -1739}, {2, 1, 0, -2, -399, 0}, {0, 0, 2, -2, -381, -4421}, {1, 1, 1, 0, 351, 0}, {3, 0, -2, 0, -340, 0}, {4, 0, -3, 0, 330, 0}, {2, -1, 2, 0, 327, 0}, {0, 2, 1, 0, -323, 1165}, {1, 1, -1, 0, 299, 0}, {2, 0, 3, 0, 294, 0}, {2, 0, -1, -2, 0, 8752}};
    struct M8AXTermB
    {
        int8_t d, m, mp, f;
        int32_t b; };
    static const M8AXTermB M8AX_B[60] = {
        {0, 0, 0, 1, 5128122}, {0, 0, 1, 1, 280602}, {0, 0, 1, -1, 277693}, {2, 0, 0, -1, 173237}, {2, 0, -1, 1, 55413}, {2, 0, -1, -1, 46271}, {2, 0, 0, 1, 32573}, {0, 0, 2, 1, 17198}, {2, 0, 1, -1, 9266}, {0, 0, 2, -1, 8822}, {2, -1, 0, -1, 8216}, {2, 0, -2, -1, 4324}, {2, 0, 1, 1, 4200}, {2, 1, 0, -1, -3359}, {2, -1, -1, 1, 2463}, {2, -1, 0, 1, 2211}, {2, -1, -1, -1, 2065}, {0, 1, -1, -1, -1870}, {4, 0, -1, -1, 1828}, {0, 1, 0, 1, -1794}, {0, 0, 0, 3, -1749}, {0, 1, -1, 1, -1565}, {1, 0, 0, 1, -1491}, {0, 1, 1, 1, -1475}, {0, 1, 1, -1, -1410}, {0, 1, 0, -1, -1344}, {1, 0, 0, -1, -1335}, {0, 0, 3, 1, 1107}, {4, 0, 0, -1, 1021}, {4, 0, -1, 1, 833}, {0, 0, 1, -3, 777}, {4, 0, -2, 1, 671}, {2, 0, 0, -3, 607}, {2, 0, 2, -1, 596}, {2, -1, 1, -1, 491}, {2, 0, -2, 1, -451}, {0, 0, 3, -1, 439}, {2, 0, 2, 1, 422}, {2, 0, -3, -1, 421}, {2, 1, -1, 1, -366}, {2, 1, 0, 1, -351}, {4, 0, 0, 1, 331}, {2, -1, 1, 1, 315}, {2, -2, 0, -1, 302}, {0, 0, 1, 3, -283}, {2, 1, 1, -1, -229}, {1, 1, 0, -1, 223}, {1, 1, 0, 1, 223}, {0, 1, -2, -1, -220}, {2, 1, -1, -1, -220}, {1, 0, 1, 1, -185}, {2, -1, -2, -1, 181}, {0, 1, 2, 1, -177}, {4, 0, -2, -1, 176}, {4, -1, -1, -1, 166}, {1, 0, 1, -1, -164}, {4, 0, 1, -1, 132}, {1, 0, -1, -1, -119}, {4, -1, 0, -1, 115}, {2, -2, 0, 1, 107}};


    static inline void lunaPosExacta(double jde, double &lon, double &lat, double &dist)
    {
        const double T = (jde - 2451545.0) / 36525.0;
        const double Lp = 218.3164477 + (481267.88123421 + (-0.0015786 + (1.0 / 538841.0 - T / 65194000.0) * T) * T) * T;
        const double D = 297.8501921 + (445267.1114034 + (-0.0018819 + (1.0 / 545868.0 - T / 113065000.0) * T) * T) * T;
        const double M = 357.5291092 + (35999.0502909 + (-0.0001536 + T / 24490000.0) * T) * T;
        const double Mp = 134.9633964 + (477198.8675055 + (0.0087414 + (1.0 / 69699.9 + T / 14712000.0) * T) * T) * T;
        const double F = 93.2720950 + (483202.0175233 + (-0.0036539 + (-1.0 / 3526000.0 + T / 863310000.0) * T) * T) * T;
        const double A1 = std::fmod(119.75 + 131.849 * T, 360.0) * LUNA_DEG2RAD;
        const double A2 = std::fmod(53.09 + 479264.290 * T, 360.0) * LUNA_DEG2RAD;
        const double A3 = std::fmod(313.45 + 481266.484 * T, 360.0) * LUNA_DEG2RAD;
        const double E = 1.0 + (-0.002516 - 0.0000074 * T) * T;
        const double E2 = E * E;
        const double Lr = std::fmod(Lp, 360.0) * LUNA_DEG2RAD;
        const double Dr = std::fmod(D, 360.0) * LUNA_DEG2RAD;
        const double Mr = std::fmod(M, 360.0) * LUNA_DEG2RAD;
        const double Mpr = std::fmod(Mp, 360.0) * LUNA_DEG2RAD;
        const double Fr = std::fmod(F, 360.0) * LUNA_DEG2RAD;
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

    static inline void solPosExacta(double jde, double &lon, double &distUA)
    {
        const double T = (jde - 2451545.0) / 36525.0;
        const double L0 = std::fmod(280.46646 + T * (36000.76983 + T * 0.0003032), 360.0);
        const double M = 357.52911 + T * (35999.05029 - 0.0001537 * T);
        const double e = 0.016708634 - T * (0.000042037 + 0.0000001267 * T);
        const double Mr = std::fmod(M, 360.0) * LUNA_DEG2RAD;
        const double C = (1.914602 - T * (0.004817 + 0.000014 * T)) * std::sin(Mr) +
                         (0.019993 - 0.000101 * T) * std::sin(2.0 * Mr) +
                         0.000289 * std::sin(3.0 * Mr);
        lon = std::fmod(L0 + C, 360.0);
        if (lon < 0)
            lon += 360.0;
        distUA = 1.000001018 * (1.0 - e * e) / (1.0 + e * std::cos(Mr + C * LUNA_DEG2RAD));
    }

    static inline double jdeUtcExacta(double utc)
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

    static inline void faseLunaJDEExacta(double jde, double &elong, double &percentLit)
    {
        double lm, bm, dm, ls, R;
        lunaPosExacta(jde, lm, bm, dm);
        solPosExacta(jde, ls, R);
        ls -= 0.0056916 / R;
        double dl = std::fmod(lm - ls, 360.0);
        if (dl < 0)
            dl += 360.0;
        double cpsi = std::cos(bm * LUNA_DEG2RAD) * std::cos(dl * LUNA_DEG2RAD);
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
    } // namespace lunaExacta

    // % Iluminado Para Un Epoch UTC, Como lunitaporc() En Mi Firmware
    static inline double lunaPorcentajeExacto(int64_t epochUtc)
    {
        double elong = 0, percentLit = 0;
        lunaExacta::faseLunaJDEExacta(lunaExacta::jdeUtcExacta(double(epochUtc)),
                                      elong, percentLit);
        return percentLit * 100.0;
    }

    int clampTelegramMinutes(int minutes);             // 5..1440 ( 5 Min A 24 H )
    std::string telegramMinutesText(int minutes);      // "5 MIN", "2H", "1H30"...
    std::string buildTelegramMessage(TelegramData &d); // Actualiza Los Contadores De Cifras
    std::string romanNumerals(int num);
    std::string factorizeText(uint32_t n);

}