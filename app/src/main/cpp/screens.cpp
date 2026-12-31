// M8AX - Las 50 Pantallas De Mi Firmware, En Android, Y La Exclusiva Tras El Cine
// screens_blk0.cpp 0-9, screens_blk1.cpp 10-19, screens_blk2.cpp 20-29,
// screens_blk3.cpp 30-39, screens_blk4.cpp 40-50. Como En La CYD, Sin Inventar Nada.
#include "screens_common.hpp"

namespace m8ax
{

    static const char *NAMES[SCREEN_COUNT] = {
        "Minero - Pantalla Principal: Hashrate, Pool Y Datos De Minado",
        "Precio BTC - Precio En Grande, Altura De Bloque, Hashrate Y Fecha",
        "Reloj - Hora Y Fecha",
        "Gráfica BTC - Precio De Bitcoin De Las Últimas 24 Horas",
        "Halving - Cuenta Atrás Del Halving Y Fuegos Artificiales Con Cada Share",
        "Tiempo - Temperatura, Humedad, Presión, Viento, Lluvia, UV Y Previsión",
        "Astronomía - Luna Dibujada, Fase, Salida Y Puesta, Distancia Y Todos Sus Datos",
        "ECG Hashrate - Electro Con Los Últimos 30 Min De Hashrate",
        "Gran Hash - Hora, Fecha, Precio BTC A 1 Día Y 1 Semana Y Barra De Hash/s",
        "Hash Gigante - Hashrate En Números Gigantes Con Barra De Criptos",
        "Reloj Rico / No Rico - Hora, Fecha, KH/s, Bloques Válidos Y Barras De KH/s Y 24 H",
        "Frases Bitcoin - Frases Aleatorias Sobre Bitcoin",
        "Datos Del Minero - KH/s, WiFi, Ciudad, Temperatura Y Enlaces",
        "Calendario - Calendario Del Mes Con La Hora En Dígitos",
        "Factorización Nerd - Factorizando Números Y Datos Nerd ( GH/Día, GOPS, MOPS, TOPS )",
        "Noticias - Noticias Numeradas Con Hora, Fecha, KH/s, Temperatura Y Rico / No Rico",
        "Frases - Frases Numeradas Con Fecha, KH/s, Temperatura Y Rico / No Rico",
        "Precios Cripto - Los 18 Precios De Binance A La Vez, Con Flechas De Sube Y Baja",
        "Banner M8AX - Banner Animado ( Necesita RAM Libre )",
        "Primos - Cálculo De Números Primos",
        "Cifras - Juego De Cifras Que Se Resuelve Solo En Bucle",
        "Hanoi - Torres De Hanoi Resolviéndose Solas",
        "Tetris - Tetris Jugado Por La CPU",
        "Ajedrez - Partida De Ajedrez Entre Dos CPU",
        "Galaxian - Galaxian Jugado Por La CPU",
        "Nemesis - Matamarcianos Estilo Gradius",
        "Asteroides - Asteroides Jugado Por La CPU",
        "Pong - Pong Con Hashrate Y Hora",
        "Krakout - Rompeladrillos Estilo Arkanoid",
        "Snake - Snake Jugado Por La CPU",
        "Flappy Hash - Flappy Bird Con Tu Hashrate",
        "Doom - Demo 3D Estilo Doom",
        "Life - Juego De La Vida De Conway",
        "Fractales - Mandelbrot, Julia, Burning Ship, Tricorn Y Newton",
        "Fractal 3D - Fractales En 3D",
        "Atractores - Atractores Extraños",
        "Galaxias - Simulación De Galaxias",
        "Lluvia - Efecto De Lluvia Animada",
        "Acuario - Peces, Cangrejo Y Algas",
        "Demoscene - Efectos Calculados Pixel A Pixel",
        "Dado Y Moneda - El Dado Y La Moneda De La Suerte",
        "Notas - Bloc De Notas Con Teclado Táctil",
        "Calculadora - Calculadora Táctil",
        "Simon - Juego De Memoria Simon",
        "Conecta 4 - El 4 En Raya Contra La CPU",
        "QR Bitcoin - Código QR Para Donar Bitcoin Con KH/s",
        "Cine MSX - El Minero De M8AX, Película De 1 Minuto Con Fecha, Hora Y Hashrate",
        "Simulaciones - Pantalla Exclusiva Android: Luna, Sol, Piscina, Quijote Y Más Con Tu Hashrate",
        "Gracias - Agradecimiento Con Enlaces A YouTube Y PayPal",
        "Mensaje - Dibujo Enviado Desde La Web",
        "S O S - Fecha Y Hora, Hashrate Y S O S En Morse Parpadeando En Blanco Y Negro"};

