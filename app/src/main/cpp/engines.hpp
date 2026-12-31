// M8AX - Motores SHA-256 x86: SHA-NI, AVX2 x8, SSE2 x4 Y Escalar Por Si Acaso.
// Miro CPUID Al Arrancar, El exe No Exige Nada Concreto.
#pragma once
#include "sha256.hpp"
#include <cstdint>
#include <string>

namespace m8ax
{

    enum class ShaEngine
    {
        Scalar,
        Sse2x4,
        Avx2x8,
        ShaNi
    };

    struct CpuShaFeatures
    {
        bool sse2 = false;
        bool avx2 = false;
        bool shaNi = false;
    };

    CpuShaFeatures detectCpuShaFeatures();

    // Si La CPU No Tiene Lo Pedido En El Config, Bajo Al Siguiente.
    ShaEngine selectShaEngine(const std::string &preference, const CpuShaFeatures &cpu);
    ShaEngine selectShaEngine(const std::string &preference);

    const char *shaEngineName(ShaEngine e);
    int shaEngineLanes(ShaEngine e); // Nonces Por Llamada: 1, 4, 8, 1
    bool shaEngineAvailable(ShaEngine e, const CpuShaFeatures &cpu);

    // Doble SHA-256 De Count Nonces, Out[I] Es El Hash De Nonces[I].
    void hashHeaderNonces(ShaEngine e, const MinerJobCore &core,
                          const uint32_t *nonces, int count, uint8_t out[][32]);

    // Escaneo Para Minar: Solo Devuelvo Los Que Cumplen El Umbral ( Top64
    // Del Hash <= Threshold ), Con Su Indice Y Su Hash Entero. Los Demas
    // Los Corto En La Ronda 60 Del Segundo Hash, Que Ahi Ya Se Sabe La
    // Palabra Alta Y Casi Ninguno Pasa. CandIdx Y CandHash, Sitio Para Count.
    int scanHeaderNonces(ShaEngine e, const MinerJobCore &core,
                         const uint32_t *nonces, int count, uint64_t threshold,
                         int *candIdx, uint8_t candHash[][32]);

}