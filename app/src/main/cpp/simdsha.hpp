// M8AX - SHA-256 SIMD ( SSE2 x4 / AVX2 x8 ) Con Intrinsecos. Entrelazo Dos
// Bloques: Con Uno Solo Cada Ronda Espera A La Anterior Y La CPU Se Queda
// Mirando. Con Dos, Mientras Uno Espera El Otro Avanza.
#pragma once
#include "engines_internal.hpp"
#include <immintrin.h>

namespace m8ax
{
    namespace detail
    {

        static inline __m128i vadd(__m128i a, __m128i b) { return _mm_add_epi32(a, b); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        static inline __m256i vadd(__m256i a, __m256i b) { return _mm256_add_epi32(a, b); }
#endif
        static inline __m128i vand(__m128i a, __m128i b) { return _mm_and_si128(a, b); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        static inline __m256i vand(__m256i a, __m256i b) { return _mm256_and_si256(a, b); }
#endif
        static inline __m128i vor(__m128i a, __m128i b) { return _mm_or_si128(a, b); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        static inline __m256i vor(__m256i a, __m256i b) { return _mm256_or_si256(a, b); }
#endif
        static inline __m128i vxor(__m128i a, __m128i b) { return _mm_xor_si128(a, b); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        static inline __m256i vxor(__m256i a, __m256i b) { return _mm256_xor_si256(a, b); }
#endif
        static inline __m128i vandnot(__m128i a, __m128i b) { return _mm_andnot_si128(a, b); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        static inline __m256i vandnot(__m256i a, __m256i b) { return _mm256_andnot_si256(a, b); }
#endif
        template <int N>
        static inline __m128i vsrli(__m128i a) { return _mm_srli_epi32(a, N); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        template <int N>
        static inline __m256i vsrli(__m256i a) { return _mm256_srli_epi32(a, N); }
#endif
        template <int N>
        static inline __m128i vslli(__m128i a) { return _mm_slli_epi32(a, N); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        template <int N>
        static inline __m256i vslli(__m256i a) { return _mm256_slli_epi32(a, N); }
#endif
        // Sin Puntero A Funcion: Con Puntero No Se Plegaba La Constante K.
        template <typename V>
        static inline V difunde(uint32_t x);
        template <>
        inline __m128i difunde<__m128i>(uint32_t x) { return _mm_set1_epi32(int(x)); }
#if defined(__AVX2__) || defined(M8AX_SIMD256)
        template <>
        inline __m256i difunde<__m256i>(uint32_t x) { return _mm256_set1_epi32(int(x)); }
#endif

        template <typename V>
        static inline V vrotr(V x) = delete;
#define M8AX_ROTR(N)                               \
    template <typename V>                          \
    static inline V rotr##N(V x)                   \
    {                                              \
        return vor(vsrli<N>(x), vslli<32 - N>(x)); \
    }
        M8AX_ROTR(2)
        M8AX_ROTR(6)
        M8AX_ROTR(7)
        M8AX_ROTR(11)
        M8AX_ROTR(13)
        M8AX_ROTR(17)
        M8AX_ROTR(18)
        M8AX_ROTR(19)
        M8AX_ROTR(22) M8AX_ROTR(25)
#undef M8AX_ROTR

            // Las 16 Palabras En Anillo: Cada Una Pisa La De Hace 16 Rondas.
            // El Estado Inicial No Lo Guardo En El Flujo: Eran 8 Registros
            // Mas Por Flujo Y Derramaba. Se Lo Paso Al Terminar.
            template <typename V>
            struct FlujoSimd
        {
            V a, b, c, d, e, f, g, h;
            V w[16];
            void arranca(const V estado[8], const V palabras[16])
            {
                a = estado[0];
                b = estado[1];
                c = estado[2];
                d = estado[3];
                e = estado[4];
                f = estado[5];
                g = estado[6];
                h = estado[7];
                for (int i = 0; i < 16; i++)
                    w[i] = palabras[i];
            }
            // K[i] + W[i] Fuera De La Ronda, Que No Espere Por La Constante.
            // Dos Versiones Y Bucles Partidos En La 16: Sin Rama Por Ronda,
            // Que Eso En Mi i5 Se Notaba. Las Instrucciones, Las Mismas.
            V kw(int i) { return vadd(w[i & 15], difunde<V>(K256[i])); }
            V kwSchedule(int i)
            {
                V w15 = w[(i + 1) & 15];
                V w2 = w[(i - 2) & 15];
                V s0 = vxor(vxor(rotr7(w15), rotr18(w15)), vsrli<3>(w15));
                V s1 = vxor(vxor(rotr17(w2), rotr19(w2)), vsrli<10>(w2));
                w[i & 15] = vadd(vadd(w[i & 15], s0), vadd(w[(i - 7) & 15], s1));
                return vadd(w[i & 15], difunde<V>(K256[i]));
            }
            void ronda(V kw)
            {
                V S1 = vxor(vxor(rotr6(e), rotr11(e)), rotr25(e));
                // Ch Y Maj Con Menos Operaciones Que La Formula Del Libro.
                V ch = vxor(g, vand(e, vxor(f, g)));
                V t1 = vadd(vadd(h, S1), vadd(ch, kw));
                V S0 = vxor(vxor(rotr2(a), rotr13(a)), rotr22(a));
                V mj = vxor(vand(a, b), vand(c, vxor(a, b)));
                V t2 = vadd(S0, mj);
                h = g;
                g = f;
                f = e;
                e = vadd(d, t1);
                d = c;
                c = b;
                b = a;
                a = vadd(t1, t2);
            }
            void termina(V estado[8], const V inicial[8])
            {
                estado[0] = vadd(inicial[0], a);
                estado[1] = vadd(inicial[1], b);
                estado[2] = vadd(inicial[2], c);
                estado[3] = vadd(inicial[3], d);
                estado[4] = vadd(inicial[4], e);
                estado[5] = vadd(inicial[5], f);
                estado[6] = vadd(inicial[6], g);
                estado[7] = vadd(inicial[7], h);
            }
        };

        template <typename V>
        static inline void compressSimd(V state[8], const V wordsIn[16])
        {
            FlujoSimd<V> flujo;
            flujo.arranca(state, wordsIn);
            for (int i = 0; i < 16; i++)
                flujo.ronda(flujo.kw(i));
            for (int i = 16; i < 64; i++)
                flujo.ronda(flujo.kwSchedule(i));
            flujo.termina(state, state);
        }

        template <typename V>
        static inline void compressSimd2(V stateA[8], const V wordsA[16],
                                         V stateB[8], const V wordsB[16])
        {
            FlujoSimd<V> flujoA, flujoB;
            flujoA.arranca(stateA, wordsA);
            flujoB.arranca(stateB, wordsB);
            for (int i = 0; i < 16; i++)
            {
                V kwA = flujoA.kw(i);
                V kwB = flujoB.kw(i);
                flujoA.ronda(kwA);
                flujoB.ronda(kwB);
            }
            for (int i = 16; i < 64; i++)
            {
                V kwA = flujoA.kwSchedule(i);
                V kwB = flujoB.kwSchedule(i);
                flujoA.ronda(kwA);
                flujoB.ronda(kwB);
            }
            flujoA.termina(stateA, stateA);
            flujoB.termina(stateB, stateB);
        }

        // Identica Hasta La Ronda 3, Donde Entra El Nonce ( W3 ): Las 3 Primeras
        // Se Hacen Una Vez Y Se Copia El Flujo Cambiando Solo W3.
        template <typename V>
        static inline void compressSimd2Primera(V stateA[8], const V wordsA[16],
                                                V stateB[8], const V wordsB[16])
        {
            FlujoSimd<V> flujoA, flujoB;
            flujoA.arranca(stateA, wordsA);
            for (int i = 0; i < 3; i++)
                flujoA.ronda(flujoA.kw(i));
            flujoB = flujoA;
            flujoB.w[3] = wordsB[3];
            for (int i = 3; i < 16; i++)
            {
                V kwA = flujoA.kw(i);
                V kwB = flujoB.kw(i);
                flujoA.ronda(kwA);
                flujoB.ronda(kwB);
            }
            for (int i = 16; i < 64; i++)
            {
                V kwA = flujoA.kwSchedule(i);
                V kwB = flujoB.kwSchedule(i);
                flujoA.ronda(kwA);
                flujoB.ronda(kwB);
            }
            flujoA.termina(stateA, stateA);
            flujoB.termina(stateB, stateB);
        }

        template <typename V, int LANES>
        static inline void vuelcaCarriles(const V state[8], uint8_t out[][32])
        {
            alignas(32) uint32_t lanes[8][8];
            for (int i = 0; i < 8; i++)
            {
                if constexpr (LANES == 4)
                    _mm_store_si128(reinterpret_cast<__m128i *>(lanes[i]), state[i]);
                else
                    _mm256_store_si256(reinterpret_cast<__m256i *>(lanes[i]), state[i]);
            }
            for (int lane = 0; lane < LANES; lane++)
                for (int i = 0; i < 8; i++)
                {
                    uint32_t v = lanes[i][lane];
                    out[lane][i * 4] = uint8_t(v >> 24);
                    out[lane][i * 4 + 1] = uint8_t(v >> 16);
                    out[lane][i * 4 + 2] = uint8_t(v >> 8);
                    out[lane][i * 4 + 3] = uint8_t(v);
                }
        }

        template <typename V, int LANES>
        static inline void preparaBloque(const MinerJobCore &core,
                                         V state[8], V words[16])
        {
            uint32_t hw[16];
            headerWords(core, hw);
            for (int i = 0; i < 8; i++)
                state[i] = difunde<V>(core.midstate.h[i]);
            for (int i = 0; i < 16; i++)
                words[i] = difunde<V>(hw[i]);
        }

        template <typename V, int LANES>
        static inline void preparaSegundo(const V state[8], V state2[8], V words2[16])
        {
            Sha256State init = sha256Init();
            for (int i = 0; i < 8; i++)
            {
                state2[i] = difunde<V>(init.h[i]);
                words2[i] = state[i];
            }
            words2[8] = difunde<V>(0x80000000u);
            for (int i = 9; i < 15; i++)
                words2[i] = difunde<V>(0u);
            words2[15] = difunde<V>(256u);
        }

        template <typename V, int LANES>
        static inline void hashSimd(const MinerJobCore &core, const uint32_t *nonces,
                                    uint8_t out[][32],
                                    V (*nonceVec)(const uint32_t *))
        {
            V state[8], words[16], state2[8], words2[16];
            preparaBloque<V, LANES>(core, state, words);
            words[3] = nonceVec(nonces);
            compressSimd<V>(state, words);
            preparaSegundo<V, LANES>(state, state2, words2);
            compressSimd<V>(state2, words2);
            vuelcaCarriles<V, LANES>(state2, out);
        }

        template <typename V, int LANES>
        static inline void hashSimd2(const MinerJobCore &core, const uint32_t *nonces,
                                     uint8_t out[][32],
                                     V (*nonceVec)(const uint32_t *))
        {
            V stateA[8], wordsA[16], stateB[8], wordsB[16];
            preparaBloque<V, LANES>(core, stateA, wordsA);
            for (int i = 0; i < 8; i++)
                stateB[i] = stateA[i];
            for (int i = 0; i < 16; i++)
                wordsB[i] = wordsA[i];
            wordsA[3] = nonceVec(nonces);
            wordsB[3] = nonceVec(nonces + LANES);
            compressSimd2Primera<V>(stateA, wordsA, stateB, wordsB);
            V state2A[8], words2A[16], state2B[8], words2B[16];
            preparaSegundo<V, LANES>(stateA, state2A, words2A);
            preparaSegundo<V, LANES>(stateB, state2B, words2B);
            compressSimd2<V>(state2A, words2A, state2B, words2B);
            vuelcaCarriles<V, LANES>(state2A, out);
            vuelcaCarriles<V, LANES>(state2B, out + LANES);
        }

        // Escaneo: Segunda Compresion Hasta La Ronda 60, Ahi La Palabra
        // Alta Del Hash Ya Es Inicial[7] + e. Si Ningun Carril Tiene Los
        // Bytes Altos A Cero, Las Rondas 61-63 Y El Volcado Sobran. El
        // Motor Es El De Siempre, Sin Schedule Especializado: Aquello
        // En Mi i5 Bajaba El Hashrate En Vez De Subirlo.
        template <typename V, int LANES>
        static inline bool puedePasar(const FlujoSimd<V> &f, uint32_t mascara)
        {
            if (mascara == 0)
                return true;
            // Sin Guardar Carriles Ni Recorrerlos: Comparo A Cero Y
            // Miro La Mascara De Signos De Una Vez.
            V alta = vand(vadd(f.e, difunde<V>(0x5be0cd19u)),
                          difunde<V>(mascara));
            if constexpr (LANES == 4)
                return _mm_movemask_ps(_mm_castsi128_ps(
                           _mm_cmpeq_epi32(alta, _mm_setzero_si128()))) != 0;
            else
                return _mm256_movemask_ps(_mm256_castsi256_ps(
                           _mm256_cmpeq_epi32(alta,
                                              _mm256_setzero_si256()))) != 0;
        }

        template <typename V, int LANES>
        static inline int recoge(const V state2[8], int base,
                                 uint64_t threshold, int *candIdx,
                                 uint8_t candHash[][32], int n)
        {
            uint8_t out[8][32];
            vuelcaCarriles<V, LANES>(state2, out);
            for (int i = 0; i < LANES; i++)
                if (hashTop64(out[i]) <= threshold)
                {
                    candIdx[n] = base + i;
                    for (int j = 0; j < 32; j++)
                        candHash[n][j] = out[i][j];
                    n++;
                }
            return n;
        }

        // Un Grupo De 2*LANES Con La Preparacion Ya Hecha ( Se Comparte
        // Entre Grupos Del Mismo Lote ).
        template <typename V, int LANES>
        static inline int scanSimd2(const V stateBase[8], const V wordsBase[16],
                                    const uint32_t *nonces, int base,
                                    uint64_t threshold, int *candIdx,
                                    uint8_t candHash[][32], int n,
                                    V (*nonceVec)(const uint32_t *))
        {
            V stateA[8], wordsA[16], stateB[8], wordsB[16];
            for (int i = 0; i < 8; i++)
                stateA[i] = stateB[i] = stateBase[i];
            for (int i = 0; i < 16; i++)
                wordsA[i] = wordsB[i] = wordsBase[i];
            wordsA[3] = nonceVec(nonces);
            wordsB[3] = nonceVec(nonces + LANES);
            compressSimd2Primera<V>(stateA, wordsA, stateB, wordsB);
            V state2A[8], words2A[16], state2B[8], words2B[16];
            preparaSegundo<V, LANES>(stateA, state2A, words2A);
            preparaSegundo<V, LANES>(stateB, state2B, words2B);
            FlujoSimd<V> flujoA, flujoB;
            flujoA.arranca(state2A, words2A);
            flujoB.arranca(state2B, words2B);
            for (int i = 0; i < 16; i++)
            {
                V kwA = flujoA.kw(i);
                V kwB = flujoB.kw(i);
                flujoA.ronda(kwA);
                flujoB.ronda(kwB);
            }
            for (int i = 16; i <= 60; i++)
            {
                V kwA = flujoA.kwSchedule(i);
                V kwB = flujoB.kwSchedule(i);
                flujoA.ronda(kwA);
                flujoB.ronda(kwB);
            }
            uint32_t mascara = mascaraAlta(threshold);
            bool pasaA = puedePasar<V, LANES>(flujoA, mascara);
            bool pasaB = puedePasar<V, LANES>(flujoB, mascara);
            if (pasaA && pasaB)
            {
                for (int i = 61; i < 64; i++)
                {
                    V kwA = flujoA.kwSchedule(i);
                    V kwB = flujoB.kwSchedule(i);
                    flujoA.ronda(kwA);
                    flujoB.ronda(kwB);
                }
            }
            else if (pasaA)
            {
                for (int i = 61; i < 64; i++)
                    flujoA.ronda(flujoA.kwSchedule(i));
            }
            else if (pasaB)
            {
                for (int i = 61; i < 64; i++)
                    flujoB.ronda(flujoB.kwSchedule(i));
            }
            if (pasaA)
            {
                flujoA.termina(state2A, state2A);
                n = recoge<V, LANES>(state2A, base, threshold, candIdx, candHash, n);
            }
            if (pasaB)
            {
                flujoB.termina(state2B, state2B);
                n = recoge<V, LANES>(state2B, base + LANES, threshold,
                                     candIdx, candHash, n);
            }
            return n;
        }

        template <typename V, int LANES>
        static inline int scanSimd1(const V stateBase[8], const V wordsBase[16],
                                    const uint32_t *nonces, int base,
                                    uint64_t threshold, int *candIdx,
                                    uint8_t candHash[][32], int n,
                                    V (*nonceVec)(const uint32_t *))
        {
            V state[8], words[16];
            for (int i = 0; i < 8; i++)
                state[i] = stateBase[i];
            for (int i = 0; i < 16; i++)
                words[i] = wordsBase[i];
            words[3] = nonceVec(nonces);
            compressSimd<V>(state, words);
            V state2[8], words2[16];
            preparaSegundo<V, LANES>(state, state2, words2);
            FlujoSimd<V> flujo;
            flujo.arranca(state2, words2);
            for (int i = 0; i < 16; i++)
                flujo.ronda(flujo.kw(i));
            for (int i = 16; i <= 60; i++)
                flujo.ronda(flujo.kwSchedule(i));
            if (!puedePasar<V, LANES>(flujo, mascaraAlta(threshold)))
                return n;
            for (int i = 61; i < 64; i++)
                flujo.ronda(flujo.kwSchedule(i));
            flujo.termina(state2, state2);
            return recoge<V, LANES>(state2, base, threshold, candIdx, candHash, n);
        }
    }
}