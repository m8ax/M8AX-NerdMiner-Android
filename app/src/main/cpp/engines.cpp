// M8AX - Motores SHA-256 x86 Con Intrinsecos, Sin Asm Inline. Asi Compila En
// Visual Studio En 64 Y 32 Bits, Atom N270 Incluido.
#include "engines.hpp"
#include "engines_internal.hpp"
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#include "simdsha.hpp"
#elif defined(__aarch64__)
#include "simdsha_neon.hpp"
#include <arm_neon.h>
#endif
#include <algorithm>
#include <cstring>
#include <mutex>
#if defined(__aarch64__) && defined(__ANDROID__)
#include <sys/auxv.h>
#ifndef HWCAP_SHA2
#define HWCAP_SHA2 (1 << 6)
#endif
#endif

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#define M8AX_X86 1
#include <immintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#else
#define M8AX_X86 0
#endif

namespace m8ax
{

    CpuShaFeatures detectCpuShaFeatures()
    {
        CpuShaFeatures f;
#if defined(__aarch64__)
        f.sse2 = true; // En ARM Ese Hueco Es NEON x4, Que Va Siempre En AArch64
#if defined(__ANDROID__)
        // Y El Hueco SHA-NI Es El SHA2 Por Hardware De ARM, Si El
        // Kernel Dice Que El Movil Lo Tiene. Sin Eso, NEON Y Ya.
        f.shaNi = (getauxval(AT_HWCAP) & HWCAP_SHA2) != 0;
#endif
#endif
#if M8AX_X86
        unsigned a = 0, b = 0, c = 0, d = 0;
#if defined(_MSC_VER)
        int regs[4];
        __cpuid(regs, 0);
        unsigned maxLeaf = unsigned(regs[0]);
        if (maxLeaf >= 1)
        {
            __cpuidex(regs, 1, 0);
            c = unsigned(regs[2]);
            d = unsigned(regs[3]);
        }
#else
        unsigned maxLeaf = __get_cpuid_max(0, nullptr);
        if (maxLeaf >= 1)
            __cpuid_count(1, 0, a, b, c, d);
#endif
        f.sse2 = (d & (1u << 26)) != 0;
        bool osxsave = (c & (1u << 27)) != 0;
        bool avx = (c & (1u << 28)) != 0;
        bool ssse3 = (c & (1u << 9)) != 0;
        bool sse41 = (c & (1u << 19)) != 0;
        bool osAvx = false;
        if (osxsave)
        {
#if defined(_MSC_VER)
            unsigned long long xcr0 = _xgetbv(0);
#else
            unsigned xlo = 0, xhi = 0;
            __asm__ volatile("xgetbv" : "=a"(xlo), "=d"(xhi) : "c"(0));
            unsigned long long xcr0 = xlo | (unsigned long long)(xhi) << 32;
#endif
            osAvx = (xcr0 & 0x6) == 0x6; // XMM E YMM Guardados Por El SO
        }
        if (maxLeaf >= 7)
        {
            unsigned a7 = 0, b7 = 0, c7 = 0, d7 = 0;
#if defined(_MSC_VER)
            int r7[4];
            __cpuidex(r7, 7, 0);
            b7 = unsigned(r7[1]);
            (void)a7;
            (void)c7;
            (void)d7;
#else
            __cpuid_count(7, 0, a7, b7, c7, d7);
#endif
            f.avx2 = avx && osAvx && ((b7 & (1u << 5)) != 0);
            f.shaNi = ssse3 && sse41 && ((b7 & (1u << 29)) != 0);
        }
#endif
        return f;
    }

    bool shaEngineAvailable(ShaEngine e, const CpuShaFeatures &cpu)
    {
        switch (e)
        {
        case ShaEngine::Scalar:
            return true;
        case ShaEngine::Sse2x4:
            return cpu.sse2;
        case ShaEngine::Avx2x8:
            return cpu.avx2;
        case ShaEngine::ShaNi:
            return cpu.shaNi;
        }
        return true;
    }

