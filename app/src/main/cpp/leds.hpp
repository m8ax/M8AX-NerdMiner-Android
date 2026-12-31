// M8AX - Los 3 LEDs RGB De La CYD, Virtuales En El PC. Igual Que En Mi Firmware:
//   HR > 900 KH/s : Rojo, Verde, Azul De Uno En Uno. 0 < HR <= 900: Azul Fijo
//                   Y Rojo Y Verde Parpadeando. HR = 0: Azul Y Rojo, Algo Va Mal.
//   Noche 20-08 Tenue ( 15/255 ), Finde Cambios Cada 500 ms En Vez De 1000.
//   Bloque Minado: Fiesta 12 H Al Azar Cada 80 ms, Aviso ES/EN Cada 5 s Y
//                  "Pi Pi Pi" Cada 30 s Hasta El Clic. 10 De Marzo Igual, Mi Cumple.
//   Hora/Y Media: "Pi Pi" / "Piiii" En Cualquier Pantalla, Con Su Pitido.
//   Apagado Web Manda Sobre Todo, El Pitido Va Aparte. Juegos Con Sus Helpers
//   Originales, Sin Destellos Inventados. Navidad Sin LEDs Ni Pitidos Extra.
//   El Altavoz Solo Suena A La Hora, A Y Media Y Si Mino Un Bloque.
// El Reloj Me Lo Pasan Desde Fuera Para Poder Probarlo En El Selftest.
#pragma once
#include <cstdint>
#include <chrono>

namespace m8ax
{

    constexpr int LED_BRILLO_DIA = 255;
    constexpr int LED_BRILLO_NOCHE = 15;
    constexpr int64_t LED_MS_NORMAL = 1000;
    constexpr int64_t LED_MS_FINDE = 500;
    constexpr int64_t LED_MS_FIESTA = 80;
    constexpr int64_t LED_FIESTA_BLOQUE_MS = 12LL * 3600 * 1000; // 12 H, Que Un Bloque No Sale Cada Dia
    constexpr int PITIDO_CORTO_MS = 70;
    constexpr int PITIDO_HUECO_MS = 110;
    constexpr int PITIDO_LARGO_MS = 400;
    constexpr int PITIDO_BLOQUE_MS = 80; // SND_P_BLOQUE De Mi Firmware
    constexpr int PITIDO_BLOQUE_HUECO_MS = 100;
    constexpr int64_t PITIDO_BLOQUE_REPITE_MS = 30000; // SND_BLOQUE_REPITE_MS De Mi Firmware
    constexpr int SND_FREQ = 2000;                     // Hz, El Tono Casio De Mi Firmware

    struct LedClock
    {
        int64_t nowMs = 0;    // Monotono, Para Los Intervalos
        int64_t epochSec = 0; // Para Pillar La Hora En Punto / Y Media
        int hour = 12, minute = 0, second = 0;
        int wday = 1; // 0=domingo .. 6=sabado ( Como Struct Tm )
        int month = 1, mday = 1;
    };

    struct LedOutput
    {
        uint8_t r = 0, g = 0, b = 0;
        int beepFreq = 0, beepMs = 0; // Pitido De Este Tick ( 0 = Ninguno )
    };