    const char *screenName(int index)
    {
        if (index < 0 || index >= SCREEN_COUNT)
            return "?";
        return NAMES[index];
    }

    // Pantalla Sin Configurar: NEGRO Con Texto Legible. Nada De Escribir Sobre La Imagen Setup, Que No Se
    // Leia.
    static void drawSinConfig(ScreenContext &c)
    {
        c.gfx.clear(palette::BLACK);
        c.gfx.text(160, 40, "M8AX - NerdMiner Android", 24, palette::YELLOW, 1);
        c.gfx.text(160, 90, "Sin Configurar", 16, palette::WHITE, 1);
        c.gfx.text(160, 115, "Toca El Botón Config", 16, palette::WHITE, 1);
        c.gfx.text(160, 137, "Y Pon Tu Wallet", 16, palette::WHITE, 1);
        c.gfx.text(160, 162, "O Edita El config.ini", 16, palette::WHITE, 1);
        c.gfx.text(160, 190, "El config.ini Esta En SdCard/M8AX-NerdMiner", 12, palette::GRAY, 1);
    }

    // Pantalla Exclusiva Android: Mis Simulaciones De noDisplayDriver, Una
    // Detras De Otra. Al Entrar Empiezan De Cero Y El Automatico No
    // Pasa De Pantalla Hasta Que Acaban Todas.
    static std::string tiempoSim(double segundos)
    {
        // Mi convertirTiempoNoMinando Tal Cual.
        uint32_t s;
        if (!(segundos > 0))
            s = 0;
        else if (segundos > 4294967000.0)
            s = 4294967000UL;
        else
            s = uint32_t(segundos);
        char b[40];
        snprintf(b, sizeof b, "%02ud %02uh %02um %02us", s / 86400,
                 (s / 3600) % 24, (s / 60) % 60, s % 60);
        return b;
    }
    static std::string numSim(double v, int dec = 2)
    {
        char b[48];
        snprintf(b, sizeof b, "%.*f", dec, v);
        return b;
    }

    // Cuanto Dura Cada Simulacion En Pantalla A Mi Hashrate: Lo Que
    // Tardaria De Verdad, Pero Ni Menos De 10 s Ni Mas De 45 s, Que
    // Al Sol Serian Horas. Las De Ritmo, 15 s.
    static void duracionesSim(double kh, double dur[10])
    {
        double kmS = kh * 1000.0 * 64.0 * 2.5 / 1e6;
        double litrosS = (kh * 1000.0 * 64.0) * 0.00005;
        auto visual = [](double real)
        { return real <= 0 ? 15.0 : std::clamp(real, 10.0, 45.0); };
        auto para = [&](double km) { return kmS > 0 ? km / kmS : 0.0; };
        dur[0] = visual(0);
        dur[1] = visual(para(384400.0));
        dur[2] = visual(para(10921.0));
        dur[3] = visual(para(149600000.0));
        dur[4] = visual(para(1390900.0));
        dur[5] = visual(0);
        dur[6] = visual(litrosS > 0 ? 2500000.0 / litrosS : 0.0);
        dur[7] = visual(0);
        dur[8] = visual(0);
        dur[9] = visual(0);
    }
    static int g_sim = 0;
    static double g_simUltimaVez = -1.0;
    static double g_simFrac = 0.0;
    static bool g_simAcabada = false;
    void reiniciaSimulaciones(double timeSec)
    {
        g_sim = 0;
        g_simUltimaVez = timeSec;
        g_simFrac = 0.0;
        g_simAcabada = false;
    }
    bool simulacionesAcabadas(double timeSec, double hashrateHs)
    {
        if (g_simUltimaVez < 0 || timeSec < g_simUltimaVez)
            reiniciaSimulaciones(timeSec);
        if (g_simAcabada)
            return true;
        double dur[10];
        duracionesSim(hashrateHs / 1000.0, dur);
        // Sumo El Tiempo A La Velocidad De Mi Hashrate De Ahora:
        // Si Baja, Sube Mas Despacio, Pero Nunca Para Atras.
        double queda = timeSec - g_simUltimaVez;
        g_simUltimaVez = timeSec;
        while (queda > 0.0)
        {
            double falta = (1.0 - g_simFrac) * dur[g_sim];
            if (queda < falta)
            {
                g_simFrac += queda / dur[g_sim];
                break;
            }
            queda -= falta;
            if (g_sim == 9)
            {
                g_simFrac = 1.0;
                g_simAcabada = true;
                break;
            }
            g_sim++;
            g_simFrac = 0.0;
        }
        return g_simAcabada;
    }