    ShaEngine selectShaEngine(const std::string &preference, const CpuShaFeatures &cpu)
    {
        std::string p = preference;
        std::transform(p.begin(), p.end(), p.begin(),
                       [](unsigned char ch)
                       { return char(std::tolower(ch)); });
        ShaEngine want = ShaEngine::ShaNi;
        if (p == "escalar" || p == "scalar")
            want = ShaEngine::Scalar;
        else if (p == "sse2")
            want = ShaEngine::Sse2x4;
        else if (p == "avx2")
            want = ShaEngine::Avx2x8;
        else if (p == "shani" || p == "sha-ni" || p == "sha_ni" || p == "sha2")
            want = ShaEngine::ShaNi;
        // Si Lo Pedido No Esta En La CPU, Bajo Al Siguiente Que Si Este. Auto Pide El Maximo.
        const ShaEngine order[] = {ShaEngine::ShaNi, ShaEngine::Avx2x8,
                                   ShaEngine::Sse2x4, ShaEngine::Scalar};
        bool reached = false;
        for (ShaEngine e : order)
        {
            if (e == want)
                reached = true;
            if (reached && shaEngineAvailable(e, cpu))
                return e;
        }
        return ShaEngine::Scalar;
    }
    ShaEngine selectShaEngine(const std::string &preference)
    {
        return selectShaEngine(preference, detectCpuShaFeatures());
    }

    const char *shaEngineName(ShaEngine e)
    {
        switch (e)
        {
        case ShaEngine::ShaNi:
#if defined(__aarch64__)
            return "SHA2";
#else
            return "SHA-NI";
#endif
        case ShaEngine::Avx2x8:
            return "AVX2 x8";
        case ShaEngine::Sse2x4:
#if defined(__aarch64__)
            return "NEON x4";
#else
            return "SSE2 x4";
#endif
        case ShaEngine::Scalar:
            return "escalar";
        }
        return "escalar";
    }
    int shaEngineLanes(ShaEngine e)
    {
        switch (e)
        {
        case ShaEngine::Avx2x8:
            return 8;
        case ShaEngine::Sse2x4:
            return 4;
        default:
            return 1;
        }
    }

#if M8AX_X86
    namespace detail
    {
        static __m128i nonceVec4(const uint32_t *n)
        {
            return _mm_set_epi32(int(bswap32(n[3])), int(bswap32(n[2])),
                                 int(bswap32(n[1])), int(bswap32(n[0])));
        }
        void hashSse2x4(const MinerJobCore &core, const uint32_t *nonces,
                        uint8_t out[][32])
        {
            hashSimd<__m128i, 4>(core, nonces, out, &nonceVec4);
        }
        // Dos Bloques SSE2 Entrelazados: Sin Esto El Core 2 Duo Iba A 2,5 MH/s Y Otros A 5.
        void hashSse2x8(const MinerJobCore &core, const uint32_t *nonces,
                        uint8_t out[][32])
        {
            hashSimd2<__m128i, 4>(core, nonces, out, &nonceVec4);
        }
        int scanSse2(const MinerJobCore &core, const uint32_t *nonces, int count,
                     uint64_t threshold, int *candIdx, uint8_t candHash[][32])
        {
            __m128i state[8], words[16];
            preparaBloque<__m128i, 4>(core, state, words);
            int n = 0, i = 0;
            for (; i + 8 <= count; i += 8)
                n = scanSimd2<__m128i, 4>(state, words, nonces + i, i, threshold,
                                          candIdx, candHash, n, &nonceVec4);
            for (; i + 4 <= count; i += 4)
                n = scanSimd1<__m128i, 4>(state, words, nonces + i, i, threshold,
                                          candIdx, candHash, n, &nonceVec4);
            if (i < count)
            {
                int m = scanScalar(core, nonces + i, count - i, threshold,
                                   candIdx + n, candHash + n);
                for (int j = 0; j < m; j++)
                    candIdx[n + j] += i;
                n += m;
            }
            return n;
        }

    }
#endif


#if defined(__aarch64__)
    namespace detail
    {
        static uint32x4_t nonceVec4(const uint32_t *n)
        {
            uint32_t v[4] = {bswap32(n[0]), bswap32(n[1]), bswap32(n[2]), bswap32(n[3])};
            return vld1q_u32(v);
        }
        void hashNeonx8(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32])
        {
            hashSimd2<uint32x4_t, 4>(core, nonces, out, &nonceVec4);
        }
        void hashNeonx4(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32])
        {
            hashSimd<uint32x4_t, 4>(core, nonces, out, &nonceVec4);
        }
        int scanNeon(const MinerJobCore &core, const uint32_t *nonces, int count,
                     uint64_t threshold, int *candIdx, uint8_t candHash[][32])
        {
            uint32x4_t state[8], words[16];
            preparaBloque<uint32x4_t, 4>(core, state, words);
            int n = 0, i = 0;
            for (; i + 8 <= count; i += 8)
                n = scanSimd2<uint32x4_t, 4>(state, words, nonces + i, i, threshold, candIdx, candHash, n, &nonceVec4);
            for (; i + 4 <= count; i += 4)
                n = scanSimd1<uint32x4_t, 4>(state, words, nonces + i, i, threshold, candIdx, candHash, n, &nonceVec4);
            if (i < count)
            {
                int m = scanScalar(core, nonces + i, count - i, threshold, candIdx + n, candHash + n);
                for (int j = 0; j < m; j++) candIdx[n + j] += i;
                n += m;
            }
            return n;
        }

        // SHA2 Por Hardware De ARM: Una Instruccion Hace 4 Rondas.
        // Entrelazo 4 Nonces, Que Con Uno Solo La Instruccion Espera
        // A La Anterior Y El Nucleo Grande Se Queda Mirando. Solo Se
        // Llama Si El Kernel Dice Que Hay SHA2, Y Antes De Usarlo Lo
        // Compruebo Contra El Escalar Con El Bloque Genesis: Si Algo
        // No Cuadra, NEON Como Siempre Y A Minar Igual.
        struct FlujoSha2
        {
            uint32x4_t s0, s1, m[4];
        };
