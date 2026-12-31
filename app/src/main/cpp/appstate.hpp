// M8AX - Lo Que Comparten La Ventana, La Web Y Los Servicios
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>

namespace m8ax
{

    struct AppState
    {
        std::atomic<int> screen{0};
        std::atomic<bool> autoMode{false};
        std::atomic<int> telegramMinutes{120}; // De 5 A 1440
        std::atomic<bool> telegramIntervalChanged{false};
        std::atomic<bool> screenOn{true};        // POST /l
        std::atomic<int64_t> blinkUntilEpoch{0}; // POST /p, 60 s
        std::atomic<bool> ledsOff{false};        // POST /led, El Indicador En PC
        std::atomic<int> nightMode{0};           // POST /n: 0 No, 1 Al 25%, 2 Apagada
        std::atomic<int> brightness{255};        // POST /b: De 10 A 255
        std::atomic<int> horario{1};             // 1 Todo El Tiempo, 2 Dia 8-20, 3 Noche 20-8
        // Cartelito Modo Auto 1,5 s Al Pulsarlo, Que Si No No Sabes Si Ha Entrado.
        // Reloj Monotono, Que No Salta Si Windows Ajusta La Hora.
        std::atomic<int64_t> autoCartelHastaMs{0};
        std::atomic<bool> autoCartelOn{false};
        void avisaModoAuto(bool on)
        {
            autoCartelOn = on;
            autoCartelHastaMs =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch())
                    .count() +
                1500;
        }
        bool cartelModoAutoVisible() const
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                       .count() < autoCartelHastaMs.load();
        }

        // RAM En MB Para La Pantalla 1, Donde En Mi Firmware Va El Heap. 0 = Aun Sin Leer.
        std::atomic<uint64_t> ramLibreMB{0};
        std::atomic<uint64_t> ramTotalMB{0};

        // Mensaje Dibujado Desde La Web ( Pantalla 49 ): 160x120, Paleta De 16
        static constexpr int MSG_W = 160, MSG_H = 120;
        std::mutex msgMutex;
        std::vector<uint8_t> msgPixels; // Indices 0..15, El 0 Es Vacio
        uint32_t msgBackground = 0x000000;
        bool msgHay = false;
        int msgPrevScreen = -1;
        bool msgPrevAuto = false;

        std::mutex consoleMutex;
        std::string consoleLog;
        uint64_t consolePos = 0; // Bytes Totales Escritos
        void log(const std::string &line)
        {
            char ts[16] = "";
            std::time_t t = std::time(nullptr);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &t);
#else
            localtime_r(&t, &tm);
#endif
            std::strftime(ts, sizeof ts, "[%H:%M:%S] ", &tm);
            std::string stamped = std::string(ts) + line;
            std::lock_guard<std::mutex> lk(consoleMutex);
            consoleLog += stamped;
            if (!line.empty() && line.back() != '\n')
                consoleLog += '\n';
            consolePos += stamped.size() + 1;
            if (consoleLog.size() > 200000)
                consoleLog.erase(0, consoleLog.size() - 100000);
        }
    };

    // RAM En MB, 0 Si No La Puedo Leer. Estan En netdata.cpp.
    uint64_t leerRamLibreMB();
    uint64_t leerRamTotalMB();

}