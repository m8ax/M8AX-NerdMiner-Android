// M8AX - Las 50 Pantallas De La CYD, Version PC, Y La Exclusiva PC Tras El Cine
#pragma once
#include "gfx.hpp"
#include "miner.hpp"
#include "netdata.hpp"
#include "config.hpp"
#include "appstate.hpp"
#include <string>

namespace m8ax
{

    struct InputState
    {
        int mouseX = -1, mouseY = -1;
        bool mouseDown = false;
        bool clicked = false;
        int clickX = -1, clickY = -1;
        char typed = 0;
        bool backspace = false;
    };

    struct ScreenContext
    {
        Gfx &gfx;
        MinerStats &stats;
        MarketData &data;
        const Config &cfg;
        InputState &input;
        double timeSec; // Segundos Desde El Arranque, Para Animaciones
        int screenIndex;
        bool autoMode;
        int threads;
        AppState *state = nullptr;
    };

    constexpr int SCREEN_COUNT = 51; // 50 De La CYD + 1 Exclusiva PC
    constexpr int PANTALLA_SIMULACIONES = 47; // Tras El Cine MSX ( 46 )
    // Al Entrar En Las Simulaciones Empiezan De Cero Y El Automatico
    // No Pasa Hasta Que Acaban Todas.
    void reiniciaSimulaciones(double timeSec);
    bool simulacionesAcabadas(double timeSec, double hashrateHs);
    const char *screenName(int index);
    // Enlace De La Noticia Que Hay En Ese Punto De La Pantalla De
    // Noticias, O "" Si Ahi No Hay Noticia Que Abrir.
    std::string noticiaEnlaceEn(int x, int y);
    void drawScreen(ScreenContext &ctx);
    bool drawBlk0(ScreenContext &ctx); // Pantallas 0-9   ( screens_blk0.cpp )
    bool drawBlk1(ScreenContext &ctx); // Pantallas 10-19 ( screens_blk1.cpp )
    bool drawBlk2(ScreenContext &ctx); // Pantallas 20-29 ( screens_blk2.cpp )
    bool drawBlk3(ScreenContext &ctx); // Pantallas 30-39 ( screens_blk3.cpp )
    bool drawBlk4(ScreenContext &ctx); // Pantallas 40-50 ( screens_blk4.cpp )

}