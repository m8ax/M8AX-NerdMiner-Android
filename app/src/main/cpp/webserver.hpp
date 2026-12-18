// M8AX - Servidor Web Local Como El De Mi Firmware CYD. Uso Las Mismas Rutas Cortas:
//   /          Estado + Controles + Gestor De La SdCard
//   /f?P=      Descargar O Ver Fichero De La SdCard    /x  Borrar ( POST )
//   /u         Subir Fichero A La SdCard ( POST )       /s?N=  Cambiar Pantalla ( POST )
//   /a         Modo Auto on/off ( POST )               /m?F=  Mensaje Dibujado, Pantalla 49
//   /e         Estado Corto                          /consola  Consola Web
//   /c?D=      Datos De La Consola                   /h  Hashrate, /estado Bloque De Estado
//   /t?V=      Minutos De Telegram                /horario?V=  Horario De Minar 1/2/3 ( POST )
//   /l /p /led /n /b   Pantalla, Parpadeo, LEDs, Noche Y Brillo ( POST )
#pragma once
#include "appstate.hpp"
#include "config.hpp"
#include "miner.hpp"
#include "netdata.hpp"
#include "sdcard.hpp"
#include <atomic>
#include <thread>

namespace m8ax
{

    // Host De Casa O Nada: IP, localhost, Nombre Sin Puntos O .local/
    // .lan/.home. Un Dominio De Fuera Apuntando A Mi IP ( DNS
    // Rebinding ) No Entra. El Puerto, Si Viene, El De La Web.
    bool webHostValido(const std::string &host, int puerto);
    // Origin/Referer De Mi Propia Pagina: Mismo Host Que El Host.
    bool webOrigenValido(const std::string &origen, const std::string &host,
                         int puerto);

    class WebServer
    {
    public:
        WebServer(const Config &cfg, MinerStats &stats, MarketData &data,
                  AppState &state, SdCard &sd, int threads)
            : cfg_(cfg), stats_(stats), data_(data), state_(state), sd_(sd),
              threads_(threads) {}
        ~WebServer() { stop(); }
        void start();
        void stop();

    private:
        void loop();
        void handle(intptr_t sock);
        Config cfg_;
        MinerStats &stats_;
        MarketData &data_;
        AppState &state_;
        SdCard &sd_;
        int threads_;
        std::atomic<bool> running_{false};
        std::atomic<int> conexiones_{0}; // Tope De Hilos Web A La Vez
        std::atomic<intptr_t> listenSock_{-1};
        std::thread thread_;
    };

}