#define M8AX_SHA2 __attribute__((target("+sha2")))
        M8AX_SHA2 __attribute__((always_inline)) static inline void
        grupoSha2(FlujoSha2 f[4], int i)
        {
            uint32x4_t k = vld1q_u32(K256 + 4 * i);
            uint32x4_t wk[4];
            for (int s = 0; s < 4; s++)
                wk[s] = vaddq_u32(f[s].m[i & 3], k);
            if (i < 12)
                for (int s = 0; s < 4; s++)
                    f[s].m[i & 3] =
                        vsha256su0q_u32(f[s].m[i & 3], f[s].m[(i + 1) & 3]);
            for (int s = 0; s < 4; s++)
            {
                uint32x4_t tmp = f[s].s0;
                f[s].s0 = vsha256hq_u32(f[s].s0, f[s].s1, wk[s]);
                f[s].s1 = vsha256h2q_u32(f[s].s1, tmp, wk[s]);
            }
            if (i < 12)
                for (int s = 0; s < 4; s++)
                    f[s].m[i & 3] = vsha256su1q_u32(
                        f[s].m[i & 3], f[s].m[(i + 2) & 3], f[s].m[(i + 3) & 3]);
        }
        // Cuatro Nonces De Una Vez: Primera Compresion Desde Mi
        // Midstate Y Segunda Desde El Estado Inicial, Como Siempre.
        M8AX_SHA2 __attribute__((noinline)) static void
        hashArmSha2x4Palabras(const MinerJobCore &core,
                              const uint32_t *nonces, uint32_t out[][8])
        {
            uint32_t hw[16];
            headerWords(core, hw);
            FlujoSha2 f[4];
            uint32x4_t mid0 = vld1q_u32(core.midstate.h);
            uint32x4_t mid1 = vld1q_u32(core.midstate.h + 4);
            for (int s = 0; s < 4; s++)
            {
                f[s].s0 = mid0;
                f[s].s1 = mid1;
                for (int j = 0; j < 4; j++)
                    f[s].m[j] = vld1q_u32(hw + 4 * j);
                f[s].m[0] = vsetq_lane_u32(bswap32(nonces[s]), f[s].m[0], 3);
            }
#pragma clang loop unroll(full)
            for (int i = 0; i < 16; i++)
                grupoSha2(f, i);
            Sha256State init = sha256Init();
            uint32x4_t ini0 = vld1q_u32(init.h);
            uint32x4_t ini1 = vld1q_u32(init.h + 4);
            for (int s = 0; s < 4; s++)
            {
                f[s].m[0] = vaddq_u32(f[s].s0, mid0);
                f[s].m[1] = vaddq_u32(f[s].s1, mid1);
                f[s].m[2] = vsetq_lane_u32(0x80000000u, vdupq_n_u32(0), 0);
                f[s].m[3] = vsetq_lane_u32(256u, vdupq_n_u32(0), 3);
                f[s].s0 = ini0;
                f[s].s1 = ini1;
            }
#pragma clang loop unroll(full)
            for (int i = 0; i < 16; i++)
                grupoSha2(f, i);
            for (int s = 0; s < 4; s++)
            {
                vst1q_u32(out[s], vaddq_u32(f[s].s0, ini0));
                vst1q_u32(out[s] + 4, vaddq_u32(f[s].s1, ini1));
            }
        }
        // Serializar Los 32 Bytes Solo Cuando Hacen Falta: En El
        // Escaneo Miro El Umbral Desde Las Palabras Y Los Demas
        // Hashes Ni Se Escriben En Memoria.
        static void hashArmSha2x4(const MinerJobCore &core,
                                  const uint32_t *nonces, uint8_t out[][32])
        {
            uint32_t h[4][8];
            hashArmSha2x4Palabras(core, nonces, h);
            for (int s = 0; s < 4; s++)
                for (int j = 0; j < 8; j++)
                {
                    out[s][j * 4] = uint8_t(h[s][j] >> 24);
                    out[s][j * 4 + 1] = uint8_t(h[s][j] >> 16);
                    out[s][j * 4 + 2] = uint8_t(h[s][j] >> 8);
                    out[s][j * 4 + 3] = uint8_t(h[s][j]);
                }
        }
