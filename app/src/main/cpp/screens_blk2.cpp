// M8AX - Pantallas 20 A 29 ( Los Juegos ), Como En Mi Firmware
// La Logica Y El Dibujo Salen De src/drivers/displays/esp23_2432s028r.cpp
// ( En Cada Bloque Pongo De Que Lineas Viene ). En La CYD Cada Juego Iba
// En Su Bucle De 5 s Con Tactil, LED, Serial Y printPoolData. En PC Los
// Pasos Salen De c.timeSec, Se Redibuja Todo Cada Frame Y printPoolData
// Es Scr::bottomBar(). La Hora Y Los KH/s Van En Su Sitio
// ( Scr::localNow()/scr::hashOrig() ). Si Pasa De 999.99 KH/s, La Unidad
// Cambia Sola ( Scr::hashUnit() ).
// - Tft.* Es Un Apano Sobre c.gfx: Colores RGB565 Con C565(), Texto 1/2/3
//   -> 8/16/24 px, Datum TL/TC/TR/MC. setTextPadding Se Ignora, Que Aqui
//   Se Redibuja Todo Cada Frame. pushColors Vuelca Los Pixeles Tal Cual
//   ( Ajedrez, Asteroides, Nemesis ). Mientras Corre La Logica El Apano Va
//   Apagado: Los Borrados A Trozos Sobran Si Luego Pinto Todo.
// - Millis() Sale De c.timeSec*1000 Mas Lo Que Avance El Reloj Dentro Del
//   Frame. Asi Vencen Los Plazos De Cifras ( 1200 ms ) Y Ajedrez ( 2000 ms,
//   Profundidad 10, TT De 2^10 ) Aunque El Frame Tarde. Micros() Es El De
//   Verdad ( El planCada De Asteroides Se Mide Como En La Placa; En PC Da
//   Casi Siempre El Minimo, 3 ). esp_random() Es Un Mt19937.
// - ledFlash()/digitalWrite() Van A Los LEDs Virtuales ( leds.hpp ).
//   Delay() Y vTaskDelay() No Hacen Nada.
// - Cifras Resuelve Una Cuenta Por Frame Como Mucho. El OBJ/S Se Mide Por
//   Ventana De 1 s. cifrasTelegram() No Viene, Eso Es De Telegram.
// - Entered(C) Es Salir Y Volver A Entrar: Hanoi, Galaxian, Nemesis,
//   Asteroides Y Snake Empiezan Partida Nueva ( Records Y Partidas Se
//   Quedan ). Ajedrez Suelta TT/killers/historial Y La Partida Sigue.
//   Cifras, Tetris, Pong Y Krakout Siguen Donde Iban. Frame Tarde: Tope
//   De Pasos 8 ( Hanoi 20 ); Pong/Krakout, Dt Con Tope 3.
#include "screens_common.hpp"
#include "leds.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

namespace m8ax
{
  namespace
  {

    using std::max;
    using std::min;

    static uint32_t g_virtMs = 0;
    static std::chrono::steady_clock::time_point g_syncReal = std::chrono::steady_clock::now();
    static inline unsigned long millis()
    {
      auto dt = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - g_syncReal)
                    .count();
      return (unsigned long)(g_virtMs + (uint32_t)dt);
    }
    static inline unsigned long micros()
    {
      static const auto t0 = std::chrono::steady_clock::now();
      return (unsigned long)std::chrono::duration_cast<std::chrono::microseconds>(
                 std::chrono::steady_clock::now() - t0)
          .count();
    }
    static inline uint32_t esp_random()
    {
      static std::mt19937 rng((uint32_t)std::random_device{}() ^ (uint32_t)micros());
      return rng();
    }
    // Tal Cual En Mi Firmware ( L378 ): Plazo Vencido Con Cuentas De 32 Bits, Que Millis() Da La Vuelta
    static inline bool m8axPlazoVencido(uint32_t ahoraMs, uint32_t limiteMs)
    {
      const uint32_t d = ahoraMs - limiteMs;
      return d < 0x80000000UL || (uint32_t)(limiteMs - ahoraMs) > 600000UL;
    }
    static inline void delay(unsigned long) {}
    static inline void vTaskDelay(int) {}
    static inline void digitalWrite(int pin, int level) { gameLedWrite(pin, level); }
    static inline void liberaPantallasMem() {}
    static const int LED_PIN = 0, LED_PIN_G = 1, LED_PIN_B = 2, LOW = 0, HIGH = 1;
    struct EspShim
    {
      size_t getMaxAllocHeap() { return (size_t)1 << 30; } // En PC Cabe De Sobra, La TT Siempre Entra
      size_t getFreeHeap() { return (size_t)1 << 30; }
    };
    static EspShim ESP;
#define CH_CEDE() ((void)0) // En La Placa Cedia CPU Al Minero; Aqui No Hay A Quien Cederle Nada

    static const uint16_t TFT_BLACK = 0x0000, TFT_WHITE = 0xFFFF, TFT_RED = 0xF800,
                          TFT_GREEN = 0x07E0, TFT_BLUE = 0x001F, TFT_CYAN = 0x07FF,
                          TFT_MAGENTA = 0xF81F, TFT_YELLOW = 0xFFE0, TFT_ORANGE = 0xFDA0,
                          TFT_NAVY = 0x000F, TFT_DARKGREY = 0x7BEF, TFT_LIGHTGREY = 0xD69A,
                          TFT_SKYBLUE = 0x867D;
    static const int TL_DATUM = 0, TC_DATUM = 1, TR_DATUM = 2, MC_DATUM = 3;

    struct TftShim
    {
      ScreenContext *c = nullptr;
      bool on = true;
      int textSize = 1;
      uint16_t textCol = TFT_WHITE;
      int datum = TL_DATUM;
      int winX = 0, winY = 0, winW = 0, curX = 0, curY = 0;

      bool ok() const { return c && on; }
      void fillRect(int x, int y, int w, int h, uint16_t col)
      {
        if (ok())
          c->gfx.fillRect(x, y, w, h, c565(col));
      }
      void drawRect(int x, int y, int w, int h, uint16_t col)
      {
        if (ok())
          c->gfx.rect(x, y, w, h, c565(col));
      }
      void drawFastHLine(int x, int y, int w, uint16_t col) { fillRect(x, y, w, 1, col); }
      void drawFastVLine(int x, int y, int h, uint16_t col) { fillRect(x, y, 1, h, col); }
      void fillCircle(int x, int y, int r, uint16_t col)
      {
        if (ok())
          c->gfx.fillCircle(x, y, r, c565(col));
      }
      void drawPixel(int x, int y, uint16_t col)
      {
        if (ok())
          c->gfx.pixel(x, y, c565(col));
      }
      void fillRoundRect(int x, int y, int w, int h, int r, uint16_t col)
      {
        if (ok())
          c->gfx.fillRoundRect(x, y, w, h, r, c565(col));
      }
      uint16_t color565(uint8_t r, uint8_t g, uint8_t b)
      {
        return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
      }
      void setFreeFont(const void *) {}
      void setTextFont(int) {}
      void setTextSize(int s) { textSize = s; }
      void setTextColor(uint16_t col) { textCol = col; }
      void setTextColor(uint16_t col, uint16_t) { textCol = col; }
      void setTextPadding(int) {}
      void setTextDatum(int d) { datum = d; }
      void drawString(const std::string &s, int x, int y)
      {
        if (!ok())
          return;
        int px = textSize * 8; // La Fuente TFT 1/2/3 Son 8/16/24 px, Ni Mas Ni Menos
        int align = (datum == TR_DATUM) ? 2 : (datum == TL_DATUM ? 0 : 1);
        if (datum == MC_DATUM)
          y -= px / 2;
        c->gfx.text(x, y, s, px, c565(textCol), align);
      }
      void drawString(const char *s, int x, int y) { drawString(std::string(s ? s : ""), x, y); }
      void startWrite() {}
      void endWrite() {}
      void setAddrWindow(int x, int y, int w, int h)
      {
        winX = curX = x;
        winY = curY = y;
        winW = w;
        (void)h;
      }
      void pushColors(const uint16_t *buf, int n, bool)
      {
        uint32_t *bits = ok() ? c->gfx.pixels() : nullptr;
        for (int i = 0; i < n; i++)
        {
          if (bits && (unsigned)curX < FB_W && (unsigned)curY < FB_H)
          {
            bits[curY * FB_W + curX] = rgb(c565(buf[i]));
            c->gfx.markDrawn(curX, curY); // Sprite Encima: No Es Fondo
          }
          if (++curX >= winX + winW)
          {
            curX = winX;
            curY++;
          }
        }
      }
    };
    static TftShim tft;

    struct Acc
    {
      double last = -1;
      double acc = 0;
      double delta(ScreenContext &c, bool entered, double acc0)
      {
        if (entered || last < 0)
        {
          last = c.timeSec;
          acc = acc0;
          return 0;
        }
        double d = (c.timeSec - last) * 1000.0;
        last = c.timeSec;
        if (d < 0)
          d = 0;
        acc += d;
        return d;
      }
      bool due(double stepMs, int &steps, int maxSteps)
      {
        if (acc < stepMs || steps >= maxSteps)
        {
          if (steps >= maxSteps)
            acc = 0; // Frame Muy Tarde: Se Tira Lo Que Sobra, Nada De Espirales
          return false;
        }
        acc -= stepMs;
        steps++;
        return true;
      }
    };

