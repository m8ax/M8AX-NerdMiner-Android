// M8AX - Imagenes Originales Del Firmware, Embebidas Como Recurso En El exe
#pragma once
#include "assets/images_manifest.hpp"
#include "gfx.hpp"

namespace m8ax
{

    // Carga El Blob RGB565 Desde El Recurso Del .exe ( O De Fichero Suelto En Desarrollo ).
    bool loadEmbeddedImages();
    bool loadImagesFromMemory(const uint8_t *data, size_t size);
    bool imagesLoaded();
    void drawImage(Gfx &gfx, Img img, int x = 0, int y = 0);
    void drawFirmwareBackground(Gfx &gfx, Img top, bool greenBottom = false);

    // Pre-Escalo x4 Una Vez Y Lo Guardo. Al Presentar, El Fondo Sin Tocar Sale
    // De Esa Version Grande; Lo Dibujado Encima Y La Letra Van Como Siempre.
    struct HiResImage
    {
        int w = 0, h = 0;
        std::vector<uint32_t> px; // RGB888 Empaquetado Como El Framebuffer
    };
    const HiResImage *hiResImage(Img img);
    // Compone El Frame A Tamano De Ventana. Brightness Solo Atenua El Fondo:
    // El Dibujo Ya Viene Atenuado Y Los LEDs Van A Tope. Entero = False Solo
    // Repinta Lo Que Cambio; False Si No Hay Fondo O No Se Amplia.
    bool compositeHiResBackground(Gfx &gfx, uint32_t *dst, int dstW, int dstH,
                                  int ox, int oy, int w, int h,
                                  double brightness, bool entero = true,
                                  uint64_t estadoHash = 0);

}