#undef M8AX_SHA2
        static bool armSha2Vale()
        {
            static std::once_flag unaVez;
            static bool vale = false;
            std::call_once(unaVez, [] {
                static const uint8_t genesis[80] = {
                    0x01, 0, 0, 0,
                    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                    0x3b, 0xa3, 0xed, 0xfd, 0x7a, 0x7b, 0x12, 0xb2,
                    0x7a, 0xc7, 0x2c, 0x3e, 0x67, 0x76, 0x8f, 0x61,
                    0x7f, 0xc8, 0x1b, 0xc3, 0x88, 0x8a, 0x51, 0x32,
                    0x3a, 0x9f, 0xb8, 0xaa, 0x4b, 0x1e, 0x5e, 0x4a,
                    0x29, 0xab, 0x5f, 0x49, 0xff, 0xff, 0x00, 0x1d,
                    0x1d, 0xac, 0x2b, 0x7c};
                MinerJobCore core = prepareHeader(genesis);
                uint32_t nonces[4] = {2083236893u, 0, 1, 0xffffffffu};
                uint8_t out[4][32];
                hashArmSha2x4(core, nonces, out);
                vale = true;
                for (int i = 0; i < 4; i++)
                {
                    uint8_t ref[32];
                    hashHeaderNonce(core, nonces[i], ref);
                    if (memcmp(ref, out[i], 32) != 0)
                        vale = false;
                }
            });
            return vale;
        }
        static void hashArmSha2(const MinerJobCore &core,
                                const uint32_t *nonces, int count,
                                uint8_t out[][32])
        {
            int i = 0;
            for (; i + 4 <= count; i += 4)
                hashArmSha2x4(core, nonces + i, out + i);
            if (i < count)
            {
                uint32_t ns[4] = {nonces[i], nonces[i], nonces[i], nonces[i]};
                uint8_t tmp[4][32];
                hashArmSha2x4(core, ns, tmp);
                for (int j = 0; i + j < count; j++)
                    memcpy(out[i + j], tmp[j], 32);
            }
        }
        static int scanArmSha2(const MinerJobCore &core,
                               const uint32_t *nonces, int count,
                               uint64_t threshold, int *candIdx,
                               uint8_t candHash[][32])
        {
            // Sin Corte Temprano: El Grupo De Rondas 60-63 Es Una
            // Instruccion, Cortarlo Costaba Mas Que Hacerlo.
            int n = 0, i = 0;
            uint32_t h[4][8];
            for (; i + 4 <= count; i += 4)
            {
                hashArmSha2x4Palabras(core, nonces + i, h);
                for (int j = 0; j < 4; j++)
                {
                    // El Mismo Top64 De Siempre, Desde Las Palabras
                    uint64_t top = (uint64_t(bswap32(h[j][7])) << 32) |
                                   bswap32(h[j][6]);
                    if (top <= threshold)
                    {
                        candIdx[n] = i + j;
                        for (int w = 0; w < 8; w++)
                        {
                            candHash[n][w * 4] = uint8_t(h[j][w] >> 24);
                            candHash[n][w * 4 + 1] = uint8_t(h[j][w] >> 16);
                            candHash[n][w * 4 + 2] = uint8_t(h[j][w] >> 8);
                            candHash[n][w * 4 + 3] = uint8_t(h[j][w]);
                        }
                        n++;
                    }
                }
            }
            if (i < count)
            {
                int m = scanScalar(core, nonces + i, count - i, threshold,
                                   candIdx + n, candHash + n);
                for (int j = 0; j < m; j++)
                    candIdx[n + j] += i;
                n += m;
            }
            return n;
        }
    }
