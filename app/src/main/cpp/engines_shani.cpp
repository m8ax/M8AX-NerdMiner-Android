// M8AX - Motor SHA-NI Por Hardware. Lleva /arch:AVX2 Desde El CMake Y Solo Lo
// Llamo Si CPUID Dice Que Hay SHA-NI. Entrelazo 8 Nonces Para Tapar La
// Latencia De rnds2: Con 4 La CPU Esperaba, Con 12 Ya Derrama De Mas.
#include "engines_internal.hpp"
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#include <immintrin.h>
#include <cstring>

namespace m8ax
{
    namespace detail
    {

        // Estado Como Lo Piden Las Instrucciones SHA: ABEF Y CDGH. Lo Calculo Una Vez.
        static void estadoShaNi(const uint32_t state[8], __m128i &abef, __m128i &cdgh)
        {
            __m128i s0 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(state));
            __m128i s1 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(state + 4));
            __m128i tmp = _mm_shuffle_epi32(s0, 0xB1);
            s1 = _mm_shuffle_epi32(s1, 0x1B);
            abef = _mm_alignr_epi8(tmp, s1, 8);
            cdgh = _mm_blend_epi16(s1, tmp, 0xF0);
        }

        struct ShaNiCtx
        {
            __m128i state0, state1;
            __m128i msg[4];

            void expande(int g)
            {
                int i = g & 3;
                __m128i next = _mm_sha256msg1_epu32(msg[i], msg[(i + 1) & 3]);
                next = _mm_add_epi32(next, _mm_alignr_epi8(msg[(i + 3) & 3],
                                                           msg[(i + 2) & 3], 4));
                msg[i] = _mm_sha256msg2_epu32(next, msg[(i + 3) & 3]);
            }
            // La K Del Grupo La Cargo Una Vez Para Los 4 Nonces Y La
            // Expansion Solo Hasta El Grupo 11: Sin Rama Por Grupo.
            void groupExpande(int g, __m128i k)
            {
                __m128i m = _mm_add_epi32(msg[g & 3], k);
                state1 = _mm_sha256rnds2_epu32(state1, state0, m);
                m = _mm_shuffle_epi32(m, 0x0E);
                state0 = _mm_sha256rnds2_epu32(state0, state1, m);
                expande(g);
            }
            void groupSinExpande(int g, __m128i k)
            {
                __m128i m = _mm_add_epi32(msg[g & 3], k);
                state1 = _mm_sha256rnds2_epu32(state1, state0, m);
                m = _mm_shuffle_epi32(m, 0x0E);
                state0 = _mm_sha256rnds2_epu32(state0, state1, m);
            }
            // Las Rondas 0 Y 1 Ya Vienen Hechas: El Nonce Es W3 Y No Entra Hasta La 3.
            void group0Resto()
            {
                __m128i m = _mm_add_epi32(
                    msg[0],
                    _mm_loadu_si128(reinterpret_cast<const __m128i *>(K256)));
                m = _mm_shuffle_epi32(m, 0x0E);
                state0 = _mm_sha256rnds2_epu32(state0, state1, m);
                expande(0);
            }
            void finish(__m128i abefSave, __m128i cdghSave, uint32_t state[8])
            {
                __m128i s0 = _mm_add_epi32(state0, abefSave);
                __m128i s1 = _mm_add_epi32(state1, cdghSave);
                __m128i tmp = _mm_shuffle_epi32(s0, 0x1B);
                s1 = _mm_shuffle_epi32(s1, 0xB1);
                __m128i out0 = _mm_alignr_epi8(s1, tmp, 8);
                __m128i out1 = _mm_blend_epi16(tmp, s1, 0xF0);
                _mm_storeu_si128(reinterpret_cast<__m128i *>(state), out1);     // ABCD
                _mm_storeu_si128(reinterpret_cast<__m128i *>(state + 4), out0); // EFGH
            }
        };

        static void storeHash(const uint32_t state[8], uint8_t out[32])
        {
            const __m128i mascara = _mm_setr_epi8(
                3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
            _mm_storeu_si128(reinterpret_cast<__m128i *>(out),
                             _mm_shuffle_epi8(
                                 _mm_loadu_si128(reinterpret_cast<const __m128i *>(state)),
                                 mascara));
            _mm_storeu_si128(reinterpret_cast<__m128i *>(out + 16),
                             _mm_shuffle_epi8(
                                 _mm_loadu_si128(reinterpret_cast<const __m128i *>(state + 4)),
                                 mascara));
        }

        // N Nonces Entrelazados. La Base Es Igual Menos El Nonce: La Cargo Una Vez
        // Y Meto Cada Nonce En Su Sitio.
        template <int N>
        static void hashShaNiN(const MinerJobCore &core, const uint32_t *nonces,
                               uint8_t out[][32])
        {
            uint32_t words[16];
            headerWords(core, words);
            __m128i baseMsg[4];
            for (int i = 0; i < 4; i++)
                baseMsg[i] = _mm_loadu_si128(reinterpret_cast<const __m128i *>(words + i * 4));
            __m128i abef, cdgh;
            estadoShaNi(core.midstate.h, abef, cdgh);
            // Rondas 0 Y 1 Una Vez Para Todo El Lote, No Dependen Del Nonce.
            __m128i mPre = _mm_add_epi32(
                baseMsg[0],
                _mm_loadu_si128(reinterpret_cast<const __m128i *>(K256)));
            __m128i cdghPre = _mm_sha256rnds2_epu32(cdgh, abef, mPre);
            ShaNiCtx ctx[N];
            for (int i = 0; i < N; i++)
            {
                ctx[i].state0 = abef;
                ctx[i].state1 = cdghPre;
                for (int j = 0; j < 4; j++)
                    ctx[i].msg[j] = baseMsg[j];
                ctx[i].msg[0] = _mm_insert_epi32(ctx[i].msg[0], int(bswap32(nonces[i])), 3);
            }
            for (int i = 0; i < N; i++)
                ctx[i].group0Resto();
            for (int g = 1; g < 12; g++)
            {
                __m128i k = _mm_loadu_si128(
                    reinterpret_cast<const __m128i *>(K256 + g * 4));
                for (int i = 0; i < N; i++)
                    ctx[i].groupExpande(g, k);
            }
            for (int g = 12; g < 16; g++)
            {
                __m128i k = _mm_loadu_si128(
                    reinterpret_cast<const __m128i *>(K256 + g * 4));
                for (int i = 0; i < N; i++)
                    ctx[i].groupSinExpande(g, k);
            }
            uint32_t state[N][8];
            Sha256State init = sha256Init();
            __m128i abef2, cdgh2;
            estadoShaNi(init.h, abef2, cdgh2);
            for (int i = 0; i < N; i++)
            {
                ctx[i].finish(abef, cdgh, state[i]);
                ctx[i].state0 = abef2;
                ctx[i].state1 = cdgh2;
                ctx[i].msg[0] = _mm_loadu_si128(reinterpret_cast<const __m128i *>(state[i]));
                ctx[i].msg[1] = _mm_loadu_si128(reinterpret_cast<const __m128i *>(state[i] + 4));
                ctx[i].msg[2] = _mm_set_epi32(0, 0, 0, int(0x80000000u));
                ctx[i].msg[3] = _mm_set_epi32(256, 0, 0, 0);
            }
            for (int g = 0; g < 12; g++)
            {
                __m128i k = _mm_loadu_si128(
                    reinterpret_cast<const __m128i *>(K256 + g * 4));
                for (int i = 0; i < N; i++)
                    ctx[i].groupExpande(g, k);
            }
            for (int g = 12; g < 16; g++)
            {
                __m128i k = _mm_loadu_si128(
                    reinterpret_cast<const __m128i *>(K256 + g * 4));
                for (int i = 0; i < N; i++)
                    ctx[i].groupSinExpande(g, k);
            }
            for (int i = 0; i < N; i++)
            {
                ctx[i].finish(abef2, cdgh2, state[i]);
                storeHash(state[i], out[i]);
            }
        }

        void hashShaNi(const MinerJobCore &core, uint32_t nonce, uint8_t out[32])
        {
            uint8_t tmp[1][32];
            hashShaNiN<1>(core, &nonce, tmp);
            memcpy(out, tmp[0], 32);
        }

        void hashShaNi2(const MinerJobCore &core, const uint32_t *nonces,
                        uint8_t out[][32])
        {
            hashShaNiN<2>(core, nonces, out);
        }

        void hashShaNi8(const MinerJobCore &core, const uint32_t *nonces,
                        uint8_t out[][32])
        {
            hashShaNiN<8>(core, nonces, out);
        }
        void hashShaNi4(const MinerJobCore &core, const uint32_t *nonces,
                        uint8_t out[][32])
        {
            hashShaNiN<4>(core, nonces, out);
        }

        // Escaneo SHA-NI: La Preparacion Se Comparte Entre Grupos De 4 Y
        // En El Ultimo Grupo, Tras El Primer rnds2 ( Rondas 60-61 ), El
        // Carril 0 De state1 Es La e De La Ronda 60: La Palabra Alta Del
        // Hash Es Inicial[7] + Eso. Si No Pasa, Ni Segundo rnds2 Ni Volcado.
        int scanShaNi(const MinerJobCore &core, const uint32_t *nonces, int count,
                      uint64_t threshold, int *candIdx, uint8_t candHash[][32])
        {
            uint32_t words[16];
            headerWords(core, words);
            __m128i baseMsg[4];
            for (int i = 0; i < 4; i++)
                baseMsg[i] = _mm_loadu_si128(reinterpret_cast<const __m128i *>(words + i * 4));
            __m128i abef, cdgh;
            estadoShaNi(core.midstate.h, abef, cdgh);
            __m128i mPre = _mm_add_epi32(
                baseMsg[0],
                _mm_loadu_si128(reinterpret_cast<const __m128i *>(K256)));
            __m128i cdghPre = _mm_sha256rnds2_epu32(cdgh, abef, mPre);
            Sha256State init = sha256Init();
            __m128i abef2, cdgh2;
            estadoShaNi(init.h, abef2, cdgh2);
            uint32_t mascara = mascaraAlta(threshold);
            int n = 0, base = 0;
            for (; base + 8 <= count; base += 8)
            {
                ShaNiCtx ctx[8];
                for (int i = 0; i < 8; i++)
                {
                    ctx[i].state0 = abef;
                    ctx[i].state1 = cdghPre;
                    for (int j = 0; j < 4; j++)
                        ctx[i].msg[j] = baseMsg[j];
                    ctx[i].msg[0] = _mm_insert_epi32(ctx[i].msg[0],
                                                     int(bswap32(nonces[base + i])), 3);
                }
                for (int i = 0; i < 8; i++)
                    ctx[i].group0Resto();
                for (int g = 1; g < 12; g++)
                {
                    __m128i k = _mm_loadu_si128(
                        reinterpret_cast<const __m128i *>(K256 + g * 4));
                    for (int i = 0; i < 8; i++)
                        ctx[i].groupExpande(g, k);
                }
                for (int g = 12; g < 16; g++)
                {
                    __m128i k = _mm_loadu_si128(
                        reinterpret_cast<const __m128i *>(K256 + g * 4));
                    for (int i = 0; i < 8; i++)
                        ctx[i].groupSinExpande(g, k);
                }
                uint32_t state[8][8];
                for (int i = 0; i < 8; i++)
                {
                    ctx[i].finish(abef, cdgh, state[i]);
                    ctx[i].state0 = abef2;
                    ctx[i].state1 = cdgh2;
                    ctx[i].msg[0] = _mm_loadu_si128(reinterpret_cast<const __m128i *>(state[i]));
                    ctx[i].msg[1] = _mm_loadu_si128(reinterpret_cast<const __m128i *>(state[i] + 4));
                    ctx[i].msg[2] = _mm_set_epi32(0, 0, 0, int(0x80000000u));
                    ctx[i].msg[3] = _mm_set_epi32(256, 0, 0, 0);
                }
                for (int g = 0; g < 12; g++)
                {
                    __m128i k = _mm_loadu_si128(
                        reinterpret_cast<const __m128i *>(K256 + g * 4));
                    for (int i = 0; i < 8; i++)
                        ctx[i].groupExpande(g, k);
                }
                for (int g = 12; g < 15; g++)
                {
                    __m128i k = _mm_loadu_si128(
                        reinterpret_cast<const __m128i *>(K256 + g * 4));
                    for (int i = 0; i < 8; i++)
                        ctx[i].groupSinExpande(g, k);
                }
                __m128i m15[8];
                bool pasa[8];
                for (int i = 0; i < 8; i++)
                {
                    m15[i] = _mm_add_epi32(
                        ctx[i].msg[3],
                        _mm_loadu_si128(reinterpret_cast<const __m128i *>(K256 + 60)));
                    ctx[i].state1 = _mm_sha256rnds2_epu32(ctx[i].state1, ctx[i].state0, m15[i]);
                    uint32_t e60 = uint32_t(_mm_cvtsi128_si32(ctx[i].state1));
                    pasa[i] = mascara == 0 || ((init.h[7] + e60) & mascara) == 0;
                }
                for (int i = 0; i < 8; i++)
                {
                    if (!pasa[i])
                        continue;
                    __m128i m = _mm_shuffle_epi32(m15[i], 0x0E);
                    ctx[i].state0 = _mm_sha256rnds2_epu32(ctx[i].state0, ctx[i].state1, m);
                    ctx[i].finish(abef2, cdgh2, state[i]);
                    uint8_t out[32];
                    storeHash(state[i], out);
                    if (hashTop64(out) <= threshold)
                    {
                        candIdx[n] = base + i;
                        memcpy(candHash[n], out, 32);
                        n++;
                    }
                }
            }
            if (base < count)
            {
                int m = scanScalar(core, nonces + base, count - base, threshold,
                                   candIdx + n, candHash + n);
                for (int j = 0; j < m; j++)
                    candIdx[n + j] += base;
                n += m;
            }
            return n;
        }
    }
}
#endif