// M8AX - SHA-256 Con Midstate. Lo Escribi Yo, Dominio Publico.
#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>

namespace m8ax
{

    static inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    struct Sha256State
    {
        uint32_t h[8];
    };

    static inline Sha256State sha256Init()
    {
        return {{0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u}};
    }

    static inline void sha256Compress(Sha256State &s, const uint8_t *block)
    {
        static const uint32_t K[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t(block[i * 4]) << 24) | (uint32_t(block[i * 4 + 1]) << 16) |
                   (uint32_t(block[i * 4 + 2]) << 8) | uint32_t(block[i * 4 + 3]);
        for (int i = 16; i < 64; i++)
        {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = s.h[0], b = s.h[1], c = s.h[2], d = s.h[3], e = s.h[4], f = s.h[5], g = s.h[6], h = s.h[7];
        for (int i = 0; i < 64; i++)
        {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = h + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        s.h[0] += a;
        s.h[1] += b;
        s.h[2] += c;
        s.h[3] += d;
        s.h[4] += e;
        s.h[5] += f;
        s.h[6] += g;
        s.h[7] += h;
    }

    static inline void stateToBytes(const Sha256State &s, uint8_t out[32])
    {
        for (int i = 0; i < 8; i++)
        {
            out[i * 4] = uint8_t(s.h[i] >> 24);
            out[i * 4 + 1] = uint8_t(s.h[i] >> 16);
            out[i * 4 + 2] = uint8_t(s.h[i] >> 8);
            out[i * 4 + 3] = uint8_t(s.h[i]);
        }
    }

    // SHA-256 De Un Buffer Cualquiera, Para Coinbase, Merkle Y El Selftest.
    static inline void sha256(const uint8_t *data, size_t len, uint8_t out[32])
    {
        Sha256State s = sha256Init();
        size_t off = 0;
        while (len - off >= 64)
        {
            sha256Compress(s, data + off);
            off += 64;
        }
        uint8_t tail[128];
        size_t rem = len - off;
        memcpy(tail, data + off, rem);
        tail[rem++] = 0x80;
        size_t total = (rem <= 56) ? 64 : 128;
        memset(tail + rem, 0, total - rem);
        uint64_t bits = uint64_t(len) * 8;
        for (int i = 0; i < 8; i++)
            tail[total - 1 - i] = uint8_t(bits >> (8 * i));
        sha256Compress(s, tail);
        if (total == 128)
            sha256Compress(s, tail + 64);
        stateToBytes(s, out);
    }

    static inline void sha256d(const uint8_t *data, size_t len, uint8_t out[32])
    {
        uint8_t tmp[32];
        sha256(data, len, tmp);
        sha256(tmp, 32, out);
    }

    // Precalculo Midstate Y Segundo Bloque: Por Nonce Solo Quedan 2 Compresiones.
    struct MinerJobCore
    {
        Sha256State midstate;
        uint8_t block2[64]; // Bytes 64..79 De La Cabecera + Padding SHA ( Len=640 Bits )
    };

    static inline MinerJobCore prepareHeader(const uint8_t header[80])
    {
        MinerJobCore j;
        j.midstate = sha256Init();
        sha256Compress(j.midstate, header);
        memset(j.block2, 0, 64);
        memcpy(j.block2, header + 64, 16);
        j.block2[16] = 0x80;
        j.block2[62] = 0x02; // 640 = 0x280
        j.block2[63] = 0x80;
        return j;
    }

    // Doble SHA-256 De La Cabecera Con El Nonce Dado ( Little-Endian En Los Bytes 76..79 ).
    static inline void hashHeaderNonce(const MinerJobCore &j, uint32_t nonce, uint8_t out[32])
    {
        uint8_t b2[64];
        memcpy(b2, j.block2, 64);
        b2[12] = uint8_t(nonce);
        b2[13] = uint8_t(nonce >> 8);
        b2[14] = uint8_t(nonce >> 16);
        b2[15] = uint8_t(nonce >> 24);
        Sha256State s = j.midstate;
        sha256Compress(s, b2);
        uint8_t first[32];
        stateToBytes(s, first);
        uint8_t pad[64] = {0};
        memcpy(pad, first, 32);
        pad[32] = 0x80;
        pad[62] = 0x01; // 256 = 0x100
        Sha256State s2 = sha256Init();
        sha256Compress(s2, pad);
        stateToBytes(s2, out);
    }

    // Dificultad Del Hash, Que Va Al Reves: Hash[31] Es El Byte Alto. Uso Los 64 Altos.
    static inline long double hashDifficulty(const uint8_t hash[32])
    {
        uint64_t top = 0;
        for (int i = 0; i < 8; i++)
            top = (top << 8) | hash[31 - i];
        if (top == 0)
            return 1e30L;
        const long double diff1top = (long double)0x00000000FFFF0000ULL;
        return diff1top / (long double)top;
    }

    static inline bool hashMeetsDifficulty(const uint8_t hash[32], double difficulty)
    {
        if (difficulty >= 1.0 && (hash[31] | hash[30] | hash[29] | hash[28]) != 0)
            return false;
        return hashDifficulty(hash) >= (long double)difficulty;
    }

    // Umbral Rapido Para El Bucle De Minado: Hay Share Si Top64(Hash) <= Umbral.
    static inline uint64_t difficultyThreshold(double difficulty)
    {
        if (difficulty <= 0)
            return ~0ULL;
        long double t = (long double)0x00000000FFFF0000ULL / (long double)difficulty;
        if (t >= (long double)~0ULL)
            return ~0ULL;
        return (uint64_t)t;
    }
    static inline uint64_t hashTop64(const uint8_t hash[32])
    {
        uint64_t top = 0;
        for (int i = 0; i < 8; i++)
            top = (top << 8) | hash[31 - i];
        return top;
    }

    // Bloque De Verdad O No: Comparo El Hash Entero Contra El Target
    // Que Sale Del nbits Del Job, Byte A Byte Y Sin Flotantes. El Hash
    // Va Al Reves ( Hash[31] Es El Byte Alto, Como En hashDifficulty )
    // Y El Target Lo Monto En Ese Mismo Orden. nbits Roto ( Signo,
    // Mantisa Cero O Target Que Se Sale De 256 Bits ) No Es Bloque.
    static inline bool hashMeetsNbits(const uint8_t hash[32], uint32_t nbits)
    {
        uint32_t exponent = nbits >> 24;
        uint32_t mantissa = nbits & 0x007fffffu;
        if (mantissa == 0 || (nbits & 0x00800000u) != 0)
            return false;
        if (exponent > 34 || (exponent == 34 && mantissa > 0xffu) ||
            (exponent == 33 && mantissa > 0xffffu))
            return false;
        uint8_t target[32] = {0};
        if (exponent >= 3)
        {
            // Target = Mantisa << ( 8 * ( Exponente - 3 ) )
            int shiftBytes = int(exponent) - 3;
            for (int i = 0; i < 3; i++)
            {
                int pos = shiftBytes + i;
                if (pos < 32)
                    target[pos] = uint8_t(mantissa >> (8 * i));
            }
        }
        else
        {
            uint32_t value = mantissa >> (8 * (3 - exponent));
            for (int i = 0; i < 3; i++)
                target[i] = uint8_t(value >> (8 * i));
        }
        for (int i = 31; i >= 0; i--)
        {
            if (hash[i] != target[i])
                return hash[i] < target[i];
        }
        return true; // Justo En El Target Tambien Vale
    }

    // La Dificultad De Red Que Dice El nbits, Solo Para No Dejarme Un
    // Bloque Fuera Del Escaneo Si La Pool Pide Mas Que La Red. La
    // Decision De Bloque Es La De Arriba, Exacta. 0 Si El nbits No Vale.
    static inline long double nbitsDifficulty(uint32_t nbits)
    {
        uint32_t exponent = nbits >> 24;
        uint32_t mantissa = nbits & 0x007fffffu;
        if (mantissa == 0 || (nbits & 0x00800000u) != 0 || exponent > 34)
            return 0;
        long double diff = (long double)0xffffu / (long double)mantissa;
        diff = ldexpl(diff, 8 * (29 - int(exponent)));
        if (!(diff > 0) || diff > 1e30L)
            return 1e30L;
        return diff;
    }
}