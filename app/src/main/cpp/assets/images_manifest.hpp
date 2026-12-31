// M8AX - Esto Lo Genera tools/convert_images.py Desde Mis Arrays RGB565.
// No Lo Edites A Mano, Regenera Con El Script.
#pragma once
#include <cstddef>
#include <cstdint>

namespace m8ax
{

    enum class Img : int
    {
        Init,        // initScreen (images_320_170.h)
        Miner,       // MinerScreen (images_320_170.h)
        Setup,       // setupModeScreen (images_320_170.h)
        MinerClock,  // minerClockScreen (images_320_170.h)
        GlobalHash,  // globalHashScreen (images_320_170.h)
        Price,       // priceScreen (images_320_170.h)
        ImagenM8AX,  // ImagenM8AX (images_320_170.h)
        Final,       // ImagenFinalPM8AX (images_320_170.h)
        Creditos,    // CreditosScreen (images_320_170.h)
        RelojLunar,  // M8AXRelojLunar (images_320_170.h)
        Quote1,      // M8AXQuote1 (images_320_170.h)
        Quote2,      // M8AXQuote2 (images_320_170.h)
        BottomPool,  // bottonPoolScreen (images_bottom_320_70.h)
        BottomPoolG, // bottonPoolScreen_g (images_bottom_320_70.h)
        Count
    };

    struct ImageInfo
    {
        int width;
        int height;
        size_t offset;
    };
    static const ImageInfo IMAGE_INFO[] = {
        {320, 170, 0},       // Init
        {320, 170, 108800},  // Miner
        {320, 170, 217600},  // Setup
        {320, 170, 326400},  // MinerClock
        {320, 170, 435200},  // GlobalHash
        {320, 170, 544000},  // Price
        {320, 170, 652800},  // ImagenM8AX
        {320, 170, 761600},  // Final
        {320, 170, 870400},  // Creditos
        {320, 170, 979200},  // RelojLunar
        {320, 170, 1088000}, // Quote1
        {320, 170, 1196800}, // Quote2
        {320, 70, 1305600},  // BottomPool
        {320, 70, 1350400},  // BottomPoolG
    };
    static const size_t IMAGE_BLOB_SIZE = 1395200;
}