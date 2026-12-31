// M8AX - Minero Stratum V1 De Verdad, Multihilo Y Con Midstate
#pragma once
#include "config.hpp"
#include "sha256.hpp"
#include "engines.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <chrono>
#include <functional>
#include <utility>
#include <unordered_set>

namespace m8ax
{

    struct MinerStats
    {
        std::atomic<uint64_t> totalHashes{0};
        std::atomic<uint64_t> sharesSent{0};
        std::atomic<uint64_t> sharesAccepted{0};
        std::atomic<uint64_t> sharesRejected{0};
        // completedShares Del Firmware: Solo Shares De 32 Bits ACEPTADOS ( Hash[28]==0 Y Hash[29]==0 ), No
        // Cada Share De Pool.
        std::atomic<uint64_t> shares32bit{0};
        std::atomic<double> hashrate{0};
        std::atomic<double> bestDifficulty{0};
        std::atomic<double> poolDifficulty{0.00015};
        // La Dificultad Que Le Pido A La Pool Segun Mi Hashrate ( Ver
        // miner.cpp ). Arranca En 0.00015 Como En Mi Firmware Y Sube Para
        // Mandar Mas O Menos 1 Share Cada 8 s.
        std::atomic<double> suggestedDifficulty{0.00015};
        std::atomic<bool> connected{false};
        std::atomic<bool> authorized{false};
        std::atomic<int64_t> startEpoch{0};
        std::atomic<int64_t> lastShareEpoch{0};
        std::atomic<uint64_t> templates{0};
        std::atomic<uint64_t> valids{0};
        std::atomic<double> hashrateMax{0}, hashrateMin{0};
        std::mutex textMutex;
        std::string status = "Arrancando...";
        std::string poolInfo;
        std::string engineName = "escalar";
        std::string workerName = "M8AX-Android"; // Worker En Uso, O Wallet A Secas Si La Pool Lo Rechazo
        std::string jobId;
        std::vector<double> hashrateHistory; // 1 Muestra Por Segundo, Maximo 1800 ( 30 Min )
        std::mutex historyMutex;

        void setStatus(const std::string &s)
        {
            std::lock_guard<std::mutex> lk(textMutex);
            status = s;
        }
        std::string getStatus()
        {
            std::lock_guard<std::mutex> lk(textMutex);
            return status;
        }
    };

    // Un Nucleo Fisico Y Sus Logicos. En CPUs Hibridas, Eficiencia
    // Mayor Es Nucleo Fuerte ( P ) Y Menor Es Nucleo Flojo ( E ).
    struct NucleoFisico
    {
        int eficiencia;
        std::vector<int> logicos;
    };
    // Mi Orden Para Repartir Hilos: Primero Un Hilo En Cada Fisico,
    // Los Fuertes Antes Que Los Flojos, Y Los Hyperthread Al Final.
    // Un E Entero Rinde Mas Que El Segundo Hilo De Un P, Asi Que El
    // Hyperthread No Va Antes Que Los E.
    inline std::vector<int> ordenNucleosMineros(std::vector<NucleoFisico> fisicos)
    {
        std::stable_sort(fisicos.begin(), fisicos.end(),
                         [](const NucleoFisico &a, const NucleoFisico &b)
                         { return a.eficiencia > b.eficiencia; });
        std::vector<int> orden;
        for (size_t pos = 0;; pos++)
        {
            bool alguno = false;
            for (const NucleoFisico &fisico : fisicos)
            {
                if (pos < fisico.logicos.size())
                {
                    orden.push_back(fisico.logicos[pos]);
                    alguno = true;
                }
            }
            if (!alguno)
                break;
        }
        return orden;
    }

