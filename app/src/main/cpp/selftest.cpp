// M8AX - Autoprueba: SHA-256, Doble SHA, Dificultad Y Formatos. Si Esto Falla, Algo Gordo He Roto.
#include "sha256.hpp"
#include "miner.hpp"
#include "telegram.hpp"
#include "sdcard.hpp"
#include "engines.hpp"
#include "leds.hpp"
#include "titulo.hpp"
#include "config.hpp"
#include "appstate.hpp"
#include "images.hpp"
#include "webserver.hpp"
#include <chrono>
#include <vector>
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <string>

namespace m8ax
{

    static std::string toHex(const uint8_t *data, size_t len)
    {
        static const char *d = "0123456789abcdef";
        std::string s;
        for (size_t i = 0; i < len; i++)
        {
            s += d[data[i] >> 4];
            s += d[data[i] & 15];
        }
        return s;
    }

    int runSelfTest()
    {
        int failures = 0;
        auto check = [&](const char *name, bool ok)
        {
            printf("[%s] %s\n", ok ? "OK   " : "FALLO", name);
            if (!ok)
                failures++;
        };

        uint8_t out[32];
        sha256((const uint8_t *)"", 0, out);
        check("SHA256(\"\")",
              toHex(out, 32) == "e3b0c44298fc1c149afbf4c8996fb924"
                                "27ae41e4649b934ca495991b7852b855");
        sha256((const uint8_t *)"abc", 3, out);
        check("SHA256(\"abc\")",
              toHex(out, 32) == "ba7816bf8f01cfea414140de5dae2223"
                                "b00361a396177a9cb410ff61f20015ad");
        const char *longMsg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        sha256((const uint8_t *)longMsg, strlen(longMsg), out);
        check("SHA256(mensaje largo 56B)",
              toHex(out, 32) == "248d6a61d20638b8e5c026930c3e6039"
                                "a33ce45964ff2167f6ecedd419db06c1");

        // Bloque Genesis: Cabecera De 80 Bytes En Orden De Red.
        static const uint8_t genesis[80] = {
            0x01, 0x00, 0x00, 0x00,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0x3b, 0xa3, 0xed, 0xfd, 0x7a, 0x7b, 0x12, 0xb2, 0x7a, 0xc7, 0x2c, 0x3e, 0x67, 0x76, 0x8f, 0x61,
            0x7f, 0xc8, 0x1b, 0xc3, 0x88, 0x8a, 0x51, 0x32, 0x3a, 0x9f, 0xb8, 0xaa, 0x4b, 0x1e, 0x5e, 0x4a,
            0x29, 0xab, 0x5f, 0x49, 0xff, 0xff, 0x00, 0x1d, 0x1d, 0xac, 0x2b, 0x7c};
        MinerJobCore core = prepareHeader(genesis);
        hashHeaderNonce(core, 2083236893u, out);
        // Hash Ensenado ( Invertido ): 000000000019d6689c085ae165831e934ff763ae46a2a6c172b3f1b60a8ce26f
        uint8_t reversed[32];
        for (int i = 0; i < 32; i++)
            reversed[i] = out[31 - i];
        check("Doble SHA cabecera genesis (midstate)",
              toHex(reversed, 32) ==
                  "000000000019d6689c085ae165831e934ff763ae46a2a6c172b3f1b60a8ce26f");
        check("Dificultad del hash genesis ~= 2537",
              hashDifficulty(out) > 2500.0L && hashDifficulty(out) < 2580.0L);
        check("Genesis cumple dificultad 1", hashMeetsDifficulty(out, 1.0));
        check("Genesis no cumple dificultad 10000", !hashMeetsDifficulty(out, 10000.0));
        check("Umbral dificultad 1", difficultyThreshold(1.0) == 0x00000000FFFF0000ULL);
        check("Umbral dificultad baja satura",
              difficultyThreshold(1e-12) == ~0ULL);

        // Motores SHA-256 De Bajo Nivel: Tienen Que Dar Lo Mismo Que El Escalar
        {
            CpuShaFeatures cpu = detectCpuShaFeatures();
            printf("       CPU: SSE2=%d AVX2=%d SHA-NI=%d -> auto=%s\n",
                   cpu.sse2, cpu.avx2, cpu.shaNi,
                   shaEngineName(selectShaEngine("auto", cpu)));
            uint32_t nonces[] = {2083236893u, 0, 1, 2, 3, 0xffffffffu, 123456789u,
                                 42, 777, 0x80000000u, 5, 6, 7, 8, 9, 10, 11};
            const int n = int(sizeof(nonces) / sizeof(nonces[0]));
            for (ShaEngine e : {ShaEngine::Sse2x4, ShaEngine::Avx2x8,
                                ShaEngine::ShaNi})
            {
                char name[64];
                snprintf(name, sizeof name, "Motor %s = escalar (genesis+nonces)",
                         shaEngineName(e));
                if (!shaEngineAvailable(e, cpu))
                {
                    printf("[--   ] %s (CPU sin soporte, se salta)\n", name);
                    continue;
                }
                uint8_t outs[17][32];
                hashHeaderNonces(e, core, nonces, n, outs);
                bool ok = true;
                for (int i = 0; i < n; i++)
                {
                    uint8_t ref[32];
                    hashHeaderNonce(core, nonces[i], ref);
                    if (memcmp(ref, outs[i], 32) != 0)
                        ok = false;
                }
                check(name, ok);
            }
            // Si La CPU No Tiene Lo Pedido, Uso El Motor Que Si Va
            CpuShaFeatures soloSse2{true, false, false};
            check("Auto en Atom (solo SSE2) -> SSE2 x4",
                  selectShaEngine("auto", soloSse2) == ShaEngine::Sse2x4);
            check("Pedir shani sin SHA-NI cae a SSE2 x4",
                  selectShaEngine("shani", soloSse2) == ShaEngine::Sse2x4);
            CpuShaFeatures nada{false, false, false};
            check("Sin SIMD -> escalar",
                  selectShaEngine("auto", nada) == ShaEngine::Scalar);
            check("Forzar escalar se respeta",
                  selectShaEngine("escalar", cpu) == ShaEngine::Scalar);
            // Escaneo Con Corte Temprano: Ni Un Candidato Perdido Ni Uno
            // Inventado, Y El Hash Del Candidato Entero E Identico.
            {
                uint32_t ns[130];
                uint8_t ref[130][32];
                for (int i = 0; i < 130; i++)
                    ns[i] = uint32_t(i) * 2654435761u;
                hashHeaderNonces(ShaEngine::Scalar, core, ns, 130, ref);
                for (double diff : {0.00015, 0.03, 1.0, 100.0, 1e-9})
                {
                    uint64_t thr = difficultyThreshold(diff);
                    for (ShaEngine e : {ShaEngine::Scalar, ShaEngine::Sse2x4,
                                        ShaEngine::Avx2x8, ShaEngine::ShaNi})
                    {
                        if (!shaEngineAvailable(e, cpu))
                            continue;
                        int candIdx[130];
                        uint8_t candHash[130][32];
                        int nc = scanHeaderNonces(e, core, ns, 130, thr,
                                                  candIdx, candHash);
                        bool ok = true;
                        int esperado = 0;
                        for (int i = 0; i < 130; i++)
                            if (hashTop64(ref[i]) <= thr)
                                esperado++;
                        if (nc != esperado)
                            ok = false;
                        for (int c = 0; c < nc && ok; c++)
                            if (candIdx[c] < 0 || candIdx[c] >= 130 ||
                                memcmp(candHash[c], ref[candIdx[c]], 32) != 0 ||
                                hashTop64(candHash[c]) > thr)
                                ok = false;
                        char name[80];
                        snprintf(name, sizeof name,
                                 "Escaneo %s diff %g = completo",
                                 shaEngineName(e), diff);
                        check(name, ok);
                    }
                }
            }
        }

        check("55.12 KH/s", formatHashrate(55120) == "55.12 KH/s");
        check("999.99 KH/s", formatHashrate(999990) == "999.99 KH/s");
        check("1000 KH/s -> 1.00 MH/s", formatHashrate(1000000) == "1.00 MH/s");
        check("12345.6 KH/s -> 12.35 MH/s", formatHashrate(12345600) == "12.35 MH/s");
        auto huge = formatHashrateVariants(9.8765e14);
        check("Valor enorme recorta decimales",
              huge.size() == 3 && huge[0].size() > huge[2].size() &&
                  huge[2].find('.') == std::string::npos);
        printf("       enorme: %s | %s | %s\n", huge[0].c_str(), huge[1].c_str(),
               huge[2].c_str());
        check("0 H/s", formatHashrate(0) == "0.00 H/s");

        check("Telegram clamp minimo 5", clampTelegramMinutes(1) == 5);
        check("Telegram clamp maximo 1440", clampTelegramMinutes(9999) == 1440);
        check("Telegram 120 se queda", clampTelegramMinutes(120) == 120);
        check("Romanos 2026", romanNumerals(2026) == "MMXXVI");
        check("Factorizacion 360", factorizeText(360) == "2e3 * 3e2 * 5");
        check("Factorizacion primo", factorizeText(97) == "97 ( PRIMO )");
        check("Luna exacta 16/12/2026 23:37:40 CET = 47.146",
              lunaPorcentajeExacto(1797460660) > 47.1455 &&
                  lunaPorcentajeExacto(1797460660) < 47.1465);
        {
            TelegramData d;
            d.nowEpoch = 1765713600; // Fecha Fija, Para Que Salga Siempre Igual
            d.startEpoch = d.nowEpoch - 90061;
            d.miningSeconds = 90061;
            d.hashrateText = "12.35 MH/s";
            d.hashrateMaxText = "15.00 MH/s";
            d.hashrateMinText = "1.00 MH/s";
            d.sdSpaceText = "Espacio Libre En El SSD - 100/200 MB";
            d.pool = "pool.ejemplo";
            d.poolPort = 3334;
            d.wallet = "bc1qEJEMPLO";
            d.btcPriceText = "100000$";
            d.blockHeight = 900000;
            d.publicIp = "1.2.3.4";
            d.wifiText = "Red - PC";
            d.cryptoPrices = {{"BTC", 100000}, {"ETH", 3000}, {"XRP", 2}, {"ADA", 1}, {"SOL", 200}, {"BNB", 600}, {"DOGE", 0.3}, {"TRX", 0.2}, {"AVAX", 40}, {"LINK", 20}, {"SUI", 4}, {"DOT", 7}, {"LTC", 100}, {"BCH", 400}, {"XLM", 0.4}, {"UNI", 10}, {"NEAR", 5}, {"ATOM", 8}};
            d.cryptoOk = true;
            d.random1 = 360;
            d.random2 = 97;
            d.random3 = 1024;
            d.cifrasSeed = 42;
            std::string msg = buildTelegramMessage(d);
            check("Telegram cabecera M8AX", msg.find("DATOS DE MINER") != std::string::npos);
            check("Telegram HR adaptativo", msg.find("HR Actual - 12.35 MH/s") != std::string::npos);
            check("Telegram halving", msg.find("Bloques Restantes Para Halving") != std::string::npos);
            check("Telegram bloque criptos", msg.find("PRECIOS CRIPTO (USDT)") != std::string::npos);
            check("Telegram cifras", msg.find("DE LAS CIFRAS") != std::string::npos);
            check("Telegram pie By M8AX", msg.find("By M8AX Corp.") != std::string::npos);
            check("Telegram sin pasta", msg.find("SIN PASTA") != std::string::npos);
            check("Telegram SSD no MicroSD",
                  msg.find("Espacio Libre En El SSD") != std::string::npos &&
                      msg.find("MicroSD") == std::string::npos);
            check("Telegram Hace tras F.C.FW",
                  msg.find(" | Hace - ") != std::string::npos);
            check("Telegram Luna exacta",
                  msg.find("Luna Ilu. Al - ") != std::string::npos);
            check("Telegram sin temp CPU inventada",
                  msg.find("Temp. De CPU") == std::string::npos);
            printf("       mensaje Telegram: %zu caracteres\n", msg.size());
        }
        if (loadEmbeddedImages())
        {
            const HiResImage *hi = hiResImage(Img::Miner);
            check("Fondo x4 1280x680", hi && hi->w == 1280 && hi->h == 680 &&
                                           hi->px.size() == size_t(1280) * 680);
            const HiResImage *hi2 = hiResImage(Img::Miner);
            check("Fondo x4 sale de cache", hi && hi == hi2);
            const HiResImage *bot = hiResImage(Img::BottomPool);
            check("Barra x4 1280x280", bot && bot->w == 1280 && bot->h == 280);
            // Si Sale Un Color Plano, La Imagen No Se Ha Cargado Bien
            bool detalle = false;
            if (hi)
                for (size_t i = 1; i < hi->px.size(); i += 997)
                    if (hi->px[i] != hi->px[0])
                    {
                        detalle = true;
                        break;
                    }
            check("Fondo x4 con detalle", detalle);
        }
        else
        {
            printf("       sin blob de imagenes, fondo x4 no probado\n");
        }
        {
            std::filesystem::path tmp = std::filesystem::temp_directory_path() / "m8ax_sd_test";
            std::filesystem::remove_all(tmp);
            std::filesystem::create_directories(tmp);
            SdCard sd(tmp.string());
            check("SD init crea carpetas", sd.init());
            check("SD guarda telegram", sd.guardaTelegram("MENSAJE DE PRUEBA"));
            std::vector<SdCard::Entry> entries;
            check("SD lista logs", sd.list("", entries) && !entries.empty());
            check("SD no se sale de la carpeta", sd.resolve("../fuera").empty());
            // p=. No Borra Los Logs, Y Un %FF No Tumba Nada.
            check("SD p=. no borra la raiz", !sd.removePath(".") &&
                                                  !sd.removePath("./") &&
                                                  !sd.removePath("M8AX-2026/..") &&
                                                  sd.list("", entries));
            std::string roto = std::string("\xff", 1);
            std::string leido;
            check("SD UTF-8 roto no tumba",
                  sd.resolve(roto).empty() && !sd.readFile(roto, leido) &&
                      !sd.removePath(roto));
            check("SD escribe y borra fichero suyo",
                  sd.writeFile("Uploads/prueba.txt", "hola") &&
                      sd.readFile("Uploads/prueba.txt", leido) &&
                      leido == "hola" && sd.removePath("Uploads/prueba.txt"));
            check("Espacio libre dice SdCard",
                  sd.espacioTexto().find("Espacio Libre En La SdCard") == 0);
            std::filesystem::remove_all(tmp);
        }

        {
            auto reloj = [](int64_t ms, int hora, int wday, int mes, int dia)
            {
                LedClock c;
                c.nowMs = ms;
                c.hour = hora;
                c.minute = 15;
                c.wday = wday;
                c.month = mes;
                c.mday = dia;
                c.epochSec = 1765714500; // Minuto 15: Sin Pulso
                return c;
            };
            {
                LedController led;
                LedOutput o1 = led.tick(reloj(0, 12, 2, 6, 15), 2000000, 0, 0, false, false);
                LedOutput o2 = led.tick(reloj(1000, 12, 2, 6, 15), 2000000, 0, 0, false, false);
                LedOutput o3 = led.tick(reloj(2000, 12, 2, 6, 15), 2000000, 0, 0, false, false);
                check("LED HR>900 ciclo R-G-B",
                      o1.r == 255 && o1.g == 0 && o1.b == 0 &&
                          o2.g == 255 && o2.r == 0 && o3.b == 255 && o3.g == 0);
            }
            {
                LedController led;
                LedOutput o1 = led.tick(reloj(0, 12, 2, 6, 15), 500000, 0, 0, false, false);
                LedOutput o2 = led.tick(reloj(1000, 12, 2, 6, 15), 500000, 0, 0, false, false);
                check("LED HR<=900 azul fijo + R/G parpadeo",
                      o1.b == 255 && o1.r == 255 && o1.g == 255 &&
                          o2.b == 255 && o2.r == 0 && o2.g == 0);
            }
            {
                LedController led;
                LedOutput o1 = led.tick(reloj(0, 12, 2, 6, 15), 0, 0, 0, false, false);
                LedOutput o2 = led.tick(reloj(1000, 12, 2, 6, 15), 0, 0, 0, false, false);
                check("LED HR=0 azul fijo + rojo parpadeo",
                      o1.b == 255 && o1.r == 255 && o1.g == 0 &&
                          o2.b == 255 && o2.r == 0 && o2.g == 0);
            }
            {
                LedController led;
                LedOutput o = led.tick(reloj(0, 23, 2, 6, 15), 2000000, 0, 0, false, false);
                check("LED noche brillo 15", o.r == LED_BRILLO_NOCHE);
            }
            {
                LedController finde, semana;
                finde.tick(reloj(0, 12, 6, 6, 14), 2000000, 0, 0, false, false);
                LedOutput of = finde.tick(reloj(500, 12, 6, 6, 14), 2000000, 0, 0, false, false);
                semana.tick(reloj(0, 12, 2, 6, 15), 2000000, 0, 0, false, false);
                LedOutput os = semana.tick(reloj(500, 12, 2, 6, 15), 2000000, 0, 0, false, false);
                check("LED finde cambia a 500ms", of.g == 255 && os.r == 255);
            }
            // 10 De Marzo: Fiesta A Tope Aunque Sea De Noche. El 11 Ya No.
            {
                LedController led;
                bool tope = false;
                for (int i = 0; i < 20; i++)
                {
                    LedOutput o = led.tick(reloj(i * 80, 23, 2, 3, 10), 0, 0, 0, false, false);
                    if (o.r == 255 || o.g == 255 || o.b == 255)
                        tope = true;
                }
                LedController led2;
                LedOutput o = led2.tick(reloj(0, 23, 2, 3, 11), 0, 0, 0, false, false);
                check("LED 10/03 fiesta a tope, 11/03 normal tenue",
                      tope && o.b == LED_BRILLO_NOCHE);
            }
            // Fiesta De Bloque Solo Si Valids Sube Con El Programa Abierto.
            {
                LedController led;
                LedOutput o0 = led.tick(reloj(0, 12, 2, 6, 15), 2000000, 0, 0, false, false);
                bool sinFiesta = !led.fiestaActiva(0) && o0.beepMs == 0;
                LedOutput o1 = led.tick(reloj(100, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                LedOutput o1b = led.tick(reloj(180, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                LedOutput o1c = led.tick(reloj(280, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                led.tick(reloj(360, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                led.tick(reloj(460, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                led.tick(reloj(540, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                LedOutput o2 = led.tick(reloj(30100, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                LedOutput o3 = led.tick(reloj(30200, 12, 2, 6, 15), 2000000, 1, 0, false, true);
                LedOutput o4 = led.tick(reloj(60100, 12, 2, 6, 15), 2000000, 1, 0, false, false);
                bool fiesta = led.fiestaActiva(100) &&
                              led.fiestaActiva(100 + LED_FIESTA_BLOQUE_MS - 1) &&
                              !led.fiestaActiva(100 + LED_FIESTA_BLOQUE_MS + 1);
                check("LED fiesta bloque 12h con pi pi pi cada 30s",
                      sinFiesta && fiesta &&
                          o1.beepMs == PITIDO_BLOQUE_MS && o1b.beepMs == 0 &&
                          o1c.beepMs == PITIDO_BLOQUE_MS &&
                          o2.beepMs == PITIDO_BLOQUE_MS && o4.beepMs == 0);
                (void)o3;
            }
            // Las Posiciones De Los LEDs Que Quiero ( Numeracion De Las Pantallas = Interna + 1 )
            {
                auto eq = [](int s, int x, int y)
                {
                    LedPos p = ledPosicion(s);
                    return p.x == x && p.y == y;
                };
                // 2 px Mas Abajo, Menos La Fila Inferior, Que Pisa Los Precios.
                check("LED posiciones P1/P18/P21/P42-45 (2px abajo)",
                      eq(0, 205, 115) && eq(17, 216, 6) && eq(20, 292, 104) &&
                          eq(41, 234, 12) && eq(42, 234, 12) && eq(43, 234, 12) &&
                          eq(44, 234, 12));
            }
            {
                uint64_t libre = leerRamLibreMB(), total = leerRamTotalMB();
                check("RAM libre/total MB", libre > 0 && total >= libre);
            }
            // Pulso De Hora En Punto: Pi Pi ( 70 ms, Hueco De 110, 70 ) Con Pitidos
            {
                LedController led;
                LedClock c = reloj(0, 12, 2, 6, 15);
                c.minute = 0;
                c.epochSec = 1765713600; // En Punto
                LedOutput o1 = led.tick(c, 0, 0, 22, false, false);
                c.nowMs = 70;
                LedOutput o2 = led.tick(c, 0, 0, 22, false, false);
                c.nowMs = 180;
                LedOutput o3 = led.tick(c, 0, 0, 22, false, false);
                check("LED pulso hora pi pi",
                      o1.r == 255 && o1.beepMs == PITIDO_CORTO_MS &&
                          o2.r == 0 && o3.r == 255 && o3.beepMs == PITIDO_CORTO_MS);
            }
            // Pulso De Y Media: Un Destello Largo De 400 ms
            {
                LedController led;
                LedClock c = reloj(0, 12, 2, 6, 15);
                c.minute = 30;
                c.epochSec = 1765715400;
                LedOutput o1 = led.tick(c, 0, 0, 0, false, false);
                c.nowMs = 399;
                LedOutput o2 = led.tick(c, 0, 0, 0, false, false);
                c.nowMs = 400;
                LedOutput o3 = led.tick(c, 0, 0, 0, false, false);
                check("LED pulso y media piiii",
                      o1.r == 255 && o1.beepMs == PITIDO_LARGO_MS &&
                          o2.r == 255 && o3.beepMs == 0);
            }
            // El Apagado De La Web Manda Sobre Todo, Pero El Pitido Sigue
            {
                LedController led;
                LedClock c = reloj(0, 12, 2, 3, 10);
                LedOutput o = led.tick(c, 2000000, 0, 0, true, false);
                LedClock c2 = reloj(1000, 12, 2, 6, 15);
                c2.minute = 0;
                c2.epochSec = 1765713600;
                LedController led2;
                LedOutput o2 = led2.tick(c2, 0, 0, 0, true, false);
                check("LED apagado web manda, altavoz sigue",
                      o.r == 0 && o.g == 0 && o.b == 0 &&
                          o2.r == 0 && o2.beepMs == PITIDO_CORTO_MS);
            }
            // Normales Las Que Llaman A manejandoLeds. Halving, ECG, Banner, Primos Y SOS No.
            check("LED pantallas normales como el firmware",
                  ledPantallaNormal(0) && ledPantallaNormal(6) &&
                      ledPantallaNormal(17) && ledPantallaNormal(40) &&
                      ledPantallaNormal(45) && ledPantallaNormal(46) &&
                      ledPantallaNormal(47) && ledPantallaNormal(48) &&
                      ledPantallaNormal(49) &&
                      !ledPantallaNormal(4) && !ledPantallaNormal(7) &&
                      !ledPantallaNormal(18) && !ledPantallaNormal(19) &&
                      !ledPantallaNormal(50));
            // En Juego Va A Tope Aunque Sea De Noche, Como digitalWrite En La Placa.
            {
                LedController led;
                led.tick(reloj(0, 23, 2, 6, 15), 0, 0, 22, false, false);
                gameLedFlash(true, false, false, 15); // Tetris: Pieza Que Baja, Rojo
                LedOutput o = led.tick(reloj(80, 23, 2, 6, 15), 0, 0, 22, false, false);
                check("LED juego destellos a tope de noche", o.r == 255);
                gameLedOff();
            }
        }

        // El Puerto De config.ini Es El Que Sale En Pantalla Y Abre El Servidor.
        {
            std::string ruta = "m8ax-selftest-config.ini";
            {
                std::ofstream f(ruta, std::ios::binary);
                f << "\xEF\xBB\xBF[web]\r\npuerto_web = 9090 ; el mio\r\n";
            }
            Config cfg = loadConfig(ruta);
            std::remove(ruta.c_str());
            check("Config puerto_web 9090 (con BOM y CRLF)", cfg.webPort == 9090);
            check("Pool por defecto solobtc.nmminer.com:3333",
                  Config().pool == "solobtc.nmminer.com" && Config().port == 3333);
            check("Config sin lugar fijo por defecto", !cfg.lugarFijo());
            // Cartelito «Modo Auto On/Off»: Al Avisar Se Ve Y Guarda El Valor
            {
                AppState st;
                check("Cartel Modo Auto oculto al arrancar",
                      !st.cartelModoAutoVisible());
                st.avisaModoAuto(true);
                check("Cartel Modo Auto On visible",
                      st.cartelModoAutoVisible() && st.autoCartelOn.load());
                st.avisaModoAuto(false);
                check("Cartel Modo Auto Off visible",
                      st.cartelModoAutoVisible() && !st.autoCartelOn.load());
            }
            // El config De Ejemplo Ya No Pide Coordenadas: Automatico Por IP
            {
                std::string ruta2 = "m8ax-selftest-defecto.ini";
                writeDefaultConfig(ruta2);
                std::ifstream f2(ruta2);
                std::string todo((std::istreambuf_iterator<char>(f2)),
                                 std::istreambuf_iterator<char>());
                std::remove(ruta2.c_str());
                check("Config de ejemplo sin seccion lugar",
                      todo.find("[lugar]") == std::string::npos &&
                          todo.find("latitud") == std::string::npos);
            }
        }

        // Romanos Siempre En Mayusculas Y Lugar Fijo De config.ini.
        {
            check("Titulo romanos III/II en mayusculas",
                  tituloM8AX("... DATOS NERD III ...") == "... Datos Nerd III ..." &&
                      tituloM8AX("... DATOS NERD II ...") == "... Datos Nerd II ..." &&
                      tituloM8AX("... DATOS NERD I ...") == "... Datos Nerd I ...");
            std::string ruta = "m8ax-selftest-lugar.ini";
            {
                std::ofstream f(ruta, std::ios::binary);
                f << "[lugar]\r\nlatitud = 42,36\r\nlongitud = -8,71\r\nciudad = Mi Pueblo\r\n";
            }
            Config cfg = loadConfig(ruta);
            std::remove(ruta.c_str());
            check("Config lugar fijo lat/lon con coma decimal",
                  cfg.lugarFijo() && cfg.latFija > 42.35 && cfg.latFija < 42.37 &&
                      cfg.lonFija < -8.70 && cfg.lonFija > -8.72 &&
                      cfg.ciudadFija == "Mi Pueblo");
        }

        // Subscribe: Primero El Nombre Largo, Si No Entra Un Reintento Con
        // NerdMinerV2M8AXAndroid, Sin Barra.
        {
            const std::vector<std::string> uas = subscribeUserAgents();
            check("Nombre subscribe primero el original con BARRA",
                  uas.size() == 2 &&
                      uas[0] == "NerdMinerV2-MvIiIaX.M8AX-----YouTube.Com-BARRA-M8AX/V10.03.77");
            check("Nombre subscribe reintento sin barra",
                  uas.size() == 2 && uas[1] == "NerdMinerV2M8AXAndroid");
        }

        {
            SubscribeResult sub;
            std::string err;
            // Clasica: Id Primero, Result [[Subs], Extranonce1, Tamano]
            check("Subscribe clasico",
                  parseSubscribeResponse(
                      "{\"id\":1,\"result\":[[[\"mining.set_difficulty\",\"a\"],"
                      "[\"mining.notify\",\"b\"]],\"f80012ab\",4],\"error\":null}",
                      sub, err) &&
                      sub.extranonce1Hex == "f80012ab" && sub.extranonce2Size == 4);
            // Orden Bitronics: Result Primero E id/error Despues. Con El Metodo Viejo El Tamano Salia De
            // Tras La Ultima Coma: "Error":null, O Sea 0.
            check("Subscribe result primero id/error despues",
                  parseSubscribeResponse(
                      "{\"result\":[[[\"mining.notify\",\"b\"]],\"00ff\",8],"
                      "\"id\":1,\"error\":null}",
                      sub, err) &&
                      sub.extranonce1Hex == "00ff" && sub.extranonce2Size == 8);
            // Id Como Cadena Y Tamano Como Cadena
            check("Subscribe id y tamano como cadena",
                  parseSubscribeResponse(
                      "{\"error\":null,\"id\":\"1\",\"result\":[[],\"abcd\",\"2\"]}",
                      sub, err) &&
                      sub.extranonce1Hex == "abcd" && sub.extranonce2Size == 2);
            // Sin Subs Y Extranonce1 Corto E Impar
            check("Subscribe sin subs, extranonce1 impar",
                  parseSubscribeResponse(
                      "{\"id\":1,\"result\":[\"abc\",4],\"error\":null}", sub, err) &&
                      sub.extranonce1Hex == "0abc" && sub.extranonce2Size == 4);
            // Rechazo De La Pool: Error No Null, Con Su Motivo Concreto
            check("Subscribe rechazado con error de pool",
                  !parseSubscribeResponse(
                      "{\"id\":1,\"result\":null,\"error\":[20,\"UA no admitido\",null]}",
                      sub, err) &&
                      err.find("UA no admitido") != std::string::npos);
            // Si Llega Una Notificacion En Medio, Esa No Es La Respuesta Al Subscribe
            check("Notify no se confunde con subscribe",
                  !parseSubscribeResponse(
                      "{\"params\":[0.001],\"id\":null,"
                      "\"method\":\"mining.set_difficulty\"}",
                      sub, err));
            // El Id De Respuesta Puede Venir Como Venga, Y El Id Null Lo Descarto
            int rid = 0;
            check("Id respuesta cadena y null",
                  parseStratumResponseId("{\"result\":true,\"id\":\"7\"}", rid, err) &&
                      rid == 7 &&
                      !parseStratumResponseId("{\"id\":null,\"result\":true}", rid, err));
            // Notify Con Params Primero ( Bitronics ): Merkle Sin Colar Version Ni Nbits
            NotifyJob nj;
            check("Notify params primero",
                  parseMiningNotify(
                      "{\"params\":[\"job1\",\"" + std::string(64, '0') +
                          "\",\"01000000\",\"ffffffff\","
                          "[],\"20000000\",\"1d00ffff\",\"65f00000\",true],"
                          "\"id\":null,\"method\":\"mining.notify\"}",
                      nj, err) &&
                      nj.jobId == "job1" && nj.merkleHex.empty() &&
                      nj.versionHex == "20000000" && nj.cleanJobs);
        }

        {
            LedController lc;
            LedClock c;
            c.nowMs = 100000;
            c.epochSec = 100000;
            c.hour = 12;
            c.minute = 15;
            c.wday = 2;
            c.month = 6;
            c.mday = 15;
            // En Un Juego ( 24, Galaxian ) Manda Lo Que Escribe El Juego
            lc.tick(c, 24e6, 0, 24, false, false);
            gameLedFlash(false, true, false, 110); // Matar Un Alien: Verde
            LedOutput o = lc.tick(c, 24e6, 0, 24, false, false);
            check("LED juego: verde al matar (Galaxian)", o.g == 255 && o.r == 0 && o.b == 0);
            // Si El Juego No Escribe Nada, No Me Inventes Un Destello
            gameLedOff();
            o = lc.tick(c, 24e6, 0, 24, false, false);
            check("LED juego: sin destello generico", o.r == 0 && o.g == 0 && o.b == 0);
            // Al Cambiar De Pantalla Se Apagan ( ledsLibres )
            gameLedSet(true, true, true);
            o = lc.tick(c, 24e6, 0, 25, false, false);
            check("LED juego: cambio de pantalla apaga", o.r == 0 && o.g == 0 && o.b == 0);
            // Bloque Minado: Aviso ES/EN Y El Clic Lo Apaga
            o = lc.tick(c, 24e6, 1, 0, false, false);
            bool ing = true;
            check("Bloque: aviso visible ES", lc.avisoBloqueVisible(c.nowMs + 1000, ing) && !ing);
            check("Bloque: aviso oculto 3-5 s", !lc.avisoBloqueVisible(c.nowMs + 4000, ing));
            check("Bloque: aviso EN al siguiente ciclo",
                  lc.avisoBloqueVisible(c.nowMs + 6000, ing) && ing);
            lc.tick(c, 24e6, 1, 0, false, true);
            check("Bloque: clic apaga el aviso", !lc.avisoBloqueActivo());
            // Cumpleanos El 10 De Marzo: Fiesta En Pantalla Normal, Sin Pisar Los Juegos
            LedClock cb = c;
            cb.month = 3;
            cb.mday = 10;
            cb.nowMs = 200000;
            gameLedOff();
            o = lc.tick(cb, 24e6, 1, 24, false, false);
            check("Cumple: no pisa los juegos", o.r == 0 && o.g == 0 && o.b == 0);
            bool algunColor = false;
            for (int i = 0; i < 20; i++)
            {
                cb.nowMs += 100;
                o = lc.tick(cb, 24e6, 1, 0, false, false);
                if (o.r || o.g || o.b)
                    algunColor = true;
            }
            check("Cumple: fiesta LED en pantalla normal", algunColor);
            // Navidad: Epoca Y Horario Exactos Del Firmware
            check("Navidad: epoca 20dic-6ene",
                  esEpocaNavidad(12, 20) && esEpocaNavidad(12, 25) &&
                      esEpocaNavidad(1, 1) && esEpocaNavidad(1, 6) &&
                      !esEpocaNavidad(12, 19) && !esEpocaNavidad(1, 7) &&
                      !esEpocaNavidad(6, 15));
            check("Navidad: horario dias pares y media hora par",
                  navidadHorario(12, 24, 20, 30) && !navidadHorario(12, 25, 20, 30) &&
                      !navidadHorario(12, 24, 21, 30) && !navidadHorario(12, 24, 20, 0) &&
                      navidadHorario(1, 2, 0, 30) && !navidadHorario(12, 24, 18, 30));
        }

        // Revision Claude: clean_jobs, Suelo, Extranonce Largo, Web.
        check("clean_jobs=false deja share anterior",
              shareJobAceptable("job2", "job1", "job1") &&
                  shareJobAceptable("job2", "job1", "job2") &&
                  !shareJobAceptable("job2", "", "job1") &&
                  !shareJobAceptable("job2", "job1", "job0"));
        check("Rechazo dificultad baja por codigo 23",
              esRechazoDificultadBaja(
                  "{\"id\":4,\"result\":false,\"error\":[23,\"Low difficulty share\",null]}"));
        check("Not allowed no es dificultad baja",
              !esRechazoDificultadBaja(
                  "{\"id\":4,\"result\":false,\"error\":[21,\"Job not found, not allowed\",null]}") &&
                  !esRechazoDificultadBaja(
                      "{\"id\":4,\"result\":false,\"error\":[20,\"Difficulty is fine\",null]}"));
        check("Extranonce2 de 8 bytes sin desplazar de mas",
              extranonce2Byte(0x11223344u, 8, 0) == 0 &&
                  extranonce2Byte(0x11223344u, 8, 3) == 0 &&
                  extranonce2Byte(0x11223344u, 8, 4) == 0x11 &&
                  extranonce2Byte(0x11223344u, 8, 7) == 0x44 &&
                  extranonce2Byte(0x11223344u, 4, 0) == 0x11);
        check("Web Host de casa si, dominio de fuera no",
              webHostValido("192.168.1.50:8080", 8080) &&
                  webHostValido("localhost:8080", 8080) &&
                  webHostValido("MI-PC:8080", 8080) &&
                  webHostValido("mi-pc.local:8080", 8080) &&
                  !webHostValido("malicioso.example.com:8080", 8080) &&
                  !webHostValido("192.168.1.50:9999", 8080));
        check("Web Origin propio si, ajeno no",
              webOrigenValido("http://192.168.1.50:8080", "192.168.1.50:8080",
                              8080) &&
                  !webOrigenValido("https://malicioso.example.com",
                                   "192.168.1.50:8080", 8080));
        check("Animo condicion del firmware",
              animoToca(10031977u, 20, 16) && !animoToca(10031978u, 20, 16) &&
                  !animoToca(0u, 21, 16) && !animoToca(0u, 19, 16) &&
                  !animoToca(0u, 20, 17));
        // Reparto De Nucleos: En Un Hibrido Tipo 12300H ( 4 P Con
        // Hyperthread Y 8 E ), Primero Los P, Luego Los E Enteros Y
        // Los Hyperthread Al Final. Con 14 Hilos Quedan Fuera Dos
        // Hyperthread, Que Es Lo Que Deja El PC Usable.
        check("Nucleos hibrido 4P+8E: P, E enteros, hyperthread",
              ordenNucleosMineros({{1, {0, 1}}, {1, {2, 3}}, {1, {4, 5}},
                                   {1, {6, 7}}, {0, {8}}, {0, {9}},
                                   {0, {10}}, {0, {11}}, {0, {12}},
                                   {0, {13}}, {0, {14}}, {0, {15}}}) ==
                  std::vector<int>({0, 2, 4, 6, 8, 9, 10, 11, 12, 13, 14,
                                    15, 1, 3, 5, 7}));
        // Sin Hibrido, Como Mi 10210U: Fisicos Primero Y Luego
        // Hyperthread, Igual Que Antes De Todo Esto.
        check("Nucleos no hibrido: fisicos y luego hyperthread",
              ordenNucleosMineros(
                  {{0, {0, 1}}, {0, {2, 3}}, {0, {4, 5}}, {0, {6, 7}}}) ==
                  std::vector<int>({0, 2, 4, 6, 1, 3, 5, 7}));
        check("Nucleos sin topologia: orden vacio",
              ordenNucleosMineros({}).empty() &&
                  ordenNucleosMineros({{0, {3}}}) == std::vector<int>({3}));

        printf(failures == 0 ? "\nSELFTEST OK - todo correcto\n"
                             : "\nSELFTEST FALLO - %d pruebas mal\n",
               failures);
        return failures == 0 ? 0 : 1;
    }

    int runBenchmark()
    {
        static const uint8_t genesis[80] = {
            0x01, 0x00, 0x00, 0x00,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0x3b, 0xa3, 0xed, 0xfd, 0x7a, 0x7b, 0x12, 0xb2, 0x7a, 0xc7, 0x2c, 0x3e, 0x67, 0x76, 0x8f, 0x61,
            0x7f, 0xc8, 0x1b, 0xc3, 0x88, 0x8a, 0x51, 0x32, 0x3a, 0x9f, 0xb8, 0xaa, 0x4b, 0x1e, 0x5e, 0x4a,
            0x29, 0xab, 0x5f, 0x49, 0xff, 0xff, 0x00, 0x1d, 0x1d, 0xac, 0x2b, 0x7c};
        MinerJobCore core = prepareHeader(genesis);
        CpuShaFeatures cpu = detectCpuShaFeatures();
        printf("M8AX - Benchmark motores SHA-256 (1 hilo, doble SHA cabecera)\n");
        printf("CPU: SSE2=%d AVX2=%d SHA-NI=%d -> auto=%s\n",
               cpu.sse2, cpu.avx2, cpu.shaNi,
               shaEngineName(selectShaEngine("auto", cpu)));
        double scalarRate = 0;
        for (ShaEngine e : {ShaEngine::Scalar, ShaEngine::Sse2x4,
                            ShaEngine::Avx2x8, ShaEngine::ShaNi})
        {
            if (!shaEngineAvailable(e, cpu))
            {
                printf("%-8s no disponible en esta CPU\n", shaEngineName(e));
                continue;
            }
            const int kChunk = 64;
            uint32_t nonces[kChunk];
            uint8_t hashes[kChunk][32];
            uint64_t total = 0, acc = 0;
            auto t0 = std::chrono::steady_clock::now();
            double elapsed = 0;
            while (elapsed < 1.5)
            {
                for (int r = 0; r < 250; r++)
                {
                    for (int i = 0; i < kChunk; i++)
                        nonces[i] = uint32_t(total) + i;
                    hashHeaderNonces(e, core, nonces, kChunk, hashes);
                    acc += hashes[0][31] + hashes[kChunk - 1][0];
                    total += kChunk;
                }
                elapsed = std::chrono::duration<double>(
                              std::chrono::steady_clock::now() - t0)
                              .count();
            }
            double rate = double(total) / elapsed / 1e6;
            if (e == ShaEngine::Scalar)
                scalarRate = rate;
            printf("%-8s %8.2f MH/s por hilo  (%.2fx escalar, acc %llu)\n",
                   shaEngineName(e), rate,
                   scalarRate > 0 ? rate / scalarRate : 1.0,
                   (unsigned long long)acc);
        }
        return 0;
    }

}

#ifdef SELFTEST_STANDALONE
int main(int argc, char **argv)
{
    if (argc > 1 && std::string(argv[1]) == "--benchmark")
        return m8ax::runBenchmark();
    return m8ax::runSelfTest();
}
#endif