    // Los Helpers De Cada Juego Escriben Aqui, LOW = Encendido Como En La CYD.
    // ledFlash() No Bloquea: Apunto La Hora De Apagado. Minimo 90 ms, Que Los
    // Flashes De 15-35 ms Del Original A 30 fps Casi Ni Se Pillaban.
    inline uint8_t g_gameLedR = 0, g_gameLedG = 0, g_gameLedB = 0;
    inline int64_t g_gameLedOffAtMs = -1;
    inline int64_t gameLedNowMs()
    {
        return (int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }
    inline void gameLedOff()
    {
        g_gameLedR = g_gameLedG = g_gameLedB = 0;
        g_gameLedOffAtMs = -1;
    }
    inline void gameLedWrite(int pin, int level)
    { // Pin 0=R,1=G,2=B; LOW(0)=encendido, Como En La Placa
        uint8_t v = level == 0 ? 255 : 0;
        if (pin == 0)
            g_gameLedR = v;
        else if (pin == 1)
            g_gameLedG = v;
        else if (pin == 2)
            g_gameLedB = v;
        g_gameLedOffAtMs = -1; // Escritura Directa: Manda Hasta Que Alguien Escriba Otra Cosa
    }
    inline void gameLedSet(bool r, bool g, bool b, uint8_t br = 255)
    {
        g_gameLedR = r ? br : 0;
        g_gameLedG = g ? br : 0;
        g_gameLedB = b ? br : 0;
        g_gameLedOffAtMs = -1;
    }
    inline void gameLedFlash(bool r, bool g, bool b, int ms)
    {
        gameLedSet(r, g, b);
        g_gameLedOffAtMs = gameLedNowMs() + (ms < 90 ? 90 : ms);
    }
    inline void gameLedFlashUntil(bool r, bool g, bool b, int64_t offAtMs)
    {
        gameLedSet(r, g, b);
        g_gameLedOffAtMs = offAtMs;
    }

    // Navidad Como nevarFelicita: 20 Dic - 6 Ene, Al Arrancar Y En Dias Pares
    // A Y Media En Horas Pares De Sus Franjas, Una Vez Por Hora.
    // Diciembre 100 Copos, Enero 200. Nieve 5 s + Texto 1,5 s.
    inline bool esEpocaNavidad(int month, int mday)
    {
        return (month == 12 && mday >= 20) || (month == 1 && mday <= 6);
    }
    inline bool navidadHorario(int month, int mday, int hour, int minute)
    {
        return esEpocaNavidad(month, mday) && minute == 30 && (hour % 2 == 0) &&
               ((hour >= 8 && hour <= 15) || (hour >= 19 && hour <= 23) || hour <= 2) &&
               (mday % 2 == 0);
    }

    // Animo Como mensajeAnimo De Mi Firmware: Dias Pares, Segundos
    // Pares Hasta El 20, Y El Azar Mandando. 6 Variantes, 3 Segundos.
    inline bool animoToca(uint32_t rnd, int second, int mday)
    {
        return rnd <= 10031977u && second <= 20 && second % 2 == 0 &&
               mday % 2 == 0;
    }

    // Normales: Las Que En Mi Firmware Llaman A manejandoLeds(), Miradas Una A Una.
    // Halving 4, ECG 7, Banner 18, Primos 19, Juegos Y SOS 50 No, Llevan Lo Suyo.
    // No Tocar, Que Asi Va En La CYD.
    static inline bool ledPantallaNormal(int screen)
    {
        switch (screen)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 5:
        case 6:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
        case 17:
        case 40:
        case 45:
        case 46:
        case 47:
        case 48: // Gracias
        case 49:
            return true;
        default:
            return false;
        }
    }

    class LedController
    {
    public:
        explicit LedController(uint32_t seed = 0x4D384158u) : rng_(seed ? seed : 1) {}

        // Al rearrancar dejo la celebracion a cero: ni se repite la
        // fiesta anterior ni pierdo un bloque que salga antes del
        // primer frame, que el contador nuevo tambien nace en 0.
        void reiniciaBloque()
        {
            validsPrev_ = 0;
            fiestaHastaMs_ = -1;
            avisoActivo_ = false;
            bloquePitidoPaso_ = -1;
            bloquePitidoSigueMs_ = -1;
        }