    class StratumMiner
    {
    public:
        explicit StratumMiner(const Config &cfg);
        ~StratumMiner();
        void start();
        void stop();
        // Al Minimizar Y Al Volver Reaplico Nucleo, Prioridad Y Que
        // Windows No Frene Mis Hilos, Por Si Al Esconder La Ventana
        // Me Los Trata Como Fondo Prescindible.
        void reaplicaPrioridadMineros();
        // Mi Horario: Fuera De Horario Pauso Los Hilos Mineros Y La CPU Queda Libre, Pero La
        // Red, La Web Y Las Pantallas Siguen Como Siempre. Al Volver El Horario, A Minar.
        void setPaused(bool pausado) { paused_ = pausado; }
        bool paused() const { return paused_.load(); }
        // Para La Consola De La Web: Desde Main Me Conectan Aqui El Log
        // De AppState. Si No Me Conectan Nada, Escribo Solo En
        // M8AX-Minero.Log Como Siempre.
        void setConsoleSink(std::function<void(const std::string &)> sink)
        {
            std::lock_guard<std::mutex> lk(sinkMutex_);
            consoleSink_ = std::move(sink);
        }
        MinerStats &stats() { return stats_; }
        int threadCount() const { return threadCount_; }
        const char *engineName() const { return shaEngineName(engine_); }

    private:
        struct Job
        {
            std::string jobId;
            uint8_t prevHash[32] = {0};
            std::vector<uint8_t> coinbase1, coinbase2;
            std::vector<std::array<uint8_t, 32>> merkle;
            uint32_t version = 0, nbits = 0, ntime = 0;
            double difficulty = 1.0;
            // La Dificultad De Pool De Este Job. Si La Pool Manda Un
            // set_difficulty, Se La Cambio Al Job En Curso Al Momento.
            double poolDifficulty = 0.00015;
            uint64_t seq = 0;
            uint64_t session = 0; // Conexion Que Me Dio Este Job
            int64_t receivedMs = 0; // Cuando Llego, Para Rodar El ntime
            bool valid = false;
        };

        void netLoop();
        void netLoopInner();
        void workerLoopInner(int index);
        void statsLoopInner();
        // Conexion Nueva O Muerta: Fuera Job, Pendientes Y Duplicados
        // De La Sesion Anterior, Que Sus Id Se Repiten En La Nueva.
        void resetSessionState();
        // Pruebo Un mining.subscribe Con Ese Nombre, Con El Socket Ya
        // Abierto. Lo Que Mande La Pool Antes De Contestar No Se Pierde,
        // Se Procesa Igual. Y Si La Pool Rechaza, Cierra O No Contesta,
        // En failReason Dejo El Motivo Para El Log.
        bool trySubscribe(const std::string &ua, std::string &buffer,
                          std::string &failReason);
        void logDiag(const std::string &msg, bool toConsole = true);
        void logConsole(const std::string &msg);
        std::string effectiveWorker() const;
        std::string userName() const;
        double computeSuggestedDifficulty() const;
        // Por Debajo De Esto No Mando Un Share: Lo Mayor Entre Lo Que
        // Manda La Pool, Lo Que Le He Pedido Yo ( Hay Pools Que Lo Aplican
        // Sin Avisar Y Luego Te Rechazan Todo Por Dificultad Baja ) Y Lo
        // Que He Aprendido De Rechazos De Antes.
        double effectiveSubmitDifficulty() const;
        // Lo Mismo Pero Para Un Job Concreto, Con Su Dificultad De
        // Pool, Que Es La Que Miro Al Mandar Su Share.
        double effectiveSubmitDifficultyFor(const Job &job) const;
        // Mi Suelo Aprendido Con Tope: Si Con El Me Tocara Un Share
        // Cada Mas De 10 Minutos, Lo Recorto Y Pruebo Antes. Si La
        // Pool Sigue Sin Querer, Rechaza Uno Y Vuelvo A Aprender.
        double cappedSubmitFloor(double base) const;
        std::string maskedWallet() const;
        bool readLineTimeout(std::string &buffer, std::string &line, int timeoutMs);
        // Mis Hilos Mineros Miran Esto Antes De Mandar Un Share. Si El
        // Notify Llega Antes Que La Respuesta Al Subscribe, Todavia No
        // Tengo Extranonce1 Y Esos Shares Saldrian Mal.
        std::atomic<bool> subscribeDone_{false};
        // Esperando El Subscribe: Si La Pool Contesta Id=1 Mal O Me
        // Rechaza, Salgo Ya Sin Esperar Al Timeout. El Motivo Lo Dejo En
        // subscribeError_ Para Mi Log.
        bool awaitingSubscribe_ = false;
        bool subscribeRejected_ = false;
        std::string subscribeError_;
        std::string currentUa_;
        std::atomic<bool> socketDead_{false}; // Lo Marca Tambien Quien Envia
        void workerLoop(int index);
        void statsLoop();
        bool connectSocket();
        void closeSocket();
        bool sendLine(const std::string &line);
        void handleLine(const std::string &line);
        void submitShare(const Job &job, uint32_t extranonce2, uint32_t ntime, uint32_t nonce,
                         double shareDiff, bool is32bit, bool isBlock,
                         uint64_t extranonceGen);