#endif

    namespace detail
    {
        // Escaneo Escalar Con El Hash De Siempre: El Escalar Rapido Que
        // Probe En Mi i5 Bajaba De 1,99 A 1,22, Asi Que Fuera.
        int scanScalar(const MinerJobCore &core, const uint32_t *nonces, int count,
                       uint64_t threshold, int *candIdx, uint8_t candHash[][32])
        {
            int n = 0;
            for (int i = 0; i < count; i++)
            {
                uint8_t out[32];
                hashHeaderNonce(core, nonces[i], out);
                if (hashTop64(out) <= threshold)
                {
                    candIdx[n] = i;
                    memcpy(candHash[n], out, 32);
                    n++;
                }
            }
            return n;
        }
    }

    void hashHeaderNonces(ShaEngine e, const MinerJobCore &core,
                          const uint32_t *nonces, int count, uint8_t out[][32])
    {
        int i = 0;
#if defined(__aarch64__)
        if (e == ShaEngine::ShaNi && detail::armSha2Vale())
        {
            detail::hashArmSha2(core, nonces, count, out);
            return;
        }
        if (e == ShaEngine::Sse2x4 || e == ShaEngine::ShaNi)
        {
            for (; i + 8 <= count; i += 8) detail::hashNeonx8(core, nonces + i, out + i);
            for (; i + 4 <= count; i += 4) detail::hashNeonx4(core, nonces + i, out + i);
        }
#endif
#if M8AX_X86
        if (e == ShaEngine::Sse2x4)
        {
            for (; i + 8 <= count; i += 8)
                detail::hashSse2x8(core, nonces + i, out + i);
            for (; i + 4 <= count; i += 4)
                detail::hashSse2x4(core, nonces + i, out + i);
        }
        else if (e == ShaEngine::Avx2x8)
        {
            for (; i + 16 <= count; i += 16)
                detail::hashAvx2x16(core, nonces + i, out + i);
            for (; i + 8 <= count; i += 8)
                detail::hashAvx2x8(core, nonces + i, out + i);
        }
        else if (e == ShaEngine::ShaNi)
        {
            for (; i + 8 <= count; i += 8)
                detail::hashShaNi8(core, nonces + i, out + i);
            for (; i + 4 <= count; i += 4)
                detail::hashShaNi4(core, nonces + i, out + i);
            for (; i + 2 <= count; i += 2)
                detail::hashShaNi2(core, nonces + i, out + i);
            if (i < count)
                detail::hashShaNi(core, nonces[i], out[i]);
            return;
        }
#endif
        for (; i < count; i++)
            hashHeaderNonce(core, nonces[i], out[i]);
    }

    int scanHeaderNonces(ShaEngine e, const MinerJobCore &core,
                         const uint32_t *nonces, int count, uint64_t threshold,
                         int *candIdx, uint8_t candHash[][32])
    {
#if defined(__aarch64__)
        if (e == ShaEngine::ShaNi && detail::armSha2Vale())
            return detail::scanArmSha2(core, nonces, count, threshold,
                                        candIdx, candHash);
        if (e == ShaEngine::Sse2x4 || e == ShaEngine::ShaNi)
            return detail::scanNeon(core, nonces, count, threshold, candIdx, candHash);
#endif
#if M8AX_X86
        if (e == ShaEngine::Sse2x4)
            return detail::scanSse2(core, nonces, count, threshold, candIdx, candHash);
        if (e == ShaEngine::Avx2x8)
            return detail::scanAvx2(core, nonces, count, threshold, candIdx, candHash);
        if (e == ShaEngine::ShaNi)
            return detail::scanShaNi(core, nonces, count, threshold, candIdx, candHash);
#endif
        return detail::scanScalar(core, nonces, count, threshold, candIdx, candHash);
    }

}