        // Touched = Clic En Este Tick: Apaga El Aviso De Bloque Y Su Pitido.
        LedOutput tick(const LedClock &c, double hashrateHs, uint64_t valids,
                       int screen, bool ledsOff, bool touched)
        {
            if (screen != lastScreen_)
            { // ledsLibres() Al Cambiar De Pantalla, Como En Mi Firmware
                lastScreen_ = screen;
                gameLedOff();
            }
            if (touched)
            { // toqueXY() Apaga El Aviso Y El Pitido De Bloque
                avisoActivo_ = false;
                bloquePitidoPaso_ = -1;
                bloquePitidoSigueMs_ = -1;
            }
            LedOutput out;
            const bool noche = (c.hour >= 20 || c.hour < 8);
            const bool finde = (c.wday == 0 || c.wday == 5 || c.wday == 6);
            const bool cumple = (c.month == 3 && c.mday == 10); // Mi Cumple, El Unico Que Hay
            const bool normal = ledPantallaNormal(screen);

            // El contador nace en 0, asi que si en el primer tick ya
            // va por encima ese bloque es de esta sesion y lo celebro.
            // Si baja es que he reiniciado: fuera la fiesta anterior.
            if ((int64_t)valids < validsPrev_)
                reiniciaBloque();
            if ((int64_t)valids > validsPrev_)
            {
                fiestaHastaMs_ = c.nowMs + LED_FIESTA_BLOQUE_MS;
                avisoActivo_ = true;
                avisoDesdeMs_ = c.nowMs;
                bloquePitidoSigueMs_ = c.nowMs;
            }
            validsPrev_ = (int64_t)valids;
            const bool fiesta = c.nowMs < fiestaHastaMs_;

            tickPulso(c, normal, noche, out);
            if (pulsoActivo_)
            {
                if (!ledsOff && pulsoOn_)
                {
                    uint8_t br = (uint8_t)(pulsoNoche_ && normal
                                               ? LED_BRILLO_NOCHE
                                               : LED_BRILLO_DIA);
                    out.r = out.g = out.b = br;
                }
                return out;
            }

            // El Pitido De Bloque Espera Al Pulso De Hora. Suena Aunque Los
            // LEDs Esten Apagados: Eso Lo Apaga Sonido = 0, No La Web.
            tickBloque(c, out);

            if (ledsOff)
                return out; // Apagados Desde La Web: Manda Sobre Todo

            // Cine 46 Normal, Salvo En La Fiesta BOOM, Que Escribe El.
            if (screen == 46 && g_gameLedOffAtMs >= 0 &&
                gameLedNowMs() < g_gameLedOffAtMs)
            {
                out.r = g_gameLedR;
                out.g = g_gameLedG;
                out.b = g_gameLedB;
                return out;
            }

            // Juegos A Tope Y Sin Brillo De Noche, Como En La Placa.
            // Mi Cumple Y La Fiesta De Bloque No Pisan Los Juegos.
            if (!normal)
            {
                if (g_gameLedOffAtMs >= 0 && gameLedNowMs() >= g_gameLedOffAtMs)
                    gameLedOff();
                out.r = g_gameLedR;
                out.g = g_gameLedG;
                out.b = g_gameLedB;
                return out;
            }

            // 10 De Marzo, Mi Dia.
            if (cumple)
            {
                if (c.nowMs - ultimoCambioMs_ >= LED_MS_FIESTA)
                {
                    ultimoCambioMs_ = c.nowMs;
                    paso_++;
                    if (paso_ % 8 == 0)
                        colorCumple_ = (uint8_t)(1 + rand() % 7);
                    mascara_ = (paso_ % 2 == 0) ? colorCumple_ : 0;
                }
                aplicaMascara(out, mascara_, LED_BRILLO_DIA);
                return out;
            }

            if (fiesta)
            {
                if (c.nowMs - ultimoCambioMs_ >= LED_MS_FIESTA)
                {
                    ultimoCambioMs_ = c.nowMs;
                    mascara_ = (uint8_t)(rand() % 8);
                }
                aplicaMascara(out, mascara_, LED_BRILLO_DIA);
                return out;
            }

            const uint8_t br = (uint8_t)(noche ? LED_BRILLO_NOCHE : LED_BRILLO_DIA);
            const int64_t ms = finde ? LED_MS_FINDE : LED_MS_NORMAL;
            if (c.nowMs - ultimoCambioMs_ >= ms)
            {
                ultimoCambioMs_ = c.nowMs;
                paso_++;
            }
            const double khs = hashrateHs / 1000.0;
            if (khs > 900.0)
            {
                uint8_t p = (uint8_t)(paso_ % 3);
                out.r = p == 0 ? br : 0;
                out.g = p == 1 ? br : 0;
                out.b = p == 2 ? br : 0;
            }
            else if (khs > 0.0)
            {
                bool on = (paso_ % 2 == 0);
                out.b = br;
                out.r = on ? br : 0;
                out.g = on ? br : 0;
            }
            else
            {
                out.b = br;
                out.g = 0;
                out.r = (paso_ % 2 == 0) ? br : 0;
            }
            return out;
        }