    static std::string horaStr()
    {
      auto tm = scr::localNow();
      char b[16];
      snprintf(b, sizeof(b), "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
      return b;
    }
    static void fondo(ScreenContext &c) { c.gfx.fillRect(0, 0, 320, 170, c565(TFT_BLACK)); }

    // Antes De Escribir El Hashrate Hay Que Tapar Su Hueco Con Negro ( En Los
    // Juegos 20-29 El Fondo Es Negro ). Si No, Se Ve El KH/s Viejo Debajo Del
    // MH/s. Rectangulo Justo: El Texto + 2 px Por Lado, De Y-1 A Y+17
    // ( Tamano 2 = 16 px ). Aqui No Hay Fondo Con KH/s Impreso.
    static void tapaHashHud(const char *b, int xRight, int y)
    {
      if (!tft.ok())
        return;
      int w = tft.c->gfx.textWidth(b, 16);
      tft.fillRect(xRight - w - 2, y - 1, w + 4, 18, TFT_BLACK);
    }

// ===== PONG: Mis Helpers De Siempre, L7948-8220 ( pongDrawHud Y ledFlash Los Usan Los Demas Juegos ) =====
#define PONG_YT 34  // Linea Superior Del Campo
#define PONG_YB 148 // Linea Inferior Del Campo
#define PONG_PW 4   // Ancho De Pala
#define PONG_PH 24  // Alto De Pala
#define PONG_BS 5   // Tamaño De La Bola
#define PONG_LX 8   // x De La Pala Izquierda (CPU2)
#define PONG_RX 308 // x De La Pala Derecha (CPU1)
#define PONG_SPEED0 2.4f
#define PONG_SPEEDMAX 6.0f
#define PONG_PADDLE_SPEED 3.0f
#define PONG_SLICE_MS 5000 // Tandas Largas = Menos Cortes Entre Tandas (El Tactil Se Atiende Dentro)

    struct PongState
    {
      bool init;
      float bx, by, vx, vy; // Bola (Esquina Superior Izquierda)
      float lp, rp;         // Y (Arriba) De Cada Pala
      float lerr, rerr;     // Error De Punteria De Cada CPU En Este Golpe
      int sL, sR;           // sL = CPU2 (Izquierda), sR = CPU1 (Derecha)
      unsigned long serveAt;
    };
    static PongState pg = {false};

    // Donde Llegara La Bola (Centro) A La x Indicada, Contando Rebotes En Las Paredes
    static float pongPredict(float bx, float by, float vx, float vy, float tx)
    {
      float top = PONG_YT + 2;
      float h = (PONG_YB - PONG_BS) - top;
      float t = (tx - bx) / vx;
      float y = by + vy * t - top;
      float r = fmodf(y, 2.0f * h);
      if (r < 0)
        r += 2.0f * h;
      if (r > h)
        r = 2.0f * h - r;
      return top + r + PONG_BS / 2.0f;
    }

    // Error De Punteria: Mas Rapida La Bola, Mas Impreciso; De Vez En Cuando Se Despista Del Todo
    static float pongNewErr()
    {
      float sp = fabsf(pg.vx);
      float amp = 5.0f + (sp - PONG_SPEED0) * 2.0f;
      if (amp > 11.0f)
        amp = 11.0f;
      float e = ((int)(esp_random() % 2001) - 1000) / 1000.0f * amp;
      if (esp_random() % 100 < 9)
        e += ((esp_random() & 1) ? 1.0f : -1.0f) * 20.0f;
      return e;
    }

    static void pongServe(int dir)
    {
      pg.bx = 160 - PONG_BS / 2;
      pg.by = (PONG_YT + PONG_YB) / 2 - PONG_BS / 2 + (int)(esp_random() % 41) - 20;
      float ang = ((int)(esp_random() % 101) - 50) / 50.0f; // -1..1
      pg.vx = PONG_SPEED0 * dir;
      pg.vy = ang * 1.8f;
      pg.lerr = pongNewErr();
      pg.rerr = pongNewErr();
      pg.serveAt = millis() + 700;
    }

    static void pongCenterLine()
    {
      for (int y = PONG_YT + 2; y < PONG_YB; y += 8)
        tft.fillRect(159, y, 2, 4, TFT_WHITE);
    }

    static void pongDrawField()
    {
      tft.fillRect(0, 0, 320, 170, TFT_BLACK);
      tft.fillRect(0, PONG_YT, 320, 2, TFT_WHITE);
      tft.fillRect(0, PONG_YB, 320, 2, TFT_WHITE);
      pongCenterLine();
    }

    static void pongDrawScores()
    {
      char b[16];
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(144);
      tft.setTextDatum(TL_DATUM);
      snprintf(b, sizeof(b), "CPU-1 %06d", pg.sL);
      tft.drawString(b, 4, 153);
      tft.setTextDatum(TR_DATUM);
      snprintf(b, sizeof(b), "CPU-2 %06d", pg.sR);
      tft.drawString(b, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    // La Unidad Hay Que Pasarla ( Scr::hashUnit(C) ). Nada De "KH/s" Por
    // Defecto, Que En PC El Numero Puede Ir En MH/s O Mas.
    static void pongDrawHud(const char *hash, const char *hora, const char *unit)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      // Hora Arriba A La Izquierda
      tft.setTextPadding(100);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(hora, 4, 9);
      // Hashrate Arriba A La Derecha
      char b[24];
      snprintf(b, sizeof(b), "%s %s", hash, unit);
      tapaHashHud(b, 316, 9);
      tft.setTextPadding(150);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(b, 316, 9);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    // Mueve Una Pala Repintando Solo Lo Que Cambia (Sin Parpadeo)
    static void pongMovePaddle(int x, int oldY, int newY)
    {
      if (oldY == newY)
        return;
      int d = abs(newY - oldY);
      if (d >= PONG_PH)
      {
        tft.fillRect(x, oldY, PONG_PW, PONG_PH, TFT_BLACK);
        tft.fillRect(x, newY, PONG_PW, PONG_PH, TFT_WHITE);
      }
      else if (newY > oldY)
      {
        tft.fillRect(x, oldY, PONG_PW, d, TFT_BLACK);
        tft.fillRect(x, oldY + PONG_PH, PONG_PW, d, TFT_WHITE);
      }
      else
      {
        tft.fillRect(x, newY + PONG_PH, PONG_PW, d, TFT_BLACK);
        tft.fillRect(x, newY, PONG_PW, d, TFT_WHITE);
      }
    }

    static inline float pongClampPaddle(float p)
    {
      if (p < PONG_YT + 2)
        return PONG_YT + 2;
      if (p > PONG_YB - PONG_PH)
        return PONG_YB - PONG_PH;
      return p;
    }

    // IA De Una Pala. Toward = La Bola Viene Hacia Ella
    static void pongMoveAI(float &p, bool toward, float contactX, float err, float dt)
    {
      float target;
      float spd;
      if (toward)
      {
        float c = pongPredict(pg.bx, pg.by, pg.vx, pg.vy, contactX);
        target = c + err - PONG_PH / 2.0f;
        spd = PONG_PADDLE_SPEED;
      }
      else
      {
        target = (PONG_YT + 2 + PONG_YB - PONG_PH) / 2.0f; // Vuelve Al Centro
        spd = 1.2f;
      }
      target = pongClampPaddle(target);
      float d = target - p;
      float m = spd * dt;
      if (d > m)
        d = m;
      else if (d < -m)
        d = -m;
      p = pongClampPaddle(p + d);
    }

    // Un Paso De Fisica (Dt <= 1)
    static bool pongStep(float dt)
    {
      bool scored = false;
      pg.bx += pg.vx * dt;
      pg.by += pg.vy * dt;

      // Paredes
      float ymin = PONG_YT + 2, ymax = PONG_YB - PONG_BS;
      if (pg.by < ymin)
      {
        pg.by = ymin + (ymin - pg.by);
        pg.vy = -pg.vy;
      }
      else if (pg.by > ymax)
      {
        pg.by = ymax - (pg.by - ymax);
        pg.vy = -pg.vy;
      }

      float c = pg.by + PONG_BS / 2.0f;

      // Pala Izquierda (CPU2)
      if (pg.vx < 0 && pg.bx <= PONG_LX + PONG_PW && pg.bx + PONG_BS >= PONG_LX &&
          c >= pg.lp - 1 && c <= pg.lp + PONG_PH + 1)
      {
        float off = (c - (pg.lp + PONG_PH / 2.0f)) / (PONG_PH / 2.0f);
        float sp = fabsf(pg.vx) * 1.04f;
        if (sp > PONG_SPEEDMAX)
          sp = PONG_SPEEDMAX;
        pg.bx = PONG_LX + PONG_PW;
        pg.vx = sp;
        pg.vy = pg.vy * 0.4f + off * 3.0f;
        pg.rerr = pongNewErr();
      }
      // Pala Derecha (CPU1)
      else if (pg.vx > 0 && pg.bx + PONG_BS >= PONG_RX && pg.bx <= PONG_RX + PONG_PW &&
               c >= pg.rp - 1 && c <= pg.rp + PONG_PH + 1)
      {
        float off = (c - (pg.rp + PONG_PH / 2.0f)) / (PONG_PH / 2.0f);
        float sp = fabsf(pg.vx) * 1.04f;
        if (sp > PONG_SPEEDMAX)
          sp = PONG_SPEEDMAX;
        pg.bx = PONG_RX - PONG_BS;
        pg.vx = -sp;
        pg.vy = pg.vy * 0.4f + off * 3.0f;
        pg.lerr = pongNewErr();
      }
      else
      {
        // Evita Tiros Demasiado Planos Y Limita El Angulo
        if (fabsf(pg.vy) > 3.4f)
          pg.vy = (pg.vy > 0) ? 3.4f : -3.4f;
        if (pg.bx + PONG_BS < 0) // Se Le Escapa A CPU2 -> Punto De CPU1
        {
          pg.sR++;
          scored = true;
          pongServe(-1);
        }
        else if (pg.bx > 320) // Se Le Escapa A CPU1 -> Punto De CPU2
        {
          pg.sL++;
          scored = true;
          pongServe(1);
        }
      }
      if (fabsf(pg.vy) > 3.4f)
        pg.vy = (pg.vy > 0) ? 3.4f : -3.4f;
      if (fabsf(pg.vy) < 0.35f)
        pg.vy = (esp_random() & 1) ? 0.8f : -0.8f;
      return scored;
    }

#define PONG_LED_MS 80 // Cuanto Dura El Destello (ms)
    static void pongLeds(bool encendidos)
    {
      digitalWrite(LED_PIN, encendidos ? LOW : HIGH);
      digitalWrite(LED_PIN_G, encendidos ? LOW : HIGH);
      digitalWrite(LED_PIN_B, encendidos ? LOW : HIGH);
    }

    static void pongLedRojo(bool encendido)
    {
      digitalWrite(LED_PIN, encendido ? LOW : HIGH);
      digitalWrite(LED_PIN_G, HIGH);
      digitalWrite(LED_PIN_B, HIGH);
    }

#define LED_FLASH_MS 20
    static void ledFlash(bool r, bool g, bool b, uint16_t ms)
    {
      // En La Placa Era Encender, Delay(ms) Bloqueando Y Apagar. Aqui Se Apunta
      // Cuando Toca Apagar ( leds.hpp ) Y El Frame Sigue A Lo Suyo.
      gameLedFlash(r, g, b, ms);
    }

// ===== 20 CIFRAS: Original L9334-9745 ( Sin cifrasTelegram L9563-9604, Que Es De Telegram, Ni El Tactil ) =====
#define CIF_MAX_NUMBERS 6
#define CIF_MAX_STEPS (CIF_MAX_NUMBERS - 1)
#define CIF_BUDGET_MS 1200 // Tiempo Maximo Buscando La Mejor Cuenta (Baja A 800 Si Lo Notas Lento)
#define CIF_PAUSA_MS 0     // Pausa Entre Cuenta Y Cuenta (0 = A Toda Pastilla)
#define CIF_SLICE_MS 5000  // Tandas Largas, Como En Pong/Life/Krakout

    struct CifPaso
    {
      int a;
      char op;
      int b;
      int r;
      int ia; // -1 = Numero Original, Si No Indice Del Paso Que Lo Produjo
      int ib;
    };

    struct CifCtx
    {
      int target;
      int bestVal;
      int bestDiff;
      int bestCount;
      CifPaso best[CIF_MAX_STEPS];
      CifPaso cur[CIF_MAX_STEPS];
      uint32_t nodes;
      uint32_t deadline;
      bool done;
    };

    struct CifState
    {
      bool init;
      bool tiene; // Ya Hay Una Cuenta Calculada Para Pintar
      int nums[CIF_MAX_NUMBERS];
      int target;
      CifPaso pasos[CIF_MAX_STEPS]; // Solo Los Pasos Que De Verdad Se Usan
      int nPasos;
      int valor;
      bool exacto;
      int ac, fa;
      unsigned long nextAt;
    };
    static CifState cf = {false};
    static uint32_t cifWinN = 0;
    static unsigned long cifWinT = 0;
    static float cifRate = 0.0f;
    static unsigned long cifSolveUs = 0;
    static uint32_t cifSolveN = 0;

    static inline void cif_candidate(CifCtx &c, int value, int steps)
    {
      int diff = abs(value - c.target);
      if (diff < c.bestDiff)
      {
        c.bestDiff = diff;
        c.bestVal = value;
        c.bestCount = steps;
        for (int k = 0; k < steps; k++)
          c.best[k] = c.cur[k];
        if (diff == 0)
          c.done = true;
      }
    }

    static void cif_search(CifCtx &c, const int *vals, const int *ids, int n, int depth)
    {
      for (int i = 0; i < n - 1 && !c.done; i++)
      {
        bool dupI = false;
        for (int k = 0; k < i; k++)
          if (vals[k] == vals[i])
          {
            dupI = true;
            break;
          }
        if (dupI)
          continue;
        for (int j = i + 1; j < n && !c.done; j++)
        {
          bool dupJ = false;
          for (int k = i + 1; k < j; k++)
            if (vals[k] == vals[j])
            {
              dupJ = true;
              break;
            }
          if (dupJ)
            continue;
          int x = vals[i], y = vals[j];
          int ix = ids[i], iy = ids[j];
          if (x < y)
          {
            int t = x;
            x = y;
            y = t;
            t = ix;
            ix = iy;
            iy = t;
          }
          int rest[CIF_MAX_NUMBERS];
          int restId[CIF_MAX_NUMBERS];
          int m = 0;
          for (int k = 0; k < n; k++)
            if (k != i && k != j)
            {
              rest[m] = vals[k];
              restId[m] = ids[k];
              m++;
            }
          for (int o = 0; o < 4 && !c.done; o++)
          {
            int r;
            char op;
            switch (o)
            {
            case 0:
              if (x + y > 1000000000)
                continue;
              r = x + y;
              op = '+';
              break;
            case 1:
              if (x == y)
                continue;
              r = x - y;
              op = '-';
              break;
            case 2:
              if (x == 1 || y == 1 || (int64_t)x * y > 1000000000)
                continue;
              r = x * y;
              op = '*';
              break;
            default:
              if (y == 1 || x % y != 0)
                continue;
              r = x / y;
              op = '/';
              break;
            }
            if ((++c.nodes & 0x3FF) == 0)
            {
              if ((int32_t)(millis() - c.deadline) > 0)
              {
                c.done = true;
                return;
              }
              vTaskDelay(1); // Cede CPU Al Minero / Watchdog
            }
            c.cur[depth] = {x, op, y, r, ix, iy};
            cif_candidate(c, r, depth + 1);
            if (c.done)
              return;
            if (m >= 1)
            {
              rest[m] = r;
              restId[m] = depth;
              cif_search(c, rest, restId, m + 1, depth + 1);
            }
          }
        }
      }
    }

    // Genera Numeros Y Objetivo Nuevos, Busca La Mejor Cuenta Y Deja Todo En Cf
    static void cifNuevaCuenta()
    {
      static CifCtx c;
      for (int i = 0; i < CIF_MAX_NUMBERS; i++)
        cf.nums[i] = 1 + (esp_random() % 100);
      cf.target = 1 + (esp_random() % 1000);

      c.target = cf.target;
      c.bestVal = cf.nums[0];
      c.bestDiff = abs(cf.nums[0] - cf.target);
      c.bestCount = 0;
      c.nodes = 0;
      c.done = false;
      c.deadline = millis() + CIF_BUDGET_MS;
      for (int i = 0; i < CIF_MAX_NUMBERS && c.bestDiff != 0; i++)
      {
        int d = abs(cf.nums[i] - cf.target);
        if (d < c.bestDiff)
        {
          c.bestDiff = d;
          c.bestVal = cf.nums[i];
        }
      }
      if (c.bestDiff == 0)
        c.done = true;
      if (!c.done)
      {
        int ids0[CIF_MAX_NUMBERS];
        for (int k = 0; k < CIF_MAX_NUMBERS; k++)
          ids0[k] = -1;
        cif_search(c, cf.nums, ids0, CIF_MAX_NUMBERS, 0);
      }

      // Quedarse Solo Con Los Pasos Que De Verdad Se Usan
      bool usado[CIF_MAX_STEPS];
      for (int k = 0; k < CIF_MAX_STEPS; k++)
        usado[k] = false;
      if (c.bestCount > 0)
      {
        usado[c.bestCount - 1] = true;
        for (int k = c.bestCount - 1; k >= 0; k--)
        {
          if (!usado[k])
            continue;
          if (c.best[k].ia >= 0)
            usado[c.best[k].ia] = true;
          if (c.best[k].ib >= 0)
            usado[c.best[k].ib] = true;
        }
      }
      cf.nPasos = 0;
      for (int k = 0; k < c.bestCount; k++)
        if (usado[k])
          cf.pasos[cf.nPasos++] = c.best[k];

      cf.valor = c.bestVal;
      cf.exacto = (c.bestVal == cf.target);
      if (cf.exacto)
        cf.ac++;
      else
        cf.fa++;
      cf.tiene = true;
    }

    static void cifDrawRate()
    {
      char b[12];
      if (cifRate >= 100.0f)
        snprintf(b, sizeof(b), "%.0f", cifRate);
      else
        snprintf(b, sizeof(b), "%.1f", cifRate);
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextDatum(TR_DATUM);
      tft.setTextColor(TFT_CYAN, TFT_BLACK);
      tft.setTextSize(2);
      tft.setTextPadding(72);
      tft.drawString(b, 316, 67);
      tft.setTextPadding(0);
      tft.setTextSize(1);
      tft.drawString("OBJ/S", 316, 83);
      tft.setTextDatum(TL_DATUM);
    }

    // El Cuerpo De La Pantalla: Numeros, Objetivo Y La Cuenta. La Linea De Arriba Y El Pie Van Aparte.
    static void cifDrawAll()
    {
      tft.fillRect(0, 23, 320, 129, TFT_BLACK);
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextPadding(0);
      tft.drawFastHLine(0, 22, 320, TFT_DARKGREY);

      // Numeros Seleccionados
      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextColor(TFT_CYAN, TFT_BLACK);
      tft.drawString("NUMEROS", 4, 27);
      tft.setTextSize(2);
      tft.setTextDatum(MC_DATUM);
      for (int i = 0; i < CIF_MAX_NUMBERS; i++)
      {
        int x = 4 + i * 52;
        tft.drawRect(x, 38, 48, 24, TFT_CYAN);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        // El Numero Centrado En Su Cuadrado ( x+24, Centro Y=50 ). Con Segoe El
        // Digito Queda Bajo En Su Caja, Asi Que Al Datum MC Le Pido Y=46 Y Cae
        // En El Centro. Antes 51 Y Se Veia Bajo.
        tft.drawString(std::to_string(cf.nums[i]), x + 24, 46);
      }

      // Objetivo
      tft.setTextDatum(TL_DATUM);
      tft.setTextSize(2);
      tft.setTextColor(TFT_YELLOW, TFT_BLACK);
      tft.drawString("OBJETIVO", 4, 70);
      tft.setTextSize(3);
      tft.setTextColor(TFT_YELLOW, TFT_BLACK);
      tft.drawString(std::to_string(cf.target), 150, 59); // 8 px Mas Arriba, Que Ahi Quedaba Bajo
      cifDrawRate();
      tft.drawFastHLine(0, 92, 320, TFT_DARKGREY);

      // Resolucion Paso A Paso (2 Columnas)
      tft.setTextSize(1);
      tft.setTextColor(TFT_GREEN, TFT_BLACK);
      if (cf.nPasos == 0)
      {
        tft.drawString("Sin Operaciones: Ya Hay Un Numero Asi", 4, 98);
      }
      else
      {
        char b[32];
        for (int i = 0; i < cf.nPasos; i++)
        {
          snprintf(b, sizeof(b), "%d) %d %c %d = %d", i + 1, cf.pasos[i].a, cf.pasos[i].op, cf.pasos[i].b, cf.pasos[i].r);
          tft.drawString(b, 4 + (i % 2) * 160, 98 + (i / 2) * 12);
        }
      }

      // Resultado
      char r[40];
      tft.setTextSize(2);
      if (cf.exacto)
      {
        snprintf(r, sizeof(r), "= %d  EXACTO", cf.valor);
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
      }
      else
      {
        snprintf(r, sizeof(r), "= %d  DIF %d", cf.valor, abs(cf.valor - cf.target));
        tft.setTextColor(TFT_ORANGE, TFT_BLACK);
      }
      tft.drawString(r, 4, 134);
      tft.setTextSize(1);
    }

    // Hora A La Izquierda, Hashrate A La Derecha. El Centro ( x~140-180,
    // Y~2-20 ) Libre Para Los 3 LEDs De La 21, Entre La Hora ( x=4 ) Y El
    // Hashrate ( Pegado A x=316 ). Ahi No Pinto Nada.
    static void cifDrawTop(const char *hora, const char *hash, const char *unit)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(110);
      tft.setTextDatum(TL_DATUM);
      // La Hora Arriba Del Todo ( Y=4 -> Y=0 ), A La Izquierda. Aqui No Hay
      // Fecha: Hora + Hashrate, Como En El Original. Los LEDs De Cifras Van
      // Debajo Del OBJ/S, Que Abajo Pisaban Los Aciertos.
      tft.drawString(hora, 4, 0);
      char b[24];
      snprintf(b, sizeof(b), "%s %s", hash, unit);
      tapaHashHud(b, 316, 0);
      tft.setTextPadding(190);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(b, 316, 0);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    // Pie: Aciertos, Fallos Y El Porcentaje
    static bool cifFootChico = false;

    static void cifDrawFoot()
    {
      char izq[40], der[16];
      int tot = cf.ac + cf.fa;
      float pct = tot > 0 ? (cf.ac * 100.0f) / tot : 0.0f;
      snprintf(izq, sizeof(izq), "AC %d FA %d", cf.ac, cf.fa);
      snprintf(der, sizeof(der), "%.1f%%", pct);

      bool chico = strlen(izq) > 20; // Con Tamaño 2 Solo Caben 20 Caracteres, Ni Uno Mas
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      if (chico != cifFootChico)
      {
        cifFootChico = chico;
        tft.fillRect(0, 152, 244, 18, TFT_BLACK); // Fuera Los Restos Del Otro Tamaño
      }
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(240);
      tft.setTextDatum(TL_DATUM);
      tft.setTextSize(chico ? 1 : 2);
      tft.drawString(izq, 4, chico ? 157 : 153);
      tft.setTextSize(2);
      tft.setTextPadding(72);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(der, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

// La Misma Logica De Tactil Que Pong/Life/Krakout: True = Salir De La Tanda.

// ===== 21 HANOI: Original L22666-22954, Los 4 Postes =====
#define HN_MIN_DISCOS 5
#define HN_MAX_DISCOS 32
#define HN_MAX_MOVS 1400
#define HN_SLICE_MS 5000
#define HN_PAUSA_MS 2500
#define HN_BASE_Y 138
#define HN_POSTE_Y 50
#define HN_VUELO_Y 34
#define HN_ALEATORIO (HN_MIN_DISCOS + esp_random() % (HN_MAX_DISCOS - HN_MIN_DISCOS + 1))

    struct HanoiState
    {
      bool init;
      int n;
      uint8_t peg[4][HN_MAX_DISCOS];
      uint8_t cnt[4];
      uint32_t mov, total;
      uint8_t fase; // 0 Elegir, 1 Subir, 2 Deslizar, 3 Bajar, 4 Pausa Final
      int from, to, disco;
      int x, y;
      int paso, alto;
      unsigned long hasta;
      uint8_t ancho[HN_MAX_DISCOS];
      uint16_t col[HN_MAX_DISCOS];
      uint8_t *lista; // Se Reserva Al Entrar En La Pantalla Y Se Libera Al Salir
    };
    static HanoiState hn = {false};

    static const int HN_PX[4] = {40, 120, 200, 280};
    static uint16_t hnT[HN_MAX_DISCOS + 1];
    static uint8_t hnK[HN_MAX_DISCOS + 1];
    static int hnW = 0;

    static inline int hnYNivel(int nivel)
    {
      return HN_BASE_Y - hn.paso * (nivel + 1) + 1;
    }

    static uint16_t hnColor(int d, int n)
    {
      int h = (d * 360 / n) % 360;
      int s = h / 60, f = (h % 60) * 255 / 60;
      uint8_t r = 0, g = 0, b = 0;
      switch (s)
      {
      case 0:
        r = 255;
        g = f;
        break;
      case 1:
        r = 255 - f;
        g = 255;
        break;
      case 2:
        g = 255;
        b = f;
        break;
      case 3:
        g = 255 - f;
        b = 255;
        break;
      case 4:
        r = f;
        b = 255;
        break;
      default:
        r = 255;
        b = 255 - f;
        break;
      }
      return tft.color565(r, g, b);
    }

    static void hnDisco(int cx, int y, int d)
    {
      tft.fillRoundRect(cx - hn.ancho[d] / 2, y, hn.ancho[d], hn.alto, hn.alto / 3, hn.col[d]);
    }

    static void hnMov(int a, int b)
    {
      if (hnW < HN_MAX_MOVS)
        hn.lista[hnW++] = (a << 2) | b;
    }

    static void hnH3(int k, int s, int d, int x)
    {
      if (k == 0)
        return;
      hnH3(k - 1, s, x, d);
      hnMov(s, d);
      hnH3(k - 1, x, d, s);
    }

    static void hnH4(int n, int s, int d, int a, int b)
    {
      if (n == 0)
        return;
      if (n == 1)
      {
        hnMov(s, d);
        return;
      }
      int k = hnK[n];
      hnH4(n - k, s, a, d, b);
      hnH3(k, s, d, b);
      hnH4(n - k, a, d, s, b);
    }

    static void hnNueva(int n)
    {
      hn.n = n;
      hn.paso = min(10, 80 / n);
      hn.alto = hn.paso - 1;
      for (int d = 0; d < n; d++)
      {
        hn.ancho[d] = 10 + d * 62 / (n - 1);
        hn.col[d] = hnColor(d, n);
      }

      hnT[0] = 0;
      hnT[1] = 1;
      for (int m = 2; m <= n; m++)
      {
        uint32_t mejor = 0xFFFFFFFF;
        for (int k = 1; k < m; k++)
        {
          uint32_t c = 2 * hnT[m - k] + (1UL << k) - 1;
          if (c < mejor)
          {
            mejor = c;
            hnK[m] = k;
          }
        }
        hnT[m] = mejor;
      }

      int s = esp_random() % 4;
      int d = (s + 1 + esp_random() % 3) % 4;
      int ax[2], j = 0;
      for (int p = 0; p < 4; p++)
        if (p != s && p != d)
          ax[j++] = p;
      if (esp_random() & 1)
      {
        int t = ax[0];
        ax[0] = ax[1];
        ax[1] = t;
      }

      hnW = 0;
      hnH4(n, s, d, ax[0], ax[1]);
      hn.total = hnW;

      for (int p = 0; p < 4; p++)
        hn.cnt[p] = 0;
      for (int i = n - 1; i >= 0; i--)
        hn.peg[s][hn.cnt[s]++] = i;
      hn.mov = 0;
      hn.fase = 0;
    }

    static void hnCampo()
    {
      tft.fillRect(0, 0, 320, 170, TFT_BLACK);
      tft.fillRect(4, HN_BASE_Y, 312, 4, TFT_WHITE);
      for (int p = 0; p < 4; p++)
      {
        tft.fillRect(HN_PX[p] - 2, HN_POSTE_Y, 4, HN_BASE_Y - HN_POSTE_Y, TFT_LIGHTGREY);
        for (int i = 0; i < hn.cnt[p]; i++)
          hnDisco(HN_PX[p], hnYNivel(i), hn.peg[p][i]);
      }
      if (hn.fase >= 1 && hn.fase <= 3)
        hnDisco(hn.x, hn.y, hn.disco);
    }

    // Borra El Disco En Vuelo Y Repone Solo El Trozo De Poste Que Tapaba
    static void hnMueve(int nx, int ny)
    {
      int w = hn.ancho[hn.disco];
      int x0 = hn.x - w / 2, x1 = x0 + w;
      tft.fillRect(x0, hn.y, w, hn.alto, TFT_BLACK);
      int yA = max(HN_POSTE_Y, hn.y), yB = min(HN_BASE_Y, hn.y + hn.alto);
      for (int p = 0; p < 4; p++)
        if (HN_PX[p] + 2 > x0 && HN_PX[p] - 2 < x1 && yB > yA)
          tft.fillRect(HN_PX[p] - 2, yA, 4, yB - yA, TFT_LIGHTGREY);
      hn.x = nx;
      hn.y = ny;
      hnDisco(hn.x, hn.y, hn.disco);
    }

    static void hnTextos()
    {
      char b[16];
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(144);
      tft.setTextDatum(TL_DATUM);
      snprintf(b, sizeof(b), "MOV %03u/%03u", (unsigned)hn.mov, (unsigned)hn.total);
      tft.drawString(b, 4, 153);
      tft.setTextDatum(TR_DATUM);
      snprintf(b, sizeof(b), "DISCOS %d", hn.n);
      tft.drawString(b, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    static void hnHud(const char *hash, const char *hora, const char *unit)
    {
      char b[24];
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(100);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(hora, 4, 9);
      snprintf(b, sizeof(b), "%s %s", hash, unit);
      tapaHashHud(b, 316, 9);
      tft.setTextPadding(150);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(b, 316, 9);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    // Un Paso De La Animacion. True Si El Disco Acaba De Aterrizar
    static bool hnPaso(unsigned long now)
    {
      int vy = 3 + hn.n, vx = 6 + 3 * hn.n;
      switch (hn.fase)
      {
      case 0:
      {
        hn.from = hn.lista[hn.mov] >> 2;
        hn.to = hn.lista[hn.mov] & 3;
        hn.disco = hn.peg[hn.from][--hn.cnt[hn.from]];
        hn.x = HN_PX[hn.from];
        hn.y = hnYNivel(hn.cnt[hn.from]);
        hn.fase = 1;
        break;
      }
      case 1:
      {
        int ny = hn.y - vy;
        if (ny <= HN_VUELO_Y)
        {
          ny = HN_VUELO_Y;
          hn.fase = 2;
        }
        hnMueve(hn.x, ny);
        break;
      }
      case 2:
      {
        int dest = HN_PX[hn.to];
        int nx = (dest > hn.x) ? min(hn.x + vx, dest) : max(hn.x - vx, dest);
        if (nx == dest)
          hn.fase = 3;
        hnMueve(nx, hn.y);
        break;
      }
      case 3:
      {
        int dest = hnYNivel(hn.cnt[hn.to]);
        int ny = hn.y + vy;
        bool aterriza = (ny >= dest);
        if (aterriza)
          ny = dest;
        hnMueve(hn.x, ny);
        if (aterriza)
        {
          hn.peg[hn.to][hn.cnt[hn.to]++] = hn.disco;
          hn.mov++;
          if (hn.mov >= hn.total)
          {
            hn.fase = 4;
            hn.hasta = now + HN_PAUSA_MS;
          }
          else
            hn.fase = 0;
          return true;
        }
        break;
      }
      }
      return false;
    }

// ===== 22 TETRIS: Original L10190-10688, Juega Solo Y Todo =====
#define TT_FX 125 // x Del Campo
#define TT_FY 28  // Y Del Campo
#define TT_C 7    // Lado De Cada Casilla
#define TT_COLS 10
#define TT_ROWS 20
#define TT_FIN_MS 5000 // Lo Que Se Queda El Campo Lleno Antes De Empezar Otra Partida

#define TT_GRIS 0xBDF7
#define TT_ROJO 0xF800
#define TT_AMARILLO 0xFFE0

    // Colores Por Pieza (I O T S Z J L) Y El Gris Del Game Over; El 0 Es Casilla Vacia
    static const uint16_t TT_COL[9] = {0x0000, 0x07FF, 0xFFE0, 0xA01E, 0x07E0, 0xF800, 0x041F, 0xFD20, 0x7BEF};

    // Piezas En Su Posicion Inicial (x, Y De Cada Una De Las 4 Casillas)
    static const int8_t TT_BASE[7][4][2] = {
        {{0, 0}, {1, 0}, {2, 0}, {3, 0}}, // I
        {{0, 0}, {1, 0}, {0, 1}, {1, 1}}, // O
        {{1, 0}, {0, 1}, {1, 1}, {2, 1}}, // T
        {{1, 0}, {2, 0}, {0, 1}, {1, 1}}, // S
        {{0, 0}, {1, 0}, {1, 1}, {2, 1}}, // Z
        {{0, 0}, {0, 1}, {1, 1}, {2, 1}}, // J
        {{2, 0}, {0, 1}, {1, 1}, {2, 1}}  // L
    };
    static const uint8_t TT_NROT[7] = {2, 1, 4, 2, 2, 4, 4}; // Giros Distintos De Cada Pieza

    // Lo Unico Que Se Guarda Entre Tandas: ~150 Bytes. El Campo Va A 4 Bits Por Casilla (Dos Por Byte)
    struct TtGuardado
    {
      uint8_t celdas[100];
      uint8_t init, estado; // Estado: 0 Jugando, 1 Game Over
      int8_t pieza, rot, px, py, sig, tgtRot, tgtX;
      uint8_t bolsa[7], bolsaI;
      uint32_t puntos, record, lineas, partidas;
      unsigned long finAt, ultLlamada;
    };
    static TtGuardado tt = {{0}, 0};

    typedef uint8_t TtCampo[TT_ROWS][TT_COLS];

    static void ttGuarda(TtCampo b)
    {
      const uint8_t *p = &b[0][0];
      for (int i = 0; i < 100; i++)
        tt.celdas[i] = (p[i * 2] & 15) | (p[i * 2 + 1] << 4);
    }

    static void ttCarga(TtCampo b)
    {
      uint8_t *p = &b[0][0];
      for (int i = 0; i < 100; i++)
      {
        p[i * 2] = tt.celdas[i] & 15;
        p[i * 2 + 1] = tt.celdas[i] >> 4;
      }
    }

    // Casillas De La Pieza P Girada Rot Veces (A La Derecha), Pegadas Arriba A La Izquierda
    static void ttCeldas(int p, int rot, int8_t c[4][2], int &w, int &h)
    {
      int x[4], y[4];
      for (int i = 0; i < 4; i++)
      {
        x[i] = TT_BASE[p][i][0];
        y[i] = TT_BASE[p][i][1];
      }
      for (int r = 0; r < rot; r++)
        for (int i = 0; i < 4; i++)
        {
          int nx = 3 - y[i];
          y[i] = x[i];
          x[i] = nx;
        }
      int mx = 9, my = 9, Mx = 0, My = 0;
      for (int i = 0; i < 4; i++)
      {
        if (x[i] < mx)
          mx = x[i];
        if (y[i] < my)
          my = y[i];
      }
      for (int i = 0; i < 4; i++)
      {
        c[i][0] = x[i] - mx;
        c[i][1] = y[i] - my;
        if (c[i][0] > Mx)
          Mx = c[i][0];
        if (c[i][1] > My)
          My = c[i][1];
      }
      w = Mx + 1;
      h = My + 1;
    }

    static bool ttChoca(TtCampo b, const int8_t c[4][2], int px, int py)
    {
      for (int i = 0; i < 4; i++)
      {
        int x = px + c[i][0], y = py + c[i][1];
        if (x < 0 || x >= TT_COLS || y >= TT_ROWS)
          return true;
        if (y >= 0 && b[y][x])
          return true;
      }
      return false;
    }

    static void ttColoca(TtCampo b, const int8_t c[4][2], int px, int py, uint8_t id)
    {
      for (int i = 0; i < 4; i++)
        if (py + c[i][1] >= 0)
          b[py + c[i][1]][px + c[i][0]] = id;
    }

    // Quita Las Filas Completas Y Devuelve Cuantas Eran
    static int ttLimpia(TtCampo b)
    {
      int w = TT_ROWS - 1, n = 0;
      for (int r = TT_ROWS - 1; r >= 0; r--)
      {
        bool llena = true;
        for (int c = 0; c < TT_COLS; c++)
          if (!b[r][c])
          {
            llena = false;
            break;
          }
        if (llena)
        {
          n++;
          continue;
        }
        if (w != r)
          memcpy(b[w], b[r], TT_COLS);
        w--;
      }
      for (; w >= 0; w--)
        memset(b[w], 0, TT_COLS);
      return n;
    }

    // ---- La CPU Piensa: Puntua Como Queda El Campo ( Menos Altura, Huecos Y Desniveles; Mas Lineas, Mejor ) ----
    static int32_t ttEval(TtCampo b, int lineas)
    {
      int h[TT_COLS], alto = 0, huecos = 0, desn = 0;
      for (int c = 0; c < TT_COLS; c++)
      {
        h[c] = 0;
        bool visto = false;
        for (int r = 0; r < TT_ROWS; r++)
        {
          if (b[r][c])
          {
            if (!visto)
            {
              h[c] = TT_ROWS - r;
              visto = true;
            }
          }
          else if (visto)
            huecos++;
        }
        alto += h[c];
      }
      for (int c = 0; c < TT_COLS - 1; c++)
        desn += h[c] > h[c + 1] ? h[c] - h[c + 1] : h[c + 1] - h[c];
      int mx = 0;
      for (int c = 0; c < TT_COLS; c++)
        if (h[c] > mx)
          mx = h[c];
      int32_t v = -510 * alto + 760 * lineas - 360 * huecos - 184 * desn;
      if (mx > 14)
        v -= (mx - 14) * 1500; // Cerca Del Techo, A Bajar Como Sea
      return v;
    }

    // Deja La Pieza En La Columna x Con Ese Giro Sobre Una Copia Del Campo. False Si No Cabe
    static bool ttSim(TtCampo b, TtCampo nb, int p, int rot, int x, int &lineas)
    {
      int8_t c[4][2];
      int w, h;
      ttCeldas(p, rot, c, w, h);
      if (x < 0 || x + w > TT_COLS || ttChoca(b, c, x, 0))
        return false;
      int y = 0;
      while (!ttChoca(b, c, x, y + 1))
        y++;
      memcpy(nb, b, TT_ROWS * TT_COLS);
      ttColoca(nb, c, x, y, p + 1);
      lineas = ttLimpia(nb);
      return true;
    }

    struct TtCand
    {
      int8_t rot, x;
      int32_t v;
    };

    // Mira Todas Las Colocaciones De La Pieza Y, Para Cada Una, La Mejor De La Siguiente. Elige La Mejor
    // (O, De Vez En Cuando Segun El Nivel, Una De Las Otras Dos: Asi Acaba Cometiendo Fallos)
    static void ttPlan(TtCampo b, int p, int sig, int nivel)
    {
      TtCand cand[TT_COLS * 4];
      int n = 0;
      uint8_t nb[TT_ROWS][TT_COLS], nb2[TT_ROWS][TT_COLS];
      for (int rot = 0; rot < TT_NROT[p]; rot++)
        for (int x = 0; x < TT_COLS; x++)
        {
          int l1;
          if (!ttSim(b, nb, p, rot, x, l1))
            continue;
          int32_t v = ttEval(nb, l1);
          if (sig >= 0)
          {
            int32_t mejor = -2000000000;
            for (int r2 = 0; r2 < TT_NROT[sig]; r2++)
              for (int x2 = 0; x2 < TT_COLS; x2++)
              {
                int l2;
                if (!ttSim(nb, nb2, sig, r2, x2, l2))
                  continue;
                int32_t v2 = ttEval(nb2, l2);
                if (v2 > mejor)
                  mejor = v2;
              }
            v = (mejor == -2000000000) ? -900000 : v / 2 + mejor;
          }
          cand[n].rot = rot;
          cand[n].x = x;
          cand[n].v = v;
          n++;
        }
      if (n == 0)
      {
        tt.tgtRot = 0;
        tt.tgtX = 3;
        return;
      }
      for (int k = 0; k < 3 && k < n; k++) // Las Tres Mejores Al Principio
      {
        int m = k;
        for (int j = k + 1; j < n; j++)
          if (cand[j].v > cand[m].v)
            m = j;
        TtCand t = cand[k];
        cand[k] = cand[m];
        cand[m] = t;
      }
      int perr = nivel * 25;
      if (perr > 450)
        perr = 450;
      int e = 0;
      if (n > 1 && (int)(esp_random() % 1000) < perr)
        e = 1 + esp_random() % ((n < 3 ? n : 3) - 1);
      tt.tgtRot = cand[e].rot;
      tt.tgtX = cand[e].x;
    }

    static int ttSiguiente()
    {
      if (tt.bolsaI >= 7) // Bolsa De 7: Salen Todas Las Piezas Antes De Repetir
      {
        for (int i = 0; i < 7; i++)
          tt.bolsa[i] = i;
        for (int i = 6; i > 0; i--)
        {
          int j = esp_random() % (i + 1);
          uint8_t t = tt.bolsa[i];
          tt.bolsa[i] = tt.bolsa[j];
          tt.bolsa[j] = t;
        }
        tt.bolsaI = 0;
      }
      return tt.bolsa[tt.bolsaI++];
    }

    static inline int ttNivel() { return (int)(tt.lineas / 10); }

    // ---- A Pintar ----
    static void ttCeldaPx(int x0, int y0, int id)
    {
      if (!id)
      {
        tft.fillRect(x0, y0, TT_C, TT_C, TFT_BLACK);
        tft.drawPixel(x0 + 3, y0 + 3, 0x2104);
        return;
      }
      uint16_t c = TT_COL[id];
      tft.fillRect(x0, y0, TT_C, TT_C, (c >> 1) & 0x7BEF); // Borde Mas Oscuro
      tft.fillRect(x0 + 1, y0 + 1, TT_C - 2, TT_C - 2, c);
    }

    static inline void ttCelda(int c, int r, int id) { ttCeldaPx(TT_FX + c * TT_C, TT_FY + r * TT_C, id); }

    static void ttDibujaCampo(TtCampo b, bool gris)
    {
      for (int r = 0; r < TT_ROWS; r++)
        for (int c = 0; c < TT_COLS; c++)
          ttCelda(c, r, (gris && b[r][c]) ? 8 : b[r][c]);
    }

    static void ttDibujaPieza(int id) // Id 0 = Borrarla
    {
      int8_t c[4][2];
      int w, h;
      ttCeldas(tt.pieza, tt.rot, c, w, h);
      for (int i = 0; i < 4; i++)
      {
        int y = tt.py + c[i][1];
        if (y >= 0)
          ttCelda(tt.px + c[i][0], y, id);
      }
    }

    static void ttTxt(const char *s, int x, int y, int size, uint16_t col, int pad)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(size);
      tft.setTextColor(col, TFT_BLACK);
      tft.setTextPadding(pad);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(s, x, y);
    }

    static void ttPanelIzq()
    {
      char b[24];
      ttTxt("M8AX-TRIS", 4, 30, 2, TT_AMARILLO, 100);
      if (tt.estado)
        ttTxt("GAME OVER", 4, 50, 1, TT_ROJO, 112);
      else
        ttTxt("JUEGA LA CPU", 4, 50, 1, TT_GRIS, 112);
      ttTxt("NIVEL", 4, 72, 1, TT_GRIS, 100);
      snprintf(b, sizeof(b), "%d", ttNivel());
      ttTxt(b, 4, 82, 2, TFT_WHITE, 100);
      ttTxt("LINEAS", 4, 104, 1, TT_GRIS, 100);
      snprintf(b, sizeof(b), "%lu", (unsigned long)tt.lineas);
      ttTxt(b, 4, 114, 2, TFT_WHITE, 100);
      snprintf(b, sizeof(b), "PARTIDAS %lu", (unsigned long)tt.partidas);
      ttTxt(b, 4, 142, 1, TT_GRIS, 112);
      tft.setTextPadding(0);
    }

    static void ttPanelDer()
    {
      char b[24];
      ttTxt("SIGUIENTE", 208, 30, 1, TT_GRIS, 100);
      tft.fillRect(208, 42, 60, 30, TFT_BLACK);
      int8_t c[4][2];
      int w, h;
      ttCeldas(tt.sig, 0, c, w, h);
      for (int i = 0; i < 4; i++)
        ttCeldaPx(214 + c[i][0] * TT_C, 46 + c[i][1] * TT_C, tt.sig + 1);
      ttTxt("PUNTOS", 208, 82, 1, TT_GRIS, 100);
      snprintf(b, sizeof(b), "%06lu", (unsigned long)tt.puntos);
      ttTxt(b, 208, 92, 2, TFT_WHITE, 108);
      ttTxt("RECORD", 208, 116, 1, TT_GRIS, 100);
      snprintf(b, sizeof(b), "%06lu", (unsigned long)tt.record);
      ttTxt(b, 208, 126, 2, TT_AMARILLO, 108);
      tft.setTextPadding(0);
    }

    static void ttPintaTodo(TtCampo b)
    {
      tft.drawRect(TT_FX - 2, TT_FY - 2, TT_COLS * TT_C + 4, TT_ROWS * TT_C + 4, TT_GRIS);
      ttDibujaCampo(b, tt.estado != 0);
      if (!tt.estado)
        ttDibujaPieza(tt.pieza + 1);
      ttPanelIzq();
      ttPanelDer();
    }

    // ---- La Partida ----
    static void ttFin()
    {
      tt.estado = 1;
      tt.finAt = millis();
      if (tt.puntos > tt.record)
        tt.record = tt.puntos;
      tt.partidas++;
    }

    // Saca La Pieza Siguiente Arriba Y Planea Donde Ponerla. False = No Cabe (Game Over)
    static bool ttSpawn(TtCampo b)
    {
      tt.pieza = tt.sig;
      tt.sig = ttSiguiente();
      tt.rot = 0;
      tt.px = 3;
      tt.py = 0;
      int8_t c[4][2];
      int w, h;
      ttCeldas(tt.pieza, 0, c, w, h);
      if (ttChoca(b, c, tt.px, tt.py))
        return false;
      ttPlan(b, tt.pieza, tt.sig, ttNivel());
      return true;
    }

    static void ttNueva(TtCampo b)
    {
      memset(b, 0, TT_ROWS * TT_COLS);
      tt.puntos = 0;
      tt.lineas = 0;
      tt.estado = 0;
      tt.bolsaI = 7;
      tt.sig = ttSiguiente();
      ttSpawn(b);
    }

    static inline unsigned long ttPasoMs()
    {
      int ms = 190 - ttNivel() * 14;
      return ms < 28 ? 28 : ms;
    }

    // Un Paso: La CPU Gira O Mueve Un Poco La Pieza Y Esta Baja Una Fila
    static void ttPaso(TtCampo b)
    {
      int8_t c[4][2];
      int w, h;
      ttDibujaPieza(0);
      if (tt.rot != tt.tgtRot)
      {
        int nr = (tt.rot + 1) % TT_NROT[tt.pieza];
        ttCeldas(tt.pieza, nr, c, w, h);
        if (!ttChoca(b, c, tt.px, tt.py))
          tt.rot = nr;
        else
          tt.tgtRot = tt.rot; // No Puede Girar: Se Queda Como Esta
      }
      else if (tt.px != tt.tgtX)
      {
        int nx = tt.px + (tt.tgtX > tt.px ? 1 : -1);
        ttCeldas(tt.pieza, tt.rot, c, w, h);
        if (!ttChoca(b, c, nx, tt.py))
          tt.px = nx;
        else
          tt.tgtX = tt.px;
      }
      ttCeldas(tt.pieza, tt.rot, c, w, h);
      if (!ttChoca(b, c, tt.px, tt.py + 1))
      {
        tt.py++;
        ttDibujaPieza(tt.pieza + 1);
        ledFlash(true, false, false, 15);
        return;
      }

      // Aterriza
      ttColoca(b, c, tt.px, tt.py, tt.pieza + 1);
      bool llena[TT_ROWS];
      int n = 0;
      for (int r = 0; r < TT_ROWS; r++)
      {
        llena[r] = true;
        for (int x = 0; x < TT_COLS; x++)
          if (!b[r][x])
          {
            llena[r] = false;
            break;
          }
        if (llena[r])
          n++;
      }
      if (n)
      {
        static const uint16_t pts[5] = {0, 40, 100, 300, 1200};
        tt.puntos += pts[n] * (ttNivel() + 1);
        tt.lineas += n;
        for (int r = 0; r < TT_ROWS; r++) // Destello Antes De Borrarlas
          if (llena[r])
            tft.fillRect(TT_FX, TT_FY + r * TT_C, TT_COLS * TT_C, TT_C, TFT_WHITE);
        ledFlash(true, true, true, 250);
        ttLimpia(b);
        ttDibujaCampo(b, false);
      }
      else
      {
        ttDibujaPieza(tt.pieza + 1);
        ledFlash(false, true, false, 40);
      }
      tt.puntos += 4;
      if (!ttSpawn(b))
      {
        ttFin();
        ttDibujaCampo(b, true);
        ttPanelIzq();
        ttPanelDer();
        return;
      }
      ttDibujaPieza(tt.pieza + 1);
      ttPanelIzq();
      ttPanelDer();
    }

// Tandas De 5 s Como El Pong; El Tactil Se Atiende Dentro, No Se Queda Sordo

// ===== 23 AJEDREZ: Mi Motor Y Mi Pantalla, L11351-13027 =====
// >>> EL MOTOR
#define CH_P 1
#define CH_N 2
#define CH_B 3
#define CH_R 4
#define CH_Q 5
#define CH_K 6

#define CHF_CAP 1   // Captura
#define CHF_EP 2    // Captura Al Paso
#define CHF_ENR 4   // Enroque
#define CHF_DOBLE 8 // Peon Que Sale De Dos En Dos

#define CH_MAXMOV 96
#define CH_MAXPLY 14 // Plies Maximos De La Busqueda (Incluye La Busqueda De Capturas)
#define CH_MATE 30000
#define CH_INF 32000
#define CH_KI(s) ((s) == 1 ? 0 : 1)

#ifndef CH_TT_BITS
#define CH_TT_BITS 10 // Tabla De Transposicion: 2^10 Entradas x 8 Bytes = 8 KB (Pon 11 Para 16 KB, 12 Para 32 KB)
#endif
#ifndef CH_TT_RESERVA
#define CH_TT_RESERVA 25000 // Bytes De Heap Que Deben Quedar Libres Tras Reservar La Tabla (Si No Cabe, Juega Sin Tabla)
#endif
#ifndef CH_CONTEMPT
#define CH_CONTEMPT 12 // Centipeones: Prefieren Jugar A Ganar Antes Que Tablas Si Estan Igualadas
#endif
#ifndef CH_CEDE
#define CH_CEDE() vTaskDelay(1) // Cede CPU Al Minero Cada Cierto Numero De Nodos
#endif

    struct ChMove
    {
      int8_t from, to, promo;
      uint8_t flag;
    };

    struct ChUndo
    {
      int8_t cap, ep;
      uint8_t castle, half;
      uint64_t key;
    };

    // Casillas 0..63: 0 = A8 (Arriba Izquierda) Y 63 = H1. Blancas En Positivo, Negras En Negativo
    struct ChGame
    {
      int8_t sq[64];
      int8_t side;    // 1 = Mueven Blancas, -1 = Mueven Negras
      uint8_t castle; // 1 = O-O Blancas, 2 = O-O-O Blancas, 4 = O-O Negras, 8 = O-O-O Negras
      int8_t ep;      // Casilla "Al Paso" O -1
      uint8_t half;   // Medios Movimientos Desde La Ultima Captura O Peon (Regla De Los 50)
      int8_t kp[2];   // Donde Esta Cada Rey (0 = Blanco, 1 = Negro)
      uint64_t key;   // Clave Zobrist De La Posicion (Se Actualiza Sola En chMake/chUnmake)
    };

    // ---- Zobrist Y Los Saltos Del Caballo ----
    // La RAM Del Motor Va En El HEAP Y Solo Existe Mientras Estas En La Pantalla De Ajedrez ( chMemAlloc / chMemLibera ).
    // Fuera De Ahi El Ajedrez No Ocupa Nada. Unos 22 KB Menos De RAM Fija Que Antes, Que En La Placa Eso Es Oro.
    struct ChMem
    {
      uint64_t Z[13][64], Zs, Zc[16], Ze[8];
      int8_t Kn[64][9]; // Destinos Del Caballo Desde Cada Casilla, Terminado En -1
      ChMove buf[CH_MAXPLY + 1][CH_MAXMOV];
      int16_t sc[CH_MAXPLY + 1][CH_MAXMOV];
      uint16_t kill[CH_MAXPLY + 1][2]; // Jugadas "Asesinas"
      int16_t hist[7][64];             // Historial De Jugadas Tranquilas Buenas
      uint64_t path[CH_MAXPLY + 2];    // Claves De La Rama Actual (Repeticiones)
    };
    static ChMem *chMem = NULL;
#define chZ (chMem->Z)
#define chZs (chMem->Zs)
#define chZc (chMem->Zc)
#define chZe (chMem->Ze)
#define chKn (chMem->Kn)
#define chBuf (chMem->buf)
#define chSc (chMem->sc)
#define chKill (chMem->kill)
#define chHist (chMem->hist)
#define chPath (chMem->path)
    static bool chZok = false;

    static uint64_t chSplit(uint64_t &x)
    {
      x += 0x9E3779B97F4A7C15ULL;
      uint64_t z = x;
      z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
      z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
      return z ^ (z >> 31);
    }

    static void chZInit()
    {
      if (chZok)
        return;
      uint64_t x = 0x4D38415853454E47ULL;
      for (int i = 0; i < 13; i++)
        for (int j = 0; j < 64; j++)
          chZ[i][j] = chSplit(x);
      chZs = chSplit(x);
      for (int i = 0; i < 16; i++)
        chZc[i] = chSplit(x);
      for (int i = 0; i < 8; i++)
        chZe[i] = chSplit(x);
      static const int8_t kn[8][2] = {{-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}};
      for (int i = 0; i < 64; i++)
      {
        int k = 0;
        for (int d = 0; d < 8; d++)
        {
          int r = (i >> 3) + kn[d][0], c = (i & 7) + kn[d][1];
          if (r >= 0 && r < 8 && c >= 0 && c < 8)
            chKn[i][k++] = r * 8 + c;
        }
        chKn[i][k] = -1;
      }
      chZok = true;
    }

    static uint64_t chKeyOf(const ChGame &g)
    {
      uint64_t k = 0;
      for (int i = 0; i < 64; i++)
        if (g.sq[i])
          k ^= chZ[g.sq[i] + 6][i];
      if (g.side == -1)
        k ^= chZs;
      k ^= chZc[g.castle & 15];
      if (g.ep >= 0)
        k ^= chZe[g.ep & 7];
      return k;
    }

    static void chRecalcKey(ChGame &g)
    {
      chZInit();
      g.key = chKeyOf(g);
    }

    static const int16_t chVal[7] = {0, 100, 320, 330, 500, 900, 0};

    // Tablas De Casillas (Vista De Las Blancas, Fila 0 = Octava). 1..5 Piezas, 6 Rey Medio Juego, 7 Rey Final
    static const int8_t chPst[8][64] = {
        {0},
        {0, 0, 0, 0, 0, 0, 0, 0, 50, 50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30, 20, 10, 10, 5, 5, 10, 25, 25, 10, 5, 5, 0, 0, 0, 20, 20, 0, 0, 0, 5, -5, -10, 0, 0, -10, -5, 5, 5, 10, 10, -20, -20, 10, 10, 5, 0, 0, 0, 0, 0, 0, 0, 0},
        {-50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0, 0, 0, 0, -20, -40, -30, 0, 10, 15, 15, 10, 0, -30, -30, 5, 15, 20, 20, 15, 5, -30, -30, 0, 15, 20, 20, 15, 0, -30, -30, 5, 10, 15, 15, 10, 5, -30, -40, -20, 0, 5, 5, 0, -20, -40, -50, -40, -30, -30, -30, -30, -40, -50},
        {-20, -10, -10, -10, -10, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10, -10, 0, 5, 10, 10, 5, 0, -10, -10, 5, 5, 10, 10, 5, 5, -10, -10, 0, 10, 10, 10, 10, 0, -10, -10, 10, 10, 10, 10, 10, 10, -10, -10, 5, 0, 0, 0, 0, 5, -10, -20, -10, -10, -10, -10, -10, -10, -20},
        {0, 0, 0, 0, 0, 0, 0, 0, 5, 10, 10, 10, 10, 10, 10, 5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, 0, 0, 0, 5, 5, 0, 0, 0},
        {-20, -10, -10, -5, -5, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10, -10, 0, 5, 5, 5, 5, 0, -10, -5, 0, 5, 5, 5, 5, 0, -5, 0, 0, 5, 5, 5, 5, 0, -5, -10, 5, 5, 5, 5, 5, 0, -10, -10, 0, 5, 0, 0, 0, 0, -10, -20, -10, -10, -5, -5, -10, -10, -20},
        {-30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -20, -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20, -20, -20, -20, -10, 20, 20, 0, 0, 0, 0, 20, 20, 20, 30, 10, 0, 0, 10, 30, 20},
        {-50, -40, -30, -20, -20, -30, -40, -50, -30, -20, -10, 0, 0, -10, -20, -30, -30, -10, 20, 30, 30, 20, -10, -30, -30, -10, 30, 40, 40, 30, -10, -30, -30, -10, 30, 40, 40, 30, -10, -30, -30, -10, 20, 30, 30, 20, -10, -30, -30, -30, 0, 0, 0, 0, -30, -30, -50, -30, -30, -30, -30, -30, -30, -50}};

    // Si Se Mueve O Se Captura En Estas Casillas, Se Pierde El Derecho A Enrocar
    static uint8_t chCastleMask(int i)
    {
      switch (i)
      {
      case 60:
        return ~3;
      case 63:
        return ~1;
      case 56:
        return ~2;
      case 4:
        return ~12;
      case 7:
        return ~4;
      case 0:
        return ~8;
      }
      return 0xFF;
    }

    // Valores Y Tablas Extra Para El Final De Partida
    static const int16_t chValEg[7] = {0, 120, 300, 320, 520, 950, 0};
    static const int8_t chPstPEg[64] = {0, 0, 0, 0, 0, 0, 0, 0, 80, 80, 80, 80, 80, 80, 80, 80, 50, 50, 50, 50, 50, 50, 50, 50, 30, 30, 30, 30, 30, 30, 30, 30, 15, 15, 15, 15, 15, 15, 15, 15, 5, 5, 5, 5, 5, 5, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    static const int16_t chPasMg[8] = {0, 2, 5, 10, 20, 40, 70, 0}; // Peon Pasado Segun Fila Relativa
    static const int16_t chPasEg[8] = {0, 8, 15, 30, 55, 90, 140, 0};

    static void chInicio(ChGame &g)
    {
      static const int8_t fila[8] = {CH_R, CH_N, CH_B, CH_Q, CH_K, CH_B, CH_N, CH_R};
      memset(g.sq, 0, 64);
      for (int c = 0; c < 8; c++)
      {
        g.sq[c] = -fila[c];
        g.sq[8 + c] = -CH_P;
        g.sq[48 + c] = CH_P;
        g.sq[56 + c] = fila[c];
      }
      g.side = 1;
      g.castle = 15;
      g.ep = -1;
      g.half = 0;
      g.kp[0] = 60;
      g.kp[1] = 4;
      chRecalcKey(g);
    }

    // True Si La Casilla Idx Esta Atacada Por El Bando "Por" (1 Blancas, -1 Negras)
    static bool chAtacada(const ChGame &g, int idx, int por)
    {
      static const int8_t kn[8][2] = {{-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}};
      static const int8_t dg[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
      static const int8_t rt[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
      int r = idx >> 3, c = idx & 7;

      int pr = r + (por == 1 ? 1 : -1); // Un Peon Blanco Ataca Hacia Arriba, Asi Que Esta Una Fila Por Debajo
      if (pr >= 0 && pr < 8)
      {
        if (c > 0 && g.sq[pr * 8 + c - 1] == por * CH_P)
          return true;
        if (c < 7 && g.sq[pr * 8 + c + 1] == por * CH_P)
          return true;
      }
      for (int k = 0; k < 8; k++)
      {
        int nr = r + kn[k][0], nc = c + kn[k][1];
        if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8 && g.sq[nr * 8 + nc] == por * CH_N)
          return true;
      }
      for (int dr = -1; dr <= 1; dr++)
        for (int dc = -1; dc <= 1; dc++)
        {
          if (!dr && !dc)
            continue;
          int nr = r + dr, nc = c + dc;
          if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8 && g.sq[nr * 8 + nc] == por * CH_K)
            return true;
        }
      for (int d = 0; d < 4; d++) // Diagonales: Alfil O Dama
      {
        int nr = r + dg[d][0], nc = c + dg[d][1];
        while (nr >= 0 && nr < 8 && nc >= 0 && nc < 8)
        {
          int p = g.sq[nr * 8 + nc];
          if (p)
          {
            if (p == por * CH_B || p == por * CH_Q)
              return true;
            break;
          }
          nr += dg[d][0];
          nc += dg[d][1];
        }
      }
      for (int d = 0; d < 4; d++) // Rectas: Torre O Dama
      {
        int nr = r + rt[d][0], nc = c + rt[d][1];
        while (nr >= 0 && nr < 8 && nc >= 0 && nc < 8)
        {
          int p = g.sq[nr * 8 + nc];
          if (p)
          {
            if (p == por * CH_R || p == por * CH_Q)
              return true;
            break;
          }
          nr += rt[d][0];
          nc += rt[d][1];
        }
      }
      return false;
    }

    static inline void chAdd(ChMove *l, int &n, int f, int t, int promo, int flag)
    {
      if (n < CH_MAXMOV)
      {
        l[n].from = f;
        l[n].to = t;
        l[n].promo = promo;
        l[n].flag = flag;
        n++;
      }
    }

    static void chPromos(ChMove *l, int &n, int f, int t, int flag, bool soloCap)
    {
      static const int8_t pz[4] = {CH_Q, CH_N, CH_R, CH_B};
      for (int k = 0; k < (soloCap ? 1 : 4); k++)
        chAdd(l, n, f, t, pz[k], flag);
    }

    // Movimientos Pseudo-Legales (Aun Puede Quedar El Rey En Jaque). soloCap = Solo Capturas Y Coronaciones
    static int chGen(const ChGame &g, ChMove *l, bool soloCap)
    {
      static const int8_t kn[8][2] = {{-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}};
      static const int8_t kg[8][2] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}};
      static const int8_t sl[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {-1, 1}, {1, -1}, {1, 1}}; // 0..3 Recto, 4..7 Diagonal
      int n = 0;
      const int s = g.side;

      for (int i = 0; i < 64; i++)
      {
        int p = g.sq[i] * s;
        if (p <= 0)
          continue;
        int r = i >> 3, c = i & 7;

        if (p == CH_P)
        {
          int dr = (s == 1) ? -1 : 1;
          int r1 = r + dr;
          int promoRow = (s == 1) ? 0 : 7;
          int startRow = (s == 1) ? 6 : 1;
          for (int dc = -1; dc <= 1; dc += 2)
          {
            int c1 = c + dc;
            if (c1 < 0 || c1 > 7)
              continue;
            int to = r1 * 8 + c1;
            if (g.sq[to] * s < 0)
            {
              if (r1 == promoRow)
                chPromos(l, n, i, to, CHF_CAP, soloCap);
              else
                chAdd(l, n, i, to, 0, CHF_CAP);
            }
            else if (to == g.ep)
              chAdd(l, n, i, to, 0, CHF_CAP | CHF_EP);
          }
          int to = r1 * 8 + c;
          if (g.sq[to] == 0)
          {
            if (r1 == promoRow)
              chPromos(l, n, i, to, 0, soloCap);
            else if (!soloCap)
            {
              chAdd(l, n, i, to, 0, 0);
              if (r == startRow && g.sq[to + dr * 8] == 0)
                chAdd(l, n, i, to + dr * 8, 0, CHF_DOBLE);
            }
          }
        }
        else if (p == CH_N || p == CH_K)
        {
          const int8_t (*d)[2] = (p == CH_N) ? kn : kg;
          for (int k = 0; k < 8; k++)
          {
            int nr = r + d[k][0], nc = c + d[k][1];
            if (nr < 0 || nr > 7 || nc < 0 || nc > 7)
              continue;
            int to = nr * 8 + nc;
            int t = g.sq[to] * s;
            if (t > 0)
              continue;
            if (t < 0)
              chAdd(l, n, i, to, 0, CHF_CAP);
            else if (!soloCap)
              chAdd(l, n, i, to, 0, 0);
          }
          if (p == CH_K && !soloCap)
          {
            // Enroques: Casillas Libres Y Que El Rey No Salga, Pase Ni Caiga En Jaque
            if (s == 1 && i == 60)
            {
              if ((g.castle & 1) && !g.sq[61] && !g.sq[62] && g.sq[63] == CH_R &&
                  !chAtacada(g, 60, -1) && !chAtacada(g, 61, -1) && !chAtacada(g, 62, -1))
                chAdd(l, n, 60, 62, 0, CHF_ENR);
              if ((g.castle & 2) && !g.sq[59] && !g.sq[58] && !g.sq[57] && g.sq[56] == CH_R &&
                  !chAtacada(g, 60, -1) && !chAtacada(g, 59, -1) && !chAtacada(g, 58, -1))
                chAdd(l, n, 60, 58, 0, CHF_ENR);
            }
            else if (s == -1 && i == 4)
            {
              if ((g.castle & 4) && !g.sq[5] && !g.sq[6] && g.sq[7] == -CH_R &&
                  !chAtacada(g, 4, 1) && !chAtacada(g, 5, 1) && !chAtacada(g, 6, 1))
                chAdd(l, n, 4, 6, 0, CHF_ENR);
              if ((g.castle & 8) && !g.sq[3] && !g.sq[2] && !g.sq[1] && g.sq[0] == -CH_R &&
                  !chAtacada(g, 4, 1) && !chAtacada(g, 3, 1) && !chAtacada(g, 2, 1))
                chAdd(l, n, 4, 2, 0, CHF_ENR);
            }
          }
        }
        else // Alfil, Torre, Dama
        {
          int d0 = (p == CH_B) ? 4 : 0;
          int d1 = (p == CH_R) ? 4 : 8;
          for (int k = d0; k < d1; k++)
          {
            int nr = r + sl[k][0], nc = c + sl[k][1];
            while (nr >= 0 && nr < 8 && nc >= 0 && nc < 8)
            {
              int to = nr * 8 + nc;
              int t = g.sq[to] * s;
              if (t > 0)
                break;
              if (t < 0)
              {
                chAdd(l, n, i, to, 0, CHF_CAP);
                break;
              }
              if (!soloCap)
                chAdd(l, n, i, to, 0, 0);
              nr += sl[k][0];
              nc += sl[k][1];
            }
          }
        }
      }
      return n;
    }

    static void chMake(ChGame &g, const ChMove &m, ChUndo &u)
    {
      const int s = g.side;
      int p = g.sq[m.from];
      u.cap = g.sq[m.to];
      u.castle = g.castle;
      u.ep = g.ep;
      u.half = g.half;
      u.key = g.key;
      uint64_t k = g.key ^ chZ[p + 6][m.from];
      if (u.cap)
        k ^= chZ[u.cap + 6][m.to];

      g.sq[m.from] = 0;
      if (m.flag & CHF_EP)
      {
        int idx = m.to + (s == 1 ? 8 : -8); // El Peon Capturado Esta Detras De La Casilla De Destino
        u.cap = g.sq[idx];
        k ^= chZ[u.cap + 6][idx];
        g.sq[idx] = 0;
      }
      int np = m.promo ? s * m.promo : p;
      g.sq[m.to] = np;
      k ^= chZ[np + 6][m.to];
      if (m.flag & CHF_ENR)
      {
        int rf, rt;
        if (m.to > m.from)
        {
          rf = m.from + 3;
          rt = m.from + 1;
        }
        else
        {
          rf = m.from - 4;
          rt = m.from - 1;
        }
        int rook = g.sq[rf];
        g.sq[rt] = rook;
        g.sq[rf] = 0;
        k ^= chZ[rook + 6][rf] ^ chZ[rook + 6][rt];
      }
      k ^= chZc[g.castle & 15];
      g.castle &= chCastleMask(m.from) & chCastleMask(m.to);
      k ^= chZc[g.castle & 15];
      if (g.ep >= 0)
        k ^= chZe[g.ep & 7];
      g.ep = (m.flag & CHF_DOBLE) ? (m.from + m.to) / 2 : -1;
      if (g.ep >= 0)
        k ^= chZe[g.ep & 7];
      if (p * s == CH_K)
        g.kp[CH_KI(s)] = m.to;
      g.half = ((p * s == CH_P) || (m.flag & CHF_CAP)) ? 0 : (g.half < 250 ? g.half + 1 : 250);
      g.side = -s;
      g.key = k ^ chZs;
    }

    static void chUnmake(ChGame &g, const ChMove &m, const ChUndo &u)
    {
      g.side = -g.side;
      const int s = g.side;
      int p = m.promo ? s * CH_P : g.sq[m.to];
      g.sq[m.from] = p;
      if (m.flag & CHF_EP)
      {
        g.sq[m.to] = 0;
        g.sq[m.to + (s == 1 ? 8 : -8)] = u.cap;
      }
      else
        g.sq[m.to] = u.cap;
      if (m.flag & CHF_ENR)
      {
        if (m.to > m.from)
        {
          g.sq[m.from + 3] = g.sq[m.from + 1];
          g.sq[m.from + 1] = 0;
        }
        else
        {
          g.sq[m.from - 4] = g.sq[m.from - 1];
          g.sq[m.from - 1] = 0;
        }
      }
      g.castle = u.castle;
      g.ep = u.ep;
      g.half = u.half;
      g.key = u.key;
      if (p * s == CH_K)
        g.kp[CH_KI(s)] = m.from;
    }

    // Jugada Nula (Pasar Turno) Para La Poda Del Mismo Nombre
    static void chMakeNull(ChGame &g, ChUndo &u)
    {
      u.ep = g.ep;
      u.key = g.key;
      if (g.ep >= 0)
        g.key ^= chZe[g.ep & 7];
      g.ep = -1;
      g.key ^= chZs;
      g.side = -g.side;
    }

    static void chUnmakeNull(ChGame &g, const ChUndo &u)
    {
      g.side = -g.side;
      g.ep = u.ep;
      g.key = u.key;
    }

    static inline bool chReyEnJaque(const ChGame &g, int bando)
    {
      return chAtacada(g, g.kp[CH_KI(bando)], -bando);
    }

    // Rellena L Con Los Movimientos Legales Y Devuelve Cuantos Hay
    static int chLegales(ChGame &g, ChMove *l)
    {
      ChMove tmp[CH_MAXMOV];
      int n = chGen(g, tmp, false), k = 0;
      const int s = g.side;
      for (int i = 0; i < n; i++)
      {
        ChUndo u;
        chMake(g, tmp[i], u);
        bool ok = !chReyEnJaque(g, s);
        chUnmake(g, tmp[i], u);
        if (ok)
          l[k++] = tmp[i];
      }
      return k;
    }

    // Casillas A Las Que Llega Una Pieza Deslizante Por Una Direccion (Propias No, Capturas Si)
    static inline int chRayo(const ChGame &g, int i, int dr, int dc, int col)
    {
      int r = (i >> 3) + dr, c = (i & 7) + dc, n = 0;
      while (r >= 0 && r < 8 && c >= 0 && c < 8)
      {
        int p = g.sq[r * 8 + c];
        if (p == 0)
          n++;
        else
        {
          if ((p > 0) != (col == 0))
            n++;
          break;
        }
        r += dr;
        c += dc;
      }
      return n;
    }

    // Evaluacion En Centipeones, Desde El Que Mueve. Se Suma Todo: Material, Casillas,
    // Movilidad, Peones ( Doblados, Aislados Y Pasados ), Torres En Columnas Abiertas
    // Y En Septima, Pareja De Alfiles, El Rey Con Su Escudo De Peones Y El Final ( Se
    // Mezcla Medio Juego Y Final Segun El Material Que Quede ), Y Que Sepa Dar Mate Con Rey Y torre/dama, Que Si No...
    static int chEval(const ChGame &g)
    {
      int mg[2] = {0, 0}, eg[2] = {0, 0}, mat[2] = {0, 0}, npm[2] = {0, 0}, nb[2] = {0, 0};
      int fase = 0, peones = 0;
      int8_t pf[2][8], minR[2][8], maxR[2][8];
      for (int c = 0; c < 8; c++)
      {
        pf[0][c] = pf[1][c] = 0;
        minR[0][c] = minR[1][c] = 8;
        maxR[0][c] = maxR[1][c] = -1;
      }
      for (int i = 0; i < 64; i++)
      {
        int v = g.sq[i];
        if (v == CH_P || v == -CH_P)
        {
          int col = v > 0 ? 0 : 1, f = i & 7, r = i >> 3;
          pf[col][f]++;
          peones++;
          if (r < minR[col][f])
            minR[col][f] = r;
          if (r > maxR[col][f])
            maxR[col][f] = r;
        }
      }

      static const int8_t dg[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
      static const int8_t rt[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
      for (int i = 0; i < 64; i++)
      {
        int v = g.sq[i];
        if (!v)
          continue;
        int t = v < 0 ? -v : v;
        if (t == CH_K)
          continue;
        int col = v > 0 ? 0 : 1;
        int si = col ? (i ^ 56) : i;
        int f = i & 7, r = i >> 3;
        mat[col] += chVal[t];
        mg[col] += chVal[t] + chPst[t][si];
        eg[col] += chValEg[t] + (t == CH_P ? chPstPEg[si] : chPst[t][si]);
        if (t == CH_P)
        {
          int rel = col == 0 ? 7 - r : r;
          if ((f == 0 || !pf[col][f - 1]) && (f == 7 || !pf[col][f + 1]))
          {
            mg[col] -= 12;
            eg[col] -= 18;
          }
          bool pasado = true;
          for (int ff = f - 1; ff <= f + 1 && pasado; ff++)
          {
            if (ff < 0 || ff > 7)
              continue;
            if (col == 0 ? (minR[1][ff] < r) : (maxR[0][ff] > r))
              pasado = false;
          }
          if (pasado)
          {
            mg[col] += chPasMg[rel];
            eg[col] += chPasEg[rel];
          }
          continue;
        }
        npm[col] += chVal[t];
        if (t == CH_N)
        {
          fase += 1;
          int n = 0;
          for (const int8_t *q = chKn[i]; *q >= 0; q++)
          {
            int p = g.sq[*q];
            if (p == 0 || (p > 0) != (col == 0))
              n++;
          }
          mg[col] += 4 * (n - 4);
          eg[col] += 4 * (n - 4);
        }
        else if (t == CH_B)
        {
          fase += 1;
          nb[col]++;
          int n = 0;
          for (int d = 0; d < 4; d++)
            n += chRayo(g, i, dg[d][0], dg[d][1], col);
          mg[col] += 4 * (n - 6);
          eg[col] += 5 * (n - 6);
        }
        else if (t == CH_R)
        {
          fase += 2;
          int n = 0;
          for (int d = 0; d < 4; d++)
            n += chRayo(g, i, rt[d][0], rt[d][1], col);
          mg[col] += 2 * (n - 7);
          eg[col] += 4 * (n - 7);
          if (!pf[col][f])
          {
            if (!pf[1 - col][f])
            {
              mg[col] += 20;
              eg[col] += 10;
            }
            else
            {
              mg[col] += 10;
              eg[col] += 5;
            }
          }
          if (col == 0 ? r == 1 : r == 6)
          {
            mg[col] += 10;
            eg[col] += 20;
          }
        }
        else // Dama
        {
          fase += 4;
          int n = 0;
          for (int d = 0; d < 4; d++)
            n += chRayo(g, i, dg[d][0], dg[d][1], col) + chRayo(g, i, rt[d][0], rt[d][1], col);
          mg[col] += 1 * (n - 14);
          eg[col] += 2 * (n - 14);
        }
      }
      if (peones == 0 && npm[0] <= 330 && npm[1] <= 330)
        return 0; // Rey Solo, Rey Y Una Pieza Menor...: Nadie Puede Ganar

      for (int col = 0; col < 2; col++)
      {
        for (int f = 0; f < 8; f++)
          if (pf[col][f] > 1)
          {
            mg[col] -= (pf[col][f] - 1) * 10;
            eg[col] -= (pf[col][f] - 1) * 18;
          }
        if (nb[col] >= 2)
        {
          mg[col] += 30;
          eg[col] += 45;
        }
        int k = g.kp[col], kr = k >> 3, kc = k & 7;
        if ((col == 0 ? 7 - kr : kr) <= 1) // Rey En Sus Dos Primeras Filas: Contar El Escudo De Peones
        {
          int dir = col == 0 ? -1 : 1, files = 0, found = 0;
          for (int ff = kc - 1; ff <= kc + 1; ff++)
          {
            if (ff < 0 || ff > 7)
              continue;
            files++;
            for (int d = 1; d <= 2; d++)
            {
              int rr = kr + dir * d;
              if (rr < 0 || rr > 7)
                break;
              if (g.sq[rr * 8 + ff] == (col == 0 ? CH_P : -CH_P))
              {
                found++;
                break;
              }
            }
          }
          mg[col] -= (files - found) * 12;
          if (!pf[col][kc])
            mg[col] -= 10;
        }
        int ks = col ? (g.kp[col] ^ 56) : g.kp[col];
        mg[col] += chPst[6][ks];
        eg[col] += chPst[7][ks];
      }
      if (fase > 24)
        fase = 24;
      int score = ((mg[0] - mg[1]) * fase + (eg[0] - eg[1]) * (24 - fase)) / 24;

      // Final Con Ventaja Clara: Empujar Al Rey Contrario A Una Esquina Y Acercar El Nuestro (Si No, No Sabe Dar Mate)
      int dif = mat[0] - mat[1];
      if (npm[0] + npm[1] <= 2600 && (dif >= 250 || dif <= -250))
      {
        int w = dif > 0 ? 0 : 1;
        int lk = g.kp[1 - w], wk = g.kp[w];
        int lr = lk >> 3, lc = lk & 7;
        int cd = (lr < 4 ? 3 - lr : lr - 4) + (lc < 4 ? 3 - lc : lc - 4);
        int dr = (lk >> 3) - (wk >> 3), dc = (lk & 7) - (wk & 7);
        int dist = (dr < 0 ? -dr : dr) + (dc < 0 ? -dc : dc);
        int b = cd * 10 + (14 - dist) * 4;
        score += (w == 0) ? b : -b;
      }
      return score * g.side + 8; // +8 Por Tener El Turno
    }

    static uint32_t chNodes;
    static uint32_t chDeadline;
    static bool chAbort;
    static const uint32_t *chHistG; // Posiciones Ya Jugadas En La Partida
    static int chNHistG;

    // Tabla De Transposicion: Recuerda Lo Ya Calculado De Cada Posicion (8 Bytes Por Entrada)
    struct ChTT
    {
      uint16_t k;  // 16 Bits Altos De La Clave
      uint16_t mv; // Mejor Jugada Empaquetada
      int16_t sc;
      int8_t d;
      uint8_t fg; // Bits 0-1: 1 Exacto, 2 Cota Inferior, 3 Cota Superior; Bits 2-7: Generacion
    };
    static ChTT *chTT = NULL;
    static uint32_t chTTmask = 0;
    static uint8_t chGen8 = 0;
    static bool chTTtry = false;

    static void chTTInit()
    {
      if (chTTtry)
        return;
      chTTtry = true;
      size_t sz = sizeof(ChTT) * ((size_t)1 << CH_TT_BITS);
      if ((size_t)ESP.getMaxAllocHeap() >= sz && (size_t)ESP.getFreeHeap() >= sz + CH_TT_RESERVA)
      {
        chTT = (ChTT *)malloc(sz);
        if (chTT)
        {
          memset(chTT, 0, sz);
          chTTmask = ((uint32_t)1 << CH_TT_BITS) - 1;
        }
      }
    }

    // Reserva / Libera Toda La RAM Del Motor (Llamar Al Entrar Y Al Salir De La Pantalla)
    static bool chMemAlloc()
    {
      if (chMem)
        return true;
      liberaPantallasMem();
      chMem = (ChMem *)calloc(1, sizeof(ChMem));
      chZok = false; // Se Recalculan Las Tablas (Semilla Fija: Mismas Claves Siempre)
      return chMem != NULL;
    }

    static void chMemLibera()
    {
      if (chTT)
      {
        free(chTT);
        chTT = NULL;
        chTTmask = 0;
      }
      chTTtry = false;
      if (chMem)
      {
        free(chMem);
        chMem = NULL;
      }
      chZok = false;
    }

    // Llamar Al Empezar Cada Partida
    static void chNuevoJuego()
    {
      chZInit();
      chTTInit();
      if (chTT)
        memset(chTT, 0, sizeof(ChTT) * ((size_t)1 << CH_TT_BITS));
      memset(chKill, 0, sizeof(chKill));
      memset(chHist, 0, sizeof(chHist));
      chGen8 = 0;
    }

    static inline uint16_t chPack(const ChMove &m) { return (uint16_t)(m.from | (m.to << 6) | (m.promo << 12)); }

    static const int16_t chFutM[3] = {0, 140, 280};

    // Ordena: Jugada De La Tabla, Capturas Buenas (Victima Valiosa, Atacante Barato), Coronaciones, Asesinas, Historial
    static void chPuntua(const ChGame &g, const ChMove *mv, int16_t *sc, int n, int ply, uint16_t ttMove)
    {
      for (int i = 0; i < n; i++)
      {
        uint16_t pk = chPack(mv[i]);
        int v;
        int at = g.sq[mv[i].from] < 0 ? -g.sq[mv[i].from] : g.sq[mv[i].from];
        if (pk == ttMove)
          v = 32000;
        else if (mv[i].flag & CHF_CAP)
        {
          int cap = (mv[i].flag & CHF_EP) ? CH_P : (g.sq[mv[i].to] < 0 ? -g.sq[mv[i].to] : g.sq[mv[i].to]);
          v = 20000 + chVal[cap] * 10 - chVal[at] + 100;
          if (mv[i].promo == CH_Q)
            v += 8000;
        }
        else if (mv[i].promo)
          v = (mv[i].promo == CH_Q) ? 28000 : 100;
        else if (pk == chKill[ply][0])
          v = 15000;
        else if (pk == chKill[ply][1])
          v = 14500;
        else
          v = chHist[at][mv[i].to];
        sc[i] = (int16_t)(v > 31999 ? 31999 : v);
      }
    }

    static inline int chSiguiente(ChMove *mv, int16_t *sc, int n, int desde)
    {
      int b = desde;
      for (int j = desde + 1; j < n; j++)
        if (sc[j] > sc[b])
          b = j;
      if (b != desde)
      {
        ChMove t = mv[b];
        mv[b] = mv[desde];
        mv[desde] = t;
        int16_t ts = sc[b];
        sc[b] = sc[desde];
        sc[desde] = ts;
      }
      return desde;
    }

    static inline bool chHayPiezas(const ChGame &g, int s)
    {
      for (int i = 0; i < 64; i++)
      {
        int p = g.sq[i] * s;
        if (p >= CH_N && p <= CH_Q)
          return true;
      }
      return false;
    }

    // Busqueda De Capturas: Sigue Hasta Que La Posicion Se Calma, Para No Evaluar En Medio De Un Cambio De Piezas
    static int chQ(ChGame &g, int alpha, int beta, int ply)
    {
      if ((++chNodes & 255) == 0)
      {
        if ((int32_t)(millis() - chDeadline) > 0)
          chAbort = true;
        if ((chNodes & 2047) == 0)
          CH_CEDE();
      }
      if (chAbort)
        return 0;
      int stand = chEval(g);
      if (ply >= CH_MAXPLY - 1)
        return stand;
      if (stand >= beta)
        return stand;
      if (stand > alpha)
        alpha = stand;
      ChMove *mv = chBuf[ply];
      int16_t *sc = chSc[ply];
      int n = chGen(g, mv, true);
      chPuntua(g, mv, sc, n, ply, 0);
      const int s = g.side;
      int best = stand;
      for (int i = 0; i < n; i++)
      {
        chSiguiente(mv, sc, n, i);
        if (!mv[i].promo) // Poda Delta: Ni Capturando Esa Pieza Se Llega A Alpha
        {
          int cap = (mv[i].flag & CHF_EP) ? CH_P : (g.sq[mv[i].to] < 0 ? -g.sq[mv[i].to] : g.sq[mv[i].to]);
          if (stand + chVal[cap] + 200 < alpha)
            continue;
        }
        ChUndo u;
        chMake(g, mv[i], u);
        if (chReyEnJaque(g, s))
        {
          chUnmake(g, mv[i], u);
          continue;
        }
        int v = -chQ(g, -beta, -alpha, ply + 1);
        chUnmake(g, mv[i], u);
        if (chAbort)
          return 0;
        if (v > best)
        {
          best = v;
          if (v > alpha)
          {
            alpha = v;
            if (alpha >= beta)
              break;
          }
        }
      }
      return best;
    }

    // La Busqueda De Verdad: Negamax Con Poda Alfa-Beta, Variante Principal ( PVS ), Tabla De Transposicion, Jugada Nula,
    // Reducciones De Jugadas Tardias ( LMR ), Poda Por Futilidad, Extension Por Jaque, Asesinas E Historial. De Todo Un Poco.
    static int chNeg(ChGame &g, int depth, int alpha, int beta, int ply, bool nulaOK)
    {
      if ((++chNodes & 255) == 0)
      {
        if ((int32_t)(millis() - chDeadline) > 0)
          chAbort = true;
        if ((chNodes & 2047) == 0)
          CH_CEDE();
      }
      if (chAbort)
        return 0;
      const int s = g.side;
      const bool pv = (beta - alpha) > 1;
      chPath[ply] = g.key;

      if (ply > 0)
      {
        if (g.half >= 100)
          return (ply & 1) ? CH_CONTEMPT : -CH_CONTEMPT;
        if (g.half >= 4) // Repeticion: Dentro De La Busqueda O Con Posiciones Ya Jugadas En La Partida
        {
          for (int j = ply - 2; j >= 0 && (ply - j) <= g.half; j -= 2)
            if (chPath[j] == g.key)
              return (ply & 1) ? CH_CONTEMPT : -CH_CONTEMPT;
          uint32_t fk = (uint32_t)(g.key ^ (g.key >> 32));
          for (int j = (ply & 1); j < chNHistG && ply + j <= g.half; j += 2)
            if (chHistG[chNHistG - 1 - j] == fk)
              return (ply & 1) ? CH_CONTEMPT : -CH_CONTEMPT;
        }
      }

      const bool jaque = chReyEnJaque(g, s);
      if (jaque && ply < CH_MAXPLY - 4)
        depth++;
      if (depth <= 0 || ply >= CH_MAXPLY - 1)
        return chQ(g, alpha, beta, ply);

      uint16_t ttMove = 0;
      if (chTT)
      {
        const ChTT *e = &chTT[(uint32_t)g.key & chTTmask];
        if (e->k == (uint16_t)(g.key >> 48))
        {
          ttMove = e->mv;
          if (!pv && e->d >= depth)
          {
            int v = e->sc;
            if (v > CH_MATE - 200)
              v -= ply;
            else if (v < -(CH_MATE - 200))
              v += ply;
            int f = e->fg & 3;
            if (f == 1 || (f == 2 && v >= beta) || (f == 3 && v <= alpha))
              return v;
          }
        }
      }

      int se = 0;
      if (!pv && !jaque)
      {
        se = chEval(g);
        if (depth <= 3 && se - 110 * depth >= beta && beta > -(CH_MATE - 200) && beta < CH_MATE - 200)
          return se; // Tan Por Encima De Beta Que No Hace Falta Mirar
        if (nulaOK && depth >= 3 && se >= beta && chHayPiezas(g, s))
        {
          ChUndo nu;
          chMakeNull(g, nu);
          int v = -chNeg(g, depth - 3 - (depth >= 6 ? 1 : 0), -beta, -beta + 1, ply + 1, false);
          chUnmakeNull(g, nu);
          if (chAbort)
            return 0;
          if (v >= beta)
            return v >= CH_MATE - 200 ? beta : v;
        }
      }

      ChMove *mv = chBuf[ply];
      int16_t *sc = chSc[ply];
      int n = chGen(g, mv, false);
      chPuntua(g, mv, sc, n, ply, ttMove);
      const int alpha0 = alpha;
      int best = -CH_INF, legal = 0;
      uint16_t bestMv = 0;
      for (int i = 0; i < n; i++)
      {
        chSiguiente(mv, sc, n, i);
        const ChMove m = mv[i];
        const bool tranquila = !(m.flag & CHF_CAP) && !m.promo;
        ChUndo u;
        chMake(g, m, u);
        if (chReyEnJaque(g, s))
        {
          chUnmake(g, m, u);
          continue;
        }
        legal++;
        int nd = depth - 1;
        if (legal > 1 && tranquila && !jaque)
        {
          if (!pv && depth <= 2 && se + chFutM[depth] <= alpha && alpha > -(CH_MATE - 200) && !chReyEnJaque(g, g.side))
          {
            chUnmake(g, m, u); // Futilidad: Una Jugada Tranquila No Va A Levantar La Posicion Hasta Alpha
            continue;
          }
        }
        int v;
        if (legal == 1)
          v = -chNeg(g, nd, -beta, -alpha, ply + 1, true);
        else
        {
          int red = 0;
          if (depth >= 3 && tranquila && !jaque && legal >= 4 && chPack(m) != chKill[ply][0] && chPack(m) != chKill[ply][1])
          {
            red = 1;
            if (depth >= 6 && legal >= 9)
              red = 2;
            if (chReyEnJaque(g, g.side))
              red = 0;
          }
          v = -chNeg(g, nd - red, -alpha - 1, -alpha, ply + 1, true);
          if (v > alpha && red)
            v = -chNeg(g, nd, -alpha - 1, -alpha, ply + 1, true);
          if (v > alpha && v < beta)
            v = -chNeg(g, nd, -beta, -alpha, ply + 1, true);
        }
        chUnmake(g, m, u);
        if (chAbort)
          return 0;
        if (v > best)
        {
          best = v;
          bestMv = chPack(m);
          if (v > alpha)
          {
            alpha = v;
            if (alpha >= beta)
            {
              if (tranquila)
              {
                uint16_t pk = chPack(m);
                if (chKill[ply][0] != pk)
                {
                  chKill[ply][1] = chKill[ply][0];
                  chKill[ply][0] = pk;
                }
                int at = g.sq[m.from] < 0 ? -g.sq[m.from] : g.sq[m.from];
                int h = chHist[at][m.to] + depth * depth;
                if (h > 12000)
                {
                  for (int a = 0; a < 7; a++)
                    for (int b = 0; b < 64; b++)
                      chHist[a][b] >>= 1;
                  h >>= 1;
                }
                chHist[at][m.to] = (int16_t)h;
              }
              break;
            }
          }
        }
      }
      if (!legal)
        return jaque ? -CH_MATE + ply : 0; // Mate (Cuanto Mas Cerca Mejor) O Ahogado

      if (chTT)
      {
        ChTT *e = &chTT[(uint32_t)g.key & chTTmask];
        uint16_t chk = (uint16_t)(g.key >> 48);
        if (e->k != chk || e->d <= depth || (e->fg >> 2) != chGen8)
        {
          int v = best;
          if (v > CH_MATE - 200)
            v += ply;
          else if (v < -(CH_MATE - 200))
            v -= ply;
          e->k = chk;
          e->mv = bestMv;
          e->sc = (int16_t)v;
          e->d = (int8_t)depth;
          e->fg = (uint8_t)((best <= alpha0 ? 3 : (best >= beta ? 2 : 1)) | (chGen8 << 2));
        }
      }
      return best;
    }

    // Clave De 32 Bits De La Posicion (Para El Historial De Repeticiones De La Partida)
    static uint32_t chClave(const ChGame &g)
    {
      return (uint32_t)(g.key ^ (g.key >> 32));
    }

    // Elige Jugada: Profundizacion Iterativa Con Limite De Tiempo. Entre Las Jugadas Casi Igual De Buenas
    // Sortea Una (Mas Margen En La Apertura, Casi Nada En El Final), Asi No Juegan Siempre La Misma Partida.
    static bool chElegir(ChGame &g, ChMove &out, int profMax, uint32_t ms, const uint32_t *hist, int nHist)
    {
      ChMove root[CH_MAXMOV];
      int16_t rs[CH_MAXMOV], cur[CH_MAXMOV];
      chZInit();
      chTTInit();
      int n = chLegales(g, root);
      if (n == 0)
        return false;
      out = root[esp_random() % n];
      if (n == 1)
        return true;

      int piezas = 0;
      for (int i = 0; i < 64; i++)
        if (g.sq[i])
          piezas++;
#ifndef CH_M1
#define CH_M1 20 // Margen (Cp) Para Sortear Entre Jugadas Casi Iguales: Apertura
#define CH_M2 12
#define CH_M3 6
#define CH_M4 3 // Final
#endif
      const int margen = piezas >= 30 ? CH_M1 : (piezas >= 26 ? CH_M2 : (piezas >= 20 ? CH_M3 : CH_M4));

      chHistG = hist;
      chNHistG = nHist;
      chPath[0] = g.key;
      chGen8 = (chGen8 + 1) & 63;
      memset(chKill, 0, sizeof(chKill));
      for (int a = 0; a < 7; a++)
        for (int b = 0; b < 64; b++)
          chHist[a][b] >>= 1;

      const uint32_t t0 = millis();
      chAbort = false;
      chNodes = 0;
      chPuntua(g, root, rs, n, 0, 0);

      for (int d = 1; d <= profMax; d++)
      {
        chDeadline = (d == 1) ? t0 + 600000u : t0 + ms; // La Primera Vuelta Siempre Se Completa
        for (int i = 1; i < n; i++)                     // La Mejor De La Vuelta Anterior, Primero
        {
          ChMove m = root[i];
          int16_t v = rs[i];
          int j = i - 1;
          while (j >= 0 && rs[j] < v)
          {
            root[j + 1] = root[j];
            rs[j + 1] = rs[j];
            j--;
          }
          root[j + 1] = m;
          rs[j + 1] = v;
        }
        int best = -CH_INF;
        bool completa = true;
        for (int i = 0; i < n; i++)
        {
          ChUndo u;
          chMake(g, root[i], u);
          int alpha = (best == -CH_INF) ? -CH_INF : best - margen;
          int v = -chNeg(g, d - 1, -CH_INF, -alpha, 1, true);
          chUnmake(g, root[i], u);
          if (chAbort)
          {
            completa = false;
            break;
          }
          cur[i] = (int16_t)v;
          if (v > best)
            best = v;
        }
        if (!completa)
          break;
        int cand[CH_MAXMOV], nc = 0;
        for (int i = 0; i < n; i++)
          if (cur[i] > best - margen)
            cand[nc++] = i;
        out = root[cand[esp_random() % nc]];
        for (int i = 0; i < n; i++)
          rs[i] = cur[i];
        if (best >= CH_MATE - 50 || best <= -CH_MATE + 50)
          break;
        if ((uint32_t)(millis() - t0) * 2 > ms) // Ya Gastado El 50 %: Otra Vuelta Mas No Cabe
          break;
      }
      return true;
    }

    // Notacion Algebraica (Cf3, Exd5, O-O, E8=D#...). Hay Que Llamarla ANTES De Hacer La Jugada
    static void chSAN(ChGame &g, const ChMove &m, char *b)
    {
      static const char letras[7] = {' ', 'P', 'C', 'A', 'T', 'D', 'R'};
      int s = g.side;
      int p = g.sq[m.from] * s;
      int k = 0;
      if (m.flag & CHF_ENR)
      {
        const char *t = (m.to > m.from) ? "O-O" : "O-O-O";
        while (*t)
          b[k++] = *t++;
      }
      else
      {
        if (p == CH_P)
        {
          if (m.flag & CHF_CAP)
          {
            b[k++] = 'a' + (m.from & 7);
            b[k++] = 'x';
          }
        }
        else
        {
          b[k++] = letras[p];
          ChMove l[CH_MAXMOV];
          int n = chLegales(g, l);
          bool otra = false, mismaCol = false, mismaFila = false;
          for (int i = 0; i < n; i++)
            if (l[i].to == m.to && l[i].from != m.from && g.sq[l[i].from] == g.sq[m.from])
            {
              otra = true;
              if ((l[i].from & 7) == (m.from & 7))
                mismaCol = true;
              if ((l[i].from >> 3) == (m.from >> 3))
                mismaFila = true;
            }
          if (otra)
          {
            if (!mismaCol)
              b[k++] = 'a' + (m.from & 7);
            else if (!mismaFila)
              b[k++] = '8' - (m.from >> 3);
            else
            {
              b[k++] = 'a' + (m.from & 7);
              b[k++] = '8' - (m.from >> 3);
            }
          }
          if (m.flag & CHF_CAP)
            b[k++] = 'x';
        }
        b[k++] = 'a' + (m.to & 7);
        b[k++] = '8' - (m.to >> 3);
        if (m.promo)
        {
          b[k++] = '=';
          b[k++] = letras[m.promo];
        }
      }
      ChUndo u;
      chMake(g, m, u);
      if (chReyEnJaque(g, g.side))
      {
        ChMove l[CH_MAXMOV];
        b[k++] = chLegales(g, l) ? '+' : '#';
      }
      chUnmake(g, m, u);
      b[k] = 0;
    }

    // Rey Solo, Rey Y Un caballo/alfil, O Solo Alfiles Del Mismo Color: Nadie Puede Dar Mate
    static bool chMaterialInsuf(const ChGame &g)
    {
      int menores = 0, caballos = 0;
      bool claro = false, oscuro = false;
      for (int i = 0; i < 64; i++)
      {
        int p = g.sq[i] < 0 ? -g.sq[i] : g.sq[i];
        if (p == CH_P || p == CH_R || p == CH_Q)
          return false;
        if (p == CH_N)
        {
          menores++;
          caballos++;
        }
        if (p == CH_B)
        {
          menores++;
          if (((i >> 3) + (i & 7)) & 1)
            oscuro = true;
          else
            claro = true;
        }
      }
      if (menores <= 1)
        return true;
      return caballos == 0 && !(claro && oscuro);
    }
    // <<< MOTOR

    // ---------------------------------------------------------------------------------------------------------
    //  LA PANTALLA
    // ---------------------------------------------------------------------------------------------------------

#define CH_BX 104         // x Del Tablero
#define CH_BY 34          // Y Del Tablero (Casillas De 14x14 -> 112 px)
#define CH_SQ 14          // Lado De La Casilla
#define CH_SLICE_MS 5000  // Tandas De 5 s Como El Pong, El Táctil Se Atiende Dentro
#define CH_PROF 10        // Profundidad Máxima De Búsqueda (Manda El Tiempo)
#define CH_TIEMPO_MS 2000 // Tiempo Máximo Que Piensa Cada CPU Por Jugada
#define CH_PAUSA_MS 650   // Pausa Entre Jugadas Para Que Dé Tiempo A Verlas
#define CH_FIN_MS 7000    // Cuánto Se Queda El Tablero Final Antes De Empezar Otra

#define CH_C_CLARA 0xF6D6
#define CH_C_OSCURA 0xB44C
#define CH_C_CLARA_HL 0xCE8D
#define CH_C_OSCURA_HL 0xACC7
#define CH_C_JAQUE 0xD9E7
#define CH_GRIS 0xBDF7
#define CH_VERDE 0x07E0
#define CH_ROJO 0xF800
#define CH_AMARILLO 0xFFE0

    // Dibujo De Las Piezas En 12x12 (X = Pieza). Se Pintan Con Borde Para Que Se Vean Sobre Cualquier Casilla
    static const char *const CH_SPR[7][12] = {
        {""},
        {"............", ".....XX.....", "....XXXX....", "....XXXX....", ".....XX.....", "....XXXX....", ".....XX.....", ".....XX.....", "....XXXX....", "...XXXXXX...", "..XXXXXXXX..", "............"},
        {"...XX.......", "..XXXXX.....", ".XXXXXXX....", ".XXXXXXXX...", "XXX.XXXXX...", "XX..XXXXX...", ".....XXXX...", "....XXXXX...", "...XXXXXX...", "..XXXXXXXX..", ".XXXXXXXXXX.", "............"},
        {".....XX.....", "....XXXX....", "...XXX.XX...", "...XXXXXX...", "....XXXX....", ".....XX.....", "....XXXX....", ".....XX.....", "....XXXX....", "..XXXXXXXX..", ".XXXXXXXXXX.", "............"},
        {"............", "..XX.XX.XX..", "..XXXXXXXX..", "...XXXXXX...", "...XXXXXX...", "...XXXXXX...", "...XXXXXX...", "...XXXXXX...", "..XXXXXXXX..", "..XXXXXXXX..", ".XXXXXXXXXX.", "............"},
        {"X..X.XX.X..X", "XX.XXXXXX.XX", "XXXXXXXXXXXX", ".XXXXXXXXXX.", "..XXXXXXXX..", "...XXXXXX...", "...XXXXXX...", "....XXXX....", "...XXXXXX...", "..XXXXXXXX..", ".XXXXXXXXXX.", "............"},
        {".....XX.....", "....XXXX....", ".....XX.....", "..XX.XX.XX..", ".XXXXXXXXXX.", ".XXXXXXXXXX.", "..XXXXXXXX..", "...XXXXXX...", "...XXXXXX...", "..XXXXXXXX..", ".XXXXXXXXXX.", "............"}};

    struct ChPartida
    {
      bool init;
      ChGame g;
      uint32_t hist[104];
      int nHist;
      int full;          // Número De Jugada (1, 2, 3...)
      int8_t cpuBlancas; // 1 O 2: Qué CPU Lleva Las Blancas En Esta Partida
      int estado;        // 0 Jugando, 1 Mate, 2 Ahogado, 3 Repetición, 4 Regla 50, 5 Material, 6 Límite
      int ganador;       // 0 Nadie (Tablas), 1 CPU-1, 2 CPU-2
      int score1, score2, tablas;
      bool hayUlt, enJaque;
      ChMove ult;
      int matDif; // Material Blancas - Negras (En Peones)
      unsigned long siguiente, finAt;
      char log[2][6][16];
      int16_t shown[64];
    };
    static ChPartida ch = {false};

    static bool chM(int p, int x, int y)
    {
      if (x < 0 || x > 11 || y < 0 || y > 11)
        return false;
      return CH_SPR[p][y][x] == 'X';
    }

    static void chPintaCasilla(int i, int pz, bool hl, bool jaque)
    {
      uint16_t buf[CH_SQ * CH_SQ];
      int r = i >> 3, c = i & 7;
      uint16_t base = ((r + c) & 1) ? (hl ? CH_C_OSCURA_HL : CH_C_OSCURA) : (hl ? CH_C_CLARA_HL : CH_C_CLARA);
      if (jaque)
        base = CH_C_JAQUE;
      int t = pz < 0 ? -pz : pz;
      uint16_t relleno = pz > 0 ? 0xFFFF : 0x0000;
      uint16_t borde = pz > 0 ? 0x0000 : 0xFFFF;
      for (int y = 0; y < CH_SQ; y++)
        for (int x = 0; x < CH_SQ; x++)
        {
          uint16_t col = base;
          if (t)
          {
            if (chM(t, x - 1, y - 1))
              col = relleno;
            else if (chM(t, x - 2, y - 1) || chM(t, x, y - 1) || chM(t, x - 1, y - 2) || chM(t, x - 1, y))
              col = borde;
          }
          buf[y * CH_SQ + x] = col;
        }
      tft.startWrite();
      tft.setAddrWindow(CH_BX + c * CH_SQ, CH_BY + r * CH_SQ, CH_SQ, CH_SQ);
      tft.pushColors(buf, CH_SQ * CH_SQ, true);
      tft.endWrite();
    }

    // Solo Repinta Las Casillas Que Han Cambiado (Sin Parpadeo)
    static void chPintaTablero(bool forzar)
    {
      for (int i = 0; i < 64; i++)
      {
        int pz = ch.g.sq[i];
        bool hl = ch.hayUlt && (i == ch.ult.from || i == ch.ult.to);
        bool jaque = ch.enJaque && ch.estado != 2 && (pz == ((ch.g.side == 1) ? CH_K : -CH_K));
        int16_t key = (pz + 8) | (hl ? 16 : 0) | (jaque ? 32 : 0);
        if (forzar || key != ch.shown[i])
        {
          chPintaCasilla(i, pz, hl, jaque);
          ch.shown[i] = key;
        }
      }
    }

    static void chPintaMarcador()
    {
      char b[16];
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(144);
      tft.setTextDatum(TL_DATUM);
      snprintf(b, sizeof(b), "CPU-1 %05d", ch.score1);
      tft.drawString(b, 4, 153);
      tft.setTextDatum(TR_DATUM);
      snprintf(b, sizeof(b), "CPU-2 %05d", ch.score2);
      tft.drawString(b, 316, 153);
      // Tablas, Chiquito Y En El Centro
      tft.setTextSize(1);
      tft.setTextColor(CH_GRIS, TFT_BLACK);
      tft.setTextPadding(28);
      tft.setTextDatum(TC_DATUM);
      snprintf(b, sizeof(b), "=%d", ch.tablas);
      tft.drawString(b, 160, 157);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    static void chPintaPanel(int cpu) // 1 = Izquierda, 2 = Derecha
    {
      const int x = (cpu == 1) ? 4 : 222;
      const bool blancas = (ch.cpuBlancas == cpu);
      const int mover = (ch.g.side == 1) ? ch.cpuBlancas : 3 - ch.cpuBlancas;
      char b[24];
      const char *txt = "";
      uint16_t col = CH_GRIS;

      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextPadding(94);

      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawString(cpu == 1 ? "CPU-1" : "CPU-2", x, 36);

      tft.setTextSize(1);
      tft.setTextColor(CH_GRIS, TFT_BLACK);
      tft.drawString(blancas ? "BLANCAS" : "NEGRAS", x, 54);

      // Linea De Estado
      if (ch.estado == 0)
      {
        if (cpu == mover)
        {
          txt = ch.enJaque ? "EN JAQUE" : "Pensando...";
          col = ch.enJaque ? CH_ROJO : CH_AMARILLO;
        }
      }
      else if (ch.ganador == 0)
      {
        txt = "TABLAS";
      }
      else if (ch.ganador == cpu)
      {
        txt = "GANA";
        col = CH_VERDE;
      }
      else
      {
        txt = "PIERDE";
        col = CH_ROJO;
      }
      tft.setTextColor(col, TFT_BLACK);
      tft.drawString(txt, x, 64);

      // Segunda Linea: Motivo Del Final O Material
      tft.setTextColor(CH_GRIS, TFT_BLACK);
      if (ch.estado == 0)
      {
        int d = blancas ? ch.matDif : -ch.matDif;
        if (d == 0)
          snprintf(b, sizeof(b), "Mat: =");
        else
          snprintf(b, sizeof(b), "Mat: %+d", d);
      }
      else
      {
        static const char *const motivo[] = {"", "JAQUE MATE", "AHOGADO", "REPETICION", "REGLA 50 MOV", "SIN MATERIAL", "LIMITE JUGADAS"};
        snprintf(b, sizeof(b), "%s", motivo[ch.estado]);
      }
      tft.drawString(b, x, 74);

      // Ultimas Jugadas De Esta CPU
      for (int i = 0; i < 6; i++)
        tft.drawString(ch.log[cpu - 1][i], x, 88 + i * 9);

      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    static void chPintaTodo()
    {
      tft.fillRect(0, 0, 320, 170, TFT_BLACK);
      tft.drawRect(CH_BX - 1, CH_BY - 1, CH_SQ * 8 + 2, CH_SQ * 8 + 2, CH_GRIS);
      memset(ch.shown, 0xFF, sizeof(ch.shown));
      chPintaTablero(true);
      chPintaPanel(1);
      chPintaPanel(2);
      chPintaMarcador();
    }

    static void chMaterial()
    {
      int m = 0;
      for (int i = 0; i < 64; i++)
      {
        int v = ch.g.sq[i];
        if (!v)
          continue;
        int t = v < 0 ? -v : v;
        if (t == CH_K)
          continue;
        m += (v > 0 ? 1 : -1) * (t == CH_B ? 3 : chVal[t] / 100);
      }
      ch.matDif = m;
    }

    static void chNuevaPartida(bool primera)
    {
      chInicio(ch.g);
      chNuevoJuego(); // Limpia La Memoria De Posiciones Del Motor
      ch.nHist = 0;
      ch.hist[ch.nHist++] = chClave(ch.g);
      ch.full = 1;
      ch.estado = 0;
      ch.ganador = 0;
      ch.hayUlt = false;
      ch.enJaque = false;
      ch.matDif = 0;
      memset(ch.log, 0, sizeof(ch.log));
      if (primera)
      {
        ch.cpuBlancas = 1;
        ch.score1 = ch.score2 = ch.tablas = 0;
      }
      else
        ch.cpuBlancas = 3 - ch.cpuBlancas; // Cambio De Colores
      ch.siguiente = millis() + 1200;
    }

    static void chFin(int estado, int ganador)
    {
      ch.estado = estado;
      ch.ganador = ganador;
      if (ganador == 1)
      {
        if (ch.score1 < 99999)
          ch.score1++;
      }
      else if (ganador == 2)
      {
        if (ch.score2 < 99999)
          ch.score2++;
      }
      else if (ch.tablas < 9999)
        ch.tablas++;
      ch.finAt = millis();
    }

    // Aplica La Jugada, Apunta La Notacion Y Comprueba Si La Partida Se Ha Acabado
    static void chJuega(const ChMove &m)
    {
      ChGame &g = ch.g;
      const int mover = (g.side == 1) ? ch.cpuBlancas : 3 - ch.cpuBlancas;
      char san[12];
      chSAN(g, m, san);
      const int num = ch.full;
      const bool juegaBlanca = (g.side == 1);
      const bool hayCaptura = (g.sq[m.to] != 0) || (m.flag & CHF_CAP) || (m.flag & CHF_EP);

      ChUndo u;
      chMake(g, m, u);
      if (g.side == 1)
        ch.full++; // Acaban De Mover Las Negras

      char (*lg)[16] = ch.log[mover - 1];
      for (int i = 0; i < 5; i++)
        memcpy(lg[i], lg[i + 1], 16);
      snprintf(lg[5], 16, "%3d %s", num, san);

      ch.ult = m;
      ch.hayUlt = true;
      ch.enJaque = chReyEnJaque(g, g.side);
      chMaterial();

      if (g.half == 0)
        ch.nHist = 0; // Tras Captura O Peon No Puede Repetirse Nada De Lo Anterior
      if (ch.nHist < 104)
        ch.hist[ch.nHist++] = chClave(g);

      ChMove l[CH_MAXMOV];
      int nl = chLegales(g, l);
      int rep = 0;
      for (int i = 0; i < ch.nHist; i++)
        if (ch.hist[i] == ch.hist[ch.nHist - 1])
          rep++;

      if (nl == 0)
      {
        if (ch.enJaque)
          chFin(1, mover);
        else
          chFin(2, 0);
      }
      else if (g.half >= 100)
        chFin(4, 0);
      else if (chMaterialInsuf(g))
        chFin(5, 0);
      else if (rep >= 3)
        chFin(3, 0);
      else if (ch.full > 250) // Por Si Acaso, Que Ninguna Partida Dure Eternamente
        chFin(6, 0);
      if (hayCaptura)
        ledFlash(true, true, true, 120);
      else if (juegaBlanca)
        ledFlash(false, true, false, 60);
      else
        ledFlash(true, false, false, 60);
      ch.siguiente = millis() + CH_PAUSA_MS;
    }

// ===== 24 GALAXIAN: Original L13669-14246, Los Marcianos De Siempre =====
#define GAL_COLS 8
#define GAL_ROWS 5
#define GAL_N (GAL_COLS * GAL_ROWS)
#define GAL_DX 26
#define GAL_DY 12
#define GAL_AW 12
#define GAL_AH 7
#define GAL_FY 36
#define GAL_FXMIN 4
#define GAL_FXMAX 122
#define GAL_TOP 28
#define GAL_SHIPY 146
#define GAL_SW 13
#define GAL_SH 8
#define GAL_FRAME_MS 25
#define GAL_FIN_MS 3000
#define GAL_SLICE_MS 5000 // Tandas Largas, Como En Las Demás
#define GAL_VIDAS 3
#define GAL_MAXB 3
#define GAL_MAXE 5
#define GAL_MAXX 6

    struct GalAlien
    {
      int x, y;   // Donde Está
      int dx, dy; // Donde Se Pintó La Última Vez
      int x0;
      float ph;
      uint8_t vivo, modo, amp; // Modo: 0 Formación, 1 Picando, 2 Volviendo
    };

    struct GalBala
    {
      int x, y;
      bool on;
    };

    struct GalExp
    {
      int x, y, w, h, ttl;
    };

    struct GalMem
    {
      GalAlien al[GAL_N];
      GalBala bp[GAL_MAXB]; // Las De La Nave
      GalBala be[GAL_MAXE]; // Las De Los Marcianos
      GalExp ex[GAL_MAXX];
      int fx, fdir;
      int nx, nxPintada;
      uint16_t nCol;
      uint8_t estado; // 0 Jugando, 1 Nave Explotando, 2 Game Over, 3 Oleada Limpia
      uint8_t vidas, nivel, vivos, ledPrio;
      bool anim, sucio;
      uint32_t puntos, fr;
      unsigned long finAt, disparoAt, picadoAt, animAt, inmuneHasta, ledOff;
    };
    static GalMem *galM = NULL;
    static uint32_t galRecord = 0;
    static uint32_t galPartidas = 0;
    static const uint16_t GAL_COL[GAL_ROWS] = {TFT_MAGENTA, TFT_ORANGE, TFT_CYAN, TFT_GREEN, TFT_SKYBLUE};

    static void galLed(bool r, bool g, bool b, uint16_t ms, uint8_t prio)
    {
      unsigned long now = millis();
      if (galM->ledOff && !m8axPlazoVencido(now, galM->ledOff) && prio < galM->ledPrio)
        return;
      digitalWrite(LED_PIN, r ? LOW : HIGH);
      digitalWrite(LED_PIN_G, g ? LOW : HIGH);
      digitalWrite(LED_PIN_B, b ? LOW : HIGH);
      // Apagado Programado: Sin Esto El LED Se Quedaba Pegado, Que En El
      // PC Nadie Llama A pongLeds(False) Al Vencer ledOff Como En La Placa.
      g_gameLedOffAtMs = gameLedNowMs() + (ms < 90 ? 90 : ms);
      galM->ledOff = now + ms;
      galM->ledPrio = prio;
    }

    static void galDibujaAlien(int x, int y, uint16_t c, bool f)
    {
      tft.fillRect(x + 2, y, 8, 2, c);
      tft.fillRect(x, y + 2, 12, 3, c);
      tft.fillRect(x + 3, y + 2, 2, 1, TFT_BLACK);
      tft.fillRect(x + 7, y + 2, 2, 1, TFT_BLACK);
      if (f)
      {
        tft.fillRect(x, y + 5, 2, 2, c);
        tft.fillRect(x + 10, y + 5, 2, 2, c);
      }
      else
      {
        tft.fillRect(x + 2, y + 5, 2, 2, c);
        tft.fillRect(x + 8, y + 5, 2, 2, c);
      }
    }

    static void galDibujaNave(int x, uint16_t c)
    {
      tft.fillRect(x + 5, GAL_SHIPY, 3, 2, c);
      tft.fillRect(x + 3, GAL_SHIPY + 2, 7, 2, c);
      tft.fillRect(x, GAL_SHIPY + 4, 13, 4, c);
    }

    static void galStatus()
    {
      char b[64];
      uint32_t rec = (galM->puntos > galRecord) ? galM->puntos : galRecord;
      snprintf(b, sizeof(b), "PTS %06lu   NIV %02u   VIDAS %u   REC %06lu",
               (unsigned long)galM->puntos, galM->nivel, galM->vidas, (unsigned long)rec);
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(1);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextDatum(TC_DATUM);
      tft.setTextPadding(312);
      tft.drawString(b, 160, 160);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    static void galTextoFin()
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(3);
      tft.setTextColor(TFT_RED, TFT_BLACK);
      tft.setTextDatum(MC_DATUM);
      tft.drawString("GAME OVER", 160, 95);
      tft.setTextDatum(TL_DATUM);
      tft.setTextSize(1);
    }

    static void galExplota(int x, int y, int w, int h, int ttl)
    {
      for (int i = 0; i < GAL_MAXX; i++)
        if (!galM->ex[i].ttl)
        {
          galM->ex[i] = {x, y, w, h, ttl};
          return;
        }
    }

    static void galExplosiones()
    {
      for (int i = 0; i < GAL_MAXX; i++)
      {
        GalExp *e = &galM->ex[i];
        if (!e->ttl)
          continue;
        if (--e->ttl == 0)
        {
          tft.fillRect(e->x, e->y, e->w, e->h, TFT_BLACK);
          continue;
        }
        uint16_t c = (e->ttl & 1) ? TFT_YELLOW : TFT_RED;
        tft.fillRect(e->x + e->w / 3, e->y, e->w / 3, e->h, c);
        tft.fillRect(e->x, e->y + e->h / 3, e->w, e->h / 3, c);
      }
    }

    static void galOleada()
    {
      galM->fx = 60;
      galM->fdir = 1;
      for (int i = 0; i < GAL_N; i++)
      {
        int hx = galM->fx + (i % GAL_COLS) * GAL_DX;
        int hy = GAL_FY + (i / GAL_COLS) * GAL_DY;
        galM->al[i] = {hx, hy, hx, hy, 0, 0.0f, 1, 0, 0};
      }
      for (int i = 0; i < GAL_MAXB; i++)
        galM->bp[i].on = false;
      for (int i = 0; i < GAL_MAXE; i++)
        galM->be[i].on = false;
      galM->vivos = GAL_N;
      galM->picadoAt = millis() + 1500;
    }

    static void galNueva()
    {
      memset(galM, 0, sizeof(GalMem));
      galM->vidas = GAL_VIDAS;
      galM->nivel = 1;
      galM->nx = 150;
      galM->nxPintada = 150;
      galM->sucio = true;
      galOleada();
      digitalWrite(LED_PIN, HIGH);
      digitalWrite(LED_PIN_G, HIGH);
      digitalWrite(LED_PIN_B, HIGH);
    }

    static void galPintaTodo()
    {
      tft.fillRect(0, GAL_TOP, 320, 170 - GAL_TOP, TFT_BLACK);
      for (int i = 0; i < GAL_N; i++)
      {
        GalAlien *a = &galM->al[i];
        if (!a->vivo)
          continue;
        galDibujaAlien(a->x, a->y, GAL_COL[i / GAL_COLS], galM->anim);
        a->dx = a->x;
        a->dy = a->y;
      }
      if (galM->estado == 0 || galM->estado == 3)
      {
        galDibujaNave(galM->nx, TFT_WHITE);
        galM->nxPintada = galM->nx;
        galM->nCol = TFT_WHITE;
      }
      galStatus();
      if (galM->estado == 2)
        galTextoFin();
    }

    static void galDisparo()
    {
      for (int i = 0; i < GAL_MAXB; i++)
        if (!galM->bp[i].on)
        {
          galM->bp[i] = {galM->nx + 6, GAL_SHIPY - 6, true};
          galM->disparoAt = millis() + 230;
          galLed(true, false, false, 45, 0);
          return;
        }
    }

    static void galDisparoEnemigo(GalAlien *a)
    {
      for (int i = 0; i < GAL_MAXE; i++)
        if (!galM->be[i].on)
        {
          galM->be[i] = {a->x + 5, a->y + GAL_AH, true};
          return;
        }
    }

    static void galMata(int i, bool puntua)
    {
      GalAlien *a = &galM->al[i];
      tft.fillRect(a->dx, a->dy, GAL_AW, GAL_AH, TFT_BLACK);
      galExplota(a->x, a->y, GAL_AW, GAL_AH, 6);
      a->vivo = 0;
      if (galM->vivos)
        galM->vivos--;
      if (puntua)
      {
        uint32_t pts = 10 * (GAL_ROWS - i / GAL_COLS);
        if (a->modo != 0)
          pts *= 3;
        galM->puntos += pts;
        galM->sucio = true;
        galLed(false, true, false, 110, 1);
      }
    }

    static void galNaveMuere()
    {
      tft.fillRect(galM->nxPintada, GAL_SHIPY, GAL_SW, GAL_SH, TFT_BLACK);
      galExplota(galM->nxPintada - 4, GAL_SHIPY - 3, 21, 14, 16);
      galM->estado = 1;
      galM->finAt = millis();
      if (galM->vidas)
        galM->vidas--;
      galM->sucio = true;
      galLed(true, true, true, 450, 2);
    }

    static void galFin()
    {
      galM->estado = 2;
      galM->finAt = millis();
      if (galM->puntos > galRecord)
        galRecord = galM->puntos;
      galPartidas++;
      galStatus();
      galTextoFin();
    }

    // Aquí Decide La CPU: Esquivar Si Hay Peligro, Y Si No, Apuntar Y Disparar
    static void galIA(unsigned long now)
    {
      int cx = galM->nx + 6;
      int ventana = 46 - galM->nivel * 3;
      if (ventana < 22)
        ventana = 22;
      int yPeor = -1, dPeor = 0;
      for (int i = 0; i < GAL_MAXE; i++)
      {
        GalBala *b = &galM->be[i];
        if (b->on && b->y > GAL_SHIPY - ventana && b->y < GAL_SHIPY + 4 && abs(b->x + 1 - cx) < 14 && b->y > yPeor)
        {
          yPeor = b->y;
          dPeor = b->x + 1 - cx;
        }
      }
      for (int i = 0; i < GAL_N; i++)
      {
        GalAlien *a = &galM->al[i];
        if (a->vivo && a->modo == 1 && a->y > GAL_SHIPY - ventana - 8 && abs(a->x + 6 - cx) < 20 && a->y > yPeor)
        {
          yPeor = a->y;
          dPeor = a->x + 6 - cx;
        }
      }

      int dir = 0, paso = 3;
      if (yPeor >= 0)
      {
        dir = (dPeor > 0) ? -1 : 1;
        if (dPeor == 0)
          dir = (cx > 160) ? -1 : 1;
        if ((galM->nx <= 3 && dir < 0) || (galM->nx >= 320 - GAL_SW - 3 && dir > 0))
          dir = -dir;
        paso = 4;
      }
      else
      {
        int mejor = -1, mejorD = 9999;
        for (int i = 0; i < GAL_N; i++)
        {
          GalAlien *a = &galM->al[i];
          if (!a->vivo)
            continue;
          int d = abs(a->x + 6 - cx);
          if (a->modo == 1 && a->y > 50)
            d -= 400;
          if (d < mejorD)
          {
            mejorD = d;
            mejor = i;
          }
        }
        if (mejor >= 0)
        {
          GalAlien *a = &galM->al[mejor];
          int lead = 0;
          if (a->modo == 0)
            lead = galM->fdir * ((galM->nivel > 3) ? 2 : 1) * ((GAL_SHIPY - a->y) / 6);
          int d = a->x + 6 + lead - cx;
          if (abs(d) > 3)
            dir = (d > 0) ? 1 : -1;
          if (abs(d) <= 5 && m8axPlazoVencido(now, galM->disparoAt))
            galDisparo();
        }
      }
      galM->nx += dir * paso;
      if (galM->nx < 2)
        galM->nx = 2;
      if (galM->nx > 320 - GAL_SW - 2)
        galM->nx = 320 - GAL_SW - 2;
    }

    static void galFrame(unsigned long now)
    {
      galM->fr++;

      if (galM->estado == 2)
      {
        if (now - galM->finAt >= GAL_FIN_MS)
        {
          galNueva();
          galPintaTodo();
        }
        return;
      }
      if (galM->estado == 1 && now - galM->finAt >= 1200)
      {
        if (galM->vidas > 0)
        {
          galM->estado = 0;
          galM->nx = 150;
          galM->nxPintada = 150;
          galM->nCol = 0;
          galM->inmuneHasta = now + 1500;
        }
        else
        {
          galFin();
          return;
        }
      }
      if (galM->estado == 3 && now - galM->finAt >= 1200)
      {
        galM->nivel++;
        galOleada();
        galM->estado = 0;
        galM->sucio = true;
        galPintaTodo();
      }

      bool cambio = false;
      if (now - galM->animAt >= 350)
      {
        galM->anim = !galM->anim;
        galM->animAt = now;
        cambio = true;
      }

      int paso = (galM->nivel > 3) ? 2 : 1;
      galM->fx += galM->fdir * paso;
      if (galM->fx >= GAL_FXMAX)
      {
        galM->fx = GAL_FXMAX;
        galM->fdir = -1;
      }
      else if (galM->fx <= GAL_FXMIN)
      {
        galM->fx = GAL_FXMIN;
        galM->fdir = 1;
      }

      int cx = galM->nx + 6;
      bool vulnerable = (galM->estado == 0 && m8axPlazoVencido(now, galM->inmuneHasta));

      for (int i = 0; i < GAL_N; i++)
      {
        GalAlien *a = &galM->al[i];
        if (!a->vivo)
          continue;
        int hx = galM->fx + (i % GAL_COLS) * GAL_DX;
        int hy = GAL_FY + (i / GAL_COLS) * GAL_DY;
        if (a->modo == 0)
        {
          a->x = hx;
          a->y = hy;
        }
        else if (a->modo == 1)
        {
          a->y += (galM->nivel > 2) ? 3 : 2;
          a->ph += 0.11f;
          if (galM->nivel > 1 && (galM->fr & 1))
            a->x0 += (cx > a->x0 + 6) ? 1 : -1;
          int xx = a->x0 + (int)(a->amp * sinf(a->ph));
          if (xx < 0)
            xx = 0;
          if (xx > 308)
            xx = 308;
          a->x = xx;
          if (a->y > 98 && a->y < GAL_SHIPY - 24 && (int)(esp_random() % 1000) < 7 + galM->nivel * 2)
            galDisparoEnemigo(a);
          if (a->y >= GAL_SHIPY + 2)
          {
            a->modo = 2;
            a->x = hx;
            a->y = GAL_TOP;
          }
        }
        else
        {
          a->x = hx;
          a->y += 2;
          if (a->y >= hy)
          {
            a->y = hy;
            a->modo = 0;
          }
        }
        if (a->modo == 1 && vulnerable && a->x + GAL_AW > galM->nx && a->x < galM->nx + GAL_SW && a->y + GAL_AH > GAL_SHIPY)
        {
          galMata(i, false);
          galNaveMuere();
          vulnerable = false;
          continue;
        }
        if (cambio || a->x != a->dx || a->y != a->dy)
        {
          tft.fillRect(a->dx, a->dy, GAL_AW, GAL_AH, TFT_BLACK);
          galDibujaAlien(a->x, a->y, GAL_COL[i / GAL_COLS], galM->anim);
          a->dx = a->x;
          a->dy = a->y;
        }
      }

      if (galM->estado != 3 && m8axPlazoVencido(now, galM->picadoAt))
      {
        int picando = 0;
        for (int i = 0; i < GAL_N; i++)
          if (galM->al[i].vivo && galM->al[i].modo == 1)
            picando++;
        int maxPicando = 1 + galM->nivel / 2;
        if (maxPicando > 4)
          maxPicando = 4;
        if (picando < maxPicando)
        {
          for (int t = 0; t < 10; t++)
          {
            GalAlien *a = &galM->al[esp_random() % GAL_N];
            if (a->vivo && a->modo == 0)
            {
              a->modo = 1;
              a->x0 = a->x;
              a->ph = 0.0f;
              a->amp = 18 + esp_random() % 24;
              break;
            }
          }
        }
        int base = 1700 - galM->nivel * 170;
        if (base < 450)
          base = 450;
        galM->picadoAt = now + base + esp_random() % 500;
      }

      if (galM->estado == 0 || galM->estado == 3)
      {
        if (galM->estado == 0)
          galIA(now);
        uint16_t col = (!m8axPlazoVencido(now, galM->inmuneHasta)) ? TFT_CYAN : TFT_WHITE;
        if (galM->nx != galM->nxPintada || col != galM->nCol)
        {
          tft.fillRect(galM->nxPintada, GAL_SHIPY, GAL_SW, GAL_SH, TFT_BLACK);
          galDibujaNave(galM->nx, col);
          galM->nxPintada = galM->nx;
          galM->nCol = col;
        }
      }

      for (int i = 0; i < GAL_MAXB; i++)
      {
        GalBala *b = &galM->bp[i];
        if (!b->on)
          continue;
        tft.fillRect(b->x, b->y, 2, 6, TFT_BLACK);
        b->y -= 6;
        if (b->y < GAL_TOP)
        {
          b->on = false;
          continue;
        }
        for (int j = 0; j < GAL_N; j++)
        {
          GalAlien *a = &galM->al[j];
          if (a->vivo && b->x + 1 >= a->x && b->x <= a->x + GAL_AW - 1 && b->y <= a->y + GAL_AH - 1 && b->y + 5 >= a->y)
          {
            galMata(j, true);
            b->on = false;
            break;
          }
        }
        if (b->on)
          tft.fillRect(b->x, b->y, 2, 6, TFT_YELLOW);
      }

      for (int i = 0; i < GAL_MAXE; i++)
      {
        GalBala *b = &galM->be[i];
        if (!b->on)
          continue;
        tft.fillRect(b->x, b->y, 2, 5, TFT_BLACK);
        b->y += (galM->nivel > 3) ? 4 : 3;
        if (b->y > GAL_SHIPY + GAL_SH)
        {
          b->on = false;
          continue;
        }
        if (vulnerable && b->x + 1 >= galM->nx && b->x <= galM->nx + GAL_SW - 1 && b->y + 4 >= GAL_SHIPY)
        {
          b->on = false;
          galNaveMuere();
          vulnerable = false;
          continue;
        }
        tft.fillRect(b->x, b->y, 2, 5, TFT_RED);
      }

      galExplosiones();

      if (galM->vivos == 0 && galM->estado == 0)
      {
        galM->estado = 3;
        galM->finAt = now;
      }
      if (galM->sucio)
      {
        galStatus();
        galM->sucio = false;
      }
    }

// ===== 25 NEMESIS: Mi Motor, L23134-24667 =====
#define NEM_W 320
#define NEM_H 112
#define NEM_Y0 28 // El HUD De Arriba Ocupa Hasta La 26
#define NEM_FRAME_MS 30
#define NEM_SLICE_MS 5000
#define NEM_FIN_MS 3500
#define NEM_VIDAS 10
#define NEM_MAXE 18
#define NEM_MAXEB 16
#define NEM_MAXPB 28
#define NEM_MAXX 14
#define NEM_MAXC 3
#define NEM_NST 40
#define NEM_HIST 40
#define NEM_ESC 2        // Pixeles Que Avanza El Scroll Por Fotograma
#define NEM_FASE_PX 2600 // Distancia Hasta El Jefe
#define NEM_BW 46
#define NEM_BH 36
#define NEM_BOSS_HP 50
#define NEM_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

#define NEM_T_FAN 1
#define NEM_T_GARUN 2
#define NEM_T_RUGAL 3
#define NEM_T_DUCKER 4

    // 0 Negro | 1-2 Estrellas | 3 Blanco | 4 Gris Nave | 5 Cian | 6 Azul | 7 Rojo | 8 Naranja | 9 Amarillo | 10 Verde
    // 11-13 Terreno ( Cambia Por Fase ) | 14 Magenta | 15 Rojo Oscuro
    static const uint16_t NEM_PAL0[16] = {
        NEM_RGB(0, 0, 0), NEM_RGB(30, 34, 80), NEM_RGB(110, 120, 190), NEM_RGB(255, 255, 255),
        NEM_RGB(185, 195, 225), NEM_RGB(60, 230, 255), NEM_RGB(40, 100, 255), NEM_RGB(255, 50, 40),
        NEM_RGB(255, 150, 30), NEM_RGB(255, 240, 80), NEM_RGB(60, 255, 100), NEM_RGB(90, 50, 30),
        NEM_RGB(150, 90, 40), NEM_RGB(215, 150, 70), NEM_RGB(230, 60, 220), NEM_RGB(130, 20, 20)};

    static const uint16_t NEM_TER[4][3] = {
        {NEM_RGB(90, 50, 30), NEM_RGB(150, 90, 40), NEM_RGB(215, 150, 70)},
        {NEM_RGB(20, 60, 90), NEM_RGB(40, 110, 150), NEM_RGB(110, 200, 230)},
        {NEM_RGB(60, 20, 70), NEM_RGB(120, 40, 130), NEM_RGB(210, 110, 220)},
        {NEM_RGB(20, 70, 30), NEM_RGB(50, 130, 60), NEM_RGB(140, 230, 110)}};

    // Sprites: Cada Caracter Es Un Color De La Paleta ( 0-9, A-F ), El Punto Es Transparente
    static const char *const NEM_SP_VIC[7] = {
        "..77............",
        "..4777..........",
        "...444444444....",
        "8644444455533339",
        "...444444444....",
        "..4777..........",
        "..77............"};
    static const char *const NEM_SP_OPC[5] = {
        ".999.",
        "98889",
        "98389",
        "98889",
        ".999."};
    static const char *const NEM_SP_CAP[7] = {
        ".88888.",
        "8899988",
        "8999998",
        "8999998",
        "8999998",
        "8899988",
        ".88888."};
    static const char *const NEM_SP_FAN[7] = {
        "..66666..",
        ".6655566.",
        "665555566",
        "655333556",
        "665555566",
        ".6655566.",
        "..66666.."};
    static const char *const NEM_SP_FAN2[7] = {
        "..66666..",
        ".6633366.",
        "663555366",
        "655555556",
        "663555366",
        ".6633366.",
        "..66666.."};
    static const char *const NEM_SP_GAR[5] = {
        "7.......7",
        ".77...77.",
        "..77777..",
        "...797...",
        "....7...."};
    static const char *const NEM_SP_RUG[5] = {
        "....e....",
        "..eeeee..",
        "eeeee9eee",
        "..eeeee..",
        "....e...."};
    static const char *const NEM_SP_DUC[5] = {
        "...4...",
        "..444..",
        ".44744.",
        "4444444",
        "3.....3"};

    struct NemEn
    {
      int16_t x, y, yb;
      uint16_t t, ret;
      uint8_t tipo, hp, cap, flip;
    };

    struct NemBala
    {
      float x, y, vx, vy;
      bool on;
    };

    // Tipo: 0 Normal, 1 Diagonal ( DOUBLE ), 2 Laser, 3 Misil Cayendo, 4 Misil Pegado Al Suelo
    struct NemPb
    {
      int16_t x, y;
      int8_t vx, vy;
      uint8_t tipo;
      bool on;
    };

    struct NemExp
    {
      int16_t x, y;
      uint8_t t, tmax, r, on;
    };

    struct NemEst
    {
      int16_t x;
      uint8_t y, capa;
    };

    struct NemCap
    {
      float x, y;
      bool on;
    };

    struct NemJefe
    {
      bool on;
      int16_t x, y, hp, fin;
      uint16_t t;
      uint8_t abierto;
    };

    struct NemMem
    {
      uint8_t fb[NEM_W * NEM_H / 2];
      uint16_t linea[NEM_W];
      uint16_t pal[16];
      uint8_t techo[NEM_W], suelo[NEM_W];
      NemEn en[NEM_MAXE];
      NemBala eb[NEM_MAXEB];
      NemPb pb[NEM_MAXPB];
      NemExp ex[NEM_MAXX];
      NemEst es[NEM_NST];
      NemCap ca[NEM_MAXC];
      NemJefe jf;
      int16_t hx[NEM_HIST], hy[NEM_HIST];
      float sx, sy;
      int32_t dist, proxOla, mundo;
      int16_t tRest, tgT, tgS, curT, curS;
      uint16_t inmune, muerteT, cad, cadMis, retardoAct;
      uint8_t hi, estado, vidas, fase, vel, miss, doble, laser, opciones, escudo, meterPos, ola;
      bool sucio, sucioMeter;
      uint32_t puntos, fr, ledOff;
      uint8_t ledPrio;
      unsigned long finAt;
      char tTxt[64];
    };
    static NemMem *nemM = NULL;
    static uint32_t nemRecord = 0;
    static uint32_t nemPartidas = 0;

    // La Dificultad Deja De Subir A Partir De La Fase 10
    static inline int nemDif() { return (nemM->fase > 10) ? 10 : nemM->fase; }

    static inline int nemRnd(int n) { return (int)(esp_random() % (uint32_t)n); }

    static inline void nemPx(int x, int y, uint8_t c)
    {
      if ((unsigned)x >= (unsigned)NEM_W || (unsigned)y >= (unsigned)NEM_H)
        return;
      uint8_t *p = &nemM->fb[y * (NEM_W / 2) + (x >> 1)];
      if (x & 1)
        *p = (uint8_t)((*p & 0x0F) | (c << 4));
      else
        *p = (uint8_t)((*p & 0xF0) | c);
    }

    static void nemRect(int x, int y, int w, int h, uint8_t c)
    {
      for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
          nemPx(x + i, y + j, c);
    }

    static void nemDisco(int cx, int cy, int r, uint8_t c)
    {
      for (int dy = -r; dy <= r; dy++)
      {
        int dx = (int)sqrtf((float)(r * r - dy * dy) + 0.5f);
        for (int i = -dx; i <= dx; i++)
          nemPx(cx + i, cy + dy, c);
      }
    }

    static void nemSpr(const char *const *sp, int w, int h, int x, int y, bool flipY)
    {
      for (int r = 0; r < h; r++)
      {
        const char *fila = sp[flipY ? h - 1 - r : r];
        for (int i = 0; i < w; i++)
        {
          char ch = fila[i];
          if (ch == '.')
            continue;
          nemPx(x + i, y + r, (uint8_t)((ch <= '9') ? (ch - '0') : (ch - 'a' + 10)));
        }
      }
    }

    static inline bool nemSolapa(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
    {
      return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
    }

    static void nemLed(bool r, bool g, bool b, uint16_t ms, uint8_t prio)
    {
      unsigned long now = millis();
      if (nemM->ledOff && !m8axPlazoVencido(now, nemM->ledOff) && prio < nemM->ledPrio)
        return;
      digitalWrite(LED_PIN, r ? LOW : HIGH);
      digitalWrite(LED_PIN_G, g ? LOW : HIGH);
      digitalWrite(LED_PIN_B, b ? LOW : HIGH);
      g_gameLedOffAtMs = gameLedNowMs() + (ms < 90 ? 90 : ms); // Que No Se Quede Pegado
      nemM->ledOff = now + ms;
      nemM->ledPrio = prio;
    }

    static void nemPaleta()
    {
      NemMem &m = *nemM;
      memcpy(m.pal, NEM_PAL0, sizeof(m.pal));
      int t = (m.fase > 0 ? m.fase - 1 : 0) & 3;
      m.pal[11] = NEM_TER[t][0];
      m.pal[12] = NEM_TER[t][1];
      m.pal[13] = NEM_TER[t][2];
    }

    // ---------------------------------------------------------------- Terreno
    static void nemColumna(int x)
    {
      NemMem &m = *nemM;
      if (m.tRest <= 0)
      {
        m.tRest = 30 + nemRnd(60);
        int modo = (m.jf.on || m.dist > NEM_FASE_PX - 220) ? 0 : nemRnd(5);
        int ext = 16 + nemDif() * 2;
        if (ext > 28)
          ext = 28;
        switch (modo)
        {
        case 1: // Montañas
          m.tgS = 16 + nemRnd(ext);
          m.tgT = 2 + nemRnd(6);
          break;
        case 2: // Estalactitas
          m.tgT = 16 + nemRnd(ext);
          m.tgS = 2 + nemRnd(6);
          break;
        case 3: // Tunel
          m.tgT = 18 + nemRnd(12);
          m.tgS = 18 + nemRnd(12);
          break;
        default: // Abierto
          m.tgT = 2 + nemRnd(8);
          m.tgS = 2 + nemRnd(8);
          break;
        }
      }
      m.tRest--;
      if (m.curT < m.tgT)
        m.curT++;
      else if (m.curT > m.tgT)
        m.curT--;
      if (m.curS < m.tgS)
        m.curS++;
      else if (m.curS > m.tgS)
        m.curS--;
      m.techo[x] = (uint8_t)m.curT;
      m.suelo[x] = (uint8_t)m.curS;
    }

    static void nemScroll()
    {
      NemMem &m = *nemM;
      memmove(m.techo, m.techo + NEM_ESC, NEM_W - NEM_ESC);
      memmove(m.suelo, m.suelo + NEM_ESC, NEM_W - NEM_ESC);
      for (int i = 0; i < NEM_ESC; i++)
        nemColumna(NEM_W - NEM_ESC + i);
      m.dist += NEM_ESC;
      m.mundo += NEM_ESC;
    }

    // ---------------------------------------------------------------- Explosiones Y Disparos
    static void nemExplota(int x, int y, int r)
    {
      NemMem &m = *nemM;
      for (int i = 0; i < NEM_MAXX; i++)
        if (!m.ex[i].on)
        {
          m.ex[i].x = (int16_t)x;
          m.ex[i].y = (int16_t)y;
          m.ex[i].t = 0;
          m.ex[i].tmax = (uint8_t)(6 + r / 2);
          m.ex[i].r = (uint8_t)r;
          m.ex[i].on = 1;
          return;
        }
    }

    static void nemPb(int x, int y, int vx, int vy, uint8_t tipo)
    {
      NemMem &m = *nemM;
      for (int i = 0; i < NEM_MAXPB; i++)
        if (!m.pb[i].on)
        {
          m.pb[i].x = (int16_t)x;
          m.pb[i].y = (int16_t)y;
          m.pb[i].vx = (int8_t)vx;
          m.pb[i].vy = (int8_t)vy;
          m.pb[i].tipo = tipo;
          m.pb[i].on = true;
          return;
        }
    }

    // Disparo Desde La Nave O Desde Una Opcion
    static void nemDispara(int x, int y)
    {
      NemMem &m = *nemM;
      if (m.laser)
        nemPb(x + 15, y + 3, 9, 0, 2);
      else
        nemPb(x + 15, y + 3, 6, 0, 0);
      if (m.doble)
        nemPb(x + 9, y + 1, 5, -3, 1);
    }

    static void nemDisparoEn(float x, float y)
    {
      NemMem &m = *nemM;
      if (m.estado != 0)
        return;
      float dx = (m.sx + 8.0f) - x, dy = (m.sy + 3.0f) - y;
      float len = sqrtf(dx * dx + dy * dy);
      if (len < 1.0f || dx > -20.0f)
        return;
      float v = 1.5f + nemDif() * 0.2f;
      if (v > 3.0f)
        v = 3.0f;
      for (int i = 0; i < NEM_MAXEB; i++)
        if (!m.eb[i].on)
        {
          m.eb[i].x = x;
          m.eb[i].y = y;
          m.eb[i].vx = dx / len * v;
          m.eb[i].vy = dy / len * v;
          m.eb[i].on = true;
          return;
        }
    }

    static void nemCapsula(float x, float y)
    {
      NemMem &m = *nemM;
      for (int i = 0; i < NEM_MAXC; i++)
        if (!m.ca[i].on)
        {
          m.ca[i].x = x;
          m.ca[i].y = y;
          m.ca[i].on = true;
          return;
        }
    }

    // ---------------------------------------------------------------- Enemigos
    static NemEn *nemNuevoEn(uint8_t tipo, int x, int y, int ret)
    {
      NemMem &m = *nemM;
      for (int i = 0; i < NEM_MAXE; i++)
        if (m.en[i].hp == 0)
        {
          NemEn &e = m.en[i];
          e.x = (int16_t)x;
          e.y = (int16_t)y;
          e.yb = (int16_t)y;
          e.t = 0;
          e.ret = (uint16_t)ret;
          e.tipo = tipo;
          e.hp = (tipo == NEM_T_DUCKER) ? 2 : 1;
          e.cap = 0;
          e.flip = 0;
          return &e;
        }
      return NULL;
    }

    // El Cañon Se Pone Sobre El Terreno Que Hay Justo Al Entrar En Pantalla
    static void nemColocaDucker(NemEn &e)
    {
      NemMem &m = *nemM;
      int x0 = NEM_W - 8;
      int maxS = 0, maxT = 0;
      for (int i = 0; i < 7; i++)
      {
        if (m.suelo[x0 + i] > maxS)
          maxS = m.suelo[x0 + i];
        if (m.techo[x0 + i] > maxT)
          maxT = m.techo[x0 + i];
      }
      e.x = (int16_t)x0;
      if (maxS >= maxT)
      {
        e.flip = 0;
        e.y = (int16_t)(NEM_H - maxS - 5);
      }
      else
      {
        e.flip = 1;
        e.y = (int16_t)maxT;
      }
    }

    static void nemOla()
    {
      NemMem &m = *nemM;
      int tipo = m.ola % 6;
      m.ola++;
      switch (tipo)
      {
      case 0:
      case 3:
      {
        int yb = 34 + nemRnd(NEM_H - 70);
        for (int i = 0; i < 6; i++)
        {
          NemEn *e = nemNuevoEn(NEM_T_FAN, NEM_W + 6, yb, i * 9);
          if (e && i == 5)
            e->cap = 1;
        }
        break;
      }
      case 1:
      {
        int yb = 36 + nemRnd(NEM_H - 72);
        for (int i = 0; i < 5; i++)
        {
          NemEn *e = nemNuevoEn(NEM_T_GARUN, NEM_W + 6, yb, i * 7);
          if (e && i == 4)
            e->cap = 1;
        }
        break;
      }
      case 2:
        for (int i = 0; i < 3; i++)
          nemNuevoEn(NEM_T_RUGAL, NEM_W + 6, 12 + nemRnd(NEM_H - 30), i * 16);
        break;
      case 4:
      {
        NemEn *a = nemNuevoEn(NEM_T_DUCKER, NEM_W - 8, 0, 1);
        NemEn *b = nemNuevoEn(NEM_T_DUCKER, NEM_W - 8, 0, 40);
        if (b)
          b->cap = 1;
        (void)a;
        break;
      }
      default:
      {
        int yb = 34 + nemRnd(NEM_H - 70);
        for (int i = 0; i < 4; i++)
        {
          NemEn *e = nemNuevoEn(NEM_T_FAN, NEM_W + 6, yb, i * 9);
          if (e && i == 3)
            e->cap = 1;
        }
        nemNuevoEn(NEM_T_RUGAL, NEM_W + 6, 12 + nemRnd(NEM_H - 30), 20);
        nemNuevoEn(NEM_T_RUGAL, NEM_W + 6, 12 + nemRnd(NEM_H - 30), 40);
        break;
      }
      }
    }

    static void nemMataEn(NemEn &e)
    {
      NemMem &m = *nemM;
      static const uint16_t pts[5] = {0, 100, 150, 200, 200};
      e.hp = 0;
      m.puntos += pts[e.tipo] * m.fase;
      m.sucio = true;
      nemExplota(e.x + 4, e.y + 3, 7);
      nemLed(false, true, false, 70, 1);
      if (e.cap)
        nemCapsula(e.x, e.y);
    }

    static void nemEnemigos()
    {
      NemMem &m = *nemM;
      for (int i = 0; i < NEM_MAXE; i++)
      {
        NemEn &e = m.en[i];
        if (!e.hp)
          continue;
        if (e.ret)
        {
          e.ret--;
          if (e.ret == 0 && e.tipo == NEM_T_DUCKER)
            nemColocaDucker(e);
          continue;
        }
        e.t++;
        switch (e.tipo)
        {
        case NEM_T_FAN:
          e.x -= 2;
          e.y = (int16_t)(e.yb + (int)(sinf(e.t * 0.11f) * 22.0f));
          break;
        case NEM_T_GARUN:
          e.x -= 3;
          e.y = (int16_t)(e.yb + (int)(sinf(e.t * 0.18f) * 26.0f));
          if (nemRnd(100 - nemDif() * 6) == 0)
            nemDisparoEn(e.x + 4, e.y + 2);
          break;
        case NEM_T_RUGAL:
          e.x -= 4;
          if (m.estado == 0 && e.x > m.sx + 40)
          {
            int dy = (int)(m.sy + 3.0f) - (e.y + 2);
            e.y += (dy > 0) - (dy < 0);
          }
          break;
        default: // Cañon
          e.x -= NEM_ESC;
          if (e.x > m.sx + 40 && e.x < NEM_W - 10 && nemRnd(80 - nemDif() * 6) == 0)
            nemDisparoEn(e.x + 3, e.y + (e.flip ? 4 : 0));
          break;
        }
        if (e.x < -14)
          e.hp = 0;
      }
    }

    // ---------------------------------------------------------------- Jefe
    static void nemJefeEntra()
    {
      NemMem &m = *nemM;
      m.jf.on = true;
      m.jf.x = NEM_W + 4;
      m.jf.y = (NEM_H - NEM_BH) / 2;
      m.jf.hp = (int16_t)(NEM_BOSS_HP + nemDif() * 10);
      m.jf.t = 0;
      m.jf.abierto = 0;
      m.jf.fin = 0;
    }

    static void nemJefeMuere()
    {
      NemMem &m = *nemM;
      m.jf.fin = 80;
      m.puntos += 3000UL * m.fase;
      m.sucio = true;
      for (int i = 0; i < NEM_MAXEB; i++)
        m.eb[i].on = false;
      nemLed(true, true, true, 500, 2);
    }

    static void nemJefe()
    {
      NemMem &m = *nemM;
      NemJefe &j = m.jf;
      if (!j.on)
        return;
      if (j.fin > 0)
      {
        j.fin--;
        if ((j.fin & 3) == 0)
          nemExplota(j.x + nemRnd(NEM_BW), j.y + nemRnd(NEM_BH), 8 + nemRnd(8));
        if (j.fin == 0)
        {
          j.on = false;
          m.fase++;
          if (m.fase > 99)
            m.fase = 99;
          m.dist = 0;
          m.proxOla = 160;
          nemPaleta();
          nemCapsula(j.x + 10, j.y + 4);
          nemCapsula(j.x + 10, j.y + 24);
          m.sucio = true;
        }
        return;
      }
      j.t++;
      if (j.x > 232)
      {
        j.x -= 2;
        return;
      }
      j.y = (int16_t)((NEM_H - NEM_BH) / 2 + (int)(sinf(j.t * 0.045f) * 30.0f));
      j.abierto = (j.t % 100) < 55;
      if (j.t % 45 == 0 && m.estado == 0)
      {
        float ox = (float)j.x, oy = (float)(j.y + NEM_BH / 2);
        float ang = atan2f((m.sy + 3.0f) - oy, (m.sx + 8.0f) - ox);
        float v = 1.7f + nemDif() * 0.2f;
        if (v > 3.0f)
          v = 3.0f;
        int n = (m.fase >= 3) ? 5 : 3;
        for (int k = 0; k < n; k++)
        {
          float a = ang + (k - n / 2) * 0.3f;
          for (int i = 0; i < NEM_MAXEB; i++)
            if (!m.eb[i].on)
            {
              m.eb[i].x = ox;
              m.eb[i].y = oy;
              m.eb[i].vx = cosf(a) * v;
              m.eb[i].vy = sinf(a) * v;
              m.eb[i].on = true;
              break;
            }
        }
      }
    }

    // ---------------------------------------------------------------- Nave
    static void nemNaveMuere()
    {
      NemMem &m = *nemM;
      nemExplota((int)m.sx + 8, (int)m.sy + 3, 14);
      nemExplota((int)m.sx + 2, (int)m.sy + 2, 9);
      nemExplota((int)m.sx + 14, (int)m.sy + 4, 9);
      m.estado = 1;
      m.muerteT = 0;
      if (m.vidas)
        m.vidas--;
      m.vel = m.miss = m.doble = m.laser = m.opciones = m.escudo = m.meterPos = 0;
      m.sucio = true;
      m.sucioMeter = true;
      nemLed(true, true, true, 450, 2);
    }

    // Que Casilla Le Interesa A La CPU Ahora Mismo, En Este Orden: SPEED, LASER, OPTION, MISSL, OPTION, DOUBL, SPEED, OPTION, ?
    static int nemObjetivoPower()
    {
      NemMem &m = *nemM;
      if (m.vel < 1)
        return 0;
      if (!m.laser)
        return 3;
      if (m.opciones < 1)
        return 4;
      if (!m.miss)
        return 1;
      if (m.opciones < 2)
        return 4;
      if (!m.doble)
        return 2;
      if (m.vel < 3)
        return 0;
      if (m.opciones < 3)
        return 4;
      if (!m.escudo)
        return 5;
      return -1;
    }

    static void nemActivaPower()
    {
      NemMem &m = *nemM;
      if (m.meterPos == 0)
        return;
      if (m.retardoAct)
      {
        m.retardoAct--;
        return;
      }
      int s = m.meterPos - 1;
      if (s != nemObjetivoPower())
        return;
      switch (s)
      {
      case 0:
        m.vel++;
        break;
      case 1:
        m.miss = 1;
        break;
      case 2:
        m.doble = 1;
        break;
      case 3:
        m.laser = 1;
        break;
      case 4:
        m.opciones++;
        break;
      default:
        m.escudo = 6;
        break;
      }
      m.meterPos = 0;
      m.sucioMeter = true;
    }

    // Un Peligro Previsto: Dentro De T Fotogramas Habra Algo A La Altura Y, A Menos De Thr Pixeles De La Nave
    struct NemPeligro
    {
      float t, y, thr;
    };

    // Donde Estara Un Enemigo Dentro De Dt Fotogramas
    static float nemEnY(const NemEn &e, float dt)
    {
      switch (e.tipo)
      {
      case NEM_T_FAN:
        return e.yb + sinf((e.t + dt) * 0.11f) * 22.0f + 3.0f;
      case NEM_T_GARUN:
        return e.yb + sinf((e.t + dt) * 0.18f) * 26.0f + 2.0f;
      case NEM_T_RUGAL:
      {
        float d = (nemM->sy + 3.0f) - (e.y + 2.0f);
        if (d > dt)
          d = dt;
        if (d < -dt)
          d = -dt;
        return e.y + 2.0f + d;
      }
      default:
        return e.y + 2.5f;
      }
    }

    // Lista De Peligros Vistos Desde Una Nave Puesta En La Columna Sxc: Cada Bala O Enemigo Se Mira Cuando Entra,
    // A Mitad De Camino Y Cuando Sale De La Nave
    static int nemPeligros(float sxc, NemPeligro *pel)
    {
      NemMem &m = *nemM;
      int np = 0;
      for (int i = 0; i < NEM_MAXEB; i++)
      {
        NemBala &b = m.eb[i];
        if (!b.on || b.vx > -0.1f)
          continue;
        float tIn = (b.x - (sxc + 13.0f)) / -b.vx;
        float tOut = (b.x - (sxc + 3.0f)) / -b.vx;
        if (tOut < 0.0f || tIn > 45.0f)
          continue;
        if (tIn < 0.0f)
          tIn = 0.0f;
        float tm = (tIn + tOut) * 0.5f;
        pel[np++] = {tIn, b.y + b.vy * tIn, 8.0f};
        pel[np++] = {tm, b.y + b.vy * tm, 8.0f};
        pel[np++] = {tOut, b.y + b.vy * tOut, 8.0f};
      }
      for (int i = 0; i < NEM_MAXE; i++)
      {
        NemEn &e = m.en[i];
        if (!e.hp || e.ret)
          continue;
        float sp = (e.tipo == NEM_T_GARUN) ? 3.0f : (e.tipo == NEM_T_RUGAL ? 4.0f : 2.0f);
        float tIn = (e.x - (sxc + 13.0f)) / sp;
        float tOut = (e.x + 9.0f - (sxc + 3.0f)) / sp;
        if (tOut < 0.0f || tIn > 45.0f)
          continue;
        if (tIn < 0.0f)
          tIn = 0.0f;
        float tm = (tIn + tOut) * 0.5f;
        float thr = (e.tipo == NEM_T_FAN) ? 9.5f : 8.5f;
        pel[np++] = {tIn, nemEnY(e, tIn), thr};
        pel[np++] = {tm, nemEnY(e, tm), thr};
        pel[np++] = {tOut, nemEnY(e, tOut), thr};
      }
      return np;
    }

    // Aqui Decide La CPU: Elige La Altura Mas Segura Y Que Mejor Apunta, Y Se Mueve Hacia Ella.
    // Los Peligros Se Miran En El Momento En Que Llegarian A La Nave, Con La Nave Ya Movida Hacia Esa Altura.
    static void nemIA()
    {
      NemMem &m = *nemM;
      int vel = 2 + m.vel;
      int sxi = (int)m.sx, syi = (int)m.sy;
      int tx = 18, ty = NEM_H / 2;

      int cap = -1;
      float cd = 1e9f;
      for (int c = 0; c < NEM_MAXC; c++)
        if (m.ca[c].on && m.ca[c].x > sxi - 4 && m.ca[c].x < 250 && m.ca[c].x < cd)
        {
          cd = m.ca[c].x;
          cap = c;
        }
      if (cap >= 0)
      {
        tx = (int)m.ca[cap].x - 6;
        if (tx > 170)
          tx = 170;
        ty = (int)m.ca[cap].y + 3;
      }
      else if (m.jf.on && m.jf.fin == 0)
      {
        // El Jefe Sube Y Baja: Se Apunta A Donde Estara Cuando Llegue La Bala
        float vuelo = (m.jf.x - m.sx) / 6.0f;
        ty = (NEM_H - NEM_BH) / 2 + (int)(sinf((m.jf.t + vuelo) * 0.045f) * 30.0f) + NEM_BH / 2;
        tx = 100;
      }
      else
      {
        int best = -1, bd = 9999;
        for (int i = 0; i < NEM_MAXE; i++)
        {
          NemEn &e = m.en[i];
          if (e.hp && !e.ret && e.x > sxi + 14 && e.x < NEM_W)
          {
            int d = e.x - sxi - (e.cap ? 70 : 0);
            if (d < bd)
            {
              bd = d;
              best = i;
            }
          }
        }
        if (best >= 0)
          ty = (int)nemEnY(m.en[best], (m.en[best].x - sxi) / 8.0f);
      }

      NemPeligro pel[NEM_MAXEB * 3 + NEM_MAXE * 3];
      int mejorY = syi, mejorX = sxi;
      long mejorC = 2000000000L;
      int tope = (m.jf.on ? m.jf.x - 40 : 190);
      if (tope > 190)
        tope = 190;
      // Tres Columnas Posibles: La Actual, Un Paso Atras Y Un Paso Adelante ( Retroceder Da Tiempo Para Esquivar )
      for (int k = 0; k < 2; k++)
      {
        int cx = sxi + (k == 1 ? -14 : 0);
        if (cx < 4 || cx > tope)
          continue;
        int np = nemPeligros((float)cx, pel);
        for (int cy = 2; cy <= NEM_H - 9; cy += 3)
        {
          long c = 0;
          // Terreno: Lo De Justo Debajo Y Lo Que Viene
          for (int col = cx; col < cx + 46 && col < NEM_W; col += 3)
            if (cy < m.techo[col] + 3 || cy + 7 > NEM_H - m.suelo[col] - 3)
              c += 6000 - (col - cx) * 40;
          int dyc = cy - syi;
          for (int j = 0; j < np; j++)
          {
            int mov = vel * (int)pel[j].t;
            int ye = syi + (dyc > mov ? mov : (dyc < -mov ? -mov : dyc));
            float d = fabsf(pel[j].y - (ye + 3.5f));
            if (d < pel[j].thr)
              c += (long)((pel[j].thr - d) * 90.0f) + (long)((45.0f - pel[j].t) * 8.0f);
          }
          c += (long)abs(cy + 3 - ty) * 4;
          c += abs(cy - syi);
          c += (long)abs(cx - tx) * 2 + (k ? 6 : 0);
          if (c < mejorC)
          {
            mejorC = c;
            mejorY = cy;
            mejorX = cx;
          }
        }
      }
      int dy = mejorY - syi;
      if (dy > vel)
        dy = vel;
      if (dy < -vel)
        dy = -vel;
      m.sy += dy;
      int dx = mejorX - sxi;
      if (dx > vel)
        dx = vel;
      if (dx < -vel)
        dx = -vel;
      m.sx += dx;
      if (m.sx < 4)
        m.sx = 4;
      if (m.sx > 190)
        m.sx = 190;
      if (m.jf.on && m.sx > m.jf.x - 40)
        m.sx = (float)(m.jf.x - 40);
    }

    static void nemOpcion(int i, int &ox, int &oy)
    {
      NemMem &m = *nemM;
      int idx = (m.hi + NEM_HIST - (i + 1) * 7) % NEM_HIST;
      ox = m.hx[idx];
      oy = m.hy[idx];
    }

    static void nemNueva()
    {
      NemMem &m = *nemM;
      memset(&m, 0, sizeof(NemMem));
      m.vidas = NEM_VIDAS;
      m.fase = 1;
      nemPaleta();
      m.curT = m.tgT = 4;
      m.curS = m.tgS = 4;
      for (int x = 0; x < NEM_W; x++)
        nemColumna(x);
      m.dist = 0;
      m.proxOla = 200;
      for (int i = 0; i < NEM_NST; i++)
      {
        m.es[i].x = (int16_t)nemRnd(NEM_W);
        m.es[i].y = (uint8_t)nemRnd(NEM_H);
        m.es[i].capa = (uint8_t)nemRnd(3);
      }
      m.sx = 30;
      m.sy = NEM_H / 2 - 3;
      for (int i = 0; i < NEM_HIST; i++)
      {
        m.hx[i] = (int16_t)m.sx;
        m.hy[i] = (int16_t)m.sy;
      }
      m.inmune = 60;
      m.sucio = true;
      m.sucioMeter = true;
      m.tTxt[0] = 0;
      digitalWrite(LED_PIN, HIGH);
      digitalWrite(LED_PIN_G, HIGH);
      digitalWrite(LED_PIN_B, HIGH);
    }

    static void nemFin(unsigned long now)
    {
      NemMem &m = *nemM;
      m.estado = 2;
      m.finAt = now;
      if (m.puntos > nemRecord)
        nemRecord = m.puntos;
      nemPartidas++;
    }

    // ---------------------------------------------------------------- Un Fotograma De Logica
    static void nemActualiza(unsigned long now)
    {
      NemMem &m = *nemM;
      nemScroll();

      for (int i = 0; i < NEM_NST; i++)
      {
        m.es[i].x -= m.es[i].capa + 1;
        if (m.es[i].x < 0)
        {
          m.es[i].x = NEM_W - 1;
          m.es[i].y = (uint8_t)nemRnd(NEM_H);
        }
      }

      // Oleadas Y Jefe
      if (!m.jf.on)
      {
        if (m.dist < NEM_FASE_PX)
        {
          if (m.dist >= m.proxOla)
          {
            nemOla();
            int gap = 190 - nemDif() * 18;
            if (gap < 90)
              gap = 90;
            m.proxOla = m.dist + gap + nemRnd(80);
          }
        }
        else
        {
          bool libre = true;
          for (int i = 0; i < NEM_MAXE; i++)
            if (m.en[i].hp)
              libre = false;
          if (libre)
            nemJefeEntra();
        }
      }

      // Nave
      if (m.estado == 0)
      {
        nemIA();
        nemActivaPower();
        m.hi = (uint8_t)((m.hi + 1) % NEM_HIST);
        m.hx[m.hi] = (int16_t)m.sx;
        m.hy[m.hi] = (int16_t)m.sy;
        if (m.cad)
          m.cad--;
        else
        {
          m.cad = 7;
          nemDispara((int)m.sx, (int)m.sy);
          nemLed(true, false, false, 45, 0); // Destello Rojo Al Disparar
          for (int i = 0; i < m.opciones; i++)
          {
            int ox, oy;
            nemOpcion(i, ox, oy);
            nemDispara(ox, oy);
          }
        }
        if (m.miss)
        {
          if (m.cadMis)
            m.cadMis--;
          else
          {
            m.cadMis = 24;
            nemPb((int)m.sx + 6, (int)m.sy + 6, 2, 2, 3);
            for (int i = 0; i < m.opciones; i++)
            {
              int ox, oy;
              nemOpcion(i, ox, oy);
              nemPb(ox + 6, oy + 6, 2, 2, 3);
            }
          }
        }
        if (m.inmune)
          m.inmune--;
        else
        {
          for (int col = (int)m.sx + 2; col <= (int)m.sx + 14; col += 2)
            if ((int)m.sy + 1 < m.techo[col] || (int)m.sy + 6 >= NEM_H - m.suelo[col])
            {
              nemNaveMuere();
              break;
            }
        }
      }
      else if (m.estado == 1)
      {
        if (++m.muerteT >= 50)
        {
          if (m.vidas > 0)
          {
            m.estado = 0;
            m.sx = 30;
            m.sy = NEM_H / 2 - 3;
            for (int i = 0; i < NEM_HIST; i++)
            {
              m.hx[i] = (int16_t)m.sx;
              m.hy[i] = (int16_t)m.sy;
            }
            m.inmune = 80;
            for (int i = 0; i < NEM_MAXEB; i++)
              m.eb[i].on = false;
          }
          else
            nemFin(now);
        }
      }

      // Balas De La Nave
      for (int i = 0; i < NEM_MAXPB; i++)
      {
        NemPb &b = m.pb[i];
        if (!b.on)
          continue;
        if (b.tipo == 3)
        {
          b.x += b.vx;
          b.y += b.vy;
          int col = b.x < 0 ? 0 : (b.x >= NEM_W ? NEM_W - 1 : b.x);
          if (b.y + 3 >= NEM_H - m.suelo[col])
          {
            b.tipo = 4;
            b.vx = 3;
            b.vy = 0;
          }
        }
        else if (b.tipo == 4)
        {
          b.x += b.vx;
          int col = b.x < 0 ? 0 : (b.x >= NEM_W ? NEM_W - 1 : b.x);
          b.y = (int16_t)(NEM_H - m.suelo[col] - 3);
        }
        else
        {
          b.x += b.vx;
          b.y += b.vy;
        }
        if (b.x > NEM_W + 24 || b.y < -4 || b.y > NEM_H)
          b.on = false;
      }

      nemEnemigos();
      nemJefe();

      // Balas De Los Enemigos
      for (int i = 0; i < NEM_MAXEB; i++)
      {
        NemBala &b = m.eb[i];
        if (!b.on)
          continue;
        b.x += b.vx;
        b.y += b.vy;
        if (b.x < -4 || b.x > NEM_W + 4 || b.y < -4 || b.y > NEM_H + 4)
          b.on = false;
      }

      // Capsulas
      for (int i = 0; i < NEM_MAXC; i++)
      {
        NemCap &c = m.ca[i];
        if (!c.on)
          continue;
        c.x -= 1.5f;
        if (c.x < -8)
        {
          c.on = false;
          continue;
        }
        if (m.estado == 0 && nemSolapa((int)c.x, (int)c.y, 7, 7, (int)m.sx, (int)m.sy, 16, 7))
        {
          c.on = false;
          m.meterPos = (uint8_t)(m.meterPos % 6 + 1);
          m.retardoAct = 14;
          m.puntos += 50;
          m.sucio = true;
          m.sucioMeter = true;
          nemLed(false, false, true, 120, 1);
        }
      }

      // Balas De La Nave Contra Enemigos Y Jefe
      for (int i = 0; i < NEM_MAXPB; i++)
      {
        NemPb &b = m.pb[i];
        if (!b.on)
          continue;
        int rx, ry, rw, rh;
        if (b.tipo == 2)
        {
          rx = b.x - 20;
          ry = b.y - 1;
          rw = 21;
          rh = 3;
        }
        else if (b.tipo == 1)
        {
          rx = b.x - 1;
          ry = b.y - 1;
          rw = 3;
          rh = 3;
        }
        else
        {
          rx = b.x - 3;
          ry = b.y - 1;
          rw = 4;
          rh = 3;
        }
        bool gastada = false;
        for (int k = 0; k < NEM_MAXE && !gastada; k++)
        {
          NemEn &e = m.en[k];
          if (!e.hp || e.ret)
            continue;
          int ew = (e.tipo == NEM_T_DUCKER) ? 7 : 9;
          int eh = (e.tipo == NEM_T_FAN) ? 7 : 5;
          if (nemSolapa(rx, ry, rw, rh, e.x, e.y, ew, eh))
          {
            e.hp--;
            if (e.hp == 0)
              nemMataEn(e);
            if (b.tipo != 2)
              gastada = true;
          }
        }
        if (!gastada && m.jf.on && m.jf.fin == 0 && nemSolapa(rx, ry, rw, rh, m.jf.x, m.jf.y, NEM_BW, NEM_BH))
        {
          int cy = ry + rh / 2;
          if (m.jf.abierto && cy >= m.jf.y + 11 && cy < m.jf.y + 25)
          {
            m.jf.hp--;
            m.puntos += 10;
            m.sucio = true;
            nemExplota(rx + 2, ry, 5);
            if (m.jf.hp <= 0)
              nemJefeMuere();
          }
          gastada = true;
        }
        if (gastada)
          b.on = false;
      }

      // La Nave Contra Balas, Enemigos Y Jefe
      if (m.estado == 0 && !m.inmune)
      {
        bool muere = false;
        for (int i = 0; i < NEM_MAXEB && !muere; i++)
        {
          NemBala &b = m.eb[i];
          if (!b.on)
            continue;
          if (m.escudo && nemSolapa((int)b.x - 1, (int)b.y - 1, 3, 3, (int)m.sx + 15, (int)m.sy - 3, 5, 13))
          {
            b.on = false;
            m.escudo--;
            m.sucioMeter = true;
            continue;
          }
          if (nemSolapa((int)b.x - 1, (int)b.y - 1, 3, 3, (int)m.sx + 3, (int)m.sy + 1, 10, 5))
          {
            b.on = false;
            muere = true;
          }
        }
        for (int k = 0; k < NEM_MAXE && !muere; k++)
        {
          NemEn &e = m.en[k];
          if (!e.hp || e.ret)
            continue;
          int ew = (e.tipo == NEM_T_DUCKER) ? 7 : 9;
          int eh = (e.tipo == NEM_T_FAN) ? 7 : 5;
          bool toca = nemSolapa(e.x, e.y, ew, eh, (int)m.sx + 3, (int)m.sy + 1, 10, 5);
          bool tocaEsc = m.escudo && nemSolapa(e.x, e.y, ew, eh, (int)m.sx + 15, (int)m.sy - 3, 5, 13);
          if (tocaEsc && !toca)
          {
            m.escudo--;
            m.sucioMeter = true;
            nemMataEn(e);
          }
          else if (toca)
            muere = true;
        }
        if (!muere && m.jf.on && m.jf.fin == 0 && nemSolapa(m.jf.x, m.jf.y - 5, NEM_BW, NEM_BH + 10, (int)m.sx + 3, (int)m.sy + 1, 10, 5))
          muere = true;
        if (muere)
          nemNaveMuere();
      }

      // Explosiones
      for (int i = 0; i < NEM_MAXX; i++)
        if (m.ex[i].on && ++m.ex[i].t >= m.ex[i].tmax)
          m.ex[i].on = 0;
    }

    // ---------------------------------------------------------------- Dibujo
    static void nemJefeDib()
    {
      NemMem &m = *nemM;
      NemJefe &j = m.jf;
      if (!j.on)
        return;
      int x = j.x, y = j.y;
      nemRect(x + NEM_BW, y + 8, 3 + (m.fr & 3), 4, 8);
      nemRect(x + NEM_BW, y + NEM_BH - 12, 3 + ((m.fr >> 1) & 3), 4, 8);
      nemRect(x + 14, y - 5, 26, 5, 4);
      nemRect(x + 14, y + NEM_BH, 26, 5, 4);
      nemRect(x + 6, y, NEM_BW - 6, NEM_BH, 4);
      nemRect(x + 6, y, NEM_BW - 6, 2, 3);
      nemRect(x + 6, y + NEM_BH - 2, NEM_BW - 6, 2, 3);
      nemRect(x + 20, y + 4, 4, NEM_BH - 8, 6);
      nemRect(x + 30, y + 4, 4, NEM_BH - 8, 6);
      nemRect(x, y, 8, 11, 6);
      nemRect(x, y + 25, 8, 11, 6);
      nemRect(x + 1, y + 1, 6, 2, 5);
      nemRect(x + 1, y + 26, 6, 2, 5);
      if (j.abierto && j.fin == 0)
      {
        nemRect(x + 2, y + 11, 12, 14, 15);
        nemRect(x + 4, y + 14, 8, 8, (m.fr & 2) ? 9 : 7);
      }
      else
      {
        nemRect(x, y + 11, 8, 14, 6);
        nemRect(x + 2, y + 13, 4, 10, 5);
      }
      if (j.fin > 0 && (m.fr & 2))
        nemRect(x + 10, y + 6, 22, 12, 7);
    }

    static void nemDibuja()
    {
      NemMem &m = *nemM;
      memset(m.fb, 0, sizeof(m.fb));

      // Estrellas
      for (int i = 0; i < NEM_NST; i++)
        nemPx(m.es[i].x, m.es[i].y, (uint8_t)(1 + m.es[i].capa));

      // Terreno
      for (int x = 0; x < NEM_W; x++)
      {
        int t = m.techo[x], s = m.suelo[x];
        int w = x + m.mundo;
        for (int y = 0; y < t; y++)
          nemPx(x, y, (y == t - 1) ? 13 : (y == t - 2 ? 12 : ((((w * 7) + y * 13) & 15) == 0 ? 12 : 11)));
        for (int y = NEM_H - s; y < NEM_H; y++)
        {
          int d = y - (NEM_H - s);
          nemPx(x, y, (d == 0) ? 13 : (d == 1 ? 12 : ((((w * 7) + y * 13) & 15) == 0 ? 12 : 11)));
        }
      }

      // Enemigos
      for (int i = 0; i < NEM_MAXE; i++)
      {
        NemEn &e = m.en[i];
        if (!e.hp || e.ret)
          continue;
        switch (e.tipo)
        {
        case NEM_T_FAN:
          nemSpr((m.fr & 4) ? NEM_SP_FAN : NEM_SP_FAN2, 9, 7, e.x, e.y, false);
          break;
        case NEM_T_GARUN:
          nemSpr(NEM_SP_GAR, 9, 5, e.x, e.y, false);
          break;
        case NEM_T_RUGAL:
          nemSpr(NEM_SP_RUG, 9, 5, e.x, e.y, false);
          break;
        default:
          nemSpr(NEM_SP_DUC, 7, 5, e.x, e.y, e.flip != 0);
          break;
        }
        if (e.cap && (m.fr & 4)) // El Portador De Capsula Parpadea En Naranja
          nemRect(e.x + 3, e.y + 1, 3, 2, 8);
      }

      nemJefeDib();

      // Capsulas
      for (int i = 0; i < NEM_MAXC; i++)
        if (m.ca[i].on)
          nemSpr(NEM_SP_CAP, 7, 7, (int)m.ca[i].x, (int)m.ca[i].y, false);

      // Balas Enemigas
      for (int i = 0; i < NEM_MAXEB; i++)
        if (m.eb[i].on)
        {
          int bx = (int)m.eb[i].x, by = (int)m.eb[i].y;
          nemRect(bx - 1, by - 1, 3, 3, 8);
          nemPx(bx, by, 9);
        }

      // Balas De La Nave
      for (int i = 0; i < NEM_MAXPB; i++)
      {
        NemPb &b = m.pb[i];
        if (!b.on)
          continue;
        if (b.tipo == 2)
        {
          nemRect(b.x - 20, b.y - 1, 21, 3, 5);
          nemRect(b.x - 20, b.y, 21, 1, 3);
        }
        else if (b.tipo == 1)
          nemRect(b.x - 1, b.y - 1, 3, 3, 9);
        else if (b.tipo == 0)
          nemRect(b.x - 3, b.y - 1, 4, 2, 3);
        else
        {
          nemRect(b.x - 3, b.y - 1, 4, 3, 8);
          nemPx(b.x, b.y, 9);
        }
      }

      // Opciones Y Nave
      if (m.estado == 0)
      {
        for (int i = 0; i < m.opciones; i++)
        {
          int ox, oy;
          nemOpcion(i, ox, oy);
          nemSpr(NEM_SP_OPC, 5, 5, ox + 5, oy + 1, false);
        }
        if (!m.inmune || (m.fr & 2))
        {
          nemSpr(NEM_SP_VIC, 16, 7, (int)m.sx, (int)m.sy, false);
          if (m.fr & 1)
            nemPx((int)m.sx - 1, (int)m.sy + 3, 8);
        }
        if (m.escudo && (m.escudo > 1 || (m.fr & 2)))
        {
          int ex = (int)m.sx + 17, ey = (int)m.sy;
          nemRect(ex, ey - 2, 2, 11, 5);
          nemRect(ex + 1, ey, 1, 7, 3);
          nemRect(ex - 2, ey - 3, 3, 1, 5);
          nemRect(ex - 2, ey + 9, 3, 1, 5);
        }
      }

      // Explosiones
      for (int i = 0; i < NEM_MAXX; i++)
      {
        NemExp &x = m.ex[i];
        if (!x.on)
          continue;
        int rr = 2 + (int)x.t * x.r / x.tmax;
        uint8_t col = (x.t * 3 < x.tmax) ? 9 : ((x.t * 3 < x.tmax * 2) ? 8 : 7);
        nemDisco(x.x, x.y, rr, col);
        if (x.t * 3 < x.tmax)
          nemDisco(x.x, x.y, rr / 2, 3);
      }
    }

    // A Volcar El Buffer De 4 Bits A La Pantalla, Pasando Por La Paleta
    static void nemEmpuja()
    {
      NemMem &m = *nemM;
      tft.startWrite();
      tft.setAddrWindow(0, NEM_Y0, NEM_W, NEM_H);
      for (int y = 0; y < NEM_H; y++)
      {
        const uint8_t *s = &m.fb[y * (NEM_W / 2)];
        uint16_t *d = m.linea;
        for (int x = 0; x < NEM_W / 2; x++)
        {
          uint8_t b = s[x];
          d[0] = m.pal[b & 15];
          d[1] = m.pal[b >> 4];
          d += 2;
        }
        tft.pushColors(m.linea, NEM_W, true);
      }
      tft.endWrite();
    }

    static void nemTexto(bool forzar)
    {
      NemMem &m = *nemM;
      char b[64];
      uint32_t rec = (m.puntos > nemRecord) ? m.puntos : nemRecord;
      snprintf(b, sizeof(b), "PTS %06lu   FASE %02u   VIDAS %u   REC %06lu",
               (unsigned long)m.puntos, (unsigned)m.fase, (unsigned)m.vidas, (unsigned long)rec);
      if (!forzar && strcmp(b, m.tTxt) == 0)
        return;
      strcpy(m.tTxt, b);
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(1);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextDatum(TC_DATUM);
      tft.setTextPadding(312);
      tft.drawString(b, 160, 142);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    // La Barra De Power-Ups De Abajo: SPEED, MISSL, DOUBL, LASER, OPTION, ?
    static void nemMeter()
    {
      NemMem &m = *nemM;
      static const char *const nom[6] = {"SPEED", "MISSL", "DOUBL", "LASER", "OPTION", "  ?  "};
      bool tiene[6] = {m.vel > 0, m.miss != 0, m.doble != 0, m.laser != 0, m.opciones > 0, m.escudo > 0};
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(1);
      tft.setTextPadding(0);
      tft.setTextDatum(MC_DATUM);
      for (int i = 0; i < 6; i++)
      {
        int x = 4 + i * 52;
        bool sel = (m.meterPos == i + 1);
        uint16_t fondo = sel ? TFT_YELLOW : TFT_NAVY;
        uint16_t txt = sel ? TFT_BLACK : (tiene[i] ? TFT_GREEN : TFT_WHITE);
        tft.fillRect(x, 153, 50, 14, fondo);
        tft.drawRect(x, 153, 50, 14, sel ? TFT_WHITE : TFT_BLUE);
        tft.setTextColor(txt, fondo);
        tft.drawString(nom[i], x + 25, 160);
      }
      tft.setTextDatum(TL_DATUM);
    }

    static void nemTextoFin()
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(3);
      tft.setTextColor(TFT_RED, TFT_BLACK);
      tft.setTextDatum(MC_DATUM);
      tft.drawString("GAME OVER", 160, NEM_Y0 + 56);
      tft.setTextDatum(TL_DATUM);
      tft.setTextSize(1);
    }

    static void nemPintaTodo()
    {
      nemDibuja();
      nemEmpuja();
      nemTexto(true);
      nemMeter();
      nemM->sucioMeter = false;
      if (nemM->estado == 2)
        nemTextoFin();
    }

    static void nemFrame(unsigned long now)
    {
      NemMem &m = *nemM;
      m.fr++;
      if (m.estado == 2)
      {
        if (now - m.finAt >= NEM_FIN_MS)
        {
          nemNueva();
          nemPintaTodo();
        }
        return;
      }
      nemActualiza(now);
      nemDibuja();
      nemEmpuja();
      nemTexto(false);
      if (m.sucioMeter)
      {
        nemMeter();
        m.sucioMeter = false;
      }
      if (m.estado == 2)
        nemTextoFin();
    }
// <<< NEMESIS MOTOR

// ===== 26 ASTEROIDES: Mi Motor, L16366-17377 =====
#define AST_W 320
#define AST_H 120
#define AST_Y0 28 // El HUD De Arriba Ocupa Hasta La 26 Y El De Abajo Empieza En La 150
#define AST_FRAME_MS 20
#define AST_SLICE_MS 5000
#define AST_MAXA 20
#define AST_MAXB 5
#define AST_MAXP 64
#define AST_NSTAR 32
#define AST_NV 9
#define AST_HORIZ 36 // Fotogramas Que Mira Hacia Delante Al Pensar
#define AST_ROT 0.13f
#define AST_EMPUJE 0.19f
#define AST_ROZA 0.992f
#define AST_VMAX 3.4f
#define AST_BVEL 6.2f
#define AST_BVIDA 32
#define AST_RANGO2 22500.0f
#define AST_PI 3.14159265f
#define AST_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

    // 0 Negro | 1-2 Estrellas | 3-6 Blanco Y Sus Grises | 7-10 Fuego | 11-13 Cian | 14-15 Verde
    static const uint16_t AST_PAL[16] = {
        AST_RGB(0, 0, 0), AST_RGB(24, 28, 64), AST_RGB(80, 90, 140), AST_RGB(255, 255, 255),
        AST_RGB(205, 205, 215), AST_RGB(135, 135, 155), AST_RGB(62, 62, 78), AST_RGB(255, 240, 120),
        AST_RGB(255, 150, 30), AST_RGB(230, 50, 20), AST_RGB(110, 20, 10), AST_RGB(120, 255, 255),
        AST_RGB(40, 170, 200), AST_RGB(10, 70, 100), AST_RGB(80, 255, 120), AST_RGB(20, 110, 50)};
    // A Qué Color Pasa Cada Uno En El Siguiente Fotograma
    static const uint8_t AST_DEC[16] = {0, 0, 1, 4, 5, 6, 0, 8, 9, 10, 0, 12, 13, 0, 15, 0};
    static const float AST_RAD[4] = {0.0f, 5.0f, 9.5f, 16.0f};
    static const uint16_t AST_PTS[4] = {0, 100, 50, 20};
    static const float AST_VAL[4] = {0.0f, 1.4f, 1.1f, 0.9f};

    struct AstRoca
    {
      float x, y, vx, vy, ang, vang;
      uint8_t tam, seed, flash; // Tam: 0 Libre, 1 Chica, 2 Media, 3 Grande
    };

    struct AstBala
    {
      float x, y, vx, vy;
      uint8_t vida;
    };

    struct AstPart
    {
      float x, y, vx, vy;
      uint8_t vida, tipo; // 0 Fuego, 1 Blanca, 2 Cian
    };

    struct AstOnda
    {
      float x, y;
      uint8_t r, vida;
    };

    struct AstEstr
    {
      float x, y;
      uint8_t capa;
    };

    struct AstMem
    {
      uint8_t fb[AST_W * AST_H / 2];
      uint16_t linea[AST_W];
      AstRoca ro[AST_MAXA];
      AstBala ba[AST_MAXB];
      AstPart pt[AST_MAXP];
      AstOnda on[3];
      AstEstr es[AST_NSTAR];
      float nx, ny, nvx, nvy, nang;
      int8_t ctlRot, shx, shy, shk;
      uint8_t ctlEmp, empuje, viva, vidas, cadencia, planCnt, planCada, ipt;
      uint16_t inmune, reaparece, pausaOla, finTimer, ola;
      uint32_t puntos, mejor, frame, ledOff;
      uint8_t ledPrio;
      char tIzq[16], tCen[12], tDer[12];
    };
    static AstMem *astM = NULL;
    static uint32_t astRecord = 0;

    struct AstCtx
    {
      int n;
      float nx, ny, nvx, nvy, hx, hy, cs, sn;
      float x[AST_MAXA], y[AST_MAXA], vx[AST_MAXA], vy[AST_MAXA];
      float lim2[AST_MAXA], cer2[AST_MAXA], aim2[AST_MAXA], val[AST_MAXA];
    };

    static inline uint32_t astRnd(uint32_t n) { return esp_random() % n; }
    static inline float astRf() { return (esp_random() & 0xFFFF) * (1.0f / 65535.0f); }

    static inline float astDel(float d, float L)
    {
      if (d > L * 0.5f)
        d -= L;
      else if (d < -L * 0.5f)
        d += L;
      return d;
    }

    static inline void astPix(int x, int y, uint8_t c)
    {
      if ((unsigned)x >= AST_W || (unsigned)y >= AST_H)
        return;
      uint8_t *p = &astM->fb[y * (AST_W / 2) + (x >> 1)];
      if (x & 1)
        *p = (*p & 0x0F) | (c << 4);
      else
        *p = (*p & 0xF0) | c;
    }

    static void astLinea(int x0, int y0, int x1, int y1, uint8_t c)
    {
      int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
      int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
      int err = dx + dy;
      for (;;)
      {
        astPix(x0, y0, c);
        if (x0 == x1 && y0 == y1)
          break;
        int e2 = 2 * err;
        if (e2 >= dy)
        {
          err += dy;
          x0 += sx;
        }
        if (e2 <= dx)
        {
          err += dx;
          y0 += sy;
        }
      }
    }

    static void astCirculo(int cx, int cy, int r, uint8_t c)
    {
      int x = r, y = 0, d = 1 - r;
      while (x >= y)
      {
        astPix(cx + x, cy + y, c);
        astPix(cx - x, cy + y, c);
        astPix(cx + x, cy - y, c);
        astPix(cx - x, cy - y, c);
        astPix(cx + y, cy + x, c);
        astPix(cx - y, cy + x, c);
        astPix(cx + y, cy - x, c);
        astPix(cx - y, cy - x, c);
        y++;
        if (d < 0)
          d += 2 * y + 1;
        else
        {
          x--;
          d += 2 * (y - x) + 1;
        }
      }
    }

    // Copias Del Dibujo Que Hacen Falta Cuando Algo Se Sale Por Un Borde Y Entra Por El Contrario
    static int astOffs(float x, float y, float R, float *ox, float *oy)
    {
      float xs[2] = {0, 0}, ys[2] = {0, 0};
      int nx = 1, ny = 1, n = 0;
      if (x - R < 0)
        xs[nx++] = AST_W;
      else if (x + R >= AST_W)
        xs[nx++] = -AST_W;
      if (y - R < 0)
        ys[ny++] = AST_H;
      else if (y + R >= AST_H)
        ys[ny++] = -AST_H;
      for (int a = 0; a < nx; a++)
        for (int b = 0; b < ny; b++)
        {
          ox[n] = xs[a];
          oy[n] = ys[b];
          n++;
        }
      return n;
    }

    static inline float astRadioV(uint8_t seed, int i)
    {
      uint32_t h = (uint32_t)(seed + 7) * 2654435761u;
      h ^= (uint32_t)(i + 3) * 40503u;
      h *= 2246822519u;
      h ^= h >> 15;
      return 0.68f + ((h >> 4) & 255) * (0.40f / 255.0f);
    }

    static void astDibRoca(const AstRoca &r, uint8_t col)
    {
      float R = AST_RAD[r.tam];
      float lx[AST_NV], ly[AST_NV], ox[4], oy[4];
      for (int i = 0; i < AST_NV; i++)
      {
        float a = r.ang + i * (2.0f * AST_PI / AST_NV);
        float rr = R * astRadioV(r.seed, i);
        lx[i] = cosf(a) * rr;
        ly[i] = sinf(a) * rr;
      }
      int n = astOffs(r.x, r.y, R + 1.0f, ox, oy);
      for (int k = 0; k < n; k++)
      {
        float cx = r.x + ox[k] + astM->shx, cy = r.y + oy[k] + astM->shy;
        for (int i = 0; i < AST_NV; i++)
        {
          int j = (i + 1) % AST_NV;
          astLinea((int)(cx + lx[i] + 0.5f), (int)(cy + ly[i] + 0.5f), (int)(cx + lx[j] + 0.5f), (int)(cy + ly[j] + 0.5f), col);
        }
      }
    }

    static void astDibNave(float x, float y, float ang, uint8_t col, bool llama, bool escudo)
    {
      static const float P[4][2] = {{9.0f, 0.0f}, {-6.0f, -5.5f}, {-3.0f, 0.0f}, {-6.0f, 5.5f}};
      float ca = cosf(ang), sa = sinf(ang), ox[4], oy[4];
      int n = astOffs(x, y, 14.0f, ox, oy);
      for (int k = 0; k < n; k++)
      {
        float cx = x + ox[k] + astM->shx, cy = y + oy[k] + astM->shy;
        int X[4], Y[4];
        for (int i = 0; i < 4; i++)
        {
          X[i] = (int)(cx + P[i][0] * ca - P[i][1] * sa + 0.5f);
          Y[i] = (int)(cy + P[i][0] * sa + P[i][1] * ca + 0.5f);
        }
        for (int i = 0; i < 4; i++)
        {
          int j = (i + 1) & 3;
          astLinea(X[i], Y[i], X[j], Y[j], col);
        }
        if (llama)
        {
          float L = 5.0f + astRnd(8), s = (astRf() - 0.5f) * 3.0f;
          float fx = -3.0f - L, fy = s;
          astLinea((int)(cx - 3.0f * ca + 0.5f), (int)(cy - 3.0f * sa + 0.5f),
                   (int)(cx + fx * ca - fy * sa + 0.5f), (int)(cy + fx * sa + fy * ca + 0.5f), 8);
          fx = -3.0f - L * 0.55f;
          fy = s * 0.4f;
          astLinea((int)(cx - 3.0f * ca + 0.5f), (int)(cy - 3.0f * sa + 0.5f),
                   (int)(cx + fx * ca - fy * sa + 0.5f), (int)(cy + fx * sa + fy * ca + 0.5f), 7);
        }
        if (escudo)
          astCirculo((int)(cx + 0.5f), (int)(cy + 0.5f), 11 + (astM->frame & 3), 14);
      }
    }

    static void astLed(uint8_t prio, bool r, bool g, bool b, uint16_t ms, uint32_t now)
    {
      // Con Caducidad, Como galLed/nemLed: Sin Mirar Si ledOff Ya Vencio,
      // El Verde De Romper Un Asteroide Se Quedaba Pegado Para Siempre Y
      // Bloqueaba Los Destellos De Menor Prioridad. Eso Pasaba En El PC.
      if (astM->ledOff && !m8axPlazoVencido(now, astM->ledOff) && prio < astM->ledPrio)
        return;
      digitalWrite(LED_PIN, r ? LOW : HIGH);
      digitalWrite(LED_PIN_G, g ? LOW : HIGH);
      digitalWrite(LED_PIN_B, b ? LOW : HIGH);
      g_gameLedOffAtMs = gameLedNowMs() + (ms < 90 ? 90 : ms); // Apagado Programado
      astM->ledOff = now + ms;
      astM->ledPrio = prio;
    }

    static void astChispas(float x, float y, int n, float vel, uint8_t tipo)
    {
      AstMem &m = *astM;
      for (int k = 0; k < n; k++)
      {
        int idx = -1;
        for (int i = 0; i < AST_MAXP; i++)
        {
          uint8_t j = (m.ipt + i) % AST_MAXP;
          if (!m.pt[j].vida)
          {
            idx = j;
            m.ipt = (j + 1) % AST_MAXP;
            break;
          }
        }
        if (idx < 0)
          return;
        float a = astRf() * 2.0f * AST_PI, v = vel * (0.25f + astRf());
        AstPart &p = m.pt[idx];
        p.x = x;
        p.y = y;
        p.vx = cosf(a) * v;
        p.vy = sinf(a) * v;
        p.vida = 14 + astRnd(24);
        p.tipo = tipo;
      }
    }

    static void astOnda(float x, float y)
    {
      AstMem &m = *astM;
      for (int i = 0; i < 3; i++)
        if (!m.on[i].vida)
        {
          m.on[i].x = x;
          m.on[i].y = y;
          m.on[i].r = 2;
          m.on[i].vida = 18;
          return;
        }
    }

    static void astNave()
    {
      AstMem &m = *astM;
      m.nx = AST_W / 2;
      m.ny = AST_H / 2;
      m.nvx = m.nvy = 0;
      m.nang = -AST_PI / 2;
      m.ctlRot = 0;
      m.ctlEmp = 0;
      m.empuje = 0;
      m.cadencia = 0;
      m.planCnt = 0;
      m.viva = 1;
      m.inmune = 110;
    }

    static void astNuevaOla()
    {
      AstMem &m = *astM;
      m.ola++;
      int n = 3 + m.ola;
      if (n > 10)
        n = 10;
      float sf = 1.0f + 0.10f * m.ola;
      if (sf > 2.2f)
        sf = 2.2f;
      for (int k = 0; k < n; k++)
      {
        int idx = -1;
        for (int i = 0; i < AST_MAXA; i++)
          if (!m.ro[i].tam)
          {
            idx = i;
            break;
          }
        if (idx < 0)
          break;
        AstRoca &r = m.ro[idx];
        for (int t = 0; t < 24; t++)
        {
          r.x = astRnd(AST_W);
          r.y = astRnd(AST_H);
          float dx = astDel(r.x - m.nx, AST_W), dy = astDel(r.y - m.ny, AST_H);
          if (dx * dx + dy * dy > 3600.0f)
            break;
        }
        float a = astRf() * 2.0f * AST_PI, v = (0.35f + astRf() * 0.4f) * sf;
        r.vx = cosf(a) * v;
        r.vy = sinf(a) * v;
        r.ang = astRf() * 6.28f;
        r.vang = (astRf() - 0.5f) * 0.08f;
        r.tam = 3;
        r.seed = astRnd(256);
        r.flash = 0;
      }
      astOnda(m.nx, m.ny);
    }

    static void astNuevaPartida()
    {
      AstMem &m = *astM;
      memset(m.ro, 0, sizeof(m.ro));
      memset(m.ba, 0, sizeof(m.ba));
      memset(m.pt, 0, sizeof(m.pt));
      memset(m.on, 0, sizeof(m.on));
      m.puntos = 0;
      m.ola = 0;
      m.vidas = 3;
      m.pausaOla = 0;
      m.finTimer = 0;
      m.reaparece = 0;
      astNave();
      astNuevaOla();
    }

    static void astInit()
    {
      AstMem &m = *astM;
      memset(m.fb, 0, sizeof(m.fb));
      m.planCada = 4;
      m.frame = 0;
      m.ledOff = 0;
      m.ledPrio = 0;
      m.shk = m.shx = m.shy = 0;
      m.tIzq[0] = m.tCen[0] = m.tDer[0] = 0;
      for (int i = 0; i < AST_NSTAR; i++)
      {
        m.es[i].x = astRnd(AST_W);
        m.es[i].y = astRnd(AST_H);
        m.es[i].capa = i % 3;
      }
      astNuevaPartida();
    }

    // Rompe La Roca I: Puntos, Chispas Y Los Dos Trozos En Que Se Parte
    static void astRomper(int i, uint32_t now)
    {
      AstMem &m = *astM;
      AstRoca r = m.ro[i];
      m.ro[i].tam = 0;
      m.puntos += AST_PTS[r.tam];
      if (m.puntos > astRecord)
        astRecord = m.puntos;
      astChispas(r.x, r.y, 6 + r.tam * 6, 1.0f + r.tam * 0.5f, 0);
      astChispas(r.x, r.y, 3 + r.tam * 2, 1.6f, 1);
      if (r.tam == 3)
      {
        astOnda(r.x, r.y);
        if (m.shk < 3)
          m.shk = 3;
      }
      astLed(2, false, true, false, 40, now);
      if (r.tam > 1)
      {
        for (int h = 0; h < 2; h++)
        {
          int idx = -1;
          for (int k = 0; k < AST_MAXA; k++)
            if (!m.ro[k].tam)
            {
              idx = k;
              break;
            }
          if (idx < 0)
            return;
          AstRoca &c = m.ro[idx];
          float a = astRf() * 2.0f * AST_PI, v = 0.5f + astRf() * 0.7f;
          c.x = r.x;
          c.y = r.y;
          c.vx = r.vx * 0.5f + cosf(a) * v;
          c.vy = r.vy * 0.5f + sinf(a) * v;
          c.ang = astRf() * 6.28f;
          c.vang = (astRf() - 0.5f) * 0.14f;
          c.tam = r.tam - 1;
          c.seed = astRnd(256);
          c.flash = 6;
        }
      }
    }

    static void astMuereNave(uint32_t now)
    {
      AstMem &m = *astM;
      m.viva = 0;
      m.empuje = 0;
      astChispas(m.nx, m.ny, 22, 2.6f, 2);
      astChispas(m.nx, m.ny, 26, 2.2f, 0);
      astChispas(m.nx, m.ny, 14, 3.0f, 1);
      astOnda(m.nx, m.ny);
      m.shk = 7;
      astLed(3, true, true, true, 140, now);
      if (m.vidas)
        m.vidas--;
      if (m.vidas)
        m.reaparece = 60;
      else
        m.finTimer = 110;
    }

    // Simula Un Futuro De La Nave: Dos Maniobras Seguidas Y Luego Dejarse Llevar. Cuanto Mayor, Mejor
    static float astSimular(const AstCtx &C, int r1, int e1, int h1, int r2, int e2, int h2)
    {
      float x = C.nx, y = C.ny, vx = C.nvx, vy = C.nvy, hx = C.hx, hy = C.hy;
      float px[AST_MAXA], py[AST_MAXA], sc = 0.0f;
      const int n = C.n;
      for (int i = 0; i < n; i++)
      {
        px[i] = C.x[i];
        py[i] = C.y[i];
      }
      for (int t = 1; t <= AST_HORIZ; t++)
      {
        int rot, emp;
        if (t <= h1)
        {
          rot = r1;
          emp = e1;
        }
        else if (t <= h1 + h2)
        {
          rot = r2;
          emp = e2;
        }
        else
        {
          rot = 0;
          emp = 0;
        }
        if (rot)
        {
          float nhx = hx * C.cs - rot * C.sn * hy;
          float nhy = hy * C.cs + rot * C.sn * hx;
          hx = nhx;
          hy = nhy;
        }
        if (emp)
        {
          vx += hx * AST_EMPUJE;
          vy += hy * AST_EMPUJE;
        }
        vx *= AST_ROZA;
        vy *= AST_ROZA;
        float v2 = vx * vx + vy * vy;
        if (v2 > AST_VMAX * AST_VMAX)
        {
          float k = AST_VMAX / sqrtf(v2);
          vx *= k;
          vy *= k;
        }
        x += vx;
        y += vy;
        if (x < 0)
          x += AST_W;
        else if (x >= AST_W)
          x -= AST_W;
        if (y < 0)
          y += AST_H;
        else if (y >= AST_H)
          y -= AST_H;
        const bool mirar = (t % 3) == 0;
        for (int i = 0; i < n; i++)
        {
          float ax = px[i] + C.vx[i], ay = py[i] + C.vy[i];
          if (ax < 0)
            ax += AST_W;
          else if (ax >= AST_W)
            ax -= AST_W;
          if (ay < 0)
            ay += AST_H;
          else if (ay >= AST_H)
            ay -= AST_H;
          px[i] = ax;
          py[i] = ay;
          float dx = ax - x, dy = ay - y;
          if (dx > AST_W * 0.5f)
            dx -= AST_W;
          else if (dx < -AST_W * 0.5f)
            dx += AST_W;
          if (dy > AST_H * 0.5f)
            dy -= AST_H;
          else if (dy < -AST_H * 0.5f)
            dy += AST_H;
          float d2 = dx * dx + dy * dy;
          if (d2 < C.lim2[i])
            return sc - 1000.0f - 25.0f * (AST_HORIZ - t);
          if (d2 < C.cer2[i])
            sc -= (C.cer2[i] - d2) * 0.01f;
          if (mirar && d2 < AST_RANGO2)
          {
            float tau = (fabsf(dx) + fabsf(dy)) * 0.12f;
            float lx = dx + (C.vx[i] - vx) * tau, ly = dy + (C.vy[i] - vy) * tau;
            if (hx * lx + hy * ly > 0)
            {
              float cr = hx * ly - hy * lx;
              if (cr * cr < C.aim2[i])
                sc += C.val[i] * 3.0f * (1.0f - d2 * (1.0f / AST_RANGO2));
            }
          }
        }
      }
      sc -= (vx * vx + vy * vy) * 0.5f;
      return sc;
    }

    static void astPlanear()
    {
      AstMem &m = *astM;
      AstCtx C;
      C.n = 0;
      for (int i = 0; i < AST_MAXA; i++)
      {
        const AstRoca &r = m.ro[i];
        if (!r.tam)
          continue;
        int k = C.n++;
        float R = AST_RAD[r.tam];
        C.x[k] = r.x;
        C.y[k] = r.y;
        C.vx[k] = r.vx;
        C.vy[k] = r.vy;
        float l = R * 0.85f + 5.0f + 0.5f;
        C.lim2[k] = l * l;
        l += 10.0f;
        C.cer2[k] = l * l;
        l = R * 0.9f + 1.5f;
        C.aim2[k] = l * l;
        C.val[k] = AST_VAL[r.tam];
      }
      if (!C.n)
      {
        m.ctlRot = 0;
        m.ctlEmp = 0;
        return;
      }
      C.nx = m.nx;
      C.ny = m.ny;
      C.nvx = m.nvx;
      C.nvy = m.nvy;
      C.hx = cosf(m.nang);
      C.hy = sinf(m.nang);
      C.cs = cosf(AST_ROT);
      C.sn = sinf(AST_ROT);
      static const int8_t RR[3] = {-1, 0, 1};
      static const uint8_t HH[2] = {3, 9};
      float mejor = -1e30f;
      int mr = 0, me = 0;
      for (int r1 = 0; r1 < 3; r1++)
        for (int e1 = 0; e1 < 2; e1++)
          for (int a = 0; a < 2; a++)
            for (int r2 = 0; r2 < 3; r2++)
              for (int e2 = 0; e2 < 2; e2++)
                for (int b = 0; b < 2; b++)
                {
                  float s = astSimular(C, RR[r1], e1, HH[a], RR[r2], e2, HH[b]);
                  if (s > mejor)
                  {
                    mejor = s;
                    mr = RR[r1];
                    me = e1;
                  }
                }
      m.ctlRot = mr;
      m.ctlEmp = me;
    }

    // Dispara Si La Bala, Sumando La Velocidad De La Nave, Va A Pillar A Alguna Roca Antes De Que Se Apague
    static bool astQuieroDisparar()
    {
      AstMem &m = *astM;
      float hx = cosf(m.nang), hy = sinf(m.nang);
      const float B2 = AST_BVEL * AST_BVEL;
      for (int i = 0; i < AST_MAXA; i++)
      {
        const AstRoca &r = m.ro[i];
        if (!r.tam)
          continue;
        float dx = astDel(r.x - m.nx, AST_W), dy = astDel(r.y - m.ny, AST_H);
        float ux = r.vx - m.nvx, uy = r.vy - m.nvy;
        float A = ux * ux + uy * uy - B2, Bq = dx * ux + dy * uy, Cq = dx * dx + dy * dy;
        float t;
        if (fabsf(A) < 1e-4f)
        {
          if (fabsf(Bq) < 1e-6f)
            continue;
          t = -Cq / (2.0f * Bq);
        }
        else
        {
          float disc = Bq * Bq - A * Cq;
          if (disc < 0)
            continue;
          float sq = sqrtf(disc);
          float t1 = (-Bq - sq) / A, t2 = (-Bq + sq) / A;
          t = (t1 > 0 && (t1 < t2 || t2 <= 0)) ? t1 : t2;
        }
        if (t <= 0 || t > AST_BVIDA - 2)
          continue;
        float ix = dx + ux * t, iy = dy + uy * t;
        if (hx * ix + hy * iy <= 0)
          continue;
        float cr = hx * iy - hy * ix, R = AST_RAD[r.tam] * 0.8f + 1.0f;
        if (cr * cr < R * R)
          return true;
      }
      return false;
    }

    static void astActualizar(uint32_t now)
    {
      AstMem &m = *astM;

      // ---- La Nave ----
      if (m.viva)
      {
        if (m.planCnt == 0)
        {
          uint32_t t0 = micros();
          astPlanear();
          uint32_t dt = micros() - t0;
          uint32_t c = dt / 4000UL;
          m.planCada = c < 3 ? 3 : (c > 8 ? 8 : c);
          m.planCnt = m.planCada;
        }
        m.planCnt--;
        m.nang += m.ctlRot * AST_ROT;
        m.empuje = m.ctlEmp;
        if (m.empuje)
        {
          m.nvx += cosf(m.nang) * AST_EMPUJE;
          m.nvy += sinf(m.nang) * AST_EMPUJE;
        }
        m.nvx *= AST_ROZA;
        m.nvy *= AST_ROZA;
        float v2 = m.nvx * m.nvx + m.nvy * m.nvy;
        if (v2 > AST_VMAX * AST_VMAX)
        {
          float k = AST_VMAX / sqrtf(v2);
          m.nvx *= k;
          m.nvy *= k;
        }
        m.nx += m.nvx;
        m.ny += m.nvy;
        if (m.nx < 0)
          m.nx += AST_W;
        else if (m.nx >= AST_W)
          m.nx -= AST_W;
        if (m.ny < 0)
          m.ny += AST_H;
        else if (m.ny >= AST_H)
          m.ny -= AST_H;
        if (m.inmune)
          m.inmune--;
        if (m.cadencia)
          m.cadencia--;
        else if (astQuieroDisparar())
        {
          for (int i = 0; i < AST_MAXB; i++)
            if (!m.ba[i].vida)
            {
              float hx = cosf(m.nang), hy = sinf(m.nang);
              m.ba[i].x = m.nx + hx * 9.0f;
              m.ba[i].y = m.ny + hy * 9.0f;
              m.ba[i].vx = m.nvx + hx * AST_BVEL;
              m.ba[i].vy = m.nvy + hy * AST_BVEL;
              m.ba[i].vida = AST_BVIDA;
              m.cadencia = 7;
              astLed(1, true, false, false, 25, now);
              break;
            }
        }
      }
      else
      {
        if (m.vidas)
        {
          if (m.reaparece)
            m.reaparece--;
          if (!m.reaparece)
          {
            bool libre = true;
            for (int i = 0; i < AST_MAXA; i++)
              if (m.ro[i].tam)
              {
                float dx = astDel(m.ro[i].x - AST_W / 2, AST_W), dy = astDel(m.ro[i].y - AST_H / 2, AST_H);
                float l = AST_RAD[m.ro[i].tam] + 38.0f;
                if (dx * dx + dy * dy < l * l)
                  libre = false;
              }
            if (libre)
              astNave();
            else
              m.reaparece = 4;
          }
        }
        else if (m.finTimer)
        {
          if (--m.finTimer == 0)
            astNuevaPartida();
        }
      }

      // ---- Balas ----
      for (int i = 0; i < AST_MAXB; i++)
      {
        AstBala &b = m.ba[i];
        if (!b.vida)
          continue;
        b.vida--;
        b.x += b.vx;
        b.y += b.vy;
        if (b.x < 0)
          b.x += AST_W;
        else if (b.x >= AST_W)
          b.x -= AST_W;
        if (b.y < 0)
          b.y += AST_H;
        else if (b.y >= AST_H)
          b.y -= AST_H;
        for (int k = 0; k < AST_MAXA; k++)
        {
          if (!m.ro[k].tam)
            continue;
          float dx = astDel(m.ro[k].x - b.x, AST_W), dy = astDel(m.ro[k].y - b.y, AST_H);
          float l = AST_RAD[m.ro[k].tam] * 0.9f + 1.5f;
          if (dx * dx + dy * dy < l * l)
          {
            b.vida = 0;
            astRomper(k, now);
            break;
          }
        }
      }

      // ---- Rocas ----
      int vivas = 0;
      for (int i = 0; i < AST_MAXA; i++)
      {
        AstRoca &r = m.ro[i];
        if (!r.tam)
          continue;
        vivas++;
        r.x += r.vx;
        r.y += r.vy;
        r.ang += r.vang;
        if (r.flash)
          r.flash--;
        if (r.x < 0)
          r.x += AST_W;
        else if (r.x >= AST_W)
          r.x -= AST_W;
        if (r.y < 0)
          r.y += AST_H;
        else if (r.y >= AST_H)
          r.y -= AST_H;
        if (m.viva && !m.inmune)
        {
          float dx = astDel(r.x - m.nx, AST_W), dy = astDel(r.y - m.ny, AST_H);
          float l = AST_RAD[r.tam] * 0.82f + 4.0f;
          if (dx * dx + dy * dy < l * l)
            astMuereNave(now);
        }
      }
      if (!vivas)
      {
        if (!m.pausaOla)
          m.pausaOla = 45;
        else if (--m.pausaOla == 0)
          astNuevaOla();
      }

      // ---- Partículas, Ondas Y Estrellas ----
      for (int i = 0; i < AST_MAXP; i++)
      {
        AstPart &p = m.pt[i];
        if (!p.vida)
          continue;
        p.vida--;
        p.x += p.vx;
        p.y += p.vy;
        p.vx *= 0.96f;
        p.vy *= 0.96f;
      }
      for (int i = 0; i < 3; i++)
        if (m.on[i].vida)
        {
          m.on[i].vida--;
          m.on[i].r += 3;
        }
      for (int i = 0; i < AST_NSTAR; i++)
      {
        static const float F[3] = {0.10f, 0.25f, 0.50f};
        AstEstr &e = m.es[i];
        e.x -= m.nvx * F[e.capa];
        e.y -= m.nvy * F[e.capa];
        if (e.x < 0)
          e.x += AST_W;
        else if (e.x >= AST_W)
          e.x -= AST_W;
        if (e.y < 0)
          e.y += AST_H;
        else if (e.y >= AST_H)
          e.y -= AST_H;
      }
    }

    static void astDibujar()
    {
      AstMem &m = *astM;
      uint8_t *f = m.fb;
      for (int i = 0; i < AST_W * AST_H / 2; i++)
      {
        uint8_t b = f[i];
        f[i] = (AST_DEC[b >> 4] << 4) | AST_DEC[b & 15];
      }
      for (int i = 0; i < AST_NSTAR; i++)
      {
        const AstEstr &e = m.es[i];
        uint8_t c = e.capa == 0 ? 1 : 2;
        if (astRnd(60) == 0)
          c = 3;
        astPix((int)e.x + m.shx, (int)e.y + m.shy, c);
      }
      for (int i = 0; i < AST_MAXA; i++)
        if (m.ro[i].tam)
          astDibRoca(m.ro[i], m.ro[i].flash ? 3 : (m.ro[i].tam == 1 ? 3 : 4));
      for (int i = 0; i < AST_MAXB; i++)
        if (m.ba[i].vida)
        {
          const AstBala &b = m.ba[i];
          astLinea((int)b.x + m.shx, (int)b.y + m.shy, (int)(b.x - b.vx * 0.7f) + m.shx, (int)(b.y - b.vy * 0.7f) + m.shy, 14);
        }
      for (int i = 0; i < AST_MAXP; i++)
        if (m.pt[i].vida)
        {
          const AstPart &p = m.pt[i];
          uint8_t v = p.vida, c;
          if (p.tipo == 0)
            c = v > 24 ? 7 : (v > 14 ? 8 : (v > 6 ? 9 : 10));
          else if (p.tipo == 1)
            c = v > 20 ? 3 : (v > 12 ? 4 : (v > 5 ? 5 : 6));
          else
            c = v > 18 ? 11 : (v > 8 ? 12 : 13);
          int px = (int)p.x + m.shx, py = (int)p.y + m.shy;
          astPix(px, py, c);
          if (v > 16)
          {
            astPix(px + 1, py, c);
            astPix(px, py + 1, c);
          }
        }
      for (int i = 0; i < 3; i++)
        if (m.on[i].vida)
        {
          uint8_t v = m.on[i].vida;
          astCirculo((int)m.on[i].x + m.shx, (int)m.on[i].y + m.shy, m.on[i].r, v > 12 ? 3 : (v > 7 ? 4 : (v > 3 ? 5 : 6)));
        }
      if (m.viva)
      {
        bool visible = !m.inmune || (m.frame & 2);
        if (visible)
          astDibNave(m.nx, m.ny, m.nang, m.inmune ? 3 : 11, m.empuje, m.inmune > 0);
      }
    }

    static void astEmpujar()
    {
      AstMem &m = *astM;
      tft.startWrite();
      tft.setAddrWindow(0, AST_Y0, AST_W, AST_H);
      for (int y = 0; y < AST_H; y++)
      {
        const uint8_t *s = &m.fb[y * (AST_W / 2)];
        uint16_t *d = m.linea;
        for (int x = 0; x < AST_W / 2; x++)
        {
          uint8_t b = s[x];
          d[0] = AST_PAL[b & 15];
          d[1] = AST_PAL[b >> 4];
          d += 2;
        }
        tft.pushColors(m.linea, AST_W, true);
      }
      tft.endWrite();
    }

    static void astFrame(uint32_t now)
    {
      AstMem &m = *astM;
      m.frame++;
      if (m.shk > 0)
      {
        m.shx = (int8_t)astRnd(2 * m.shk + 1) - m.shk;
        m.shy = (int8_t)astRnd(2 * m.shk + 1) - m.shk;
        if ((m.frame & 1) == 0)
          m.shk--;
      }
      else
        m.shx = m.shy = 0;
      astActualizar(now);
      astDibujar();
      astEmpujar();
    }

    // Los Tres Textos De Abajo, Solo Se Repintan Si Cambian
    static void astTextos(bool forzar)
    {
      AstMem &m = *astM;
      char izq[16], cen[12], der[12];
      snprintf(izq, sizeof(izq), "Pts %lu", (unsigned long)m.puntos);
      snprintf(cen, sizeof(cen), "Ola %u", (unsigned)m.ola);
      snprintf(der, sizeof(der), "Vidas %u", (unsigned)m.vidas);
      bool a = forzar || strcmp(izq, m.tIzq) != 0, b = forzar || strcmp(cen, m.tCen) != 0, c = forzar || strcmp(der, m.tDer) != 0;
      if (!a && !b && !c)
        return;
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      if (a)
      {
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setTextPadding(120);
        tft.setTextDatum(TL_DATUM);
        tft.drawString(izq, 4, 151);
        strcpy(m.tIzq, izq);
      }
      if (b)
      {
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setTextPadding(72);
        tft.setTextDatum(TC_DATUM);
        tft.drawString(cen, 160, 151);
        strcpy(m.tCen, cen);
      }
      if (c)
      {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextPadding(110);
        tft.setTextDatum(TR_DATUM);
        tft.drawString(der, 316, 151);
        strcpy(m.tDer, der);
      }
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }
// <<< ASTEROIDES MOTOR

// ===== 28 KRAKOUT: Original L8761-9047 =====
#define BRK_COLS 16
#define BRK_ROWS 7
#define BRK_W 20          // Ancho De Ladrillo (16 * 20 = 320)
#define BRK_H 8           // Alto De Ladrillo
#define BRK_Y0 12         // Y Donde Empiezan Los Ladrillos
#define BRK_PY 140        // Y De La Pala
#define BRK_PH 5          // Alto De La Pala
#define BRK_PW 40         // Ancho De La Pala
#define BRK_BS 4          // Tamano De La Bola
#define BRK_SLICE_MS 5000 // Tandas Largas, Como En El Pong
#define BRK_LIVES 3

    struct BrkState
    {
      bool init;
      uint8_t br[BRK_ROWS * BRK_COLS]; // 0 = Vacio, 1 = Ladrillo, 2 = Ladrillo Duro
      float bx, by, vx, vy;            // Bola (Esquina Superior Izquierda)
      float px;                        // x (Izquierda) De La Pala
      float aim, err;                  // Punteria De La CPU Para El Proximo Golpe
      int lives, level, left;
      unsigned long score;
      unsigned long serveAt;
      unsigned long clearUntil; // 0 = Jugando; Si No, Pausa De Nivel Completado
    };
    static BrkState bk = {false};

    static const uint16_t BRK_COLORS[BRK_ROWS] = {0xF800, 0xFD20, 0xFFE0, 0x07E0, 0x07FF, 0x041F, 0xF81F};
#define BRK_HARD_COLOR 0xC618

    static float brkSpeed()
    {
      float s = 2.6f + 0.18f * (bk.level - 1);
      return s > 4.6f ? 4.6f : s;
    }

    // Dibujo De Cada Nivel (Se Repite Cada 6 Niveles, Pero Mas Rapido)
    static uint8_t brkPattern(int level, int r, int c)
    {
      int cm = c < BRK_COLS - 1 - c ? c : BRK_COLS - 1 - c; // Columna Espejada
      bool on;
      switch ((level - 1) % 6)
      {
      case 0: // Lleno
        on = true;
        break;
      case 1: // Ajedrez
        on = ((r + c) % 2) == 0;
        break;
      case 2: // Piramide Invertida
        on = (c >= r && c < BRK_COLS - r);
        break;
      case 3: // Columnas Con Huecos
        on = (c % 4) != 3;
        break;
      case 4: // Marco + Bloque Central
        on = (r == 0 || r == BRK_ROWS - 1 || c == 0 || c == BRK_COLS - 1 ||
              (r >= 2 && r <= 4 && c >= 5 && c <= 10));
        break;
      default: // Simetrico Irregular
        on = ((r * 7 + cm * 13 + level * 5) % 5) != 0;
        break;
      }
      if (!on)
        return 0;
      if (level >= 8 && r <= 1)
        return 2;
      if (level >= 4 && r == 0)
        return 2;
      return 1;
    }

    static void brkDrawBrick(int r, int c)
    {
      int x = c * BRK_W, y = BRK_Y0 + r * BRK_H;
      uint8_t h = bk.br[r * BRK_COLS + c];
      if (h == 0)
        tft.fillRect(x, y, BRK_W, BRK_H, TFT_BLACK);
      else
        tft.fillRect(x + 1, y + 1, BRK_W - 2, BRK_H - 2, h == 2 ? BRK_HARD_COLOR : BRK_COLORS[r]);
    }

    static void brkDrawAllBricks()
    {
      for (int r = 0; r < BRK_ROWS; r++)
        for (int c = 0; c < BRK_COLS; c++)
          if (bk.br[r * BRK_COLS + c])
            brkDrawBrick(r, c);
    }

    static void brkBuildLevel()
    {
      bk.left = 0;
      for (int r = 0; r < BRK_ROWS; r++)
        for (int c = 0; c < BRK_COLS; c++)
        {
          uint8_t h = brkPattern(bk.level, r, c);
          bk.br[r * BRK_COLS + c] = h;
          if (h)
            bk.left++;
        }
    }

    static void brkNewAim()
    {
      bk.aim = ((int)(esp_random() % 1401) - 700) / 1000.0f;                    // -0.7..0.7
      bk.err = ((int)(esp_random() % 1001) - 500) / 1000.0f * (BRK_PW * 0.16f); // Fallo Pequeno
      if (esp_random() % 100 < 2)                                               // A Veces Se Despista
        bk.err = ((esp_random() & 1) ? 1.0f : -1.0f) * BRK_PW * 0.85f;
    }

    // Bola Pegada A La Pala Esperando Para Salir
    static void brkServe()
    {
      bk.bx = bk.px + BRK_PW / 2.0f - BRK_BS / 2.0f;
      bk.by = BRK_PY - BRK_BS;
      float sp = brkSpeed();
      float a = ((int)(esp_random() % 1001) - 500) / 1000.0f * 0.9f; // -0.45..0.45 Rad
      bk.vx = sp * sinf(a);
      bk.vy = -sp * cosf(a);
      bk.serveAt = millis() + 700;
      brkNewAim();
    }

    // Comprueba Las 4 Esquinas De La Bola; Si Toca Un Ladrillo Lo Golpea Y Devuelve True
    static bool brkHitBricks(float x, float y)
    {
      float cx[4] = {x, x + BRK_BS - 1, x, x + BRK_BS - 1};
      float cy[4] = {y, y, y + BRK_BS - 1, y + BRK_BS - 1};
      for (int i = 0; i < 4; i++)
      {
        int py = (int)cy[i] - BRK_Y0;
        int px = (int)cx[i];
        if (py < 0 || px < 0 || px >= 320)
          continue;
        int r = py / BRK_H, c = px / BRK_W;
        if (r >= BRK_ROWS)
          continue;
        uint8_t &h = bk.br[r * BRK_COLS + c];
        if (h)
        {
          h--;
          if (h == 0)
          {
            bk.left--;
            bk.score += (BRK_ROWS - r) * 10;
            if (bk.score > 999999)
              bk.score = 0;
          }
          brkDrawBrick(r, c);
          return true;
        }
      }
      return false;
    }

    // Donde Llegara El Centro De La Bola A La Altura De La Pala (Con Rebotes En Las Paredes)
    static float brkPredict()
    {
      float w = 320 - BRK_BS;
      float t = (BRK_PY - BRK_BS - bk.by) / bk.vy;
      float x = bk.bx + bk.vx * t;
      float r = fmodf(x, 2.0f * w);
      if (r < 0)
        r += 2.0f * w;
      if (r > w)
        r = 2.0f * w - r;
      return r + BRK_BS / 2.0f;
    }

#define BRK_EV_PALA 1
#define BRK_EV_LADRILLO 2
#define BRK_EV_PERDIDA 4

    static int brkStep(float dt)
    {
      int ev = 0;
      float ox = bk.bx, oy = bk.by;

      // Eje X
      bk.bx += bk.vx * dt;
      if (bk.bx < 0)
      {
        bk.bx = -bk.bx;
        bk.vx = -bk.vx;
      }
      else if (bk.bx > 320 - BRK_BS)
      {
        bk.bx = 2 * (320 - BRK_BS) - bk.bx;
        bk.vx = -bk.vx;
      }
      if (brkHitBricks(bk.bx, bk.by))
      {
        bk.bx = ox;
        bk.vx = -bk.vx;
        ev |= BRK_EV_LADRILLO;
      }

      // Eje Y
      bk.by += bk.vy * dt;
      if (bk.by < 0)
      {
        bk.by = -bk.by;
        bk.vy = -bk.vy;
      }
      if (brkHitBricks(bk.bx, bk.by))
      {
        bk.by = oy;
        bk.vy = -bk.vy;
        ev |= BRK_EV_LADRILLO;
      }

      // Pala
      if (bk.vy > 0 && bk.by + BRK_BS >= BRK_PY && bk.by <= BRK_PY + BRK_PH &&
          bk.bx + BRK_BS >= bk.px && bk.bx <= bk.px + BRK_PW)
      {
        float off = (bk.bx + BRK_BS / 2.0f - (bk.px + BRK_PW / 2.0f)) / (BRK_PW / 2.0f);
        if (off > 1)
          off = 1;
        if (off < -1)
          off = -1;
        float sp = sqrtf(bk.vx * bk.vx + bk.vy * bk.vy) * 1.012f;
        if (sp > 5.2f)
          sp = 5.2f;
        float ang = off * 1.05f; // Hasta ~60 Grados
        bk.vx = sp * sinf(ang);
        bk.vy = -sp * cosf(ang);
        bk.by = BRK_PY - BRK_BS;
        brkNewAim();
        ev |= BRK_EV_PALA;
      }
      else if (bk.by > BRK_PY + BRK_PH + 1)
      {
        ev |= BRK_EV_PERDIDA;
      }
      return ev;
    }

    // Mueve La Pala Repintando Solo Lo Que Cambia (Sin Parpadeo)
    static void brkMovePaddle(int oldX, int newX)
    {
      if (oldX == newX)
        return;
      int d = abs(newX - oldX);
      if (d >= BRK_PW)
      {
        tft.fillRect(oldX, BRK_PY, BRK_PW, BRK_PH, TFT_BLACK);
        tft.fillRect(newX, BRK_PY, BRK_PW, BRK_PH, TFT_WHITE);
      }
      else if (newX > oldX)
      {
        tft.fillRect(oldX, BRK_PY, d, BRK_PH, TFT_BLACK);
        tft.fillRect(oldX + BRK_PW, BRK_PY, d, BRK_PH, TFT_WHITE);
      }
      else
      {
        tft.fillRect(newX + BRK_PW, BRK_PY, d, BRK_PH, TFT_BLACK);
        tft.fillRect(newX, BRK_PY, d, BRK_PH, TFT_WHITE);
      }
    }

    static void brkDrawHud(const char *izq, const char *der)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(160);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(izq, 4, 153);
      tapaHashHud(der, 316, 153);
      tft.setTextPadding(150);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(der, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    static void brkNewGame()
    {
      bk.level = 1;
      bk.lives = BRK_LIVES;
      bk.score = 0;
      bk.px = (320 - BRK_PW) / 2.0f;
      bk.clearUntil = 0;
      brkBuildLevel();
      brkServe();
    }

// ===== 29 SNAKE: Original L13194-13508 =====
#define SNK_C 8 // Lado De Cada Casilla
#define SNK_COLS 40
#define SNK_ROWS 15
#define SNK_N (SNK_COLS * SNK_ROWS)
#define SNK_FX 0
#define SNK_FY 29
#define SNK_LARGO0 3
#define SNK_PASO_MS 40
#define SNK_FIN_MS 3000    // Lo Que Se Queda El GAME OVER Antes De Empezar Otra Partida
#define SNK_SLICE_MS 5000  // Tandas Largas, Como En Las Demás
#define SNK_ERR 20         // Fallos Por Mil En Cada Paso (Se Le Suma Largo / 2)
#define SNK_SIN_COMER 1200 // Pasos Seguidos Sin Comer Antes De Rendirse

    struct SnkMem
    {
      uint8_t estado; // 0 Jugando, 1 Partida Terminada
      bool gana;
      uint16_t cuerpo[SNK_N]; // Anillo: De La Cola A La Cabeza
      uint16_t cola;
      uint16_t largo;
      uint16_t comida;
      uint16_t sinComer;
      uint8_t ocupa[SNK_N];
      unsigned long finAt;
      uint16_t fila[SNK_N];
      uint16_t dist[SNK_N];
      uint16_t camino[SNK_N];
      uint8_t virt[SNK_N];
    };
    static SnkMem *snkM = NULL;
    static uint32_t snkRecord = 0;
    static uint32_t snkPartidas = 0;

    static inline int snkElem(int i)
    {
      return snkM->cuerpo[(snkM->cola + i) % SNK_N];
    }

    static int snkVecino(int c, int d)
    {
      int x = c % SNK_COLS, y = c / SNK_COLS;
      switch (d)
      {
      case 0:
        y--;
        break;
      case 1:
        x++;
        break;
      case 2:
        y++;
        break;
      default:
        x--;
        break;
      }
      if (x < 0 || x >= SNK_COLS || y < 0 || y >= SNK_ROWS)
        return -1;
      return y * SNK_COLS + x;
    }

    // Distancias Desde Una Casilla Sin Cruzar Las Bloqueadas. Las Que No Se Alcanzan Quedan En 0xFFFF
    static void snkBfs(const uint8_t *bloq, int desde)
    {
      for (int i = 0; i < SNK_N; i++)
        snkM->dist[i] = 0xFFFF;
      int ini = 0, fin = 0;
      snkM->fila[fin++] = desde;
      snkM->dist[desde] = 0;
      while (ini < fin)
      {
        int c = snkM->fila[ini++];
        for (int d = 0; d < 4; d++)
        {
          int n = snkVecino(c, d);
          if (n < 0 || snkM->dist[n] != 0xFFFF || bloq[n])
            continue;
          snkM->dist[n] = snkM->dist[c] + 1;
          snkM->fila[fin++] = n;
        }
      }
    }

    // Reconstruye En snkM->Camino El Camino Hasta Una Casilla, Tras Un snkBfs. Devuelve Los Pasos, -1 Si No Llega
    static int snkCaminoA(int hasta)
    {
      if (snkM->dist[hasta] == 0xFFFF)
        return -1;
      int L = snkM->dist[hasta];
      int c = hasta;
      for (int k = L - 1; k >= 0; k--)
      {
        snkM->camino[k] = c;
        for (int d = 0; d < 4; d++)
        {
          int n = snkVecino(c, d);
          if (n >= 0 && snkM->dist[n] == k)
          {
            c = n;
            break;
          }
        }
      }
      return L;
    }

    // Tras Seguir El Camino De L Pasos Y Comerse La Comida, ¿La Cabeza Todavía Llega A La Cola?
    static bool snkSegura(int L)
    {
      int largo = snkM->largo;
      memset(snkM->virt, 0, sizeof(snkM->virt));
      for (int i = L - 1; i < largo + L; i++)
        snkM->virt[i < largo ? snkElem(i) : snkM->camino[i - largo]] = 1;
      int cabeza = snkM->camino[L - 1];
      int cola = (L - 1 < largo) ? snkElem(L - 1) : snkM->camino[L - 1 - largo];
      snkM->virt[cola] = 0;
      snkBfs(snkM->virt, cabeza);
      return snkM->dist[cola] != 0xFFFF;
    }

    // Lo Mismo Para Un Solo Paso Sin Comer
    static bool snkSalidaLibre(int n)
    {
      if (snkM->largo < 2)
        return true;
      memset(snkM->virt, 0, sizeof(snkM->virt));
      for (int i = 1; i < snkM->largo; i++)
        snkM->virt[snkElem(i)] = 1;
      snkM->virt[n] = 1;
      int cola = snkElem(1);
      snkM->virt[cola] = 0;
      snkBfs(snkM->virt, n);
      return snkM->dist[cola] != 0xFFFF;
    }

    // Casilla A La Que Va La Cabeza. -1 = No Tiene A Dónde Ir
    static int snkElige()
    {
      int cabeza = snkElem(snkM->largo - 1);
      int cola = snkElem(0);
      int cand[4], nc = 0;
      for (int d = 0; d < 4; d++)
      {
        int n = snkVecino(cabeza, d);
        if (n >= 0 && (!snkM->ocupa[n] || n == cola))
          cand[nc++] = n;
      }
      if (!nc)
        return -1;

      if ((int)(esp_random() % 1000) < SNK_ERR + snkM->largo / 2)
        return cand[esp_random() % nc];

      memcpy(snkM->virt, snkM->ocupa, sizeof(snkM->virt));
      snkBfs(snkM->virt, cabeza);
      int L = snkCaminoA(snkM->comida);
      if (L > 0 && snkSegura(L))
        return snkM->camino[0];

      int mejor = -1, mejorD = -1;
      for (int i = 0; i < nc; i++)
      {
        if (!snkSalidaLibre(cand[i]))
          continue;
        int d = abs(cand[i] % SNK_COLS - snkM->comida % SNK_COLS) + abs(cand[i] / SNK_COLS - snkM->comida / SNK_COLS);
        if (d > mejorD)
        {
          mejorD = d;
          mejor = cand[i];
        }
      }
      return mejor >= 0 ? mejor : cand[0];
    }

    static void snkCelda(int c, uint16_t col)
    {
      tft.fillRect(SNK_FX + (c % SNK_COLS) * SNK_C, SNK_FY + (c / SNK_COLS) * SNK_C, SNK_C - 1, SNK_C - 1, col);
    }

    static void snkFoot()
    {
      char izq[24], der[16];
      uint32_t rec = snkRecord > snkM->largo ? snkRecord : snkM->largo;
      snprintf(izq, sizeof(izq), "LON %u REC %lu", snkM->largo, (unsigned long)rec);
      snprintf(der, sizeof(der), "PART %lu", (unsigned long)snkPartidas);
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(190);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(izq, 4, 153);
      tft.setTextPadding(120);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(der, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    static void snkTextoFin()
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(3);
      tft.setTextPadding(0);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(snkM->gana ? TFT_GREEN : TFT_RED, TFT_BLACK);
      tft.drawString(snkM->gana ? "LLENO!" : "GAME OVER", 160, SNK_FY + SNK_ROWS * SNK_C / 2);
      tft.setTextDatum(TL_DATUM);
    }

    static void snkPintaTodo()
    {
      tft.fillRect(0, 26, 320, 126, TFT_BLACK);
      tft.drawFastHLine(0, 27, 320, TFT_DARKGREY);
      tft.drawFastHLine(0, SNK_FY + SNK_ROWS * SNK_C, 320, TFT_DARKGREY);
      for (int i = 0; i < snkM->largo - 1; i++)
        snkCelda(snkElem(i), TFT_GREEN);
      snkCelda(snkElem(snkM->largo - 1), TFT_WHITE);
      snkCelda(snkM->comida, TFT_RED);
      if (snkM->estado)
        snkTextoFin();
      snkFoot();
    }

    static void snkNuevaComida()
    {
      int k = esp_random() % (SNK_N - snkM->largo);
      for (int c = 0; c < SNK_N; c++)
      {
        if (!snkM->ocupa[c] && k-- == 0)
        {
          snkM->comida = c;
          return;
        }
      }
    }

    static void snkNueva()
    {
      memset(snkM->ocupa, 0, sizeof(snkM->ocupa));
      snkM->largo = SNK_LARGO0;
      snkM->cola = 0;
      for (int i = 0; i < snkM->largo; i++)
      {
        int c = (SNK_ROWS / 2) * SNK_COLS + 10 + i;
        snkM->cuerpo[i] = c;
        snkM->ocupa[c] = 1;
      }
      snkM->estado = 0;
      snkM->gana = false;
      snkM->sinComer = 0;
      snkNuevaComida();
    }

    static void snkFin(bool gana)
    {
      snkM->estado = 1;
      snkM->gana = gana;
      snkM->finAt = millis();
      if (snkM->largo > snkRecord)
        snkRecord = snkM->largo;
      snkPartidas++;
      snkTextoFin();
      snkFoot();
      ledFlash(!gana, gana, false, 150);
    }

    static void snkPaso()
    {
      int n = snkElige();
      if (n < 0)
      {
        snkFin(false);
        return;
      }
      int cabeza = snkElem(snkM->largo - 1);
      bool come = (n == snkM->comida);
      int pos = (snkM->cola + snkM->largo) % SNK_N;
      int libre = -1;
      if (come)
        snkM->largo++;
      else
      {
        libre = snkM->cuerpo[snkM->cola];
        snkM->ocupa[libre] = 0;
        snkM->cola = (snkM->cola + 1) % SNK_N;
      }
      snkM->cuerpo[pos] = n;
      snkM->ocupa[n] = 1;

      snkCelda(cabeza, TFT_GREEN);
      if (libre >= 0 && libre != n)
        snkCelda(libre, TFT_BLACK);
      snkCelda(n, TFT_WHITE);

      if (come)
      {
        snkM->sinComer = 0;
        if (snkM->largo >= SNK_N - 1)
        {
          snkFin(true);
          return;
        }
        snkNuevaComida();
        snkCelda(snkM->comida, TFT_RED);
        snkFoot();
        ledFlash(false, true, false, LED_FLASH_MS);
      }
      else if (++snkM->sinComer > SNK_SIN_COMER)
        snkFin(false);
    }

    // ===========================================================================
    // M8AX - Las Pantallas 20-29 En PC: Logica -> Dibujo Entero ->
    // printPoolData, En El Orden De Siempre
    // ===========================================================================

    static void hud(ScreenContext &c) // El pongDrawHud De Siempre: Hora Y KH/s Arriba
    {
      pongDrawHud(scr::hashOrig(c).c_str(), horaStr().c_str(), scr::hashUnit(c).c_str());
    }

    // ---- 20 CIFRAS ----
    static bool scrCifras(ScreenContext &c, bool entered)
    {
      static unsigned long lastRate = 0;
      if (!cf.init)
      {
        cf.init = true;
        cf.tiene = false;
        cf.ac = cf.fa = 0;
        cf.nextAt = millis();
        cifRate = 0.0f;
        cifWinN = 0;
        cifSolveUs = 0;
        cifSolveN = 0;
        entered = true;
      }
      if (entered)
      {
        cifWinT = millis();
        cifWinN = 0;
        lastRate = millis();
      }
      unsigned long now = millis();
      if (m8axPlazoVencido((uint32_t)now, (uint32_t)cf.nextAt))
      {
        unsigned long t0 = micros();
        cifNuevaCuenta(); // Busca La Cuenta Exacta, Con Su Presupuesto CIF_BUDGET_MS Y Sin Pasarse
        cifSolveUs += micros() - t0;
        cifSolveN++;
        cifWinN++;
        // Destello Al Resolver Cada Cuenta: Verde Si Sale Exacta, Rojo Si No,
        // Como En Mi Firmware. Faltaba Y En Cifras Los LEDs No Hacian Nada.
        ledFlash(!cf.exacto, cf.exacto, false, LED_FLASH_MS);
        cf.nextAt = millis() + CIF_PAUSA_MS;
      }
      if (now - lastRate >= 1000)
      {
        lastRate = now;
        unsigned long dtW = now - cifWinT;
        if (dtW)
          cifRate = cifWinN * 1000.0f / (float)dtW;
        cifWinN = 0;
        cifSolveN = 0;
        cifSolveUs = 0;
        cifWinT = now;
      }
      fondo(c);
      if (cf.tiene)
        cifDrawAll();
      cifDrawTop(horaStr().c_str(), scr::hashOrig(c).c_str(), scr::hashUnit(c).c_str());
      cifDrawFoot();
      scr::bottomBar(c);
      return true;
    }

    // ---- 21 HANOI ( 4 Postes, Frame-Stewart, Que Con 3 Seria Eterno ) ----
    static bool scrHanoi(ScreenContext &c, bool entered)
    {
      static Acc acc;
      if (entered || !hn.lista)
      {
        free(hn.lista);
        hn.lista = (uint8_t *)malloc(HN_MAX_MOVS);
        if (!hn.lista)
        {
          fondo(c);
          scr::bottomBar(c);
          return true;
        }
        hnNueva(HN_ALEATORIO);
      }
      acc.delta(c, entered, 10); // En La Placa El Primer Paso Era Inmediato
      int steps = 0;
      tft.on = false;
      while (acc.due(10, steps, 20)) // Bucle Original: Paso + Delay(10)
      {
        unsigned long now = millis();
        if (hn.fase == 4)
        {
          if (m8axPlazoVencido((uint32_t)now, (uint32_t)hn.hasta))
            hnNueva(HN_ALEATORIO);
        }
        else if (hnPaso(now))
        {
          // Disco Aterrizado: Destello Con La Mascara Del Disco, Como En Mi
          // Firmware. Faltaba ( Se Tiraba El Retorno De hnPaso ) Y En Hanoi No Se
          // Encendia Ningun LED.
          int c = hn.disco % 7 + 1;
          ledFlash(c & 1, c & 2, c & 4, LED_FLASH_MS);
        }
      }
      tft.on = true;
      hnCampo();
      hnHud(scr::hashOrig(c).c_str(), horaStr().c_str(), scr::hashUnit(c).c_str());
      hnTextos();
      if (hn.fase == 4)
      {
        tft.setTextFont(1);
        tft.setTextSize(2);
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextDatum(TC_DATUM);
        tft.drawString("RESUELTO!", 160, 28);
        tft.setTextDatum(TL_DATUM);
      }
      scr::bottomBar(c);
      return true;
    }

    // ---- 22 TETRIS ( La CPU Mira 2 Piezas, ttPlan ) ----
    static bool scrTetris(ScreenContext &c, bool entered)
    {
      static Acc acc;
      uint8_t b[TT_ROWS][TT_COLS];
      if (!tt.init)
      {
        tt.init = 1;
        tt.record = 0;
        tt.partidas = 0;
        ttNueva(b);
      }
      else
        ttCarga(b);
      acc.delta(c, entered, 0); // Lo Siguiente Toca En Start + ttPasoMs(), Como En La Placa
      int steps = 0;
      tft.on = false;
      if (!tt.estado)
      {
        while (acc.due((double)ttPasoMs(), steps, 8))
          ttPaso(b);
      }
      else if (millis() - tt.finAt >= TT_FIN_MS)
      {
        ttNueva(b);
        acc.acc = 0;
      }
      tft.on = true;
      fondo(c);
      ttPintaTodo(b);
      hud(c);
      scr::bottomBar(c);
      ttGuarda(b);
      return true;
    }

    // ---- 23 AJEDREZ ( El Motor Entero: TT, PVS/LMR/nula/futility Y Eval De Medio juego/final ) ----
    static bool scrAjedrez(ScreenContext &c, bool entered)
    {
      if (!ch.init)
      {
        if (!chMemAlloc())
        {
          fondo(c);
          scr::bottomBar(c);
          return true;
        }
        ch.init = true;
        chNuevaPartida(true);
      }
      else if (entered)
      {
        // Al Salir, En La Placa Se Soltaba El Motor ( TT, Killers E
        // Historial ). La Partida, El Marcador Y El Log Se Quedan.
        chMemLibera();
        if (!chMemAlloc())
        {
          fondo(c);
          scr::bottomBar(c);
          return true;
        }
      }
      unsigned long now = millis();
      tft.on = false;
      if (ch.estado == 0)
      {
        if (m8axPlazoVencido((uint32_t)now, (uint32_t)ch.siguiente))
        {
          ChMove m;
          if (chElegir(ch.g, m, CH_PROF, CH_TIEMPO_MS, ch.hist, ch.nHist))
            chJuega(m);
          else
            chFin(2, 0);
        }
      }
      else if (now - ch.finAt >= CH_FIN_MS)
        chNuevaPartida(false);
      tft.on = true;
      chPintaTodo();
      hud(c);
      tft.fillCircle(160, 7, 2, chTT ? TFT_GREEN : TFT_RED);
      scr::bottomBar(c);
      return true;
    }

    // ---- 24 GALAXIAN ( Y Si, Los Disparos Matan: Colision Bala-Alien De galFrame ) ----
    static bool scrGalaxian(ScreenContext &c, bool entered)
    {
      static Acc acc;
      if (entered || !galM)
      {
        free(galM);
        galM = (GalMem *)malloc(sizeof(GalMem));
        if (!galM)
        {
          fondo(c);
          scr::bottomBar(c);
          return true;
        }
        galNueva();
      }
      acc.delta(c, entered, GAL_FRAME_MS);
      int steps = 0;
      tft.on = false;
      while (acc.due(GAL_FRAME_MS, steps, 8))
        galFrame(millis());
      tft.on = true;
      fondo(c);
      galPintaTodo();
      // Balas Y Explosiones: En La Placa Las Iba Pintando galFrame A Trozos.
      for (int i = 0; i < GAL_MAXB; i++)
        if (galM->bp[i].on)
          tft.fillRect(galM->bp[i].x, galM->bp[i].y, 2, 6, TFT_YELLOW);
      for (int i = 0; i < GAL_MAXE; i++)
        if (galM->be[i].on)
          tft.fillRect(galM->be[i].x, galM->be[i].y, 2, 5, TFT_RED);
      for (int i = 0; i < GAL_MAXX; i++)
      {
        GalExp *e = &galM->ex[i];
        if (!e->ttl)
          continue;
        uint16_t col = (e->ttl & 1) ? TFT_YELLOW : TFT_RED;
        tft.fillRect(e->x + e->w / 3, e->y, e->w / 3, e->h, col);
        tft.fillRect(e->x, e->y + e->h / 3, e->w, e->h / 3, col);
      }
      if ((galM->estado == 0 || galM->estado == 3) &&
          !m8axPlazoVencido((uint32_t)millis(), (uint32_t)galM->inmuneHasta))
        galDibujaNave(galM->nx, TFT_CYAN); // Recien Salido E Inmune: En Cian, Como En galFrame
      if (galM->estado == 2)
        galTextoFin();
      hud(c);
      scr::bottomBar(c);
      return true;
    }

    // ---- 25 NEMESIS ----
    static bool scrNemesis(ScreenContext &c, bool entered)
    {
      static Acc acc;
      if (entered || !nemM)
      {
        free(nemM);
        nemM = (NemMem *)malloc(sizeof(NemMem));
        if (!nemM)
        {
          fondo(c);
          scr::bottomBar(c);
          return true;
        }
        nemNueva();
      }
      acc.delta(c, entered, NEM_FRAME_MS);
      int steps = 0;
      tft.on = false;
      while (acc.due(NEM_FRAME_MS, steps, 8))
        nemFrame(millis());
      tft.on = true;
      fondo(c);
      nemPintaTodo(); // Repinta El Fb De 4bpp Entero Y Lo Vuelca, Con Textos Y La Barra De Power-Ups
      hud(c);
      scr::bottomBar(c);
      return true;
    }

    // ---- 26 ASTEROIDES ----
    static bool scrAsteroides(ScreenContext &c, bool entered)
    {
      static Acc acc;
      if (entered || !astM)
      {
        free(astM);
        astM = (AstMem *)malloc(sizeof(AstMem));
        if (!astM)
        {
          fondo(c);
          scr::bottomBar(c);
          return true;
        }
        astInit();
      }
      acc.delta(c, entered, AST_FRAME_MS);
      int steps = 0;
      tft.on = false;
      while (acc.due(AST_FRAME_MS, steps, 8))
        astFrame((uint32_t)millis()); // Un Fotograma Mas: Actualiza Y Compone El Fb Con Sus Estelas
      tft.on = true;
      fondo(c);
      astEmpujar();
      astTextos(true);
      hud(c);
      scr::bottomBar(c);
      return true;
    }

    // ---- 27 PONG ----
    static bool scrPong(ScreenContext &c, bool entered)
    {
      static Acc acc;
      if (!pg.init)
      {
        pg.init = true;
        pg.lp = pg.rp = (PONG_YT + 2 + PONG_YB - PONG_PH) / 2.0f;
        pg.sL = pg.sR = 0;
        pongServe((esp_random() & 1) ? 1 : -1);
        entered = true;
      }
      double dms = acc.delta(c, entered, 0);
      float dt = (float)(dms / 16.667);
      if (dt > 3.0f)
        dt = 3.0f; // El Tope De Siempre, Que Si No La Bola Atraviesa La Pala
      unsigned long now = millis();
      bool serving = !m8axPlazoVencido((uint32_t)now, (uint32_t)pg.serveAt);
      pongMoveAI(pg.lp, !serving && pg.vx < 0, PONG_LX + PONG_PW, pg.lerr, dt);
      pongMoveAI(pg.rp, !serving && pg.vx > 0, PONG_RX - PONG_BS, pg.rerr, dt);
      if (!serving && dt > 0)
      {
        int steps = (int)ceilf(dt * fabsf(pg.vx) / 3.0f);
        if (steps < 1)
          steps = 1;
        for (int i = 0; i < steps; i++)
        {
          float vxAntes = pg.vx;
          bool punto = pongStep(dt / steps);
          // Golpe De Pala: Los 3 LEDs A Tope PONG_LED_MS, Como En Mi Firmware.
          // Faltaba Y En Pong Los LEDs No Hacian Nada.
          if (!punto && ((vxAntes < 0) != (pg.vx < 0)))
            ledFlash(true, true, true, PONG_LED_MS);
          if (punto)
            break;
        }
      }
      if (pg.sL > 999999 || pg.sR > 999999)
        pg.sL = pg.sR = 0;
      pongDrawField();
      tft.fillRect(PONG_LX, (int)(pg.lp + 0.5f), PONG_PW, PONG_PH, TFT_WHITE);
      tft.fillRect(PONG_RX, (int)(pg.rp + 0.5f), PONG_PW, PONG_PH, TFT_WHITE);
      tft.fillRect((int)pg.bx, (int)pg.by, PONG_BS, PONG_BS, TFT_WHITE);
      pongDrawScores();
      hud(c);
      scr::bottomBar(c);
      return true;
    }

    // ---- 28 KRAKOUT ----
    static bool scrKrakout(ScreenContext &c, bool entered)
    {
      static Acc acc;
      if (!bk.init)
      {
        bk.init = true;
        brkNewGame();
        entered = true;
      }
      double dms = acc.delta(c, entered, 0);
      float dt = (float)(dms / 16.667);
      if (dt > 3.0f)
        dt = 3.0f;
      unsigned long now = millis();
      bool serving = !m8axPlazoVencido((uint32_t)now, (uint32_t)bk.serveAt);
      tft.on = false;
      if (bk.clearUntil && m8axPlazoVencido((uint32_t)now, (uint32_t)bk.clearUntil))
      {
        bk.clearUntil = 0;
        bk.level++;
        if (bk.lives < BRK_LIVES)
          bk.lives++;
        brkBuildLevel();
        brkServe();
        serving = true;
      }
      {
        float tc, spd;
        if (serving || bk.clearUntil)
        {
          tc = 160;
          spd = 2.0f;
        }
        else if (bk.vy > 0)
        {
          tc = brkPredict() - bk.aim * (BRK_PW / 2.0f) + bk.err;
          spd = 5.0f;
        }
        else
        {
          tc = bk.bx + BRK_BS / 2.0f;
          spd = 2.2f;
        }
        float tx = tc - BRK_PW / 2.0f;
        if (tx < 0)
          tx = 0;
        if (tx > 320 - BRK_PW)
          tx = 320 - BRK_PW;
        float d = tx - bk.px, m = spd * dt;
        if (d > m)
          d = m;
        else if (d < -m)
          d = -m;
        bk.px += d;
        if (bk.px < 0)
          bk.px = 0;
        if (bk.px > 320 - BRK_PW)
          bk.px = 320 - BRK_PW;
      }
      if (serving)
      {
        bk.bx = bk.px + BRK_PW / 2.0f - BRK_BS / 2.0f;
        bk.by = BRK_PY - BRK_BS;
      }
      else if (!bk.clearUntil && dt > 0)
      {
        float sp = sqrtf(bk.vx * bk.vx + bk.vy * bk.vy);
        int steps = (int)ceilf(dt * sp / 2.0f);
        if (steps < 1)
          steps = 1;
        for (int i = 0; i < steps; i++)
        {
          int ev = brkStep(dt / steps);
          // LEDs Como En Mi Firmware: Ladrillo Rojo, Pala Los 3 A Tope. Faltaba
          // Mirar Los Eventos Y No Hacian Nada.
          if (ev & BRK_EV_LADRILLO)
            ledFlash(true, false, false, PONG_LED_MS);
          if (ev & BRK_EV_PALA)
            ledFlash(true, true, true, PONG_LED_MS);
          if (ev & BRK_EV_PERDIDA)
          {
            bk.lives--;
            if (bk.lives < 0)
            {
              bk.level = 1;
              bk.lives = BRK_LIVES;
              bk.score = 0;
              brkBuildLevel();
            }
            brkServe();
            break;
          }
          if (bk.left <= 0)
          {
            bk.clearUntil = now + 1200;
            ledFlash(true, true, true, 400); // Destello Largo Al Limpiar El Nivel, Como En Mi Firmware
            break;
          }
        }
      }
      tft.on = true;
      fondo(c);
      brkDrawAllBricks();
      tft.fillRect((int)(bk.px + 0.5f), BRK_PY, BRK_PW, BRK_PH, TFT_WHITE);
      tft.fillRect((int)bk.bx, (int)bk.by, BRK_BS, BRK_BS, TFT_WHITE);
      {
        char izq[28], der[28];
        int vidas = bk.lives < 0 ? 0 : bk.lives;
        snprintf(izq, sizeof(izq), "N%02d V%d %lu", bk.level, vidas, bk.score);
        snprintf(der, sizeof(der), "%s %s", scr::hashOrig(c).c_str(), scr::hashUnit(c).c_str());
        brkDrawHud(izq, der);
      }
      scr::bottomBar(c);
      return true;
    }

    // ---- 29 SNAKE ( BFS Buscando Camino Seguro, Como El Mio ) ----
    static bool scrSnake(ScreenContext &c, bool entered)
    {
      static Acc acc;
      if (entered || !snkM)
      {
        free(snkM);
        snkM = (SnkMem *)malloc(sizeof(SnkMem));
        if (!snkM)
        {
          fondo(c);
          scr::bottomBar(c);
          return true;
        }
        memset(snkM, 0, sizeof(SnkMem));
        snkNueva();
      }
      acc.delta(c, entered, SNK_PASO_MS);
      int steps = 0;
      tft.on = false;
      if (!snkM->estado)
      {
        while (acc.due(SNK_PASO_MS, steps, 8) && !snkM->estado)
          snkPaso();
      }
      else if (millis() - snkM->finAt >= SNK_FIN_MS)
      {
        snkNueva();
        acc.acc = 0;
      }
      tft.on = true;
      fondo(c);
      snkPintaTodo();
      hud(c);
      scr::bottomBar(c);
      return true;
    }

  } // Namespace

  bool drawBlk2(ScreenContext &c)
  {
    if (c.screenIndex < 20 || c.screenIndex > 29)
      return false;
    g_virtMs = (uint32_t)(c.timeSec * 1000.0);
    g_syncReal = std::chrono::steady_clock::now();
    tft.c = &c;
    tft.on = true;
    bool entered = scr::entered(c);
    switch (c.screenIndex)
    {
    case 20:
      return scrCifras(c, entered);
    case 21:
      return scrHanoi(c, entered);
    case 22:
      return scrTetris(c, entered);
    case 23:
      return scrAjedrez(c, entered);
    case 24:
      return scrGalaxian(c, entered);
    case 25:
      return scrNemesis(c, entered);
    case 26:
      return scrAsteroides(c, entered);
    case 27:
      return scrPong(c, entered);
    case 28:
      return scrKrakout(c, entered);
    default:
      return scrSnake(c, entered);
    }
  }

} // Namespace M8ax