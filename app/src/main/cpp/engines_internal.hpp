// M8AX - Cada Motor Va En Su .cpp Con Sus Flags Y Solo Lo Llamo Si CPUID Dice
// Que Vale. Asi El exe Arranca En Cualquier CPU.
#pragma once
#include "engines.hpp"
#include <cstdint>

namespace m8ax
{
    namespace detail
    {

        static const uint32_t K256[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

        static inline uint32_t bswap32(uint32_t x)
        {
            return (x >> 24) | ((x >> 8) & 0xff00u) | ((x << 8) & 0xff0000u) | (x << 24);
        }
        // Palabras Del Segundo Bloque De La Cabecera ( W3 Es El Nonce Y Se Rellena Aparte ).
        static void headerWords(const MinerJobCore &core, uint32_t w[16])
        {
            for (int i = 0; i < 16; i++)
                w[i] = (uint32_t(core.block2[i * 4]) << 24) | (uint32_t(core.block2[i * 4 + 1]) << 16) |
                       (uint32_t(core.block2[i * 4 + 2]) << 8) | uint32_t(core.block2[i * 4 + 3]);
        }

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
        // Sin Inline: Con Optimizacion De Programa Entero Una Instruccion AVX2 O
        // SHA-NI Podria Acabar En Una CPU Que No La Tiene Y Ahi Peta.
#if defined(_MSC_VER)
#define M8AX_MOTOR_SUELTO __declspec(noinline)
#else
#define M8AX_MOTOR_SUELTO __attribute__((noinline))
#endif
        M8AX_MOTOR_SUELTO void hashSse2x4(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32]);
        M8AX_MOTOR_SUELTO void hashSse2x8(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32]);
        M8AX_MOTOR_SUELTO void hashAvx2x8(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32]);
        M8AX_MOTOR_SUELTO void hashAvx2x16(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32]);
        M8AX_MOTOR_SUELTO void hashShaNi(const MinerJobCore &core, uint32_t nonce, uint8_t out[32]);
        M8AX_MOTOR_SUELTO void hashShaNi2(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32]);
        M8AX_MOTOR_SUELTO void hashShaNi8(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32]);
        M8AX_MOTOR_SUELTO void hashShaNi4(const MinerJobCore &core, const uint32_t *nonces, uint8_t out[][32]);
        M8AX_MOTOR_SUELTO int scanSse2(const MinerJobCore &core, const uint32_t *nonces, int count,
                                       uint64_t threshold, int *candIdx, uint8_t candHash[][32]);
        M8AX_MOTOR_SUELTO int scanAvx2(const MinerJobCore &core, const uint32_t *nonces, int count,
                                       uint64_t threshold, int *candIdx, uint8_t candHash[][32]);
        M8AX_MOTOR_SUELTO int scanShaNi(const MinerJobCore &core, const uint32_t *nonces, int count,
                                        uint64_t threshold, int *candIdx, uint8_t candHash[][32]);
#undef M8AX_MOTOR_SUELTO
#endif
        int scanScalar(const MinerJobCore &core, const uint32_t *nonces, int count,
                       uint64_t threshold, int *candIdx, uint8_t candHash[][32]);
        // Bytes Altos Que Tienen Que Ser Cero Para Pasar El Umbral, Como
        // Mascara Sobre La Palabra Alta Del Hash ( Hash[31] Es Su Byte Bajo ).
        static inline uint32_t mascaraAlta(uint64_t threshold)
        {
            if (threshold < (1ULL << 32))
                return 0xFFFFFFFFu;
            if (threshold < (1ULL << 40))
                return 0x00FFFFFFu;
            if (threshold < (1ULL << 48))
                return 0x0000FFFFu;
            if (threshold < (1ULL << 56))
                return 0x000000FFu;
            return 0;
        }

    }
}