        bool fiestaActiva(int64_t nowMs) const { return nowMs < fiestaHastaMs_; }
        // Aviso De Bloque: Ciclo De 5 s, Visible 3 s, Alterna ES/EN.
        bool avisoBloqueVisible(int64_t nowMs, bool &ingles) const
        {
            if (!avisoActivo_)
                return false;
            int64_t t = nowMs - avisoDesdeMs_;
            ingles = ((t / 5000) % 2) == 1;
            return (t % 5000) < 3000;
        }
        bool avisoBloqueActivo() const { return avisoActivo_; }

    private:
        uint32_t rand()
        { // Xorshift32, Rapido Y Me Vale
            rng_ ^= rng_ << 13;
            rng_ ^= rng_ >> 17;
            rng_ ^= rng_ << 5;
            return rng_;
        }
        static void aplicaMascara(LedOutput &out, uint8_t m, uint8_t br)
        {
            out.r = (m & 1) ? br : 0;
            out.g = (m & 2) ? br : 0;
            out.b = (m & 4) ? br : 0;
        }

        // "Pi Pi Pi": 3 De 80 ms Con Huecos De 100, Como SND_P_BLOQUE.
        void tickBloque(const LedClock &c, LedOutput &out)
        {
            if (bloquePitidoPaso_ >= 0)
            {
                const int64_t dur = (bloquePitidoPaso_ % 2 == 0)
                                        ? PITIDO_BLOQUE_MS
                                        : PITIDO_BLOQUE_HUECO_MS;
                if (c.nowMs - bloquePitidoT_ < dur)
                    return;
                bloquePitidoT_ = c.nowMs;
                bloquePitidoPaso_++;
                if (bloquePitidoPaso_ >= 5)
                {
                    bloquePitidoPaso_ = -1;
                    return;
                }
                if (bloquePitidoPaso_ % 2 == 0)
                {
                    out.beepFreq = SND_FREQ;
                    out.beepMs = PITIDO_BLOQUE_MS;
                }
                return;
            }
            if (!avisoActivo_ || bloquePitidoSigueMs_ < 0)
                return;
            if (c.nowMs < bloquePitidoSigueMs_)
                return;
            bloquePitidoSigueMs_ = c.nowMs + PITIDO_BLOQUE_REPITE_MS;
            bloquePitidoPaso_ = 0;
            bloquePitidoT_ = c.nowMs;
            out.beepFreq = SND_FREQ;
            out.beepMs = PITIDO_BLOQUE_MS;
        }