    static void drawSimulaciones(ScreenContext &c)
    {
        double kh = c.stats.hashrate.load() / 1000.0;
        // Mis Calculos Exactos: Hash De 64 Caracteres A 2,5 mm.
        double kmS = kh * 1000.0 * 64.0 * 2.5 / 1e6;
        double litrosS = (kh * 1000.0 * 64.0) * 0.00005;
        double kmAndando = kh * 0.0007;
        double quijotesS = (kh * 1000.0 * 64.0) / 2034611.0;
        double mbS = (kh * 1000.0 * 64.0) / 1048576.0;
        double tbDia = mbS * 86400.0 / 1024.0 / 1024.0;
        auto tiempoPara = [&](double distanciaKm)
        { return kmS > 0 ? distanciaKm / kmS : 0.0; };

        struct Sim
        {
            const char *titulo;
            double durReal; // Segundos De Verdad A Mi Hashrate, 0 Si Es Ritmo
            double objetivo;
        };
        const Sim sims[10] = {
            {"Texto En Línea Recta", 0, 0},
            {"A La Luna", tiempoPara(384400.0), 384400.0},
            {"Circunferencia De La Luna", tiempoPara(10921.0), 10921.0},
            {"Al Sol", tiempoPara(149600000.0), 149600000.0},
            {"Diámetro Del Sol", tiempoPara(1390900.0), 1390900.0},
            {"Gotas De Agua", 0, 0},
            {"Piscina Olímpica", litrosS > 0 ? 2500000.0 / litrosS : 0.0, 2500000.0},
            {"Andando A Pasos", 0, 0},
            {"Libros Del Quijote", 0, 0},
            {"Hashes En TxT", 0, 0},
        };
        // Sin Automatico, Al Acabar Vuelven A Empezar. Con Automatico
        // Se Queda La Ultima Hasta Que El Programa Pase De Pantalla.
        if (g_simAcabada && !c.autoMode)
            reiniciaSimulaciones(c.timeSec);
        simulacionesAcabadas(c.timeSec, c.stats.hashrate.load());
        int sim = g_sim;
        double frac = std::clamp(g_simFrac, 0.0, 1.0);
        double t = c.timeSec;

        c.gfx.clear(col(4, 6, 20));
        scr::stars(c, 60, 7);
        scr::header(c, "Exclusiva Android", palette::CYAN);
        c.gfx.text(160, 28, sims[sim].titulo, 17, palette::YELLOW, 1);
        c.gfx.text(160, 48, formatHashrate(c.stats.hashrate.load()), 12,
                   palette::GRAY, 1);

        auto linea = [&](int y, const std::string &s, int size, Color colr)
        { c.gfx.text(160, y, s, size, colr, 1); };
        auto barra = [&](double f, Color colr)
        {
            c.gfx.rect(20, 196, 280, 12, palette::GRAY);
            c.gfx.fillRect(21, 197, int(278 * std::clamp(f, 0.0, 1.0)), 10, colr);
        };

        switch (sim)
        {
        case 0: // Texto
            linea(66, "Si Cada Hash (64 Caracteres) Se Escribiera", 11, palette::WHITE);
            linea(80, "En Línea Recta, Letra De Libro De 2,5 mm", 11, palette::WHITE);
            for (int fila = 0; fila < 4; fila++)
            {
                std::string s;
                int despl = int(t * 30 + fila * 17) % 16;
                const char *hex = "0123456789abcdef";
                for (int i = 0; i < 36; i++)
                    s += hex[(i + despl + fila * 5) % 16];
                c.gfx.text(160, 104 + fila * 14, s, 12, palette::GREEN, 1);
            }
            linea(166, "Generaría Texto A - " + numSim(kmS) + " Km/s", 15, palette::CYAN);
            barra(frac, palette::GREEN);
            break;
        case 1: // Luna
        case 3: // Sol
        {
            bool luna = sim == 1;
            c.gfx.circle(36, 128, 16, palette::SKY, true);
            c.gfx.text(36, 150, "Tierra", 10, palette::WHITE, 1);
            if (luna)
            {
                c.gfx.circle(284, 128, 13, col(222, 230, 240), true);
                c.gfx.circle(279, 123, 3, palette::GRAY, true);
                c.gfx.text(284, 150, "Luna", 10, palette::WHITE, 1);
            }
            else
            {
                c.gfx.circle(284, 128, 24, palette::YELLOW, true);
                c.gfx.circle(284, 128, 24, palette::ORANGE, false);
                c.gfx.text(284, 158, "Sol", 10, palette::WHITE, 1);
            }
            c.gfx.line(52, 128, luna ? 271 : 260, 128, palette::GRAY);
            int x = 52 + int(frac * ((luna ? 271 : 260) - 52));
            c.gfx.circle(x, 128, 4, palette::RED, true);
            c.gfx.line(x - 12, 128, x - 4, 128, palette::ORANGE);
            linea(66, luna ? "A La Luna Llegaríamos En" : "Al Sol Llegaríamos En",
                  13, palette::WHITE);
            linea(84, tiempoSim(sims[sim].durReal), 16, palette::CYAN);
            linea(172, std::string(luna ? "Distancia Luna - 384400 Km   "
                                        : "Distancia Sol - 149600000 Km   ") +
                           numSim(frac * sims[sim].objetivo, 0) + " Km",
                   11, palette::GRAY);
            barra(frac, palette::CYAN);
            break;
        }
        case 2: // Circunferencia Luna
        {
            c.gfx.circle(160, 136, 22, col(222, 230, 240), true);
            c.gfx.circle(151, 129, 5, palette::GRAY, true);
            c.gfx.circle(168, 144, 3, palette::GRAY, true);
            double ang = -1.5708 + frac * 6.28318;
            int x = 160 + int(std::cos(ang) * 28), y = 136 + int(std::sin(ang) * 28);
            c.gfx.circle(160, 136, 28, palette::GRAY, false);
            c.gfx.circle(x, y, 4, palette::RED, true);
            linea(66, "Recorreríamos La Circunferencia De La Luna En", 11, palette::WHITE);
            linea(82, tiempoSim(sims[sim].durReal), 15, palette::CYAN);
            linea(172, "Circunferencia Luna - 10921 Km   " +
                           numSim(frac * sims[sim].objetivo, 0) + " Km",
                   11, palette::GRAY);
            barra(frac, palette::CYAN);
            break;
        }
        case 4: // Diametro Sol
        {
            c.gfx.circle(160, 137, 32, palette::YELLOW, true);
            c.gfx.circle(160, 137, 32, palette::ORANGE, false);
            int x = 128 + int(frac * 64);
            c.gfx.line(128, 137, x, 137, palette::RED);
            c.gfx.circle(x, 137, 4, palette::RED, true);
            linea(66, "Recorreríamos El Diámetro Del Sol En", 12, palette::WHITE);
            linea(82, tiempoSim(sims[sim].durReal), 15, palette::CYAN);
            linea(174, "Diámetro Sol - 1390900 Km   " +
                           numSim(frac * sims[sim].objetivo, 0) + " Km",
                   11, palette::GRAY);
            barra(frac, palette::ORANGE);
            break;
        }
        case 5: // Gotas
            linea(66, "Si Cada Carácter De Un Hash Fuera", 12, palette::WHITE);
            linea(80, "Una Gota De Agua De 0,00005 Litros", 12, palette::WHITE);
            for (int i = 0; i < 28; i++)
            {
                int x = 24 + (i * 37) % 272;
                int y = 100 + int(std::fmod(t * (40 + (i % 5) * 14) + i * 23, 62.0));
                c.gfx.fillRect(x, y, 2, 5, palette::SKY);
            }
            linea(168, numSim(litrosS) + " Litros/s", 16, palette::CYAN);
            barra(frac, palette::SKY);
            break;
        case 6: // Piscina
        {
            linea(64, "Llenaríamos Una Piscina Olímpica En", 13, palette::WHITE);
            linea(80, tiempoSim(sims[sim].durReal), 15, palette::CYAN);
            c.gfx.rect(30, 104, 260, 66, palette::WHITE);
            int alto = int(64 * frac);
            c.gfx.fillRect(31, 104 + 65 - alto, 258, alto, palette::BLUE);
            for (int i = 1; i < 6; i++)
                c.gfx.line(30 + i * 43, 104, 30 + i * 43, 170, palette::GRAY);
            linea(176, "Piscina Olímpica - 2500000 Litros   " +
                           numSim(frac * sims[sim].objetivo, 0) + " Litros",
                   11, palette::GRAY);
            barra(frac, palette::BLUE);
            break;
        }
        case 7: // Andando
        {
            linea(64, "Si Cada KH/s Fuera Un Paso De 0,0007 Km", 12, palette::WHITE);
            linea(80, "Andarías A - " + numSim(kmAndando, 5) + " Km/s", 15, palette::CYAN);
            linea(98, numSim(kmAndando * 3600.0, 5) + " Km/h", 15, palette::CYAN);
            c.gfx.line(10, 172, 310, 172, palette::GRAY);
            int x = 30 + int(frac * 260);
            double paso = std::sin(t * 10.0);
            c.gfx.circle(x, 126, 7, palette::YELLOW, true);
            c.gfx.line(x, 133, x, 152, palette::WHITE);
            c.gfx.line(x, 152, x + int(paso * 12), 172, palette::WHITE);
            c.gfx.line(x, 152, x - int(paso * 12), 172, palette::WHITE);
            c.gfx.line(x, 138, x - int(paso * 10), 150, palette::WHITE);
            c.gfx.line(x, 138, x + int(paso * 10), 150, palette::WHITE);
            barra(frac, palette::GREEN);
            break;
        }
        case 8: // Quijote
            linea(64, "Libros Del Quijote Escritos", 13, palette::WHITE);
            linea(80, "Quijote - 2034611 Caracteres", 12, palette::GRAY);
            c.gfx.rect(105, 100, 110, 66, palette::BROWN);
            c.gfx.fillRect(110, 105, 100, 56, col(240, 230, 200));
            c.gfx.line(160, 105, 160, 161, palette::BROWN);
            for (int fila = 0; fila < 5; fila++)
            {
                c.gfx.line(116, 114 + fila * 10, 154, 114 + fila * 10, palette::GRAY);
                c.gfx.line(166, 114 + fila * 10, 204, 114 + fila * 10, palette::GRAY);
            }
            linea(174, numSim(quijotesS) + " QJS/s", 16, palette::CYAN);
            barra(frac, palette::BROWN);
            break;
        default: // TxT
            linea(64, "Si Grabamos Hashes En TxT", 13, palette::WHITE);
            linea(80, "La Velocidad Sería", 12, palette::WHITE);
            c.gfx.rect(110, 100, 100, 62, palette::GRAY);
            c.gfx.fillRect(115, 105, 90, 40, palette::DARK);
            for (int fila = 0; fila < 4; fila++)
            {
                int ancho = 20 + int(std::fmod(t * 60 + fila * 31, 62.0));
                c.gfx.fillRect(120, 110 + fila * 9, ancho, 4, palette::GREEN);
            }
            c.gfx.text(160, 148, "TxT", 11, palette::WHITE, 1);
            linea(172, numSim(mbS) + " MB/s - " + numSim(tbDia) + " TB/Día", 15,
                  palette::CYAN);
            barra(frac, palette::GREEN);
            break;
        }
        scr::footer(c);
    }

    void drawScreen(ScreenContext &ctx)
    {
        if (ctx.screenIndex == PANTALLA_SIMULACIONES)
        {
            drawSimulaciones(ctx);
            return;
        }
        if (ctx.screenIndex == 0 && ctx.cfg.walletIsExample())
        {
            drawSinConfig(ctx);
            return;
        }
        if (drawBlk0(ctx))
            return;
        if (drawBlk1(ctx))
            return;
        if (drawBlk2(ctx))
            return;
        if (drawBlk3(ctx))
            return;
        if (drawBlk4(ctx))
            return;
        ctx.gfx.clear(palette::BLACK);
    }
}