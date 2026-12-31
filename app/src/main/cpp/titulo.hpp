// M8AX - Tipo Titulo. No Uso Nada De Windows Para Poder Probarlo En El Selftest
#pragma once
#include <string>

namespace m8ax
{

    // Asi Escribo Yo: Todo En Tipo Titulo. Dejo Tal Cual Cripto, Siglas, Tickers,
    // Identificadores, camelCase, Unidades Con Barra, Dominios Y Palabras Pegadas A Digitos.
    // Una Palabra Suelta En Mayusculas Es Sigla, Salvo Que La Frase Entera Venga A Gritos.
    static inline std::string tituloM8AX(const std::string &in)
    {
        // Los Romanos Van En La Lista De Siglas: III, No Iii, Ni En Frase A Gritos.
        static const char *SIGLAS[] = {"II", "III", "IV", "VI", "VII", "VIII", "IX", "XI", "XII", "XIII", "XIV", "XV", "XVI", "XVII", "XVIII", "XIX", "XX", "BTC", "ETH", "IP", "QR", "LED", "LEDS", "SSD", "RAM", "CPU", "ECG", "BPM", "UV", "PA", "SOS", "UTC", "ON", "OFF", "M8AX", "NE", "NO", "SE", "SO", "N", "S", "E", "O", "USDT", "USDC", "USD", "EUR", "KH", "MH", "GH", "TH", "PH", "HPA", "MB", "GB", "KB", "DB", "RSSI", "MAC", "WIFI", "MSX", "GPU", "API", "JSON", "HTML", "USB", "NTP", "GPS", "OK", "ACT", "MIN", "MAX", "AVG", "HR", "TX", "RX", "LTC", "DOGE", "XRP", "BNB", "ADA", "SOL", "DOT", "AVAX", "MATIC", "ATOM", "NEAR", "UNI", "AAVE", "XMR", "TRX", "TON", "SHIB", "PEPE", "KAS", "ETC", "BCH", "DAI", "SWIFT", "IBAN", "URL", "HTTP", "HTTPS", "WWW", "FTP", "SSH", "TCP", "UDP", "DNS", "DHCP", "LAN", "WAN", "VPN", "HDMI", "SD"};
        static const char *CRIPTO[] = {"bitcoin", "ethereum", "litecoin", "dogecoin", "solana", "cardano", "ripple", "polkadot", "chainlink", "monero", "tether", "stellar", "tron", "avalanche", "polygon", "cosmos", "algorand", "vechain", "filecoin", "aave", "uniswap", "dash", "zcash", "tezos", "neo", "iota", "hedera", "aptos", "arbitrum", "optimism", "kaspa", "toncoin", "shiba", "doge", "sui"};
        size_t n = in.size();
        auto esLetra = [&](size_t k)
        {
            unsigned char c = (unsigned char)in[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))
                return true;
            if (c == 0xC3 || c >= 0xC4)
                return true; // Acentuadas Y Otros Alfabetos
            // Continuacion UTF-8 De Una Letra, No De Simbolos Como El Grado
            if (c >= 0x80 && c < 0xC2 && k > 0)
            {
                unsigned char p = (unsigned char)in[k - 1];
                return p == 0xC3 || p >= 0xC4 || (p >= 0x80 && p < 0xC2);
            }
            return false;
        };
        auto esDigito = [&](size_t k)
        { return in[k] >= '0' && in[k] <= '9'; };
        auto esAlnum = [&](size_t k)
        { return esLetra(k) || esDigito(k); };
        auto todoMayusculas = [&](size_t a, size_t b)
        {
            bool algunaMay = false;
            for (size_t k = a; k < b; k++)
            {
                unsigned char c = (unsigned char)in[k];
                if (c >= 'a' && c <= 'z')
                    return false;
                if (c >= 'A' && c <= 'Z')
                    algunaMay = true;
                if (c == 0xC3 && k + 1 < b)
                {
                    unsigned char c1 = (unsigned char)in[k + 1];
                    if (c1 >= 0xA0 && c1 <= 0xBE && c1 != 0xB7)
                        return false;
                    if (c1 >= 0x80 && c1 <= 0x9E && c1 != 0x97)
                        algunaMay = true;
                }
            }
            return algunaMay;
        };
        // Cuento Palabras Solo Para Saber Si La Frase Viene A Gritos.
        int palabras = 0, palabrasMay = 0;
        for (size_t i = 0; i < n;)
        {
            if (!esLetra(i))
            {
                i++;
                continue;
            }
            size_t j = i;
            while (j < n && esLetra(j))
                j++;
            palabras++;
            // Tambien Las De 1 Letra: "DATOS NERD I" Viene A Gritos Igual Que "... III"
            if (todoMayusculas(i, j))
                palabrasMay++;
            i = j;
        }
        bool fraseMay = palabrasMay >= 3 && palabrasMay * 3 >= palabras * 2;
        std::string out = in;
        size_t i = 0;
        while (i < n)
        {
            if (!esLetra(i))
            {
                i++;
                continue;
            }
            size_t j = i;
            while (j < n && esLetra(j))
                j++;
            std::string w = in.substr(i, j - i);
            bool todoMay = todoMayusculas(i, j), internaMay = false;
            for (size_t k = 1; k < w.size(); k++)
            {
                unsigned char c = (unsigned char)w[k];
                if (c >= 'A' && c <= 'Z')
                    internaMay = true;
            }
            // Pegado Sin Espacios = Identificador, Unidad O Dominio ( MH/s, ejemplo.com ).
            // El Punto Final De Frase No Cuenta.
            bool pegado =
                (i > 0 && (esDigito(i - 1) || in[i - 1] == '/' ||
                           in[i - 1] == '_' || in[i - 1] == '@' ||
                           (in[i - 1] == '.' && i >= 2 && esAlnum(i - 2)))) ||
                (j < n && (esDigito(j) || in[j] == '/' || in[j] == '_' ||
                           in[j] == '@' ||
                           (in[j] == '.' && j + 1 < n && esAlnum(j + 1)) ||
                           (in[j] == ':' && j + 2 < n && in[j + 1] == '/' &&
                            in[j + 2] == '/')));
            // Con Guiones ( EHD-MDDD ) Es Identificador Si Hay Mayusculas O Digitos.
            // Un Compuesto En Minusculas Si Lo Transformo, Tramo A Tramo.
            bool guionId = false;
            if (i >= 2 && in[i - 1] == '-' && esAlnum(i - 2))
            {
                guionId = todoMay;
                for (size_t k = i - 2;; k--)
                {
                    unsigned char c = (unsigned char)in[k];
                    if ((c >= 'A' && c <= 'Z') || esDigito(k))
                        guionId = true;
                    if (k == 0 || !esAlnum(k - 1))
                        break;
                }
            }
            if (j + 1 < n && in[j] == '-' && esAlnum(j + 1))
            {
                guionId = guionId || todoMay;
                for (size_t k = j + 1; k < n && esAlnum(k); k++)
                {
                    unsigned char c = (unsigned char)in[k];
                    if ((c >= 'A' && c <= 'Z') || esDigito(k))
                        guionId = true;
                }
            }
            bool sigla = false;
            for (const char *sg : SIGLAS)
                if (w == sg)
                    sigla = true;
            bool cripto = false;
            {
                std::string minus = w;
                for (char &c : minus)
                    if (c >= 'A' && c <= 'Z')
                        c = char(c + 32);
                for (const char *cr : CRIPTO)
                    if (minus == cr)
                        cripto = true;
                // GRACIAS Lo Dejo Siempre Todo En Mayusculas, Asi Lo Quiero.
                if (minus == "gracias")
                {
                    for (size_t k = i; k < j; k++)
                        if (out[k] >= 'a' && out[k] <= 'z')
                            out[k] = char(out[k] - 32);
                    i = j;
                    continue;
                }
            }
            bool exenta = pegado || guionId || sigla || cripto ||
                          (internaMay && !todoMay) || // camelCase
                          (todoMay && !fraseMay);     // Sigla Suelta En La Frase
            if (!exenta && w.size() > 1)
            {
                unsigned char c0 = (unsigned char)out[i];
                if (c0 >= 'a' && c0 <= 'z')
                    out[i] = char(c0 - 32);
                else if (c0 == 0xC3 && i + 1 < n)
                {
                    unsigned char c1 = (unsigned char)out[i + 1];
                    if (c1 >= 0xA0 && c1 <= 0xBE && c1 != 0xB7)
                        out[i + 1] = char(c1 - 32);
                }
                for (size_t k = i + 1; k < j; k++)
                {
                    unsigned char c = (unsigned char)out[k];
                    if (c >= 'A' && c <= 'Z')
                        out[k] = char(c + 32);
                    else if (c == 0xC3 && k + 1 < j)
                    {
                        unsigned char c1 = (unsigned char)out[k + 1];
                        if (c1 >= 0x80 && c1 <= 0x9E && c1 != 0x97)
                            out[k + 1] = char(c1 + 32);
                    }
                }
            }
            i = j;
        }
        return out;
    }

}