        void tickPulso(const LedClock &c, bool /*Normal*/, bool noche,
                       LedOutput &out)
        {
            if (pulsoActivo_)
            {
                const bool hora = (pulsoTipo_ == 1);
                const int64_t dur = (pulsoPaso_ % 2 == 0)
                                        ? (hora ? PITIDO_CORTO_MS : PITIDO_LARGO_MS)
                                        : PITIDO_HUECO_MS;
                if (c.nowMs - pulsoT_ < dur)
                    return;
                pulsoT_ = c.nowMs;
                pulsoPaso_++;
                if (pulsoPaso_ >= (hora ? 3 : 1))
                {
                    pulsoActivo_ = false;
                    pulsoOn_ = false;
                }
                else
                {
                    pulsoOn_ = (pulsoPaso_ % 2 == 0);
                    if (pulsoOn_)
                    {
                        out.beepFreq = SND_FREQ;
                        out.beepMs = PITIDO_CORTO_MS;
                    }
                }
                return;
            }
            // Pillar El Slot De Media Hora ( Como M8axPitidoTick En Mi Firmware )
            if (c.epochSec < 1700000000LL)
                return; // Sin Hora Fiable No Hay Pulso, No Vaya A Pitar A Las 3 De La Manana
            const int64_t slot = c.epochSec / 1800;
            if (slot == pulsoSlot_)
            {
                pulsoUltimoEpoch_ = c.epochSec;
                return;
            }
            // Si El Bucle Estaba Bloqueado Justo En La Hora ( Menu Abierto,
            // Ventana Arrastrada ) Y Ya Es Y 01, El Pitido No Se Pierde:
            // Suena Al Volver, Si Cruce El Slot Desde El Tick Anterior.
            bool cruzado = pulsoUltimoEpoch_ > 0 &&
                           pulsoUltimoEpoch_ / 1800 < slot &&
                           c.epochSec - slot * 1800 < 120;
            pulsoUltimoEpoch_ = c.epochSec;
            if (c.minute % 30 != 0 && !cruzado)
                return;
            pulsoSlot_ = slot;
            int minutoSlot = c.minute - int((c.epochSec - slot * 1800) / 60);
            pulsoTipo_ = (minutoSlot % 60 == 0) ? 1 : 2;
            pulsoNoche_ = noche;
            pulsoPaso_ = 0;
            pulsoT_ = c.nowMs;
            pulsoActivo_ = true;
            pulsoOn_ = true;
            out.beepFreq = SND_FREQ;
            out.beepMs = (pulsoTipo_ == 1) ? PITIDO_CORTO_MS : PITIDO_LARGO_MS;
        }

        uint32_t rng_;
        int64_t ultimoCambioMs_ = -1000000;
        uint64_t paso_ = ~0ULL; // El Primer Cambio Lo Deja En 0 ( Rojo / Encendido )
        uint8_t mascara_ = 0;
        uint8_t colorCumple_ = 7;
        int64_t validsPrev_ = 0;
        int64_t fiestaHastaMs_ = -1;
        bool pulsoActivo_ = false;
        bool pulsoOn_ = false;
        bool pulsoNoche_ = false;
        int pulsoTipo_ = 0;
        int pulsoPaso_ = 0;
        int64_t pulsoT_ = 0;
        int64_t pulsoSlot_ = -1;
        int64_t pulsoUltimoEpoch_ = -1; // Para No Perder El Pitido Si El Bucle Se Bloquea
        int lastScreen_ = -1;
        bool avisoActivo_ = false;
        int64_t avisoDesdeMs_ = 0;
        int bloquePitidoPaso_ = -1; // -1 = No Esta Sonando El "Pi Pi Pi"
        int64_t bloquePitidoT_ = 0;
        int64_t bloquePitidoSigueMs_ = -1; // Cuando Toca Repetirlo ( Cada 30 s )
    };

