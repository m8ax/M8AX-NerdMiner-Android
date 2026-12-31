// M8AX - Datos De Red: Precios, Clima, Noticias Y Telegram
#pragma once
#include "config.hpp"
#include "miner.hpp"
#include "appstate.hpp"
#include "sdcard.hpp"
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace m8ax
{

    struct MarketData
    {
        std::mutex mutex;
        double btcUsd = 0, btcEur = 0;
        double btcChange24h = 0;
        std::vector<double> btcHistory24h;
        std::vector<std::pair<std::string, double>> prices;
        std::vector<std::pair<std::string, double>> priceChanges;
        std::string city = "Buscando...";
        // Geolocalizacion Por IP, Como En Mi Firmware. Sin Esto La Luna Sale "SIN LUGAR".
        double latitude = 0, longitude = 0;
        bool geoOk = false;
        int utcOffsetHours = 999; // De ipwho.is timezone.utc, Como obtenHoraPorIP; 999 = Aun No
        std::string localIp;      // IP LAN Del Movil ( Pantalla Mensaje ), No La Publica
        std::string mac;          // MAC Entera Del Movil ( Pantalla Mensaje )
        // Cita Pantalla 17, Ya Formateada O El Lema De Reserva.
        std::string quote;
        bool quoteOk = false;
        double temperature = 0, humidity = 0, pressure = 0, wind = 0, uv = 0;
        // Para La Pantalla 6. -1 = Aun Sin Dato, Y Solo Entonces Pongo "---".
        double apparentTemperature = -1; // SENS
        double cloudCover = -1;          // NUBES, %
        double windDirection = -1;       // Grados 0..360, Wind Va En km/h
        double windGusts = -1;           // Racha R, km/h
        double precipitation = -1;       // LLUVIA, Mm Ultima Hora
        double rain = -1;                // Solo Lluvia, Sin Nieve
        int weatherCode = -1;
        std::vector<std::string> forecast;
        bool weatherOk = false;
        int64_t weatherUpdatedEpoch = 0;
        std::vector<std::string> news;
        std::vector<std::string> newsLinks; // El Enlace De Cada Titular, Para Abrirlo Al Tocar
        int64_t blockHeight = 0;
        bool online = false;
        std::string sunrise, sunset;
        std::string publicIp;
        std::string variationDay, variationWeek;
        int64_t cryptoOkEpoch = 0;
    };

    class NetDataService
    {
    public:
        NetDataService(const Config &cfg, MinerStats &stats, AppState &state, SdCard &sd);
        ~NetDataService();
        void start();
        void stop();
        MarketData &data() { return data_; }

    private:
        void loop();
        void fetchPrices();
        void fetchWeather();
        void fetchNews();
        void fetchQuote();
        void refreshLocalIp();
        void fetchBlockHeight();
        void maybeSendTelegram();
        void maybeSendBlockTelegram();
        Config cfg_;
        MinerStats &stats_;
        AppState &state_;
        SdCard &sd_;
        MarketData data_;
        std::atomic<bool> running_{false};
        std::thread thread_;
        std::mutex startStopMutex_; // Que Guardar Config No Duplique El Hilo
        int64_t lastTelegram_ = 0;
        int64_t startEpoch_ = 0;
        int telegramNumber_ = 1;
        int cifrasGame_ = 0, cifrasHits_ = 0, cifrasMisses_ = 0;
        int telegramFailures_ = 0;
        uint64_t validsSeen_ = 0; // Bloques Ya Avisados Por Telegram
        int64_t lastBlockTelegramTry_ = 0;
        // Mensaje Pendiente: Los Reintentos Mandan Este Mismo, Sin
        // Volver A Guardarlo Ni A Contar Otra Partida De Cifras.
        std::string pendingTelegram_;
        bool pendingTelegramSaved_ = false;
        uint64_t pendingTelegramValids_ = 0;
        // La Localidad La Guardo 6 H, Como WX_GEO_REFRESCO_MS En Mi Firmware.
        int64_t geoEpoch_ = 0;
        double geoLat_ = 0, geoLon_ = 0;
        std::string geoCity_, geoPublicIp_;
        int geoUtcOffset_ = 999;
    };

}