        Config cfg_;
        MinerStats stats_;
        std::atomic<bool> running_{false};
        std::atomic<bool> paused_{false};
        std::thread netThread_, statsThread_;
        std::vector<std::thread> workers_;
        std::vector<int> ordenNucleos_; // El Nucleo De Cada Hilo Minero
        int threadCount_ = 1;
        ShaEngine engine_ = ShaEngine::Scalar;

        // Socket ( SOCKET En Windows, Int En POSIX; Se Guarda Como intptr_t )
        std::atomic<intptr_t> sock_{-1};
        std::mutex sendMutex_;

        std::mutex jobMutex_;
        Job job_;
        // Los Anteriores Si El Notify Viene Con clean_jobs=false: La
        // Pool Los Sigue Aceptando, Guardo Los Ultimos 8 Y Ya.
        std::vector<Job> prevJobs_;
        std::atomic<uint64_t> jobSeq_{0};
        std::mutex extranonceMutex_; // Extranonce1Hex_: La Red Escribe, Los Mineros Leen
        std::string extranonce1Hex_;
        // Sube Cada Vez Que Cambia El Extranonce1 O Su Tamano. Un Share
        // Minado Con El Extranonce Viejo Ya No Vale Y No Se Manda.
        uint64_t extranonceGen_ = 0; // Con extranonceMutex_
        std::atomic<int> extranonce2Size_{4};
        std::atomic<uint32_t> extranonce2Counter_{0};
        std::atomic<double> submitDiffFloor_{0}; // Suelo Aprendido Si La Pool Rechaza Por Dificultad Baja
        std::mutex sentSharesMutex_;
        std::unordered_set<std::string> sentShares_; // Job+Extranonce2+Nonce Ya Enviados, Sin Duplicados
        std::atomic<int> nextId_{4};                 // 1 Subscribe, 2 Authorize, 3 Suggest, Como El Firmware
        struct PendingShare
        {
            int id;
            bool is32bit;
            double shareDiff; // Para Aprender Del Si Y Del No De La Pool
            uint64_t session;
        };
        std::mutex pendingMutex_;
        std::vector<PendingShare> pendingShareIds_;
        // Sesion Actual Y Para Que Sesion Me Autorizo La Pool. Sin
        // Autorizar No Mando Shares, Y Los De Otra Sesion Tampoco.
        std::atomic<uint64_t> sessionGen_{0};
        std::atomic<uint64_t> authorizedSession_{0};
        // Serializa Mandar Un Share Con Cambiar De Sesion: O Sale En
        // La Sesion Suya O No Sale, Nunca En La Siguiente.
        std::mutex submitMutex_;
        std::atomic<bool> authorizeRejectedFinal_{false};
        std::atomic<int64_t> authorizeDeadlineMs_{0};
        std::atomic<int64_t> lastRxMs_{0};     // Ultimo Dato De La Pool
        std::atomic<int64_t> lastNotifyMs_{0}; // Ultimo Job De La Pool
        // Solo Los Toca El Hilo De Red ( handleLine/netLoop ).
        int64_t lastLowDiffRejectMs_ = 0;
        int64_t lastFloorDecayMs_ = 0;
        std::mutex sinkMutex_;
        std::function<void(const std::string &)> consoleSink_;
        // True Si La Pool Rechazo wallet.worker Y Se Reautorizo Solo Con La Wallet
        std::atomic<bool> workerFallback_{false};
        int authorizeId_ = 2;
        double suggestedDiff_ = 0.00015;
        // Si la pool contesta a mi suggest con su set_difficulty,
        // manda la suya: filtrar a la mia me dejaba shares sin
        // enviar y la pagina marcaba la mitad de lo que mino.
        std::atomic<bool> poolMandaDificultad_{false};
        std::atomic<bool> suggestPendiente_{false};
    };