    // Donde Van Los 3 LEDs En Cada Pantalla. Centro Del Grupo, Ocupan 35x11.
    // Revisado Pantalla A Pantalla: Cada Uno En Un Hueco Sin Tapar Nada.
    // Juegos Con HUD Arriba Al Centro ( 160,10 ), Animacion A Pantalla Completa
    // En El HUD Inferior ( 160,161 ), Nunca Sobre El Dibujo.
    struct LedPos
    {
        int x, y;
    };
    static inline LedPos ledPosicion(int screen)
    {
        static const LedPos POS[51] = {
            {205, 113}, // 0 Minero: Derecha Del Relojito, Bajo El 32-Bit Shares. No Lo Muevas
            {18, 4},    // 1 Precio: Arriba A La Izquierda, Como Pedi Yo
            {18, 4},    // 2 Reloj: Igual Que La 1
            {160, 161}, // 3 Grafica BTC: HUD Inferior, Entre % 24H Y El Rango
            {302, 8},   // 4 Halving: Bien Ahi, Ya Lo Di Por Bueno
            {224, 4},   // 5 Tiempo: Entre SOL/OPEN-METEO Y La Hora
            {226, 4},   // 6 Luna: Arriba, Sin Tapar La Hora
            {175, 8},   // 7 ECG: Entre Titulo Y corazon/BPM
            {302, 163}, // 8 Gran Hash: Abajo Derecha, Sobre La Barra De Precios
            {302, 8},   // 9 Hash Gigante: Bien Ahi, Ya Lo Di Por Bueno
            {301, 163}, // 10 Reloj Numeros: Abajo Derecha, Sin Rozar La Temp.
            {302, 162}, // 11 QR+Frases: Fuera De Los QR, Abajo Derecha
            {302, 162}, // 12 Datos: Abajo Derecha, Fuera Del Reloj
            {238, 161}, // 13 Calendario: Entre El mes/ano Y El Hashrate
            {288, 161}, // 14 MegaNerd: Abajo Derecha. En El Centro Tapaba La Factorizacion
            {302, 163}, // 15 Noticias: Abajo Derecha
            {302, 163}, // 16 Frases: Igual Que 15
            {216, 4},   // 17 Precios: En La Fila De La Hora, A Su Derecha. No Lo Muevas
            {302, 8},   // 18 Banner: Esquina, Es Lo Que Menos Tapa
            {160, 10},  // 19 Primos: Centro, Entre Hora Y Hash
            {292, 102}, // 20 Cifras: Debajo Del OBJ/S, Sin Pisar Los Aciertos
            {160, 10},  // 21 Hanoi: Centro Del HUD
            {160, 10},  // 22 Tetris: Centro Del HUD
            {115, 10},  // 23 Ajedrez: Desplazado, En 160 Tapaba El Punto De La TT
            {160, 10},  // 24 Galaxian: Centro Del HUD
            {160, 10},  // 25 Nemesis: Centro Del HUD
            {160, 10},  // 26 Asteroides: Centro Del HUD
            {160, 10},  // 27 Pong: Centro Del HUD
            {160, 161}, // 28 Krakout: HUD Inferior, Arriba Tapaba Los Ladrillos
            {160, 10},  // 29 Snake: Centro Del HUD
            {160, 10},  // 30 Flappy: Centro Del HUD
            {160, 161}, // 31 Doom: HUD Inferior, No Sobre La Vista 3D
            {160, 161}, // 32 Life: HUD Inferior, No Sobre Las Celulas
            {160, 161}, // 33 Fractales: HUD Inferior, No Sobre El Fractal
            {160, 10},  // 34 Fractal 3D: Centro Del HUD
            {160, 10},  // 35 Atractores: Centro Del HUD
            {160, 161}, // 36 Galaxias: HUD Inferior, No Sobre Las Galaxias
            {160, 161}, // 37 Lluvia: HUD Inferior, No Sobre La Lluvia
            {160, 10},  // 38 Acuario: Centro Del HUD
            {160, 161}, // 39 Demoscene: HUD Inferior, No Sobre El Efecto
            {302, 8},   // 40 Dado Y Moneda: Arriba Derecha
            {234, 10},  // 41 Notas: Izquierda De LUZ, 4 px Mas A La Izquierda
            {234, 10},  // 42 Calculadora: Igual Que Notas
            {234, 10},  // 43 Simon: Izquierda De LUZ, Sin Pisar El MH/s
            {234, 10},  // 44 Conecta 4: Igual Que Simon
            {205, 164}, // 45 QR: Derecha Del Hashrate, Fuera Del QR O No Lo Lee Ni El Movil
            {209, 4},   // 46 Pelicula: Derecha De La fecha/hora
            {302, 8},   // 47 Simulaciones: Arriba A La Derecha Del Todo
            {302, 8},   // 48 Gracias: Arriba Derecha
            {302, 8},   // 49 Mensaje: Esquina, Es Lo Que Menos Tapa
            {302, 8},   // 50 SOS: Arriba Derecha, Sobre Las Letras
        };
        if (screen < 0 || screen > 50)
            return {302, 10};
        LedPos p = POS[screen];
        // 2 px Mas Abajo, Menos La Fila Inferior, Que Pisaria Los Precios.
        if (p.y < 161)
            p.y += 2;
        return p;
    }
}