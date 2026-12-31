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
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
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
            : estado_(std::make_shared<Estado>(cfg, stats, data, state, sd,
                                               threads)) {}
        ~WebServer() { try { stop(); } catch (...) {} }
        void start();
        void stop();

    private:
        // Mi estado va compartido: un hilo web nunca toca un this ya
        // muerto, y stop() espera a los clientes registrados.
        struct Estado
        {
            Estado(const Config &c, MinerStats &s, MarketData &d,
                   AppState &st, SdCard &sdCard, int t)
                : cfg(c), stats(s), data(d), state(st), sd(sdCard), threads(t)
            {
            }
            Config cfg;
            MinerStats &stats;
            MarketData &data;
            AppState &state;
            SdCard &sd;
            int threads;
            std::atomic<bool> running{false};
            std::atomic<uint64_t> generacion{0};
            std::atomic<uint64_t> hiloGeneracion{0}; // 0 = mi hilo murio
            std::atomic<intptr_t> listenSock{-1};
            std::mutex listenMu; // shutdown y cierre, nunca a la vez
            std::mutex esperaMu;
            std::condition_variable esperaCv;
            std::mutex clientesMu;
            std::condition_variable clientesCv;
            std::map<intptr_t, std::thread::id> clientes;
            std::atomic<int64_t> memoriaReservada{0};
            std::mutex configMu; // /t y /horario no se pisan el ini
        };
        static void loop(std::shared_ptr<Estado> e, uint64_t generacion);
        static void handle(std::shared_ptr<Estado> e, intptr_t sock);
        std::shared_ptr<Estado> estado_;
        std::mutex cicloMu_; // start/stop, de uno en uno
        std::thread thread_;
    };

}