    // Byte Del Extranonce2 Sin Desplazar 32 O Mas: Si La Pool Pide Mas
    // De 4 Bytes, Los De Delante Van A Cero Y El Contador A La Derecha.
    inline uint8_t extranonce2Byte(uint32_t extranonce2, int en2Size, int i)
    {
        int sh = 8 * (en2Size - 1 - i);
        return sh < 32 ? uint8_t(extranonce2 >> sh) : uint8_t(0);
    }
    // Un Share Vale Si Es Del Job Actual O Del Anterior Que La Pool
    // Dejo Vivo Con clean_jobs=false.
    inline bool shareJobAceptable(const std::string &actual,
                                  const std::string &anterior,
                                  const std::string &share)
    {
        return share == actual || (!anterior.empty() && share == anterior);
    }
    // Rechazo Por Dificultad Baja De Verdad: Codigo 23 O El Texto
    // Entero. Buscar "low" A Secas Pillaba Hasta El "not allowed".
    bool esRechazoDificultadBaja(const std::string &line);

    struct NotifyJob
    {
        std::string jobId, prevHashHex, coinbase1Hex, coinbase2Hex;
        std::vector<std::string> merkleHex;
        std::string versionHex, nbitsHex, ntimeHex;
        bool cleanJobs = false;
    };
    // Leo El Params De Un mining.notify Como JSON De Verdad, Con Su
    // Merkle Dentro. Nada De Contar Cadenas Sueltas: Bitronics Manda
    // Params Primero Y "Id"/"Method" Despues, Y Contando Cadenas Esas
    // Claves Se Colaban Y version/nbits/ntime Acababan Como Ramas
    // Merkle Falsas.
    bool parseMiningNotify(const std::string &line, NotifyJob &out, std::string &error);

    struct SubscribeResult
    {
        std::string extranonce1Hex; // Puede Venir Vacio En Pools Raras: Vale Igual
        int extranonce2Size = 4;
    };
    // Leo La Respuesta Al Subscribe ( Id=1 ) Como JSON De Verdad. Nada
    // De Contar Cadenas Ni Buscar La Ultima Coma: Bitronics Manda Los
    // Campos En Otro Orden ( params/result Primero, id/error Despues ) Y
    // Con Lo Viejo El Extranonce2_size Salia De Donde No Era Y Un Error
    // De La Pool Parecia Que No Habia Contestado. Acepto El Id Como
    // Numero O Como Cadena ( "1" ) Y El Result En Las Formas Que Mandan
    // Las Pools: [[Subs], Extranonce1, Tamano], [Extranonce1, Tamano] Sin
    // Subs, O Como Objeto. Si No Vale, En Error Dejo El Motivo Para El Log.
    bool parseSubscribeResponse(const std::string &line, SubscribeResult &out,
                                std::string &error);
    // Los Nombres Que Pruebo En El mining.subscribe, En Orden: Primero
    // Mi Nombre Original Largo, El De La Barra, En Cualquier Pool. Si No
    // Entra, Reintento Una Vez Con NerdMinerV2M8AXAndroid, Sin Barra, Como En El PC.
    std::vector<std::string> subscribeUserAgents();
    // El Id De Una Respuesta De La Pool, Numero O Cadena Con Numero. Si
    // Es Una Notificacion ( Trae Method ), No Trae Id O No Es Un Entero,
    // False Y El Motivo En Error.
    bool parseStratumResponseId(const std::string &line, int &id,
                                std::string &error);

    std::string formatHashrate(double hs);
    // El Hashrate Con Menos Decimales Hasta Que Quepa En Su Hueco:
    // 55.12 KH/s, 999.99 KH/s, 1.00 MH/s, 12.35 MH/s...
    std::vector<std::string> formatHashrateVariants(double hs);
    int64_t nowEpoch();

} // Fin De Namespace M8ax