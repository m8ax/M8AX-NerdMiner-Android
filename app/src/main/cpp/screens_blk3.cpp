// M8AX - Pantallas 30 A 39, Como En Mi Firmware ( Esp23_2432s028r.cpp )
// 30 FlappyHash, 31 Doom, 32 Life, 33 Fractales, 34 Fractal 3D,
// 35 Atractores, 36 Galaxias, 37 Lluvia, 38 Acuario, 39 Demoscene.
// Los Motores Van Como En La CYD: Constantes, Paletas, Formulas Y
// Velocidades. Debajo Hay Una Capa Que Pasa Lo Que Piden A TFT_eSPI
// ( fillRect, drawString, pushColors... ) A c.gfx, Colores RGB565 Con
// C565(). En La CYD Cada Pantalla Iba En Su Bucle De 5 s; Aqui Un Paso
// Por Frame Con c.timeSec Y Entered(C) Hace De hasChangedScreen.
// printPoolData() Es Scr::bottomBar(C).
// Ojo Con Fractales Y Atractores: Misma Formula, Pero A Ritmo Medido Y
// Guardando El Cuadro Hecho. Si No, La Ventana Se Queda Pensando.
#include "screens_common.hpp"
#include "leds.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

namespace m8ax
{
  namespace
  {

    ScreenContext *G = nullptr;
    bool g_suppress = false; // Mueve El Estado Pero No Pinta, Que Luego Se Repinta Entero

    unsigned long millis() { return (unsigned long)(G ? G->timeSec * 1000.0 : 0.0); }
    // Micros() De Verdad: En Android La CPU Tiene Potencia Y Las
    // Animaciones De Calculo Van A Lo Que De La CPU, Sin El Ritmo
    // Fingido Del ESP32. Cada Pantalla Se Da Su Presupuesto Por Frame
    // Para No Ahogar El Dibujo Ni Robar Al Minero.
    uint32_t micros()
    {
      return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(
                 std::chrono::steady_clock::now().time_since_epoch())
          .count();
    }
    // Presupuesto De Calculo Por Frame En Las Pantallas Pesadas.
    constexpr uint32_t PRESUPUESTO_US = 4000;
    uint32_t esp_random()
    {
      static std::mt19937 rng((uint32_t)std::chrono::steady_clock::now()
                                  .time_since_epoch()
                                  .count() ^
                              (uint32_t)std::time(nullptr));
      return rng();
    }
    template <typename T>
    T constrain(T v, T a, T b) { return v < a ? a : (v > b ? b : v); }

    constexpr uint16_t TFT_BLACK = 0x0000, TFT_WHITE = 0xFFFF, TFT_YELLOW = 0xFFE0,
                       TFT_CYAN = 0x07FF, TFT_GREEN = 0x07E0, TFT_MAGENTA = 0xF81F,
                       TFT_ORANGE = 0xFDA0, TFT_RED = 0xF800;
    constexpr int TL_DATUM = 0, TC_DATUM = 1, TR_DATUM = 2, ML_DATUM = 3,
                  MC_DATUM = 4, MR_DATUM = 5, BL_DATUM = 6, BC_DATUM = 7, BR_DATUM = 8;
    constexpr int LED_PIN = 0, LED_PIN_G = 1, LED_PIN_B = 2, LOW = 0, HIGH = 1;
    void digitalWrite(int pin, int level) { gameLedWrite(pin, level); }
    void pongLeds(bool on) { gameLedSet(on, on, on); }
    void ledFlash(bool r, bool g, bool b, int ms) { gameLedFlash(r, g, b, ms); }
    struct SerialStub
    {
      template <typename... A>
      void printf(const char *, A...) {}
      template <typename... A>
      void println(A...) {}
    };
    SerialStub Serial;

    // De Mi Firmware, L378: Mirar Si Un Plazo De Millis() Ya Vencio, Sin Que La Vuelta Del Contador La Lie
    static inline bool m8axPlazoVencido(uint32_t ahoraMs, uint32_t limiteMs)
    {
      const uint32_t d = ahoraMs - limiteMs;
      return d < 0x80000000UL || (uint32_t)(limiteMs - ahoraMs) > 600000UL;
    }

    // M8AX - TFT_eSPI Sobre c.gfx ( Solo Lo Que Usan Estos Motores )
    // Fuente 1: Size 1 = 8 px, Size 2 = 16 px. El Padding Tapa El Fondo Hasta
    // Ese Ancho Segun El Datum, Como TFT_eSPI.
    struct TftShim
    {
      uint16_t fg = TFT_WHITE, bg = TFT_BLACK;
      bool hasBg = false;
      int textSize = 1, datum = TL_DATUM, padding = 0;
      int wx = 0, wy = 0, ww = 320, wh = 240;
      long cursor = 0;

      void setFreeFont(const void *) {}
      void setTextFont(int) {}
      void setTextSize(int s) { textSize = s; }
      void setTextColor(uint16_t c)
      {
        fg = c;
        bg = c;
        hasBg = false;
      }
      void setTextColor(uint16_t c, uint16_t b)
      {
        fg = c;
        bg = b;
        hasBg = true;
      }
      void setTextPadding(int p) { padding = p; }
      void setTextDatum(int d) { datum = d; }
      uint16_t color565(uint8_t r, uint8_t g, uint8_t b)
      {
        return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
      }
      void fillRect(int x, int y, int w, int h, uint16_t c)
      {
        if (!g_suppress && G)
          G->gfx.fillRect(x, y, w, h, c565(c));
      }
      void fillCircle(int x, int y, int r, uint16_t c)
      {
        if (!g_suppress && G)
          G->gfx.fillCircle(x, y, r, c565(c));
      }
      void drawPixel(int x, int y, uint16_t c)
      {
        if (!g_suppress && G)
          G->gfx.pixel(x, y, c565(c));
      }
      void drawLine(int x0, int y0, int x1, int y1, uint16_t c)
      {
        if (!g_suppress && G)
          G->gfx.line(x0, y0, x1, y1, c565(c));
      }
      void drawString(const char *s, int x, int y)
      {
        if (g_suppress || !G)
          return;
        int sz = textSize * 8, align = datum % 3, va = datum / 3;
        int ty = va == 1 ? y - sz / 2 : (va == 2 ? y - sz : y);
        if (hasBg)
        {
          int bw = padding > 0 ? padding : G->gfx.textWidth(s, sz);
          int bx = align == 1 ? x - bw / 2 : (align == 2 ? x - bw : x);
          G->gfx.fillRect(bx, ty, bw, sz, c565(bg));
        }
        G->gfx.text(x, ty, s, sz, c565(fg), align);
      }
      void drawString(const std::string &s, int x, int y) { drawString(s.c_str(), x, y); }
      void startWrite() {}
      void endWrite() {}
      void setAddrWindow(int x, int y, int w, int h)
      {
        wx = x;
        wy = y;
        ww = w;
        wh = h;
        cursor = 0;
      }
      void pushColors(const uint16_t *buf, int len, bool)
      {
        for (int i = 0; i < len; i++, cursor++)
        {
          if (g_suppress || !G || ww <= 0)
            continue;
          int px = wx + int(cursor % ww), py = wy + int(cursor / ww);
          G->gfx.pixel(px, py, c565(buf[i]));
        }
      }
    };
    TftShim tft;

    // pongDrawHud() De Mi Firmware, L8043: Hora A La Izquierda Y Hashrate A
    // La Derecha, Size 2 En Y=9. Si Pasa De 999.99 KH/s Sale La Unidad Que
    // Toque ( MH/s... ), Como hashOrig(). En La 30-39 No Hay KH/s Impreso,
    // Todo Es Texto: Antes De Escribir Tapo El Hueco Con Negro
    // ( x=166..316, Y=9..25; En lifeDrawHud/nbdDrawHud/demHud Y=153..169;
    // Doom Y=158..166, Tam 1 ). Si No, Asoma El KH/s Viejo Bajo El MH/s.
    static void pongDrawHud(const char *hash, const char *hora)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(100);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(hora, 4, 9);
      char b[24];
      snprintf(b, sizeof(b), "%s %s", hash, scr::hashUnit(*G).c_str());
      tft.setTextPadding(150);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(b, 316, 9);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

    std::string horaAhora()
    {
      std::tm tm = scr::localNow();
      char b[16];
      snprintf(b, sizeof(b), "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
      return b;
    }
    std::string hashDer(ScreenContext &c) { return scr::hashOrig(c) + " " + scr::hashUnit(c); }
    void stripBlack(int y, int h) { G->gfx.fillRect(0, y, 320, h, c565(0x0000)); }
    // Vuelca Un Cuadro RGB565 Ya Guardado ( Escala Entera ), Por Tramos Del Mismo Color
    void blit565(const uint16_t *buf, int x0, int y0, int w, int h, int scale = 1)
    {
      for (int y = 0; y < h; y++)
      {
        int x = 0;
        while (x < w)
        {
          int x1 = x + 1;
          while (x1 < w && buf[y * w + x1] == buf[y * w + x])
            x1++;
          G->gfx.fillRect(x0 + x * scale, y0 + y * scale, (x1 - x) * scale, scale,
                          c565(buf[y * w + x]));
          x = x1;
        }
      }
    }

    // ===== BAN_FONT: Letras 5x7 Del Scroller De La Demoscene ( De Mi Firmware L14436-14475, Tal Cual ) =====
    // Letras De 5x7: El Primer Byte Es El Carácter Y Los Otros Cinco Las Columnas (El Bit 0 Es La Fila De Arriba)
    static const uint8_t BAN_FONT[][6] = {
        {' ', 0x00, 0x00, 0x00, 0x00, 0x00},
        {'-', 0x08, 0x08, 0x08, 0x08, 0x08},
        {'.', 0x00, 0x60, 0x60, 0x00, 0x00},
        {'/', 0x20, 0x10, 0x08, 0x04, 0x02},
        {'0', 0x3E, 0x51, 0x49, 0x45, 0x3E},
        {'1', 0x00, 0x42, 0x7F, 0x40, 0x00},
        {'2', 0x72, 0x49, 0x49, 0x49, 0x46},
        {'3', 0x21, 0x41, 0x49, 0x4D, 0x33},
        {'4', 0x18, 0x14, 0x12, 0x7F, 0x10},
        {'5', 0x27, 0x45, 0x45, 0x45, 0x39},
        {'6', 0x3C, 0x4A, 0x49, 0x49, 0x31},
        {'7', 0x41, 0x21, 0x11, 0x09, 0x07},
        {'8', 0x36, 0x49, 0x49, 0x49, 0x36},
        {'9', 0x46, 0x49, 0x49, 0x29, 0x1E},
        {':', 0x00, 0x36, 0x36, 0x00, 0x00},
        {'A', 0x7C, 0x12, 0x11, 0x12, 0x7C},
        {'H', 0x7F, 0x08, 0x08, 0x08, 0x7F},
        {'K', 0x7F, 0x08, 0x14, 0x22, 0x41},
        {'M', 0x7F, 0x02, 0x0C, 0x02, 0x7F},
        {'X', 0x63, 0x14, 0x08, 0x14, 0x63},
        {'B', 0x7F, 0x49, 0x49, 0x49, 0x36},
        {'C', 0x3E, 0x41, 0x41, 0x41, 0x22},
        {'D', 0x7F, 0x41, 0x41, 0x22, 0x1C},
        {'E', 0x7F, 0x49, 0x49, 0x49, 0x41},
        {'G', 0x3E, 0x41, 0x49, 0x49, 0x7A},
        {'I', 0x00, 0x41, 0x7F, 0x41, 0x00},
        {'J', 0x20, 0x40, 0x41, 0x3F, 0x01},
        {'L', 0x7F, 0x40, 0x40, 0x40, 0x40},
        {'N', 0x7F, 0x04, 0x08, 0x10, 0x7F},
        {'O', 0x3E, 0x41, 0x41, 0x41, 0x3E},
        {'R', 0x7F, 0x09, 0x19, 0x29, 0x46},
        {'S', 0x46, 0x49, 0x49, 0x49, 0x31},
        {'T', 0x01, 0x01, 0x7F, 0x01, 0x01},
        {'U', 0x3F, 0x40, 0x40, 0x40, 0x3F},
        {'V', 0x1F, 0x20, 0x40, 0x20, 0x1F},
        {'P', 0x7F, 0x09, 0x09, 0x09, 0x06},
        {'Y', 0x07, 0x08, 0x70, 0x08, 0x07},
        {'s', 0x48, 0x54, 0x54, 0x54, 0x24}};

// ===== 30 FLAPPYHASH, EL MOTOR TAL CUAL ( Mi Firmware L19464-20115 ) =====
// >>> FLAPPYHASH MOTOR
#define FH_W 320
#define FH_H 120
#define FH_Y0 28 // El HUD De Arriba Ocupa Hasta La 26 Y El De Abajo Empieza En La 150
#define FH_FRAME_MS 30
#define FH_SLICE_MS 5000 // Tandas De 5 s, Como En Las Demas
#define FH_NR 4          // Racks Vivos A La Vez
#define FH_NP 32         // Particulas
#define FH_NS 18         // Estrellas
#define FH_PW 28         // Ancho Del Rack
#define FH_CAPH 6        // Alto De La Tapa Del Rack
#define FH_ESP 112       // Distancia Entre Racks
#define FH_SUELO 10      // Alto De La Cadena De Bloques
#define FH_BX 72         // x Fija Del Pajaro
#define FH_BH 14         // Alto Del Pajaro
#define FH_SEGF 18       // Ancho De Los Edificios Lejanos
#define FH_SEGN 30       // Ancho De Los Edificios Cercanos
#define FH_G 0.30f
#define FH_SALTO (-3.3f)
#define FH_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

    // Digitos 3x5 ( 3 Bits Por Fila, De Arriba A Abajo )
    static const uint16_t FH_DIG[10] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF};
    // Cuanto Se Recorta Cada Fila Del Pajaro Por Los Lados Para Que Quede En Forma De Pastilla
    static const uint8_t FH_PILL[FH_BH] = {4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4};
    // Colores De Las Particulas Segun Lo Que Les Queda De Vida ( 4 Niveles )
    static const uint16_t FH_PCOL[4][4] = {
        {FH_RGB(90, 30, 0), FH_RGB(200, 90, 0), FH_RGB(255, 170, 20), FH_RGB(255, 230, 120)},
        {FH_RGB(60, 60, 80), FH_RGB(120, 120, 150), FH_RGB(190, 190, 210), FH_RGB(255, 255, 255)},
        {FH_RGB(110, 20, 10), FH_RGB(230, 50, 20), FH_RGB(255, 150, 30), FH_RGB(255, 240, 120)},
        {FH_RGB(10, 80, 40), FH_RGB(30, 170, 80), FH_RGB(80, 255, 120), FH_RGB(200, 255, 220)}};

    struct FhRack
    {
      float x;
      int16_t gy; // Centro De La Abertura
      uint8_t gap, flash, vivo, pasado;
      uint16_t id;
    };

    struct FhPart
    {
      float x, y, vx, vy;
      uint8_t vida, tipo; // 0 Dorada, 1 Blanca, 2 Explosion, 3 Verde
    };

    struct FhStar
    {
      float x;
      uint8_t y, capa;
    };

    struct FhMem
    {
      uint16_t linea[FH_W]; // La Primera: Alineada A 4 Para Rellenar De 2 En 2 Pixeles
      FhRack rk[FH_NR];
      FhPart pt[FH_NP];
      FhStar es[FH_NS];
      float y, vy, vel, scF, scN, scS, sigX;
      int16_t ultGy;
      uint8_t nd, dg[6], estado, aleteo, flash, ipt, record; // Dg: 0-9 Cifras, 10 = Punto Decimal
      uint16_t despiste, finTimer, sigId;
      uint32_t puntos, frame;
      char tIzq[16], tCen[14], tDer[16];
    };
    static FhMem *fhM = NULL;
    static uint32_t fhMejor = 0; // Record ( Fuera Del Heap: Sobrevive A Salir De La Pantalla )
    static uint32_t fhPartidas = 0;

    static inline uint32_t fhRnd(uint32_t n) { return esp_random() % n; }
    static inline float fhRf() { return (esp_random() & 0xFFFF) * (1.0f / 65535.0f); }

    static inline uint32_t fhHash(uint32_t v)
    {
      v ^= v >> 16;
      v *= 0x7feb352dU;
      v ^= v >> 15;
      v *= 0x846ca68bU;
      v ^= v >> 16;
      return v;
    }

    static inline void fhSpan(uint16_t *L, int xa, int xb, uint16_t c)
    {
      if (xa < 0)
        xa = 0;
      if (xb > FH_W)
        xb = FH_W;
      while (xa < xb)
        L[xa++] = c;
    }

    static inline void fhPx(uint16_t *L, int x, uint16_t c)
    {
      if ((unsigned)x < FH_W)
        L[x] = c;
    }

    // El Pajaro Lleva El Hashrate Encima. En La CYD Era El Entero De KH/s;
    // En PC Pongo El Numero De Arriba, Sin Unidad: "24.04" En MH/s,
    // "999.99" En KH/s. Es Scr::hashOrig(C). Hasta 6 Glifos Con El Punto
    // ( Codigo 10 En Dg[] ).
    static void fhPonHash(const char *s)
    {
      FhMem &m = *fhM;
      int n = 0;
      for (const char *p = s; *p && n < 6; p++)
      {
        if (*p >= '0' && *p <= '9')
          m.dg[n++] = (uint8_t)(*p - '0');
        else if (*p == '.' || *p == ',')
          m.dg[n++] = 10;
      }
      if (n < 1)
      {
        m.dg[0] = 0;
        n = 1;
      }
      m.nd = (uint8_t)n;
    }

    // Ancho Del Pajaro: Margen 4 + Glifos ( Cifra: Celda 8; Punto: Celda 4 )
    // - Hueco Final + Margen 4. Con 4 Cifras Da 38, Como En La CYD; Con
    // "24.04" Da 42 Y Con "999.99", 50.
    static inline int fhAncho()
    {
      int w = 6;
      for (int k = 0; k < fhM->nd; k++)
        w += fhM->dg[k] == 10 ? 4 : 8;
      return w;
    }

    static void fhChispa(float x, float y, float vx, float vy, uint8_t vida, uint8_t tipo)
    {
      FhMem &m = *fhM;
      for (int k = 0; k < FH_NP; k++)
      {
        FhPart &p = m.pt[m.ipt];
        m.ipt = (m.ipt + 1) % FH_NP;
        if (!p.vida)
        {
          p.x = x;
          p.y = y;
          p.vx = vx;
          p.vy = vy;
          p.vida = vida;
          p.tipo = tipo;
          return;
        }
      }
    }

    static void fhNuevoRack()
    {
      FhMem &m = *fhM;
      for (int i = 0; i < FH_NR; i++)
      {
        FhRack &r = m.rk[i];
        if (r.vivo)
          continue;
        int gap = 56 - (int)(m.puntos / 2);
        if (gap < 44)
          gap = 44;
        int lo = gap / 2 + 6, hi = FH_H - FH_SUELO - gap / 2 - 6;
        int gy = m.ultGy + (int)fhRnd(89) - 44; // Cambia Como Mucho 44 px Respecto Al Anterior
        if (gy < lo)
          gy = lo;
        if (gy > hi)
          gy = hi;
        r.x = m.sigX;
        r.gy = gy;
        r.gap = (uint8_t)gap;
        r.flash = 0;
        r.vivo = 1;
        r.pasado = 0;
        r.id = m.sigId++;
        m.ultGy = gy;
        return;
      }
    }

    static void fhNuevaPartida()
    {
      FhMem &m = *fhM;
      m.y = 52.0f;
      m.vy = 0;
      m.vel = 1.9f;
      m.estado = 0;
      m.aleteo = 0;
      m.flash = 0;
      m.despiste = 0;
      m.finTimer = 0;
      m.record = 0;
      m.puntos = 0;
      m.ultGy = 58;
      m.sigX = 250.0f;
      for (int i = 0; i < FH_NR; i++)
        m.rk[i].vivo = 0;
      for (int i = 0; i < FH_NP; i++)
        m.pt[i].vida = 0;
      fhPartidas++;
    }

    static void fhInit()
    {
      FhMem &m = *fhM;
      memset(&m, 0, sizeof(FhMem));
      m.nd = 4; // "0.00" Hasta El Primer fhPonHash De Scr30 (En El Mismo Frame)
      m.dg[0] = 0;
      m.dg[1] = 10;
      m.dg[2] = 0;
      m.dg[3] = 0;
      for (int i = 0; i < FH_NS; i++)
      {
        m.es[i].x = (float)fhRnd(FH_W);
        m.es[i].y = (uint8_t)fhRnd(70);
        m.es[i].capa = (uint8_t)fhRnd(3);
      }
      m.scF = (float)fhRnd(500);
      m.scN = (float)fhRnd(500);
      fhNuevaPartida();
    }

    // La CPU Decide Si Aletea: Se Mantiene Rebotando En La Parte Baja De La Abertura Del Siguiente Rack
    static bool fhIA()
    {
      FhMem &m = *fhM;
      if (m.despiste)
      {
        m.despiste--;
        return false;
      }
      int izq = FH_BX - fhAncho() / 2;
      int tgy = 58;
      float mx = 1e9f;
      for (int i = 0; i < FH_NR; i++)
        if (m.rk[i].vivo && m.rk[i].x + FH_PW + 2 > izq && m.rk[i].x < mx)
        {
          mx = m.rk[i].x;
          tgy = m.rk[i].gy;
        }
      return (m.y + m.vy + 0.15f) > (float)(tgy + 9);
    }

    static bool fhChoca()
    {
      FhMem &m = *fhM;
      int bw = fhAncho();
      int l = FH_BX - bw / 2 + 3, rr = FH_BX + bw / 2 - 3;
      int t = (int)m.y - 6, b = (int)m.y + 6;
      if (b >= FH_H - FH_SUELO)
        return true;
      for (int i = 0; i < FH_NR; i++)
      {
        const FhRack &r = m.rk[i];
        if (!r.vivo)
          continue;
        int x0 = (int)r.x, gt = r.gy - r.gap / 2, gb = r.gy + r.gap / 2;
        bool cuerpo = rr > x0 && l < x0 + FH_PW;
        bool tapa = rr > x0 - 2 && l < x0 + FH_PW + 2;
        if (t < gt && (cuerpo || (b > gt - FH_CAPH && tapa)))
          return true;
        if (b > gb && (cuerpo || (t < gb + FH_CAPH && tapa)))
          return true;
      }
      return false;
    }

    static void fhExplota()
    {
      FhMem &m = *fhM;
      m.estado = 1;
      m.finTimer = 75;
      m.flash = 3;
      for (int i = 0; i < 36; i++)
      {
        float a = fhRf() * 6.2832f, v = 0.4f + fhRf() * 2.8f;
        fhChispa((float)FH_BX, m.y, cosf(a) * v, sinf(a) * v, 14 + fhRnd(18), 2);
      }
      for (int i = 0; i < 8; i++)
        fhChispa((float)FH_BX, m.y, (fhRf() - 0.5f) * 2.0f, -1.0f - fhRf() * 2.0f, 20 + fhRnd(10), 1);
      if (m.puntos > fhMejor)
      {
        fhMejor = m.puntos;
        m.record = 1;
      }
      Serial.printf("M8AX - FlappyHash: Partida %lu | Racks %lu | Record %lu\n",
                    (unsigned long)fhPartidas, (unsigned long)m.puntos, (unsigned long)fhMejor);
    }

    static void fhActualizar()
    {
      FhMem &m = *fhM;
      m.frame++;
      if (m.aleteo)
        m.aleteo--;
      if (m.flash)
        m.flash--;

      // Parallax Y Estrellas
      m.scF += m.vel * 0.25f;
      m.scN += m.vel * 0.5f;
      m.scS += m.vel;
      for (int i = 0; i < FH_NS; i++)
      {
        FhStar &s = m.es[i];
        s.x -= (0.1f + 0.1f * s.capa) * (m.vel + 0.3f);
        if (s.x < 0)
        {
          s.x += FH_W;
          s.y = (uint8_t)fhRnd(70);
        }
      }

      if (m.estado == 0)
      {
        int pt = m.puntos > 40 ? 40 : (int)m.puntos;
        m.vel += ((1.9f + pt * 0.03f) - m.vel) * 0.05f;

        // Se Despista Cada Tanto ( Mas A Menudo Cuanto Mas Lejos Llega )
        if (!m.despiste && fhRnd(100000) < 60 + m.puntos * 4)
          m.despiste = 10 + fhRnd(18);

        if (fhIA())
        {
          m.vy = FH_SALTO;
          m.aleteo = 6;
          for (int i = 0; i < 3; i++)
            fhChispa((float)FH_BX - 4 + fhRnd(9), m.y + 7, -m.vel * 0.6f + (fhRf() - 0.5f), 0.5f + fhRf() * 0.8f, 8 + fhRnd(6), 1);
        }
        m.vy += FH_G;
        m.y += m.vy;
        if (m.y < 7.0f)
        {
          m.y = 7.0f;
          if (m.vy < 0)
            m.vy = 0;
        }

        // Estela Dorada
        fhChispa((float)(FH_BX - fhAncho() / 2), m.y + (fhRf() - 0.5f) * 6.0f, -m.vel - 0.3f, (fhRf() - 0.5f) * 0.3f, 12 + fhRnd(10), 0);

        // Racks
        m.sigX -= m.vel;
        if (m.sigX <= FH_W + 2)
        {
          fhNuevoRack();
          m.sigX += FH_ESP;
        }
        int izq = FH_BX - fhAncho() / 2;
        for (int i = 0; i < FH_NR; i++)
        {
          FhRack &r = m.rk[i];
          if (!r.vivo)
            continue;
          r.x -= m.vel;
          if (r.flash)
            r.flash--;
          if (r.x + FH_PW + 4 < 0)
          {
            r.vivo = 0;
            continue;
          }
          if (!r.pasado && r.x + FH_PW + 2 < izq + 2)
          {
            r.pasado = 1;
            r.flash = 12;
            m.puntos++;
            for (int k = 0; k < 10; k++)
            {
              float a = k * 0.6283f, v = 0.8f + fhRf() * 1.2f;
              fhChispa(r.x + FH_PW / 2, (float)r.gy, cosf(a) * v - m.vel * 0.5f, sinf(a) * v, 14 + fhRnd(10), 3);
            }
          }
        }

        if (fhChoca())
          fhExplota();
      }
      else
      {
        m.vel *= 0.9f;
        if (m.finTimer && --m.finTimer == 0)
          fhNuevaPartida();
      }

      // Particulas
      for (int i = 0; i < FH_NP; i++)
      {
        FhPart &p = m.pt[i];
        if (!p.vida)
          continue;
        p.x += p.vx;
        p.y += p.vy;
        if (p.tipo == 2)
          p.vy += 0.05f;
        p.vida--;
        if (p.x < -2 || p.x > FH_W + 2 || p.y < -2 || p.y > FH_H)
          p.vida = 0;
      }
    }

    // ---- Pintado: Una Linea Cada Vez ----

    static void fhRackLinea(uint16_t *L, int y, const FhRack &r, uint32_t frame)
    {
      int gt = r.gy - r.gap / 2, gb = r.gy + r.gap / 2, x0 = (int)r.x;
      bool arriba = y < gt, abajo = (y >= gb) && (y < FH_H - FH_SUELO);
      if (!arriba && !abajo)
        return;
      bool tapa = arriba ? (y >= gt - FH_CAPH) : (y < gb + FH_CAPH);
      bool filoGap = arriba ? (y == gt - 1) : (y == gb);
      bool filoExt = tapa && (arriba ? (y == gt - FH_CAPH) : (y == gb + FH_CAPH - 1));
      int xa = tapa ? x0 - 2 : x0, xb = tapa ? x0 + FH_PW + 2 : x0 + FH_PW;
      if (xb <= 0 || xa >= FH_W)
        return;
      uint16_t borde = r.flash ? FH_RGB(110, 255, 150) : (tapa ? FH_RGB(140, 170, 230) : FH_RGB(96, 120, 170));
      uint16_t cuerpo = r.flash ? FH_RGB(40, 90, 66) : (tapa ? FH_RGB(52, 64, 96) : FH_RGB(34, 42, 64));
      if (filoGap || filoExt)
      {
        fhSpan(L, xa, xb, borde);
        return;
      }
      fhSpan(L, xa, xb, borde);
      fhSpan(L, xa + 1, xb - 1, cuerpo);
      if (tapa)
        return;
      int f = y & 7;
      if (f == 0)
        fhSpan(L, xa + 1, xb - 1, FH_RGB(16, 20, 34)); // Ranura Entre Servidores
      else if (f == 3 || f == 4)
      {
        int row = y >> 3;
        for (int k = 0; k < 2; k++)
        {
          uint32_t s = (r.id * 5 + row * 7 + k * 3 + (frame >> 4) * (k + 2)) & 7;
          uint16_t c = s < 5 ? FH_RGB(40, 255, 100) : (s < 7 ? FH_RGB(255, 170, 30) : FH_RGB(255, 50, 40));
          int lx = x0 + 5 + k * 5;
          fhSpan(L, lx, lx + 2, c);
        }
        if (f == 3)
          for (int vx = x0 + 17; vx < x0 + FH_PW - 4; vx += 2)
            fhPx(L, vx, FH_RGB(70, 84, 118)); // Rejilla De Ventilacion
      }
    }

    static void fhPajaroLinea(uint16_t *L, int y)
    {
      FhMem &m = *fhM;
      if (m.estado)
        return;
      int bw = fhAncho(), izq = FH_BX - bw / 2, top = (int)(m.y + 0.5f) - FH_BH / 2;
      int r = y - top;
      if (r >= -4 && r < 0 && m.aleteo)
      {
        static const uint8_t wd[4] = {1, 3, 5, 6};
        fhSpan(L, izq + 4, izq + 4 + wd[r + 4], FH_RGB(215, 240, 255));
      }
      if (r >= FH_BH && r < FH_BH + 4 && !m.aleteo)
      {
        static const uint8_t wd[4] = {6, 5, 3, 1};
        fhSpan(L, izq + 4, izq + 4 + wd[r - FH_BH], FH_RGB(215, 240, 255));
      }
      if (r < 0 || r >= FH_BH)
        return;
      int ins = FH_PILL[r], a = izq + ins, b = izq + bw - ins;
      uint16_t borde = FH_RGB(140, 60, 0);
      uint16_t cuerpo = r < 4 ? FH_RGB(255, 225, 90) : (r < 10 ? FH_RGB(255, 190, 25) : FH_RGB(235, 135, 10));
      if (r == 0 || r == FH_BH - 1)
        fhSpan(L, a, b, borde);
      else
      {
        fhSpan(L, a, b, cuerpo);
        fhPx(L, a, borde);
        fhPx(L, b - 1, borde);
      }
      if (r >= 2 && r < 12)
      {
        int dr = (r - 2) >> 1, dx = izq + 4;
        for (int k = 0; k < m.nd; k++)
        {
          if (m.dg[k] == 10) // Punto Decimal: 2x2 Abajo Del Todo (Filas 10-11)
          {
            if (r >= 10)
              fhSpan(L, dx, dx + 2, FH_RGB(70, 25, 0));
            dx += 4;
            continue;
          }
          uint16_t g = FH_DIG[m.dg[k]];
          for (int c = 0; c < 3; c++)
            if ((g >> ((4 - dr) * 3 + (2 - c))) & 1)
              fhSpan(L, dx + c * 2, dx + c * 2 + 2, FH_RGB(70, 25, 0));
          dx += 8;
        }
      }
    }

    static void fhLinea(int y, int offF, int offN, int offS, const uint8_t *hF, const uint8_t *hN)
    {
      FhMem &m = *fhM;
      uint16_t *L = m.linea;
      const int suelo = FH_H - FH_SUELO;

      // Cielo Nocturno Con Degradado
      uint16_t cielo = m.flash ? FH_RGB(200, 200, 225) : FH_RGB(6 + y * 50 / 110, 8 + y * 14 / 110, 30 + y * 50 / 110);
      uint32_t cc = ((uint32_t)cielo << 16) | cielo;
      uint32_t *d = (uint32_t *)L;
      for (int i = 0; i < FH_W / 2; i++)
        d[i] = cc;

      // Estrellas
      if (!m.flash)
        for (int i = 0; i < FH_NS; i++)
          if (m.es[i].y == y)
          {
            uint16_t c = m.es[i].capa == 0 ? FH_RGB(60, 70, 130) : (m.es[i].capa == 1 ? FH_RGB(130, 140, 190) : FH_RGB(255, 255, 255));
            if (m.es[i].capa == 2 && ((m.frame + i * 7) & 31) < 3)
              c = FH_RGB(120, 120, 160);
            fhPx(L, (int)m.es[i].x, c);
          }

      // Rascacielos Lejanos
      {
        int base = -(offF % FH_SEGF);
        for (int s = 0; s < 24 && base + s * FH_SEGF < FH_W; s++)
          if (y >= suelo - hF[s] && y < suelo)
            fhSpan(L, base + s * FH_SEGF, base + (s + 1) * FH_SEGF - 1, FH_RGB(28, 22, 62));
      }

      // Rascacielos Cercanos Con Ventanas
      {
        int base = -(offN % FH_SEGN), s0 = offN / FH_SEGN;
        for (int s = 0; s < 24 && base + s * FH_SEGN < FH_W; s++)
        {
          int t = suelo - hN[s];
          if (y < t || y >= suelo)
            continue;
          int x0 = base + s * FH_SEGN;
          fhSpan(L, x0, x0 + FH_SEGN - 2, FH_RGB(13, 11, 34));
          int ry = y - t;
          if (ry >= 4 && (ry % 7) < 2)
            for (int k = 0; k < 3; k++)
              if ((fhHash((s0 + s) * 5 + k + (ry / 7) * 131) & 3) == 0)
                fhSpan(L, x0 + 4 + k * 8, x0 + 8 + k * 8, FH_RGB(255, 210, 110));
        }
      }

      // Cadena De Bloques
      if (y >= suelo)
      {
        int gr = y - suelo, u = offS % 28;
        for (int x = 0; x < FH_W; x++)
        {
          uint16_t c;
          if (u < 24)
          {
            if (gr == 0)
              c = FH_RGB(110, 140, 220);
            else if (gr == 1)
              c = FH_RGB(70, 95, 170);
            else if (gr == FH_SUELO - 1)
              c = FH_RGB(20, 26, 60);
            else if ((gr == 4 || gr == 5) && u >= 5 && u < 10)
              c = FH_RGB(255, 190, 20); // El Nonce
            else
              c = FH_RGB(36, 48, 96);
          }
          else
            c = (gr == 4 || gr == 5) ? FH_RGB(90, 120, 200) : FH_RGB(8, 8, 20);
          L[x] = c;
          if (++u == 28)
            u = 0;
        }
      }

      // Racks
      for (int i = 0; i < FH_NR; i++)
        if (m.rk[i].vivo)
          fhRackLinea(L, y, m.rk[i], m.frame);

      // Particulas
      for (int i = 0; i < FH_NP; i++)
      {
        const FhPart &p = m.pt[i];
        if (!p.vida)
          continue;
        int py = (int)p.y;
        bool grande = p.tipo == 2 && p.vida > 16;
        if (py == y || (grande && py + 1 == y))
        {
          uint16_t c = FH_PCOL[p.tipo][p.vida >> 3];
          fhPx(L, (int)p.x, c);
          if (grande)
            fhPx(L, (int)p.x + 1, c);
        }
      }

      fhPajaroLinea(L, y);
    }

    static void fhPintar()
    {
      FhMem &m = *fhM;
      int offF = (int)m.scF, offN = (int)m.scN, offS = (int)m.scS;
      uint8_t hF[24], hN[24];
      int sF = offF / FH_SEGF, sN = offN / FH_SEGN;
      for (int s = 0; s < 24; s++)
      {
        hF[s] = (uint8_t)(14 + fhHash(sF + s) % 34);
        hN[s] = (uint8_t)(10 + fhHash((sN + s) * 3 + 1) % 30);
      }
      tft.startWrite();
      tft.setAddrWindow(0, FH_Y0, FH_W, FH_H);
      for (int y = 0; y < FH_H; y++)
      {
        fhLinea(y, offF, offN, offS, hF, hN);
        tft.pushColors(m.linea, FH_W, true);
      }
      tft.endWrite();
    }

    static void fhFrame()
    {
      fhActualizar();
      fhPintar();
    }

    // Los Tres Textos De Abajo, Solo Se Repintan Si Cambian
    static void fhTextos(bool forzar)
    {
      FhMem &m = *fhM;
      char izq[16], cen[14], der[16];
      snprintf(izq, sizeof(izq), "Pts %lu", (unsigned long)m.puntos);
      if (m.estado && m.record)
        snprintf(cen, sizeof(cen), "RECORD!");
      else if (m.estado)
        snprintf(cen, sizeof(cen), "CRASH!");
      else
        snprintf(cen, sizeof(cen), "Rec %lu", (unsigned long)fhMejor);
      snprintf(der, sizeof(der), "Part %lu", (unsigned long)fhPartidas);
      bool a = forzar || strcmp(izq, m.tIzq) != 0, b = forzar || strcmp(cen, m.tCen) != 0, c = forzar || strcmp(der, m.tDer) != 0;
      if (!a && !b && !c)
        return;
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      if (a)
      {
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setTextPadding(100);
        tft.setTextDatum(TL_DATUM);
        tft.drawString(izq, 4, 151);
        strcpy(m.tIzq, izq);
      }
      if (b)
      {
        tft.setTextColor(m.estado ? TFT_ORANGE : TFT_CYAN, TFT_BLACK);
        tft.setTextPadding(90);
        tft.setTextDatum(TC_DATUM);
        tft.drawString(cen, 160, 151);
        strcpy(m.tCen, cen);
      }
      if (c)
      {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextPadding(96);
        tft.setTextDatum(TR_DATUM);
        tft.drawString(der, 316, 151);
        strcpy(m.tDer, der);
      }
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }
// <<< FLAPPYHASH MOTOR

// ===== 31 DOOM, EL MOTOR TAL CUAL ( Mi Firmware L15607-16152 ) =====
// >>> DOOM MOTOR
#define DM_W 320
#define DM_H 152 // El HUD De Abajo Ocupa El Resto, Como En Los Fractales
#define DM_COLW 2
#define DM_COLS (DM_W / DM_COLW)
#define DM_N 16
#define DM_NEN 8
#define DM_NWP 9
#define DM_SLICE_MS 5000
#define DM_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

    // 0 = Vacío; 1 Ladrillo, 2 Metal, 3 Piedra, 4 Carne
    static const uint8_t DM_MAP[DM_N][DM_N] = {
        {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
        {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
        {1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 1},
        {1, 0, 0, 0, 0, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 3, 0, 4, 4, 0, 3, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 3, 0, 4, 0, 0, 0, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 3, 0, 0, 4, 4, 3, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 1},
        {1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 1},
        {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
        {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
        {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}};

    // Recorrido De Ida Y Vuelta: Pasillos, Puerta Este De La Sala Central, Puerta Oeste Y Vuelta
    static const float DM_WP[DM_NWP][2] = {{2.5f, 2.5f}, {13.5f, 2.5f}, {13.5f, 7.5f}, {10.5f, 7.5f}, {7.5f, 8.5f}, {2.5f, 8.5f}, {2.5f, 13.5f}, {13.5f, 13.5f}, {13.5f, 9.5f}};
    static const float DM_SPAWN[DM_NEN][2] = {{6.5f, 1.5f}, {10.5f, 3.5f}, {12.5f, 5.5f}, {8.5f, 7.5f}, {3.5f, 10.5f}, {6.5f, 12.5f}, {11.5f, 12.5f}, {12.5f, 10.5f}};

    struct DmEn
    {
      float x, y;
      int8_t hp;
      uint8_t estado; // 0 Vivo, 1 Cayendo, 2 Muerto Esperando Reaparecer
      uint32_t t;
      uint32_t flash;
    };

    struct DmMem
    {
      float px, py, ang;
      uint8_t wp;
      int8_t wpDir;
      uint16_t kills;
      float paso;
      uint32_t disparoSig, armaHasta, ultimo;
      uint8_t evDisparo, evKill, evWp;
      DmEn en[DM_NEN];
      uint8_t tex[4][256];
      uint16_t pal[4][64];
      uint32_t techo[DM_H], suelo[DM_H]; // Cada Uno Son Dos Píxeles Iguales ( Columna De 2 px )
      uint32_t col[DM_H];
    };
    static DmMem *dmM = NULL;

    struct DmSpr
    {
      int8_t i;
      uint8_t tipo, sombra;
      bool blanco, sangre;
      int cl, cr, top, h;
      float dist;
    };

    static void dmInit()
    {
      DmMem &d = *dmM;
      memset(&d, 0, sizeof(DmMem));

      // Texturas De 16x16 ( Intensidad 0..255 ) Generadas Por Código
      for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
          int n = (x * 7 + y * 13 + x * y) & 31;
          int v;
          if ((y & 7) == 0 || ((x + ((y >> 3) & 1) * 8) & 15) == 0) // Ladrillo
            v = 70;
          else
            v = 175 + n;
          d.tex[0][y * 16 + x] = v;

          v = 170 + (n >> 2); // Metal Con Remaches
          if (x == 0 || y == 0)
            v = 80;
          else if (y == 8)
            v = 125;
          if ((x == 3 || x == 12) && (y == 3 || y == 12))
            v = 250;
          d.tex[1][y * 16 + x] = v;

          v = 140 + n * 2; // Piedra Con Juntas
          if (y == 7 || y == 15 || (x == 7 && y < 7) || (x == 3 && y > 7))
            v = 75;
          d.tex[2][y * 16 + x] = v;

          v = 110 + ((x ^ y) & 15) * 8; // Carne Con Venas
          if (x % 5 == 0)
            v = v * 2 / 3;
          d.tex[3][y * 16 + x] = v;
        }
      static const uint8_t base[4][3] = {{175, 105, 70}, {100, 120, 150}, {125, 125, 112}, {170, 38, 32}};
      for (int t = 0; t < 4; t++)
        for (int l = 0; l < 64; l++)
          d.pal[t][l] = DM_RGB(base[t][0] * l / 63, base[t][1] * l / 63, base[t][2] * l / 63);

      // Techo Oscuro Y Suelo Marrón, Más Claros Cuanto Más Cerca
      for (int y = 0; y < DM_H; y++)
      {
        uint32_t c = 0;
        if (y < DM_H / 2)
        {
          int v = 10 + y * 34 / (DM_H / 2);
          uint16_t p = DM_RGB(v, v, v + v / 3);
          d.techo[y] = p | ((uint32_t)p << 16);
        }
        else
        {
          int v = 22 + (y - DM_H / 2) * 70 / (DM_H / 2);
          uint16_t p = DM_RGB(v, v * 7 / 10, v / 2);
          d.suelo[y] = p | ((uint32_t)p << 16);
        }
        (void)c;
      }

      for (int i = 0; i < DM_NEN; i++)
      {
        d.en[i].x = DM_SPAWN[i][0];
        d.en[i].y = DM_SPAWN[i][1];
        d.en[i].hp = 3;
      }
      d.px = DM_WP[0][0];
      d.py = DM_WP[0][1];
      d.ang = 0;
      d.wp = 1;
      d.wpDir = 1;
    }

    // ¿Hay Línea De Visión Libre Entre Dos Puntos?
    static bool dmLibre(float x1, float y1, float x2, float y2)
    {
      float dx = x2 - x1, dy = y2 - y1;
      int n = (int)(sqrtf(dx * dx + dy * dy) / 0.12f) + 1;
      for (int k = 1; k < n; k++)
      {
        float t = (float)k / n;
        if (DM_MAP[(int)(y1 + dy * t)][(int)(x1 + dx * t)])
          return false;
      }
      return true;
    }

    static float dmNorm(float a)
    {
      while (a > 3.14159265f)
        a -= 6.2831853f;
      while (a < -3.14159265f)
        a += 6.2831853f;
      return a;
    }

    // La CPU Juega: Apunta, Dispara, O Sigue El Recorrido
    static void dmUpdate(uint32_t now, float dt)
    {
      DmMem &d = *dmM;

      for (int i = 0; i < DM_NEN; i++)
      {
        DmEn &e = d.en[i];
        if (e.estado == 1 && m8axPlazoVencido(now, e.t))
        {
          e.estado = 2;
          e.t = now + 6000 + (esp_random() % 4000);
        }
        else if (e.estado == 2 && m8axPlazoVencido(now, e.t))
        {
          e.estado = 0;
          e.hp = 3;
        }
      }

      // Objetivo: El Demonio Vivo Más Cercano Que Se Ve
      int obj = -1;
      float mejorD = 99.0f, dif = 0;
      for (int i = 0; i < DM_NEN; i++)
      {
        DmEn &e = d.en[i];
        if (e.estado != 0)
          continue;
        float ex = e.x - d.px, ey = e.y - d.py;
        float dist = sqrtf(ex * ex + ey * ey);
        if (dist > 8.0f || dist >= mejorD)
          continue;
        float a = dmNorm(atan2f(ey, ex) - d.ang);
        if (fabsf(a) > 0.8f || !dmLibre(d.px, d.py, e.x, e.y))
          continue;
        obj = i;
        mejorD = dist;
        dif = a;
      }

      float giro = 3.2f * dt, vel = 0;
      if (obj >= 0)
      {
        d.ang += (dif > giro) ? giro : (dif < -giro ? -giro : dif);
        if (fabsf(dif) < 0.07f && m8axPlazoVencido(now, d.disparoSig))
        {
          d.disparoSig = now + 300 + (esp_random() & 127);
          d.armaHasta = now + 90;
          d.evDisparo = 1;
          DmEn &e = d.en[obj];
          e.hp--;
          e.flash = now + 90;
          if (e.hp <= 0)
          {
            e.estado = 1;
            e.t = now + 350;
            d.kills++;
            d.evKill = 1;
          }
        }
        if (mejorD > 2.6f)
          vel = 1.2f;
      }
      else
      {
        float tx = DM_WP[d.wp][0] - d.px, ty = DM_WP[d.wp][1] - d.py;
        float a = dmNorm(atan2f(ty, tx) - d.ang);
        d.ang += (a > giro) ? giro : (a < -giro ? -giro : a);
        if (fabsf(a) < 0.35f)
          vel = 2.0f;
        if (tx * tx + ty * ty < 0.09f)
        {
          int nw = d.wp + d.wpDir;
          if (nw < 0 || nw >= DM_NWP)
          {
            d.wpDir = -d.wpDir;
            nw = d.wp + d.wpDir;
          }
          d.wp = nw;
          d.evWp = 1;
        }
      }
      if (d.ang > 100.0f || d.ang < -100.0f)
        d.ang = dmNorm(d.ang);

      if (vel > 0)
      {
        float cs = cosf(d.ang), sn = sinf(d.ang);
        float nx = d.px + cs * vel * dt, ny = d.py + sn * vel * dt;
        if (!DM_MAP[(int)d.py][(int)(nx + (cs > 0 ? 0.2f : -0.2f))])
          d.px = nx;
        if (!DM_MAP[(int)(ny + (sn > 0 ? 0.2f : -0.2f))][(int)d.px])
          d.py = ny;
        d.paso += dt * 9.0f;
      }
    }

    // Un Píxel De Demonio ( Rejilla De 32x32 ). Devuelve 0 Si Es Transparente.
    static uint16_t dmSprPix(uint8_t tipo, int ux, int vy, int sombra, bool blanco, bool sangre)
    {
      static const uint8_t col[3][3] = {{165, 100, 55}, {205, 115, 125}, {195, 45, 40}};
      int r = 0, g = 0, b = 0;
      bool on = false;
      int l = 220;
      if (tipo == 2) // Cacodemonio: Una Bola Con Un Ojo Enorme
      {
        int dx = ux - 16, dy = vy - 15;
        int d2 = dx * dx + dy * dy;
        if (d2 <= 225)
        {
          on = true;
          l = 255 - d2 / 2;
          r = col[2][0];
          g = col[2][1];
          b = col[2][2];
          if (dy > 5 && dy < 12 && abs(dx) < 9 && ((ux + vy) & 3) == 0) // Dientes
            r = g = b = 230;
          if (d2 <= 30)
          {
            r = g = b = 240;
            l = 255;
            if (d2 <= 8)
            {
              r = 30;
              g = 210;
              b = 40;
            }
          }
        }
      }
      else // Humanoide: Cabeza, Cuerpo, Brazos Y Dos Patas
      {
        bool cab = ((ux - 16) * (ux - 16) + (vy - 7) * (vy - 7)) <= 28;
        bool cuerpo = (ux >= 10 && ux <= 21 && vy >= 12) && !(vy > 24 && (ux == 15 || ux == 16));
        bool brazo = (vy >= 13 && vy <= 24) && ((ux >= 5 && ux <= 9) || (ux >= 22 && ux <= 26));
        if (cab || cuerpo || brazo)
        {
          on = true;
          l = 235 - abs(ux - 16) * 5 + ((ux * 5 + vy * 3) & 15);
          r = col[tipo][0];
          g = col[tipo][1];
          b = col[tipo][2];
          if (cab && vy == 6 && (ux == 14 || ux == 18))
          {
            r = 255;
            g = 235;
            b = 40;
            l = 255;
          }
          if (tipo == 0 && vy < 4 && (ux == 13 || ux == 19)) // Cuernos
            r = g = b = 210;
        }
      }
      if (!on)
        return 0;
      if (blanco)
        r = g = b = 255;
      else if (sangre)
      {
        r = 210;
        g = 25;
        b = 10;
      }
      if (l > 255)
        l = 255;
      if (l < 0)
        l = 0;
      r = (r * l >> 8) * sombra >> 8;
      g = (g * l >> 8) * sombra >> 8;
      b = (b * l >> 8) * sombra >> 8;
      uint16_t c = DM_RGB(r, g, b);
      return c ? c : 1;
    }

    // Dibuja Todo El Fotograma, Columna A Columna
    static void dmRender(uint32_t now)
    {
      DmMem &d = *dmM;
      float dx = cosf(d.ang), dy = sinf(d.ang);
      float plx = -dy * 0.66f, ply = dx * 0.66f;

      // Demonios Visibles, Proyectados Y Ordenados Del Más Lejano Al Más Cercano
      DmSpr sp[DM_NEN];
      int ns = 0;
      float inv = 1.0f / (plx * dy - dx * ply);
      for (int i = 0; i < DM_NEN; i++)
      {
        DmEn &e = d.en[i];
        if (e.estado == 2)
          continue;
        float ex = e.x - d.px, ey = e.y - d.py;
        float tx = inv * (dy * ex - dx * ey);
        float ty = inv * (-ply * ex + plx * ey);
        if (ty < 0.25f)
          continue;
        int hh = (int)(DM_H * 0.8f / ty);
        float suelo = DM_H / 2 + DM_H * 0.5f / ty;
        if (e.estado == 1) // Cayendo: Se Encoge Mientras Se Pone Rojo
        {
          int resta = (int)(e.t - now);
          if (resta < 0)
            resta = 0;
          if (resta > 350)
            resta = 350;
          hh = (int)(hh * (0.35f + 0.65f * resta / 350.0f));
        }
        int wc = hh / DM_COLW;
        int sx = (int)((DM_COLS / 2) * (1.0f + tx / ty));
        if (wc < 2 || hh < 2 || sx + wc / 2 <= 0 || sx - wc / 2 >= DM_COLS)
          continue;
        DmSpr s;
        s.i = i;
        s.tipo = i % 3;
        int sh = 255 - (int)(ty * 22.0f);
        s.sombra = sh < 50 ? 50 : sh;
        s.blanco = !m8axPlazoVencido(now, e.flash);
        s.sangre = e.estado == 1;
        s.cl = sx - wc / 2;
        s.cr = s.cl + wc;
        s.h = hh;
        s.top = (int)suelo - hh;
        s.dist = ty;
        int k = ns++;
        while (k > 0 && sp[k - 1].dist < s.dist) // Inserción: Lejos Primero
        {
          sp[k] = sp[k - 1];
          k--;
        }
        sp[k] = s;
      }

      int bob = (int)(sinf(d.paso) * 3.0f);
      int gTop = DM_H - 58 + (bob < 0 ? -bob : bob) + (!m8axPlazoVencido(now, d.armaHasta) ? 7 : 0);
      bool fuego = !m8axPlazoVencido(now, d.armaHasta);

      tft.startWrite();
      for (int c = 0; c < DM_COLS; c++)
      {
        float cam = 2.0f * c / DM_COLS - 1.0f;
        float rdx = dx + plx * cam, rdy = dy + ply * cam;
        int mx = (int)d.px, my = (int)d.py;
        float ddx = (rdx == 0) ? 1e30f : fabsf(1.0f / rdx);
        float ddy = (rdy == 0) ? 1e30f : fabsf(1.0f / rdy);
        int stx, sty;
        float sdx, sdy;
        if (rdx < 0)
        {
          stx = -1;
          sdx = (d.px - mx) * ddx;
        }
        else
        {
          stx = 1;
          sdx = (mx + 1.0f - d.px) * ddx;
        }
        if (rdy < 0)
        {
          sty = -1;
          sdy = (d.py - my) * ddy;
        }
        else
        {
          sty = 1;
          sdy = (my + 1.0f - d.py) * ddy;
        }
        int lado = 0, tipo = 1;
        for (int it = 0; it < 32; it++)
        {
          if (sdx < sdy)
          {
            sdx += ddx;
            mx += stx;
            lado = 0;
          }
          else
          {
            sdy += ddy;
            my += sty;
            lado = 1;
          }
          if (DM_MAP[my][mx])
          {
            tipo = DM_MAP[my][mx];
            break;
          }
        }
        float perp = (lado == 0) ? sdx - ddx : sdy - ddy;
        if (perp < 0.1f)
          perp = 0.1f;
        float wx = (lado == 0) ? d.py + perp * rdy : d.px + perp * rdx;
        wx -= floorf(wx);
        int tx = (int)(wx * 16.0f) & 15;
        int lineH = (int)(DM_H / perp);
        if (lineH < 1)
          lineH = 1;
        int top = DM_H / 2 - lineH / 2;
        int bot = top + lineH;
        int sh = 255 - (int)(perp * 26.0f);
        if (sh < 30)
          sh = 30;
        if (lado == 1)
          sh = sh * 3 / 4;

        int y0 = top < 0 ? 0 : top;
        int y1 = bot > DM_H ? DM_H : bot;
        for (int y = 0; y < y0; y++)
          d.col[y] = d.techo[y];
        uint32_t step = (16u << 16) / (uint32_t)lineH;
        uint32_t tp = (uint32_t)(y0 - top) * step;
        const uint8_t *tex = d.tex[tipo - 1];
        const uint16_t *pl = d.pal[tipo - 1];
        for (int y = y0; y < y1; y++)
        {
          int lv = (tex[((tp >> 16) & 15) * 16 + tx] * sh) >> 9;
          tp += step;
          if (lv > 63)
            lv = 63;
          uint32_t cc = pl[lv];
          d.col[y] = cc | (cc << 16);
        }
        for (int y = y1; y < DM_H; y++)
          d.col[y] = d.suelo[y];

        // Demonios Por Delante De La Pared
        for (int k = 0; k < ns; k++)
        {
          DmSpr &s = sp[k];
          if (c < s.cl || c >= s.cr || s.dist >= perp)
            continue;
          int ux = ((c - s.cl) * 32) / (s.cr - s.cl);
          int ys = s.top < 0 ? 0 : s.top;
          int ye = s.top + s.h;
          if (ye > DM_H)
            ye = DM_H;
          int vstep = (32 << 8) / s.h;
          int va = (ys - s.top) * vstep;
          for (int y = ys; y < ye; y++, va += vstep)
          {
            int vy = va >> 8;
            uint16_t cc = dmSprPix(s.tipo, ux, vy > 31 ? 31 : vy, s.sombra, s.blanco, s.sangre);
            if (cc)
              d.col[y] = cc | ((uint32_t)cc << 16);
          }
        }

        // Arma Abajo En El Centro, Con Fogonazo Al Disparar
        int gx = c - DM_COLS / 2;
        if (gx > -13 && gx < 13)
        {
          int ax = gx < 0 ? -gx : gx;
          for (int y = gTop; y < DM_H; y++)
          {
            int mitad = 2 + (y - gTop) / 7;
            if (ax <= mitad)
            {
              int g = 60 + (13 - ax) * 6 - ((y - gTop) < 3 ? 25 : 0);
              if (ax == mitad)
                g = 28;
              uint16_t cc = DM_RGB(g, g, g + 12);
              d.col[y] = cc | ((uint32_t)cc << 16);
            }
          }
          if (fuego)
            for (int k = 1; k < 24; k++)
            {
              int hw = (k < 24 - k ? k : 24 - k) * 10 / 12;
              int y = gTop - k;
              if (y >= 0 && ax <= hw)
              {
                uint16_t cc = (ax <= hw / 2) ? DM_RGB(255, 235, 90) : DM_RGB(255, 140, 20);
                d.col[y] = cc | ((uint32_t)cc << 16);
              }
            }
        }

        tft.setAddrWindow(c * DM_COLW, 0, DM_COLW, DM_H);
        tft.pushColors((uint16_t *)d.col, DM_H * DM_COLW, true);
      }
      tft.endWrite();
    }
// <<< DOOM MOTOR

// ===== 32 LIFE, TAL CUAL ( Mi Firmware L8444-8583 ) =====
#define LIFE_CS 4          // Tamano De Celda En Pixeles
#define LIFE_W 80          // 320 / 4
#define LIFE_H 38          // 152 / 4 (Abajo Quedan 18 px Para Los Textos)
#define LIFE_STEP_MS 15    // ms Entre Generaciones
#define LIFE_SLICE_MS 5000 // Tandas Largas, Como En El Pong
#define LIFE_HIST 24       // Generaciones Recordadas Para Detectar Repeticion
#define LIFE_MAX_GEN 3000  // Reinicia Aunque No Se Repita
#define LIFE_PAUSE_MS 1000 // Pausa Mostrando El Dibujo Final Antes De Reiniciar
#define LIFE_N (LIFE_W * LIFE_H)

    struct LifeState
    {
      bool init;
      bool needSeed;
      uint8_t *age;   // 0 = Muerta, 1..255 = Edad (Apunta Dentro De lifeBuf)
      uint8_t *shown; // Banda De Color Pintada Ahora (0 = Negro)
      uint8_t *nx;    // Copia Temporal De lifeStep
      uint32_t gen;
      uint32_t hist[LIFE_HIST];
      uint8_t histN;
      unsigned long pauseUntil;
    };
    static LifeState lf = {false};
    static uint8_t *lifeBuf = NULL;

    static const uint16_t LIFE_COLORS[7] = {0x0000, 0xFFFF, 0x07FF, 0x07E0, 0xFFE0, 0xFD20, 0xF81F};

    static inline uint8_t lifeBand(uint8_t a)
    {
      if (a == 0)
        return 0;
      if (a == 1)
        return 1;
      if (a <= 3)
        return 2;
      if (a <= 8)
        return 3;
      if (a <= 20)
        return 4;
      if (a <= 60)
        return 5;
      return 6;
    }

    // Semilla Simetrica: Se Rellena Un Cuarto Al Azar Y Se Refleja En Los Otros Tres
    static void lifeSeed()
    {
      memset(lf.age, 0, LIFE_N);
      for (int y = 0; y < LIFE_H / 2; y++)
      {
        for (int x = 0; x < LIFE_W / 2; x++)
        {
          if (esp_random() % 100 < 25)
          {
            int x2 = LIFE_W - 1 - x;
            int y2 = LIFE_H - 1 - y;
            lf.age[y * LIFE_W + x] = 1;
            lf.age[y * LIFE_W + x2] = 1;
            lf.age[y2 * LIFE_W + x] = 1;
            lf.age[y2 * LIFE_W + x2] = 1;
          }
        }
      }
      lf.gen = 0;
      lf.histN = 0;
      memset(lf.hist, 0, sizeof(lf.hist));
    }

    // Una Generacion (Mundo Toroidal: Lo Que Sale Por Un Borde Entra Por El Contrario).
    // Devuelve Cuantas Celdas Hay Vivas Y Un Hash Del Estado Para Detectar Repeticiones.
    static int lifeStep(uint32_t &hash)
    {
      uint8_t *nx = lf.nx;
      int alive = 0;
      hash = 2166136261u;
      for (int y = 0; y < LIFE_H; y++)
      {
        int yu = ((y + LIFE_H - 1) % LIFE_H) * LIFE_W;
        int yc = y * LIFE_W;
        int yd = ((y + 1) % LIFE_H) * LIFE_W;
        for (int x = 0; x < LIFE_W; x++)
        {
          int xl = (x + LIFE_W - 1) % LIFE_W;
          int xr = (x + 1) % LIFE_W;
          int n = (lf.age[yu + xl] > 0) + (lf.age[yu + x] > 0) + (lf.age[yu + xr] > 0) +
                  (lf.age[yc + xl] > 0) + (lf.age[yc + xr] > 0) +
                  (lf.age[yd + xl] > 0) + (lf.age[yd + x] > 0) + (lf.age[yd + xr] > 0);
          uint8_t a = lf.age[yc + x];
          uint8_t r;
          if (a)
            r = (n == 2 || n == 3) ? (a < 255 ? a + 1 : 255) : 0;
          else
            r = (n == 3) ? 1 : 0;
          nx[yc + x] = r;
          if (r)
            alive++;
          hash = (hash ^ (r ? 1u : 0u)) * 16777619u;
        }
      }
      memcpy(lf.age, nx, LIFE_N);
      return alive;
    }

    // Pinta Solo Las Celdas Cuyo Color Ha Cambiado (Sin Parpadeo)
    static void lifeDrawCells(bool force)
    {
      if (force)
      {
        tft.fillRect(0, 0, 320, LIFE_H * LIFE_CS, TFT_BLACK);
        memset(lf.shown, 0, LIFE_N);
      }
      for (int y = 0; y < LIFE_H; y++)
      {
        for (int x = 0; x < LIFE_W; x++)
        {
          int i = y * LIFE_W + x;
          uint8_t b = lifeBand(lf.age[i]);
          if (b != lf.shown[i])
          {
            tft.fillRect(x * LIFE_CS, y * LIFE_CS, LIFE_CS - 1, LIFE_CS - 1, LIFE_COLORS[b]);
            lf.shown[i] = b;
          }
        }
      }
    }

    static void lifeDrawHud(const char *izq, const char *der)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(150);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(izq, 4, 153);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(der, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

// ===== 33 FRACTALES, TAL CUAL ( Mi Firmware L14711-15028 ) =====
/********************************************************************************************
 *  PANTALLA FRACTALES - Mandelbrot, Julia, Burning Ship, Tricorn Y Newton, Calculados Por El ESP32
 ********************************************************************************************/
#define FRAC_W 320
#define FRAC_H 152
#define FRAC_SLICE_MS 5000 // Tandas De 5 s Como Las Demás
#define FRAC_HOLD_MS 8000  // Tiempo Que Se Queda El Fractal Terminado Antes De Sacar Otro

    struct FracEstado
    {
      uint8_t tipo; // 0 Mandelbrot, 1 Julia, 2 Burning Ship, 3 Tricorn, 4 Newton
      float cx, cy, ancho;
      float jx, jy; // Constante C De Julia
      int iterMax;
      float escala;
      uint16_t paso; // 0..152 Filas Pintadas
      unsigned long holdHasta;
      char nombre[16];
      uint16_t pal[256];
    };

    static FracEstado fr;
    static uint16_t frLinea[FRAC_W];
    static bool fracInit = false;

    static float fracRnd() { return (esp_random() >> 8) / 16777216.0f; }

    static uint16_t fracDim(uint16_t c, int f) // Oscurece Un Color RGB565 ( F = 0..255 )
    {
      int r = ((c >> 11) & 31) * f / 255;
      int g = ((c >> 5) & 63) * f / 255;
      int b = (c & 31) * f / 255;
      return (r << 11) | (g << 5) | b;
    }

    static uint16_t fracPunto(float x, float y)
    {
      int n = 0;
      float r2 = 0;

      if (fr.tipo == 4) // ---- Newton Z^3 - 1 ----
      {
        float zx = x, zy = y;
        for (n = 0; n < 40; n++)
        {
          float z2x = zx * zx - zy * zy, z2y = 2 * zx * zy;
          float z3x = z2x * zx - z2y * zy, z3y = z2x * zy + z2y * zx;
          float nx = 2 * z3x + 1, ny = 2 * z3y;
          float ax = 3 * z2x, ay = 3 * z2y;
          float den = ax * ax + ay * ay;
          if (den < 1e-12f)
            return 0;
          zx = (nx * ax + ny * ay) / den;
          zy = (ny * ax - nx * ay) / den;
          float d0 = (zx - 1) * (zx - 1) + zy * zy;
          float d1 = (zx + 0.5f) * (zx + 0.5f) + (zy - 0.8660254f) * (zy - 0.8660254f);
          float d2 = (zx + 0.5f) * (zx + 0.5f) + (zy + 0.8660254f) * (zy + 0.8660254f);
          int raiz = -1;
          if (d0 < 1e-4f)
            raiz = 0;
          else if (d1 < 1e-4f)
            raiz = 1;
          else if (d2 < 1e-4f)
            raiz = 2;
          if (raiz >= 0)
          {
            int f = 255 - n * 22;
            if (f < 60)
              f = 60;
            return fracDim(fr.pal[raiz * 85], f);
          }
        }
        return 0;
      }

      float zx, zy, cx, cy;
      if (fr.tipo == 1) // Julia: Z Empieza En El Punto, C Fija
      {
        zx = x;
        zy = y;
        cx = fr.jx;
        cy = fr.jy;
      }
      else // Mandelbrot, Burning Ship Y Tricorn: Z Empieza En 0, C Es El Punto
      {
        zx = 0;
        zy = 0;
        cx = x;
        cy = y;
        if (fr.tipo == 0) // Atajo: Cardioide Y Bulbo Principal, Dentro Seguro
        {
          float q = (x - 0.25f) * (x - 0.25f) + y * y;
          if (q * (q + (x - 0.25f)) < 0.25f * y * y)
            return 0;
          if ((x + 1.0f) * (x + 1.0f) + y * y < 0.0625f)
            return 0;
        }
      }

      if (fr.tipo == 2) // Burning Ship
      {
        while (n < fr.iterMax)
        {
          float zx2 = zx * zx, zy2 = zy * zy;
          r2 = zx2 + zy2;
          if (r2 > 256.0f)
            break;
          zy = fabsf(2 * zx * zy) + cy;
          zx = zx2 - zy2 + cx;
          n++;
        }
      }
      else if (fr.tipo == 3) // Tricorn
      {
        while (n < fr.iterMax)
        {
          float zx2 = zx * zx, zy2 = zy * zy;
          r2 = zx2 + zy2;
          if (r2 > 256.0f)
            break;
          zy = -2 * zx * zy + cy;
          zx = zx2 - zy2 + cx;
          n++;
        }
      }
      else // Mandelbrot Y Julia
      {
        while (n < fr.iterMax)
        {
          float zx2 = zx * zx, zy2 = zy * zy;
          r2 = zx2 + zy2;
          if (r2 > 256.0f)
            break;
          zy = 2 * zx * zy + cy;
          zx = zx2 - zy2 + cx;
          n++;
        }
      }

      if (n >= fr.iterMax)
        return 0;                                   // Dentro Del Conjunto: Negro
      float mu = n + 1.0f - log2f(0.5f * logf(r2)); // Color Suave, Sin Bandas
      return fr.pal[((int)(mu * fr.escala)) & 255];
    }

    static void fracNuevo()
    {
      fr.tipo = esp_random() % 5;
      fr.paso = 0;
      fr.holdHasta = 0;
      fr.ancho = 3.4f;
      fr.cx = -0.5f;
      fr.cy = 0.0f;

      switch (fr.tipo)
      {
      case 0: // Mandelbrot: Vista Completa O Zoom A Un Sitio Famoso Con Un Poco De Azar
      {
        static const float pts[][2] = {{-0.7436f, 0.1318f}, {0.2820f, 0.0107f}, {-0.0880f, 0.6540f}, {-1.7549f, 0.0f}, {-1.9854f, 0.0f}, {-0.7269f, 0.1889f}, {-0.1600f, 1.0405f}};
        if (esp_random() % 6 != 0)
        {
          int p = esp_random() % 7;
          fr.ancho = 3.0f / (float)(1 << (2 + esp_random() % 7)); // De 0.75 A 0.012 ( El Float No Da Para Más )
          fr.cx = pts[p][0] + (fracRnd() - 0.5f) * fr.ancho * 0.4f;
          fr.cy = pts[p][1] + (fracRnd() - 0.5f) * fr.ancho * 0.4f;
        }
        strcpy(fr.nombre, "MANDELBROT");
        break;
      }
      case 1: // Julia: Constante Conocida O Una Al Azar En Un Círculo
      {
        static const float cs[][2] = {{-0.8f, 0.156f}, {-0.4f, 0.6f}, {0.285f, 0.01f}, {-0.70176f, -0.3842f}, {-0.835f, -0.2321f}, {-0.7269f, 0.1889f}, {0.355f, 0.355f}};
        if (esp_random() & 1)
        {
          int p = esp_random() % 7;
          fr.jx = cs[p][0];
          fr.jy = cs[p][1];
        }
        else
        {
          float a = fracRnd() * 6.2831853f;
          fr.jx = 0.7885f * cosf(a);
          fr.jy = 0.7885f * sinf(a);
        }
        fr.ancho = 1.8f + fracRnd() * 1.4f;
        fr.cx = (fracRnd() - 0.5f) * 0.4f;
        fr.cy = (fracRnd() - 0.5f) * 0.3f;
        strcpy(fr.nombre, "JULIA");
        break;
      }
      case 2: // Burning Ship
      {
        static const float pts[][2] = {{-1.76f, -0.03f}, {-1.65f, -0.04f}, {-1.86f, -0.005f}, {-1.62f, -0.02f}};
        if (esp_random() % 5 == 0)
        {
          fr.cx = -0.5f;
          fr.cy = -0.5f;
          fr.ancho = 3.6f;
        }
        else
        {
          int p = esp_random() % 4;
          fr.ancho = 0.4f / (float)(1 << (esp_random() % 5));
          fr.cx = pts[p][0] + (fracRnd() - 0.5f) * fr.ancho * 0.4f;
          fr.cy = pts[p][1] + (fracRnd() - 0.5f) * fr.ancho * 0.4f;
        }
        strcpy(fr.nombre, "BURNING SHIP");
        break;
      }
      case 3: // Tricorn
        fr.ancho = 0.4f + fracRnd() * 3.0f;
        fr.cx = -0.3f + (fracRnd() - 0.5f) * 1.0f;
        fr.cy = (fracRnd() - 0.5f) * 0.8f;
        strcpy(fr.nombre, "TRICORN");
        break;
      default: // Newton
        fr.ancho = 0.15f + fracRnd() * 3.5f;
        fr.cx = (fracRnd() - 0.5f) * 2.0f;
        fr.cy = (fracRnd() - 0.5f) * 1.4f;
        strcpy(fr.nombre, "NEWTON");
        break;
      }

      fr.iterMax = 60 + (int)(35.0f * log2f(3.4f / fr.ancho));
      if (fr.iterMax < 60)
        fr.iterMax = 60;
      if (fr.iterMax > 300)
        fr.iterMax = 300;
      fr.escala = 3.0f + fracRnd() * 6.0f;

      // Paleta Nueva Al Azar ( 3 Ondas De Color Con Fase Distinta )
      float pf[3], pd[3];
      for (int k = 0; k < 3; k++)
      {
        pf[k] = 1.0f + (float)(esp_random() % 2);
        pd[k] = fracRnd();
      }
      for (int i = 0; i < 256; i++)
      {
        float t = i / 255.0f;
        float r = 0.5f + 0.5f * cosf(6.2831853f * (pf[0] * t + pd[0]));
        float g = 0.5f + 0.5f * cosf(6.2831853f * (pf[1] * t + pd[1]));
        float b = 0.5f + 0.5f * cosf(6.2831853f * (pf[2] * t + pd[2]));
        fr.pal[i] = tft.color565((uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255));
      }
    }

    // Orden De Pintado Entrelazado: Primero Borroso ( Bloques De 8 Filas ), Luego Se Afina Hasta 1 Fila
    static void fracPaso(uint16_t s, int &y, int &h)
    {
      if (s < 19)
      {
        y = s * 8;
        h = 8;
      }
      else if (s < 38)
      {
        y = (s - 19) * 8 + 4;
        h = 4;
      }
      else if (s < 76)
      {
        y = (s - 38) * 4 + 2;
        h = 2;
      }
      else
      {
        y = (s - 76) * 2 + 1;
        h = 1;
      }
    }

    static void fracPintaFila(int y, int h)
    {
      float alto = fr.ancho * ((float)FRAC_H / (float)FRAC_W);
      float py = fr.cy + ((float)y / (float)FRAC_H - 0.5f) * alto;
      float dx = fr.ancho / (float)FRAC_W;
      float px = fr.cx - fr.ancho * 0.5f;
      for (int i = 0; i < FRAC_W; i++)
      {
        frLinea[i] = fracPunto(px, py);
        px += dx;
      }
      tft.startWrite();
      tft.setAddrWindow(0, y, FRAC_W, h);
      for (int k = 0; k < h; k++)
        tft.pushColors(frLinea, FRAC_W, true);
      tft.endWrite();
    }

    /****************************************************************************************************************
     *
     *   LEDs De La Pantalla Fractal
     *   ---------------------------
     *   Mientras Se Pinta Parpadean Cambiando De Color Según Lo Fino Que Va El Dibujo: Rojo En El Borroso,
     *   Luego Amarillo, Verde Y Cian Al Afinar. Al Terminar, Destello Blanco. Cuando Sale Un Fractal Nuevo,
     *   Destello Magenta. Sin Delay, El Apagado Lo Hace El Bucle Con ledApagarEn.
     *
     ****************************************************************************************************************/

    static void fracLed(bool r, bool g, bool b)
    {
      digitalWrite(LED_PIN, r ? LOW : HIGH);
      digitalWrite(LED_PIN_G, g ? LOW : HIGH);
      digitalWrite(LED_PIN_B, b ? LOW : HIGH);
    }

    static void fracLedEtapa(uint16_t paso)
    {
      if (paso < 19)
        fracLed(true, false, false);
      else if (paso < 38)
        fracLed(true, true, false);
      else if (paso < 76)
        fracLed(false, true, false);
      else
        fracLed(false, true, true);
    }

// ===== 34 FRACTAL 3D, EL MOTOR TAL CUAL ( Mi Firmware L20869-21204 ) =====
// >>> FRACTAL 3D MOTOR
#define F3_W 160
#define F3_H 60
#define F3_Y0 28 // El HUD De Arriba Ocupa Hasta La 26 Y El De Abajo Empieza En La 150
#define F3_SLICE_MS 5000
#define F3_VISTA_MS 26000
#define F3_MAXPASOS 56

    struct F3Mem
    {
      uint16_t linea[F3_W * 2];
      float ox, oy, oz, fx, fy, fz, rx, ry, rz, ux, uy, uz, lx, ly, lz;
      float ang, elev;
      uint8_t vista, nuevo;
      int fila;
      uint32_t fotograma, pasos, pasosPrev, vel, tVista, tSeg, ledOff;
      char tNom[12], tVel[20], tIt[20];
    };
    static F3Mem *f3M = NULL;

    // Por Vista: Escena ( 0 Bulbo, 1 Esponja ), Paleta, Nombre
    static const uint8_t F3_ESC[4] = {0, 1, 0, 1};
    static const uint8_t F3_PAL[4] = {0, 1, 2, 0};
    static const char *const F3_NOM[4] = {"Bulbo 3D", "Menger 3D", "Bulbo Oro", "Esponja"};
    // Por Escena: Distancia De La Cámara Y Radio De La Esfera Que Lo Envuelve
    static const float F3_RCAM[2] = {3.7f, 4.9f};
    static const float F3_RBOL[2] = {1.35f, 1.85f};
    static const float F3_PO[3][3] = {{0.00f, 0.33f, 0.67f}, {0.00f, 0.12f, 0.25f}, {0.55f, 0.40f, 0.20f}};

    static inline float f3Min(float a, float b) { return a < b ? a : b; }
    static inline float f3Max(float a, float b) { return a > b ? a : b; }
    static inline float f3Cl(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

    // Mandelbulb De Potencia 8 Sin Senos Ni Cosenos ( El Polinomio Ya Desarrollado ), Devuelve La Distancia Estimada
    static float f3Bulbo(float px, float py, float pz, float *trap)
    {
      float wx = px, wy = py, wz = pz;
      float m = wx * wx + wy * wy + wz * wz;
      float dz = 1.0f, tr = m;
      for (int i = 0; i < 4; i++)
      {
        dz = 8.0f * m * m * m * sqrtf(m) * dz + 1.0f;
        float x = wx, y = wy, z = wz;
        float x2 = x * x, y2 = y * y, z2 = z * z;
        float x4 = x2 * x2, y4 = y2 * y2, z4 = z2 * z2;
        float k3 = x2 + z2;
        float k2 = 1.0f / sqrtf(k3 * k3 * k3 * k3 * k3 * k3 * k3);
        float k1 = x4 + y4 + z4 - 6.0f * y2 * z2 - 6.0f * x2 * y2 + 2.0f * z2 * x2;
        float k4 = x2 - y2 + z2;
        wx = px + 64.0f * x * y * z * (x2 - z2) * k4 * (x4 - 6.0f * x2 * z2 + z4) * k1 * k2;
        wy = py - 16.0f * y2 * k3 * k4 * k4 + k1 * k1;
        wz = pz - 8.0f * y * k4 * (x4 * x4 - 28.0f * x4 * x2 * z2 + 70.0f * x4 * z4 - 28.0f * x2 * z2 * z4 + z4 * z4) * k1 * k2;
        m = wx * wx + wy * wy + wz * wz;
        if (m < tr)
          tr = m;
        if (m > 256.0f)
          break;
      }
      *trap = tr;
      return 0.25f * logf(m) * sqrtf(m) / dz;
    }

    static float f3Menger(float px, float py, float pz, float *trap)
    {
      float ax = fabsf(px) - 1.0f, ay = fabsf(py) - 1.0f, az = fabsf(pz) - 1.0f;
      float ox = f3Max(ax, 0.0f), oy = f3Max(ay, 0.0f), oz = f3Max(az, 0.0f);
      float d = sqrtf(ox * ox + oy * oy + oz * oz) + f3Min(f3Max(ax, f3Max(ay, az)), 0.0f);
      float s = 1.0f, tr = 1e9f;
      for (int i = 0; i < 4; i++)
      {
        float qx = px * s, qy = py * s, qz = pz * s;
        qx = qx - 2.0f * floorf(qx * 0.5f) - 1.0f;
        qy = qy - 2.0f * floorf(qy * 0.5f) - 1.0f;
        qz = qz - 2.0f * floorf(qz * 0.5f) - 1.0f;
        s *= 3.0f;
        float rx = fabsf(1.0f - 3.0f * fabsf(qx)), ry = fabsf(1.0f - 3.0f * fabsf(qy)), rz = fabsf(1.0f - 3.0f * fabsf(qz));
        float da = f3Max(rx, ry), db = f3Max(ry, rz), dc = f3Max(rz, rx);
        float c = (f3Min(da, f3Min(db, dc)) - 1.0f) / s;
        if (c > d)
          d = c;
        float q2 = qx * qx + qy * qy + qz * qz;
        if (q2 < tr)
          tr = q2;
      }
      *trap = tr;
      return d;
    }

    static inline float f3DE(int esc, float x, float y, float z, float *trap)
    {
      return esc == 0 ? f3Bulbo(x, y, z, trap) : f3Menger(x, y, z, trap);
    }

    static void f3Pal(float t, int p, float *r, float *g, float *b)
    {
      const float DOSPI = 6.2831853f;
      *r = 0.5f + 0.5f * cosf(DOSPI * (t + F3_PO[p][0]));
      *g = 0.5f + 0.5f * cosf(DOSPI * (t + F3_PO[p][1]));
      *b = 0.5f + 0.5f * cosf(DOSPI * (t + F3_PO[p][2]));
    }

    static inline uint16_t f3Rgb(float r, float g, float b)
    {
      r = f3Cl(r, 0.0f, 1.0f);
      g = f3Cl(g, 0.0f, 1.0f);
      b = f3Cl(b, 0.0f, 1.0f);
      return ((int)(r * 31.0f) << 11) | ((int)(g * 63.0f) << 5) | (int)(b * 31.0f);
    }

    // Pone La Cámara En Órbita Y Deja Calculada Su Base Y La Luz ( Que Viaja Con La Cámara )
    static void f3Camara()
    {
      F3Mem &m = *f3M;
      const float R = F3_RCAM[F3_ESC[m.vista]];
      float ce = cosf(m.elev);
      m.ox = R * ce * sinf(m.ang);
      m.oy = R * sinf(m.elev);
      m.oz = R * ce * cosf(m.ang);
      float l = 1.0f / sqrtf(m.ox * m.ox + m.oy * m.oy + m.oz * m.oz);
      m.fx = -m.ox * l;
      m.fy = -m.oy * l;
      m.fz = -m.oz * l;
      l = 1.0f / sqrtf(m.fx * m.fx + m.fz * m.fz);
      m.rx = -m.fz * l;
      m.ry = 0.0f;
      m.rz = m.fx * l;
      m.ux = m.ry * m.fz - m.rz * m.fy;
      m.uy = m.rz * m.fx - m.rx * m.fz;
      m.uz = m.rx * m.fy - m.ry * m.fx;
      float lx = -0.5f * m.rx + 0.8f * m.ux - 0.6f * m.fx;
      float ly = -0.5f * m.ry + 0.8f * m.uy - 0.6f * m.fy;
      float lz = -0.5f * m.rz + 0.8f * m.uz - 0.6f * m.fz;
      l = 1.0f / sqrtf(lx * lx + ly * ly + lz * lz);
      m.lx = lx * l;
      m.ly = ly * l;
      m.lz = lz * l;
    }

    // Una Fila Entera: Traza Los Rayos, La Deja En Linea[] Y La Manda Dos Veces A La Pantalla ( Cada Punto Es 2x2 )
    static void f3Fila(int j)
    {
      F3Mem &m = *f3M;
      const int esc = F3_ESC[m.vista], pal = F3_PAL[m.vista];
      const float rb2 = F3_RBOL[esc] * F3_RBOL[esc];
      const float c0 = m.ox * m.ox + m.oy * m.oy + m.oz * m.oz - rb2;
      const float sy = -((j + 0.5f) / F3_H * 2.0f - 1.0f) * 0.5f;
      const float foc = 1.7f;
      uint32_t pasos = 0;
      uint16_t *l = m.linea;
      for (int i = 0; i < F3_W; i++)
      {
        float sx = ((i + 0.5f) / F3_W * 2.0f - 1.0f) * 1.3333f;
        float dx = m.fx * foc + m.rx * sx + m.ux * sy;
        float dy = m.fy * foc + m.ry * sx + m.uy * sy;
        float dz = m.fz * foc + m.rz * sx + m.uz * sy;
        float il = 1.0f / sqrtf(dx * dx + dy * dy + dz * dz);
        dx *= il;
        dy *= il;
        dz *= il;
        float fondo = 0.5f + 0.5f * dy;
        float r = 0.02f + 0.05f * fondo, g = 0.02f, b = 0.06f + 0.10f * fondo;
        float bq = m.ox * dx + m.oy * dy + m.oz * dz;
        float h = bq * bq - c0;
        if (h > 0.0f)
        {
          h = sqrtf(h);
          float t = -bq - h, tmax = -bq + h;
          if (t < 0.0f)
            t = 0.0f;
          float minD = 1e9f, trap = 0.0f, px = 0.0f, py = 0.0f, pz = 0.0f;
          int n, hit = 0;
          for (n = 0; n < F3_MAXPASOS; n++)
          {
            px = m.ox + dx * t;
            py = m.oy + dy * t;
            pz = m.oz + dz * t;
            float d = f3DE(esc, px, py, pz, &trap);
            if (d < 0.0012f * t)
            {
              hit = 1;
              break;
            }
            if (d < minD)
              minD = d;
            t += d;
            if (t > tmax)
              break;
          }
          pasos += n + 1;
          if (hit)
          {
            // La Normal Sale De Cuatro Preguntas Alrededor Del Punto ( Tetraedro )
            static const float K[4][3] = {{1, -1, -1}, {-1, -1, 1}, {-1, 1, -1}, {1, 1, 1}};
            float e = 0.002f * t + 0.0004f, tt, nx = 0.0f, ny = 0.0f, nz = 0.0f;
            for (int q = 0; q < 4; q++)
            {
              float dd = f3DE(esc, px + K[q][0] * e, py + K[q][1] * e, pz + K[q][2] * e, &tt);
              nx += K[q][0] * dd;
              ny += K[q][1] * dd;
              nz += K[q][2] * dd;
            }
            pasos += 4;
            float nl = 1.0f / (sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f);
            nx *= nl;
            ny *= nl;
            nz *= nl;
            float nd = nx * m.lx + ny * m.ly + nz * m.lz;
            float dif = f3Max(nd, 0.0f);
            float ao = 1.0f - (float)n / F3_MAXPASOS;
            ao *= ao;
            float luz = (0.35f + 0.25f * ny) * ao + 0.9f * dif * (0.4f + 0.6f * ao);
            float sp = f3Max(2.0f * nd * (nx * dx + ny * dy + nz * dz) - (dx * m.lx + dy * m.ly + dz * m.lz), 0.0f);
            sp *= sp;
            sp *= sp;
            sp *= sp;
            float tc = esc == 1 ? 0.52f + 0.22f * ny + 0.12f * nx + 0.04f * t : sqrtf(trap) * 0.9f + 0.15f * t;
            float cr, cg, cb;
            f3Pal(tc, pal, &cr, &cg, &cb);
            float brillo = 0.35f * sp * ao;
            r = cr * luz + brillo;
            g = cg * luz + brillo;
            b = cb * luz + brillo;
          }
          else
          {
            // El Rayo Se Ha Ido, Pero Si Ha Pasado Cerca Del Fractal Se Lleva Un Poco De Neón
            float glow = expf(-minD * 14.0f) * 0.9f, gr, gg, gb;
            f3Pal(0.1f, pal, &gr, &gg, &gb);
            r += gr * glow;
            g += gg * glow;
            b += gb * glow;
          }
        }
        uint16_t c = f3Rgb(r, g, b);
        l[0] = c;
        l[1] = c;
        l += 2;
      }
      m.pasos += pasos;
      tft.startWrite();
      tft.setAddrWindow(0, F3_Y0 + j * 2, F3_W * 2, 2);
      tft.pushColors(m.linea, F3_W * 2, true);
      tft.pushColors(m.linea, F3_W * 2, true);
      tft.endWrite();
    }

    static void f3Init()
    {
      F3Mem &m = *f3M;
      memset(m.linea, 0, sizeof(m.linea));
      m.vista = esp_random() % 4;
      m.ang = (esp_random() % 628) / 100.0f;
      m.elev = 0.3f;
      m.fila = 0;
      m.fotograma = 0;
      m.pasos = m.pasosPrev = m.vel = m.tSeg = m.ledOff = 0;
      m.nuevo = 1;
      m.tVel[0] = m.tIt[0] = 0;
      strcpy(m.tNom, F3_NOM[m.vista]);
      m.tVista = millis();
      f3Camara();
    }

    // Destello De Los LEDs, Los Pines Son Activos En LOW
    static void f3Led(uint8_t vista, bool todos)
    {
      static const uint8_t RGB[4][3] = {{1, 0, 1}, {0, 1, 1}, {1, 1, 0}, {0, 1, 0}};
      // Color De La Vista (Blanco Si Cambia De Vista), 220/60 ms
      gameLedFlash(todos || RGB[vista][0], todos || RGB[vista][1],
                   todos || RGB[vista][2], todos ? 220 : 60);
    }

    // Avanza La Cámara Cuando Se Acaba Un Fotograma Y Cambia De Vista Si Ya Toca
    static void f3Siguiente()
    {
      F3Mem &m = *f3M;
      m.fila = 0;
      m.fotograma++;
      m.ang += 0.045f;
      m.elev = 0.12f + 0.32f * sinf(m.fotograma * 0.037f);
      if (millis() - m.tVista >= F3_VISTA_MS)
      {
        m.vista = (m.vista + 1) % 4;
        m.tVista = millis();
        m.nuevo = 1;
        strcpy(m.tNom, F3_NOM[m.vista]);
        Serial.printf("M8AX - Fractal 3D: %s\n", m.tNom);
        f3Led(m.vista, true);
      }
      else
        f3Led(m.vista, false);
      f3Camara();
    }

    // Los Tres Textos De Abajo, Solo Se Repintan Si Cambian
    static void f3Textos(bool forzar)
    {
      F3Mem &m = *f3M;
      char vel[20], it[20];
      snprintf(vel, sizeof(vel), "%lu K/s", (unsigned long)m.vel);
      snprintf(it, sizeof(it), "%lu.%02lu M", (unsigned long)(m.pasos / 1000000UL), (unsigned long)((m.pasos / 10000UL) % 100UL));
      bool a = forzar || m.nuevo, b = forzar || strcmp(vel, m.tVel) != 0, c = forzar || strcmp(it, m.tIt) != 0;
      if (!a && !b && !c)
        return;
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      if (a)
      {
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setTextPadding(110);
        tft.setTextDatum(TL_DATUM);
        tft.drawString(m.tNom, 4, 151);
        m.nuevo = 0;
      }
      if (b)
      {
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setTextPadding(84);
        tft.setTextDatum(TC_DATUM);
        tft.drawString(vel, 160, 151);
        strcpy(m.tVel, vel);
      }
      if (c)
      {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextPadding(110);
        tft.setTextDatum(TR_DATUM);
        tft.drawString(it, 316, 151);
        strcpy(m.tIt, it);
      }
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }
// <<< FRACTAL 3D MOTOR

// ===== 35 ATRACTORES, EL MOTOR TAL CUAL ( Mi Firmware L17539-17863 ) =====
// >>> ATRACTORES MOTOR
#define ATR_W 160
#define ATR_H 60
#define ATR_Y0 28 // El HUD De Arriba Ocupa Hasta La 26 Y El De Abajo Empieza En La 150
#define ATR_SLICE_MS 5000
#define ATR_REFRESCO_MS 160
#define ATR_CAMBIO_MS 24000
#define ATR_LOTE 256
#define ATR_MEDIDA 12000 // Puntos Que Se Miran Para Saber El Tamaño Del Atractor
#define ATR_PRUEBA 30000 // Puntos Tras Los Cuales Se Decide Si Merece La Pena
#define ATR_MIN_CASILLAS 450
#define ATR_ESTIRA 1.6f

    struct AtrMem
    {
      uint8_t d[ATR_W * ATR_H];
      uint16_t lut[256];
      uint16_t linea[ATR_W * 2];
      float x, y, a, b, c, e;
      float mnx, mxx, mny, mxy, sx, sy;
      uint8_t tipo, fase, llena, validado, nuevo;
      uint32_t nMed, nAcu, iter, iterPrev, tCambio, tPush, tSeg, vel, ledOff;
      char tNom[12], tVel[20], tIt[20];
    };
    static AtrMem *atrM = NULL;

    static inline float atrRf() { return (esp_random() & 0xFFFF) * (1.0f / 65535.0f); }

    static void atrColores(float tono)
    {
      AtrMem &m = *atrM;
      for (int i = 0; i < 256; i++)
      {
        float t = logf(1.0f + i) / logf(256.0f);
        float h = tono + 70.0f * t, s = 1.0f - 0.85f * t * t * t, v = t * 1.5f;
        if (v > 1.0f)
          v = 1.0f;
        h = fmodf(h, 360.0f) / 60.0f;
        int k = (int)h;
        float f = h - k, p = v * (1.0f - s), q = v * (1.0f - s * f), u = v * (1.0f - s * (1.0f - f)), r, g, b;
        switch (k)
        {
        case 0:
          r = v;
          g = u;
          b = p;
          break;
        case 1:
          r = q;
          g = v;
          b = p;
          break;
        case 2:
          r = p;
          g = v;
          b = u;
          break;
        case 3:
          r = p;
          g = q;
          b = v;
          break;
        case 4:
          r = u;
          g = p;
          b = v;
          break;
        default:
          r = v;
          g = p;
          b = q;
          break;
        }
        m.lut[i] = (uint16_t)((((int)(r * 255) & 0xF8) << 8) | (((int)(g * 255) & 0xFC) << 3) | ((int)(b * 255) >> 3));
      }
    }

    // Elige Tipo Y Parámetros Nuevos Y Vuelve A Empezar Desde Cero
    static void atrNuevo()
    {
      AtrMem &m = *atrM;
      m.tipo = (m.tipo + 1 + esp_random() % 2) % 3;
      switch (m.tipo)
      {
      case 0: // Clifford
        m.a = (atrRf() - 0.5f) * 4.4f;
        m.b = (atrRf() - 0.5f) * 4.4f;
        m.c = (atrRf() - 0.5f) * 4.4f;
        m.e = (atrRf() - 0.5f) * 4.4f;
        strcpy(m.tNom, "Clifford");
        break;
      case 1: // De Jong
        m.a = (atrRf() - 0.5f) * 6.0f;
        m.b = (atrRf() - 0.5f) * 6.0f;
        m.c = (atrRf() - 0.5f) * 6.0f;
        m.e = (atrRf() - 0.5f) * 6.0f;
        strcpy(m.tNom, "De Jong");
        break;
      default: // Svensson
        m.a = (atrRf() - 0.5f) * 6.0f;
        m.b = (atrRf() - 0.5f) * 6.0f;
        m.c = 0.5f + atrRf();
        m.e = 0.5f + atrRf();
        strcpy(m.tNom, "Svensson");
        break;
      }
      m.x = atrRf() - 0.5f;
      m.y = atrRf() - 0.5f;
      m.mnx = m.mny = 1e9f;
      m.mxx = m.mxy = -1e9f;
      m.fase = 0;
      m.llena = 0;
      m.validado = 0;
      m.nMed = 0;
      m.nAcu = 0;
      m.iter = 0;
      m.iterPrev = 0;
      m.nuevo = 1;
      memset(m.d, 0, sizeof(m.d));
      atrColores(atrRf() * 360.0f);
      Serial.printf("M8AX - Atractor: %s A:%.3f B:%.3f C:%.3f D:%.3f\n", m.tNom, m.a, m.b, m.c, m.e);
    }

    static void atrInit()
    {
      AtrMem &m = *atrM;
      memset(m.d, 0, sizeof(m.d));
      m.tipo = esp_random() % 3;
      m.tPush = 0;
      m.tSeg = 0;
      m.vel = 0;
      m.ledOff = 0;
      m.tNom[0] = m.tVel[0] = m.tIt[0] = 0;
      atrNuevo();
      m.tCambio = millis();
    }

// Aplica La Fórmula Del Atractor A (x,Y) Y Deja El Resultado En (Nx,Ny)
#define ATR_PASO(nx, ny)                \
  if (t == 0)                           \
  {                                     \
    nx = sinf(a * y) + c * cosf(a * x); \
    ny = sinf(b * x) + e * cosf(b * y); \
  }                                     \
  else if (t == 1)                      \
  {                                     \
    nx = sinf(a * y) - cosf(b * x);     \
    ny = sinf(c * x) - cosf(e * y);     \
  }                                     \
  else                                  \
  {                                     \
    nx = e * sinf(a * x) - sinf(b * y); \
    ny = c * cosf(a * x) + cosf(b * y); \
  }

    static void atrLote(int n)
    {
      AtrMem &m = *atrM;
      float x = m.x, y = m.y, nx, ny;
      const float a = m.a, b = m.b, c = m.c, e = m.e;
      const int t = m.tipo;
      if (m.fase == 0)
      {
        for (int i = 0; i < n; i++)
        {
          ATR_PASO(nx, ny)
          x = nx;
          y = ny;
          if (m.nMed + i < 200) // Los Primeros Puntos Todavía No Están En El Atractor
            continue;
          if (x < m.mnx)
            m.mnx = x;
          if (x > m.mxx)
            m.mxx = x;
          if (y < m.mny)
            m.mny = y;
          if (y > m.mxy)
            m.mxy = y;
        }
        m.nMed += n;
      }
      else
      {
        const float mnx = m.mnx, mny = m.mny, sx = m.sx, sy = m.sy;
        uint8_t *d = m.d;
        for (int i = 0; i < n; i++)
        {
          ATR_PASO(nx, ny)
          x = nx;
          y = ny;
          int cx = (int)((x - mnx) * sx), cy = (int)((y - mny) * sy);
          if ((unsigned)cx < ATR_W && (unsigned)cy < ATR_H)
          {
            uint8_t *p = &d[cy * ATR_W + cx];
            if (*p < 255)
              (*p)++;
            else
              m.llena = 1;
          }
        }
        m.nAcu += n;
      }
      m.x = x;
      m.y = y;
      m.iter += n;
    }

    static void atrTrabajar(uint32_t us)
    {
      AtrMem &m = *atrM;
      uint32_t t0 = micros();
      while (micros() - t0 < us)
      {
        atrLote(ATR_LOTE);
        if (m.fase == 0)
        {
          if (m.nMed >= ATR_MEDIDA)
          {
            float dx = m.mxx - m.mnx, dy = m.mxy - m.mny;
            if (!(dx > 0.3f && dy > 0.3f) || !(dx < 1e6f && dy < 1e6f))
            {
              atrNuevo();
              return;
            }
            // Un Poco De Margen, Y El Eje x Se Estira Para Aprovechar Que La Pantalla Es Ancha
            float sy = (ATR_H - 2) / dy, sx = (ATR_W - 2) / dx;
            if (sx > sy * ATR_ESTIRA)
              sx = sy * ATR_ESTIRA;
            m.mnx -= ((ATR_W - 1) / sx - dx) * 0.5f;
            m.mny -= ((ATR_H - 1) / sy - dy) * 0.5f;
            m.sx = sx;
            m.sy = sy;
            memset(m.d, 0, sizeof(m.d));
            m.fase = 1;
          }
        }
        else
        {
          if (m.llena)
          {
            for (int i = 0; i < ATR_W * ATR_H; i++)
              m.d[i] >>= 1;
            m.llena = 0;
          }
          if (!m.validado && m.nAcu >= ATR_PRUEBA)
          {
            int casillas = 0;
            for (int i = 0; i < ATR_W * ATR_H; i++)
              if (m.d[i])
                casillas++;
            if (casillas < ATR_MIN_CASILLAS)
            {
              atrNuevo();
              return;
            }
            m.validado = 1;
            m.tCambio = millis();
          }
        }
      }
    }

    static void atrPintar()
    {
      AtrMem &m = *atrM;
      tft.startWrite();
      tft.setAddrWindow(0, ATR_Y0, ATR_W * 2, ATR_H * 2);
      for (int y = 0; y < ATR_H; y++)
      {
        const uint8_t *s = &m.d[y * ATR_W];
        uint16_t *l = m.linea;
        for (int x = 0; x < ATR_W; x++)
        {
          uint16_t c = m.lut[s[x]];
          l[0] = c;
          l[1] = c;
          l += 2;
        }
        tft.pushColors(m.linea, ATR_W * 2, true);
        tft.pushColors(m.linea, ATR_W * 2, true);
      }
      tft.endWrite();
    }

    // Los Tres Textos De Abajo, Solo Se Repintan Si Cambian
    static void atrTextos(bool forzar)
    {
      AtrMem &m = *atrM;
      char vel[20], it[20];
      snprintf(vel, sizeof(vel), "%lu K/s", (unsigned long)m.vel);
      snprintf(it, sizeof(it), "%lu.%02lu M", (unsigned long)(m.iter / 1000000UL), (unsigned long)((m.iter / 10000UL) % 100UL));
      bool a = forzar || m.nuevo, b = forzar || strcmp(vel, m.tVel) != 0, c = forzar || strcmp(it, m.tIt) != 0;
      if (!a && !b && !c)
        return;
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      if (a)
      {
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setTextPadding(110);
        tft.setTextDatum(TL_DATUM);
        tft.drawString(m.tNom, 4, 151);
        m.nuevo = 0;
      }
      if (b)
      {
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setTextPadding(84);
        tft.setTextDatum(TC_DATUM);
        tft.drawString(vel, 160, 151);
        strcpy(m.tVel, vel);
      }
      if (c)
      {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextPadding(110);
        tft.setTextDatum(TR_DATUM);
        tft.drawString(it, 316, 151);
        strcpy(m.tIt, it);
      }
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }
// <<< ATRACTORES MOTOR

// ===== 36 GALAXIAS N CUERPOS, TAL CUAL ( Mi Firmware L15207-15403 ) =====
#define NBD_N 320 // Cuerpos: 2 Núcleos + Estrellas (Par, Y Mejor Que No Baje De 8)
#define NBD_PARES ((NBD_N * (NBD_N - 1)) / 2)
#define NBD_DT 0.002f
#define NBD_EPS2 0.0064f // Suavizado Al Cuadrado
#define NBD_EC2 0.36f    // Suavizado Al Cuadrado Entre Los Dos Núcleos
#define NBD_MC 12.0f     // Masa De Cada Núcleo
#define NBD_MS 0.02f     // Masa De Cada Estrella
#define NBD_ESC 48.0f    // Píxeles Por Unidad
#define NBD_ALTO 152
#define NBD_FRAME_MS 40
#define NBD_SLICE_MS 5000
#define NBD_PASOS_MAX 5000
#define NBD_LED_MS 80

    struct NbdMem
    {
      float x[NBD_N], y[NBD_N], z[NBD_N];
      float vx[NBD_N], vy[NBD_N], vz[NBD_N];
      float m[NBD_N];
      float ax[NBD_N], ay[NBD_N], az[NBD_N];
      int16_t px[NBD_N], py[NBD_N]; // Dónde Está Pintado Cada Cuerpo (-1 = En Ningún Sitio)
      int16_t nx[NBD_N], ny[NBD_N];
      uint8_t gal[NBD_N];
      uint32_t pasos;
      float giro;
      bool cerca;
    };
    static NbdMem *nbd = NULL;

    static const uint16_t NBD_COL_A[8] = {0x0010, 0x001F, 0x041F, 0x07FF, 0x4FFF, 0x8FFF, 0xCFFF, 0xFFFF};
    static const uint16_t NBD_COL_B[8] = {0x4000, 0x8000, 0xC000, 0xF800, 0xFC00, 0xFD20, 0xFFE0, 0xFFFF};

    static float nbdRnd() { return (esp_random() >> 8) / 16777216.0f; }

    static inline float nbdRsqrt(float x)
    {
      float h = 0.5f * x;
      uint32_t i;
      memcpy(&i, &x, 4);
      i = 0x5f3759df - (i >> 1);
      memcpy(&x, &i, 4);
      return x * (1.5f - h * x * x);
    }

    static void nbdGalaxia(int nucleo, int ini, int fin, float cx, float cy, float cz, float vx, float vy, float vz, float incl, float sentido)
    {
      float si = sinf(incl), co = cosf(incl);
      nbd->x[nucleo] = cx;
      nbd->y[nucleo] = cy;
      nbd->z[nucleo] = cz;
      nbd->vx[nucleo] = vx;
      nbd->vy[nucleo] = vy;
      nbd->vz[nucleo] = vz;
      nbd->m[nucleo] = NBD_MC;
      for (int i = ini; i < fin; i++)
      {
        float r = 0.25f + 0.75f * powf(nbdRnd(), 0.7f);
        float a = nbdRnd() * 6.2831853f;
        float v = sqrtf(NBD_MC / r) * (0.97f + 0.06f * nbdRnd()) * sentido; // Velocidad Circular
        float px = r * cosf(a), pz = r * sinf(a), py = (nbdRnd() - 0.5f) * 0.04f;
        float qx = -sinf(a) * v, qz = cosf(a) * v;
        nbd->x[i] = cx + px;
        nbd->y[i] = cy + py * co - pz * si;
        nbd->z[i] = cz + py * si + pz * co;
        nbd->vx[i] = vx + qx;
        nbd->vy[i] = vy - qz * si;
        nbd->vz[i] = vz + qz * co;
        nbd->m[i] = NBD_MS;
      }
    }

    static void nbdNueva()
    {
      memset(nbd, 0, sizeof(NbdMem));
      float off = (nbdRnd() < 0.5f ? -1.0f : 1.0f) * (1.8f + 0.6f * nbdRnd());
      float vv = 1.0f + 0.2f * nbdRnd();
      int mitad = 2 + (NBD_N - 2) / 2;
      nbdGalaxia(0, 2, mitad, -1.6f, 0, -off / 2, vv, 0, 0, nbdRnd() * 3.1416f, nbdRnd() < 0.5f ? 1.0f : -1.0f);
      nbdGalaxia(1, mitad, NBD_N, 1.6f, 0, off / 2, -vv, 0, 0, nbdRnd() * 3.1416f, nbdRnd() < 0.5f ? 1.0f : -1.0f);
      for (int i = 0; i < NBD_N; i++)
      {
        nbd->gal[i] = (i == 0 || (i >= 2 && i < mitad)) ? 0 : 1;
        nbd->px[i] = nbd->py[i] = -1;
      }
    }

    static void nbdPaso()
    {
      NbdMem *m = nbd;
      for (int i = 0; i < NBD_N; i++)
        m->ax[i] = m->ay[i] = m->az[i] = 0;

      for (int i = 0; i < NBD_N - 1; i++)
      {
        float xi = m->x[i], yi = m->y[i], zi = m->z[i], mi = m->m[i];
        float axi = 0, ayi = 0, azi = 0;
        for (int j = (i == 0 ? 2 : i + 1); j < NBD_N; j++) // El Par De Núcleos (0,1) Va Aparte
        {
          float dx = m->x[j] - xi, dy = m->y[j] - yi, dz = m->z[j] - zi;
          float inv = nbdRsqrt(dx * dx + dy * dy + dz * dz + NBD_EPS2);
          float f = inv * inv * inv;
          float fi = f * m->m[j], fj = f * mi;
          axi += dx * fi;
          ayi += dy * fi;
          azi += dz * fi;
          m->ax[j] -= dx * fj;
          m->ay[j] -= dy * fj;
          m->az[j] -= dz * fj;
        }
        m->ax[i] += axi;
        m->ay[i] += ayi;
        m->az[i] += azi;
      }

      float dx = m->x[1] - m->x[0], dy = m->y[1] - m->y[0], dz = m->z[1] - m->z[0];
      float inv = nbdRsqrt(dx * dx + dy * dy + dz * dz + NBD_EC2);
      float f = inv * inv * inv * NBD_MC;
      m->ax[0] += dx * f;
      m->ay[0] += dy * f;
      m->az[0] += dz * f;
      m->ax[1] -= dx * f;
      m->ay[1] -= dy * f;
      m->az[1] -= dz * f;

      for (int i = 0; i < NBD_N; i++)
      {
        m->vx[i] += m->ax[i] * NBD_DT;
        m->vy[i] += m->ay[i] * NBD_DT;
        m->vz[i] += m->az[i] * NBD_DT;
        m->x[i] += m->vx[i] * NBD_DT;
        m->y[i] += m->vy[i] * NBD_DT;
        m->z[i] += m->vz[i] * NBD_DT;
      }
    }

    static void nbdDibuja()
    {
      NbdMem *m = nbd;
      float cg = cosf(m->giro), sg = sinf(m->giro);
      const float ct = 0.58f, st = 0.81f; // La Cámara Mira Desde Arriba, Inclinada Unos 55 Grados

      for (int i = 0; i < NBD_N; i++)
      {
        float x1 = m->x[i] * cg - m->z[i] * sg;
        float z1 = m->x[i] * sg + m->z[i] * cg;
        float y1 = m->y[i] * ct - z1 * st;
        int sx = 160 + (int)(x1 * NBD_ESC);
        int sy = NBD_ALTO / 2 + (int)(y1 * NBD_ESC);
        if (sx < 3 || sx > 316 || sy < 3 || sy > NBD_ALTO - 4)
          sx = sy = -1;
        m->nx[i] = sx;
        m->ny[i] = sy;
      }

      for (int i = 0; i < NBD_N; i++)
      {
        if (m->px[i] >= 0 && (m->px[i] != m->nx[i] || m->py[i] != m->ny[i]))
        {
          if (i < 2)
            tft.fillCircle(m->px[i], m->py[i], 3, TFT_BLACK);
          else
            tft.drawPixel(m->px[i], m->py[i], TFT_BLACK);
        }
      }

      for (int i = 2; i < NBD_N; i++)
      {
        if (m->nx[i] < 0)
          continue;
        int b = (int)((m->vx[i] * m->vx[i] + m->vy[i] * m->vy[i] + m->vz[i] * m->vz[i]) * 0.025f);
        if (b > 7)
          b = 7;
        tft.drawPixel(m->nx[i], m->ny[i], m->gal[i] ? NBD_COL_B[b] : NBD_COL_A[b]);
      }
      if (m->nx[0] >= 0)
        tft.fillCircle(m->nx[0], m->ny[0], 3, 0x5FFF);
      if (m->nx[1] >= 0)
        tft.fillCircle(m->nx[1], m->ny[1], 3, TFT_YELLOW);

      memcpy(m->px, m->nx, sizeof(m->px));
      memcpy(m->py, m->ny, sizeof(m->py));
    }

    static void nbdDrawHud(const char *izq, const char *der)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(150);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(izq, 4, 153);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(der, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }

// ===== 37 LLUVIA MATRIX, TAL CUAL ( Mi Firmware L9915-10011 ) =====
/********************************************************************************************
 *  PANTALLA LLUVIA MATRIX (HEX) - Columnas De Digitos Hexadecimales Cayendo Como En Matrix
 ********************************************************************************************/
#define RAIN_COLS 40       // 320 / 8
#define RAIN_ROWS 19       // 152 / 8 ( Abajo Quedan 18 px Para Los Textos )
#define RAIN_CW 8          // Ancho De Celda En Pixeles
#define RAIN_CH 8          // Alto De Celda En Pixeles
#define RAIN_SLICE_MS 5000 // Tandas Largas, Como En Life / Pong
#define RAIN_MIN_LEN 8     // Longitud Minima De La Estela ( No Bajar De 8 )
#define RAIN_MAX_LEN 17    // Longitud Maxima De La Estela ( No Pasar De 19 )
#define RAIN_STEP_MIN 70   // ms Por Paso De La Gota Mas Rapida
#define RAIN_STEP_VAR 150  // Hasta Cuantos ms Mas Lenta Puede Ser ( Mas Numero = Mas Calma )

    struct RainCol
    {
      bool active;
      int16_t head;    // Fila De La Cabeza ( -1 = Todavia No Ha Entrado, Puede Pasarse Del Final )
      uint8_t len;     // Longitud De La Estela
      uint16_t stepMs; // ms Entre Pasos ( Velocidad De Esta Gota )
      uint32_t nextAt; // Cuando Toca El Siguiente Paso
    };

    static RainCol rainCols[RAIN_COLS];
    static char rainCells[RAIN_ROWS][RAIN_COLS];
    static bool rainInit = false;
    static const char RAIN_HEX[] = "0123456789ABCDEF";
    static const uint16_t RAIN_COLORS[] = {0xFFFF, 0xAFE5, 0x07E0, 0x03E0, 0x0200}; // Blanco, Lima, Verde, Verde Medio, Verde Oscuro

    static uint16_t rainColor(int off)
    {
      if (off <= 0)
        return RAIN_COLORS[0];
      if (off == 1)
        return RAIN_COLORS[1];
      if (off <= 3)
        return RAIN_COLORS[2];
      if (off <= 6)
        return RAIN_COLORS[3];
      return RAIN_COLORS[4];
    }

    static void rainDrawCell(int row, int col, uint16_t color)
    {
      if (row < 0 || row >= RAIN_ROWS)
        return;
      char s[2] = {rainCells[row][col], 0};
      tft.setTextColor(color, TFT_BLACK);
      tft.drawString(s, col * RAIN_CW + 1, row * RAIN_CH);
    }

    static void rainEraseCell(int row, int col)
    {
      if (row < 0 || row >= RAIN_ROWS)
        return;
      tft.fillRect(col * RAIN_CW, row * RAIN_CH, RAIN_CW, RAIN_CH, TFT_BLACK);
    }

    static void rainSpawn(int c, uint32_t now)
    {
      RainCol &d = rainCols[c];
      d.active = true;
      d.head = -1;
      d.len = RAIN_MIN_LEN + esp_random() % (RAIN_MAX_LEN - RAIN_MIN_LEN + 1);
      d.stepMs = RAIN_STEP_MIN + esp_random() % RAIN_STEP_VAR;
      d.nextAt = now;
    }

    // Un Paso De Una Gota: Solo Se Repintan Las Celdas Que Cambian De Color ( 5 ) Y La Que Se Borra ( 1 )
    static void rainStep(int c)
    {
      RainCol &d = rainCols[c];
      d.head++;
      int h = d.head;
      if (h >= 0 && h < RAIN_ROWS)
        rainCells[h][c] = RAIN_HEX[esp_random() & 15];

      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextPadding(0);

      static const int offs[] = {0, 1, 2, 4, 7};
      for (int k = 0; k < 5; k++)
      {
        int off = offs[k];
        if (off >= d.len)
          break;
        int row = h - off;
        if (row < 0 || row >= RAIN_ROWS)
          continue;
        if (off == 1 && (esp_random() % 5) == 0)
          rainCells[row][c] = RAIN_HEX[esp_random() & 15]; // Pequeño Centelleo
        rainDrawCell(row, c, rainColor(off));
      }
      rainEraseCell(h - d.len, c);
    }

    // ===== 38 ACUARIO, TAL CUAL ( Mi Firmware L25429-26035 ) =====
    //  ACUARIO
    // ---------------------------------------------------------------------------------------------------------

#define AQ_TOP 28    // Arriba Quedan 28 px Negros Para La Hora Y El Hashrate
#define AQ_BOT 170   // El Agua Llega Hasta La Barra De Precios
#define AQ_SANDY 153 // Altura Media De La Arena
#define AQ_CRABY 162 // Por Donde Pasea El Cangrejo
#define AQ_YMIN 48   // Los Peces Nadan Entre Estas Dos Alturas
#define AQ_YMAX 126
#define AQ_NFISH 7  // Peces ( Baja A 5 Si Quieres Aun Mas Fluidez )
#define AQ_NBUB 9   // Burbujas
#define AQ_NPLANT 6 // Algas
#define AQ_SLICE_MS 5000
#define AQ_FRAME_MS 33  // ms Entre Fotogramas De Peces Y Burbujas
#define AQ_PLANT_MS 110 // ms Entre Fotogramas Del Vaiven De Las Algas

#define AQ_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

    // A,B = Semiejes Del Cuerpo | Tl = Largo De Cola | Th = Media Altura De La Cola | Fh = Alto De Aletas
    struct AqSp
    {
      uint8_t a, b, tl, th, fh;
      uint16_t body, belly, fin, tail;
      uint8_t style;
    };
    static const AqSp AQ_SP[5] = {
        {13, 8, 7, 5, 4, AQ_RGB(255, 140, 0), AQ_RGB(255, 180, 90), AQ_RGB(230, 100, 0), AQ_RGB(255, 140, 0), 0},  // Payaso
        {15, 10, 8, 7, 6, AQ_RGB(0, 90, 255), AQ_RGB(0, 120, 255), AQ_RGB(255, 225, 0), AQ_RGB(255, 225, 0), 1},   // Cirujano Azul
        {12, 9, 6, 5, 5, AQ_RGB(255, 235, 0), AQ_RGB(255, 250, 190), AQ_RGB(255, 225, 0), AQ_RGB(255, 235, 0), 2}, // Mariposa
        {8, 3, 4, 3, 2, AQ_RGB(90, 180, 255), AQ_RGB(190, 190, 190), AQ_RGB(230, 0, 0), AQ_RGB(230, 0, 0), 3},     // Neon
        {10, 9, 6, 5, 4, AQ_RGB(255, 210, 0), AQ_RGB(255, 255, 255), AQ_RGB(255, 165, 0), AQ_RGB(255, 165, 0), 4}  // Globo
    };

    struct AqFish
    {
      float x, y, vx, ty, ph;
      int8_t dir, wag;
      uint8_t sp;
    };
    struct AqBub
    {
      float x, y, sp, ph;
      int16_t cx, cy;
      uint8_t r;
      bool on;
      uint32_t wait;
    };
    struct AqCrab
    {
      float x;
      int8_t dir;
      uint32_t pausa;
    };
    struct AqPlant
    {
      int16_t x;
      uint8_t h;
      uint16_t c1, c2;
    };
    struct AqRect
    {
      int16_t l, t, r, b;
    };

    static const AqPlant AQ_PL[AQ_NPLANT] = {
        {16, 56, AQ_RGB(0, 120, 40), AQ_RGB(40, 190, 70)},
        {58, 40, AQ_RGB(20, 140, 60), AQ_RGB(90, 210, 90)},
        {122, 62, AQ_RGB(0, 105, 55), AQ_RGB(30, 170, 100)},
        {196, 46, AQ_RGB(30, 150, 30), AQ_RGB(120, 215, 60)},
        {252, 58, AQ_RGB(0, 120, 40), AQ_RGB(40, 190, 70)},
        {298, 42, AQ_RGB(20, 140, 60), AQ_RGB(90, 210, 90)}};

    struct AqState
    {
      bool init;
      float ph; // Fase Del Vaiven De Las Algas
      unsigned long lastPlant;
      AqFish fish[AQ_NFISH];
      AqBub bub[AQ_NBUB];
      AqCrab crab;
    };
    static AqState aq = {false};

    static inline uint16_t aqC(int r, int g, int b)
    {
      if (r < 0)
        r = 0;
      else if (r > 255)
        r = 255;
      if (g < 0)
        g = 0;
      else if (g > 255)
        g = 255;
      if (b < 0)
        b = 0;
      else if (b > 255)
        b = 255;
      return AQ_RGB(r, g, b);
    }

    // ---- Un Pixel De Un Pez, Calculado Con Matematicas ( Nada De Sprites ): Ojo, Cuerpo, Aletas Y Cola ----
    static bool aqFishPix(const AqFish &f, int fx, int fy, int px, int py, uint16_t &col)
    {
      const AqSp &s = AQ_SP[f.sp];
      int dx = px - fx;
      int u = f.dir > 0 ? dx : -dx; // U > 0 Hacia La Cabeza
      int v = py - fy;
      int a = s.a, b = s.b;

      // Ojo
      int ex = (a * 5) / 9, ey = -(b / 4);
      int d2 = (u - ex) * (u - ex) + (v - ey) * (v - ey);
      if (a >= 10)
      {
        if (d2 <= 1)
        {
          col = 0x0000;
          return true;
        }
        if (d2 <= 5)
        {
          col = 0xFFFF;
          return true;
        }
      }
      else if (d2 <= 1)
      {
        col = 0x0000;
        return true;
      }

      // Cuerpo ( Elipse )
      if (u * u * b * b + v * v * a * a <= a * a * b * b)
      {
        uint16_t c = s.body;
        switch (s.style)
        {
        case 0: // Payaso: Dos Bandas Blancas Con Borde Negro
        {
          int d = abs(u - a / 4);
          int d3 = abs(u + a / 2);
          if (d3 < d)
            d = d3;
          if (d <= 1)
            c = 0xFFFF;
          else if (d == 2)
            c = 0x0000;
          else if (v > b / 2)
            c = s.belly;
          break;
        }
        case 1: // Cirujano Azul: Franja Oscura En El Lomo
          if (v >= -(b / 2) - 1 && v <= -(b / 2) + 1 && u > -(a / 2) && u < a / 2 + 3)
            c = AQ_RGB(0, 10, 90);
          else if (v > b / 2)
            c = s.belly;
          break;
        case 2: // Mariposa: Barra Negra Que Cruza El Ojo
          if (abs(u - ex) <= 1 && v > -b + 1)
            c = 0x0000;
          else if (v > b / 2)
            c = s.belly;
          break;
        case 3: // Neon: Franja Celeste Arriba, Roja Abajo
          if (v >= -1 && v <= 0 && u > -a + 2 && u < a - 1)
            c = AQ_RGB(0, 255, 255);
          else if (v >= 1)
            c = AQ_RGB(230, 0, 0);
          break;
        default: // Globo: Barriga Blanca Y Manchitas
          if (v > b / 3)
            c = s.belly;
          else if ((((u + 24) * 17 + (v + 24) * 29) % 13) == 0)
            c = AQ_RGB(200, 90, 0);
          break;
        }
        col = c;
        return true;
      }

      // Aleta Dorsal ( Triangulo Apoyado En El Lomo )
      int hw = a / 2, uc = -(a / 8);
      int du = abs(u - uc);
      if (du <= hw)
      {
        int base = (6 * b) / 10;
        int top = base + (((4 * b) / 10 + s.fh) * (hw - du)) / hw;
        int mv = -v;
        if (mv >= base && mv <= top)
        {
          col = s.fin;
          return true;
        }
      }
      // Aleta De La Barriga ( Mas Pequeña )
      int hw2 = a / 3, uc2 = -(a / 4);
      du = abs(u - uc2);
      if (hw2 > 0 && du <= hw2)
      {
        int base = (6 * b) / 10;
        int top = base + (((4 * b) / 10 + s.fh / 2) * (hw2 - du)) / hw2;
        if (v >= base && v <= top)
        {
          col = s.fin;
          return true;
        }
      }

      // Cola Con Vaiven Y Muesca En La Punta
      int n = (-a + 2) - u;
      int L = s.tl + 2;
      if (n >= 0 && n <= L)
      {
        int cv = (f.wag * n) / L;
        int hh = 1 + ((s.th - 1) * n) / L;
        int dv = abs(v - cv);
        if (dv <= hh && !(n >= s.tl + 1 && dv <= 1))
        {
          col = s.tail;
          return true;
        }
      }
      return false;
    }

    // ---- Cangrejo ----
    static bool aqCrabPix(int cx, int step, int px, int py, uint16_t &col)
    {
      int dx = px - cx, dy = py - AQ_CRABY;
      int ax = abs(dx);
      if (ax == 2 && dy >= -6 && dy <= -5) // Ojos
      {
        col = (dy == -6) ? 0xFFFF : AQ_RGB(200, 30, 20);
        return true;
      }
      int sx = dx > 0 ? 8 : -8; // Pinzas
      int pdx = dx - sx, pdy = dy + 4;
      if (pdx * pdx + pdy * pdy <= 5)
      {
        col = AQ_RGB(240, 70, 40);
        return true;
      }
      if (dx * dx * 16 + dy * dy * 36 <= 576) // Caparazon
      {
        col = (dy < -1) ? AQ_RGB(235, 60, 35) : AQ_RGB(190, 35, 25);
        return true;
      }
      if ((ax == 3 || ax == 5) && dy >= 4 && dy <= 5 + (((ax >> 1) + step) & 1)) // Patas
      {
        col = AQ_RGB(170, 30, 20);
        return true;
      }
      return false;
    }

    // ---- Una Linea De W Pixeles Ya Compuesta: Fondo + Algas + Cangrejo + Peces + Burbujas ----
    static void aqRow(int x0, int y, int w, uint16_t *buf)
    {
      const int x1 = x0 + w;

      // Fondo: Degradado De Agua Con Rayos De Luz Que Se Apagan Con La Profundidad, Y Arena Abajo
      {
        int t = ((y - AQ_TOP) * 256) / (AQ_SANDY - AQ_TOP);
        if (t > 256)
          t = 256;
        int r = 40 - ((40 * t) >> 8), g = 150 - ((115 * t) >> 8), b = 200 - ((100 * t) >> 8);
        uint16_t cn = aqC(r, g, b);
        int amt = 16 - (y - AQ_TOP) / 7;
        uint16_t cr = (amt > 0) ? aqC(r + amt / 2, g + amt, b + amt) : cn;
        for (int i = 0; i < w; i++)
        {
          int px = x0 + i;
          if (y >= AQ_SANDY - 1)
          {
            int tw = px & 63;
            if (tw > 31)
              tw = 63 - tw;
            if (y >= AQ_SANDY - 1 + (tw >> 3)) // Arena
            {
              int k = y - (AQ_SANDY - 1);
              int n = (px * 37 + y * 91 + px * y) & 31;
              int sr = 214 - k * 4, sg = 190 - k * 4, sb = 128 - k * 3;
              if (n == 0)
              {
                sr -= 45;
                sg -= 45;
                sb -= 40;
              }
              else if (n == 1)
              {
                sr += 25;
                sg += 25;
                sb += 25;
              }
              buf[i] = aqC(sr, sg, sb);
            }
            else
              buf[i] = cn;
          }
          else
          {
            int ph = (px + ((y * 3) >> 2)) & 127;
            buf[i] = (ph < 20 || (ph >= 64 && ph < 78)) ? cr : cn;
          }
        }
      }

      // Algas ( Dos Hojas Por Mata, Se Mecen Con aq.ph )
      for (int p = 0; p < AQ_NPLANT; p++)
      {
        const AqPlant &pl = AQ_PL[p];
        int hh = (AQ_SANDY + 3) - y;
        if (hh < 0 || hh >= pl.h)
          continue;
        if (x1 <= pl.x - 16 || x0 >= pl.x + 20)
          continue;
        for (int k = 0; k < 2; k++)
        {
          int H = k ? (pl.h * 3) / 4 : pl.h;
          if (hh >= H)
            continue;
          float cx = pl.x + (k ? 8 : 0) + sinf(aq.ph + hh * 0.085f + pl.x * 0.05f + k * 1.7f) * (hh * 0.11f);
          int ci = (int)cx;
          int th = 1 + ((H - hh) * 2) / H;
          int xa = ci - th, xb = ci + th;
          if (xa < x0)
            xa = x0;
          if (xb > x1 - 1)
            xb = x1 - 1;
          for (int xx = xa; xx <= xb; xx++)
            buf[xx - x0] = (xx >= ci) ? pl.c1 : pl.c2;
        }
      }

      // Cangrejo
      {
        int cx = (int)aq.crab.x;
        if (y >= AQ_CRABY - 9 && y <= AQ_CRABY + 8 && x1 > cx - 14 && x0 < cx + 15)
        {
          int step = (cx / 3) & 1;
          int xa = cx - 14 < x0 ? x0 : cx - 14, xb = cx + 14 > x1 - 1 ? x1 - 1 : cx + 14;
          uint16_t c;
          for (int xx = xa; xx <= xb; xx++)
            if (aqCrabPix(cx, step, xx, y, c))
              buf[xx - x0] = c;
        }
      }

      // Peces
      for (int i = 0; i < AQ_NFISH; i++)
      {
        const AqFish &f = aq.fish[i];
        const AqSp &s = AQ_SP[f.sp];
        int W = s.a + s.tl + 3, H = s.b + s.fh + 2;
        int fx = (int)f.x, fy = (int)f.y;
        if (y < fy - H || y > fy + H || x1 <= fx - W || x0 > fx + W)
          continue;
        int xa = fx - W < x0 ? x0 : fx - W, xb = fx + W > x1 - 1 ? x1 - 1 : fx + W;
        uint16_t c;
        for (int xx = xa; xx <= xb; xx++)
          if (aqFishPix(f, fx, fy, xx, y, c))
            buf[xx - x0] = c;
      }

      // Burbujas ( Por Encima De Todo )
      for (int i = 0; i < AQ_NBUB; i++)
      {
        const AqBub &q = aq.bub[i];
        if (!q.on)
          continue;
        int r = q.r;
        if (y < q.cy - r - 1 || y > q.cy + r + 1 || x1 <= q.cx - r - 1 || x0 > q.cx + r + 1)
          continue;
        int xa = q.cx - r - 1 < x0 ? x0 : q.cx - r - 1, xb = q.cx + r + 1 > x1 - 1 ? x1 - 1 : q.cx + r + 1;
        for (int xx = xa; xx <= xb; xx++)
        {
          int dx = xx - q.cx, dy = y - q.cy, dd = dx * dx + dy * dy;
          if (r == 1)
          {
            if (dd <= 1)
              buf[xx - x0] = 0xFFFF;
          }
          else if (dx == -1 && dy == -1)
            buf[xx - x0] = 0xFFFF;
          else if (dd <= r * r + 1 && dd >= (r - 1) * (r - 1))
            buf[xx - x0] = AQ_RGB(190, 240, 255);
        }
      }
    }

    // Repinta Un Rectangulo [x0,x1) x [Y0,Y1) Linea A Linea. Cada Pixel Se Escribe UNA Vez Con Su Color Final,
    // Asi Que No Hay Parpadeo Y No Hace Falta Ningun Sprite: Solo Un Buffer De 128 Bytes En La Pila.
    static void aqRect(int x0, int y0, int x1, int y1)
    {
      if (x0 < 0)
        x0 = 0;
      if (x1 > 320)
        x1 = 320;
      if (y0 < AQ_TOP)
        y0 = AQ_TOP;
      if (y1 > AQ_BOT)
        y1 = AQ_BOT;
      if (x0 >= x1 || y0 >= y1)
        return;
      uint16_t buf[64];
      tft.startWrite();
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x += 64)
        {
          int w = x1 - x;
          if (w > 64)
            w = 64;
          aqRow(x, y, w, buf);
          tft.setAddrWindow(x, y, w, 1);
          tft.pushColors(buf, w, true);
        }
      tft.endWrite();
    }

    static inline void aqAdd(AqRect &d, int l, int t, int r, int b)
    {
      if (d.l >= d.r)
      {
        d.l = l;
        d.t = t;
        d.r = r;
        d.b = b;
        return;
      }
      if (l < d.l)
        d.l = l;
      if (t < d.t)
        d.t = t;
      if (r > d.r)
        d.r = r;
      if (b > d.b)
        d.b = b;
    }

    static void aqFishBox(const AqFish &f, int &l, int &t, int &r, int &b)
    {
      const AqSp &s = AQ_SP[f.sp];
      int W = s.a + s.tl + 3, H = s.b + s.fh + 2;
      l = (int)f.x - W;
      r = (int)f.x + W + 1;
      t = (int)f.y - H;
      b = (int)f.y + H + 1;
    }

    static void aqFishNew(AqFish &f, uint8_t sp, bool inicial)
    {
      const AqSp &s = AQ_SP[sp];
      int W = s.a + s.tl + 3;
      f.sp = sp;
      f.dir = (esp_random() & 1) ? 1 : -1;
      f.vx = (sp == 3 ? 0.9f : 0.35f) + (esp_random() % 100) * (sp == 3 ? 0.007f : 0.008f);
      f.y = AQ_YMIN + esp_random() % (AQ_YMAX - AQ_YMIN);
      f.ty = f.y;
      f.ph = (esp_random() % 628) / 100.0f;
      f.wag = 0;
      if (inicial)
        f.x = esp_random() % 320;
      else
        f.x = f.dir > 0 ? -W - 2 : 320 + W + 2;
    }

    static void aqInit()
    {
      for (int i = 0; i < AQ_NFISH; i++)
        aqFishNew(aq.fish[i], i < 5 ? i : (i == 5 ? 3 : 0), true);
      for (int i = 0; i < AQ_NBUB; i++)
      {
        aq.bub[i].on = false;
        aq.bub[i].wait = millis() + esp_random() % 4000;
      }
      aq.crab.x = 60 + esp_random() % 200;
      aq.crab.dir = (esp_random() & 1) ? 1 : -1;
      aq.crab.pausa = millis();
      aq.ph = 0;
      aq.lastPlant = 0;
      aq.init = true;
    }

    // Un Fotograma: Mueve Todo Y Repinta Solo Lo Que Ha Cambiado ( Caja Vieja + Caja Nueva De Cada Cosa )
    static void aqFrame(unsigned long now)
    {
      AqRect d[AQ_NFISH + AQ_NBUB + 1 + AQ_NPLANT];
      int nd = 0;

      // Peces
      for (int i = 0; i < AQ_NFISH; i++)
      {
        AqFish &f = aq.fish[i];
        AqRect r = {0, 0, 0, 0};
        int l, t, rr, b;
        aqFishBox(f, l, t, rr, b);
        aqAdd(r, l, t, rr, b);
        f.x += f.dir * f.vx;
        float dy = f.ty - f.y;
        f.y += constrain(dy * 0.04f, -0.3f, 0.3f);
        if (fabsf(dy) < 1.5f && (esp_random() % 400) == 0)
          f.ty = AQ_YMIN + esp_random() % (AQ_YMAX - AQ_YMIN);
        f.ph += 0.22f + f.vx * 0.3f;
        f.wag = (int)(sinf(f.ph) * 3.4f);
        const AqSp &s = AQ_SP[f.sp];
        int W = s.a + s.tl + 3;
        if ((f.dir > 0 && f.x > 320 + W + 6) || (f.dir < 0 && f.x < -W - 6))
          aqFishNew(f, f.sp, false);
        aqFishBox(f, l, t, rr, b);
        aqAdd(r, l, t, rr, b);
        d[nd++] = r;
      }

      // Burbujas
      for (int i = 0; i < AQ_NBUB; i++)
      {
        AqBub &q = aq.bub[i];
        AqRect r = {0, 0, 0, 0};
        if (q.on)
          aqAdd(r, q.cx - q.r - 1, q.cy - q.r - 1, q.cx + q.r + 2, q.cy + q.r + 2);
        if (!q.on)
        {
          if (m8axPlazoVencido(now, q.wait))
          {
            q.on = true;
            q.x = 8 + esp_random() % 304;
            q.y = AQ_SANDY - 3;
            q.r = 1 + esp_random() % 3;
            q.sp = 0.5f + (esp_random() % 100) * 0.009f;
            q.ph = (esp_random() % 628) / 100.0f;
            q.cx = (int)q.x;
            q.cy = (int)q.y;
          }
        }
        else
        {
          q.y -= q.sp;
          q.ph += 0.13f;
          q.cx = (int)(q.x + sinf(q.ph) * 3.0f);
          q.cy = (int)q.y;
          if (q.cy < AQ_TOP + q.r + 2)
          {
            q.on = false;
            q.wait = now + esp_random() % 3000;
          }
        }
        if (q.on)
          aqAdd(r, q.cx - q.r - 1, q.cy - q.r - 1, q.cx + q.r + 2, q.cy + q.r + 2);
        d[nd++] = r;
      }

      // Cangrejo
      {
        AqCrab &c = aq.crab;
        AqRect r = {0, 0, 0, 0};
        aqAdd(r, (int)c.x - 15, AQ_CRABY - 10, (int)c.x + 16, AQ_CRABY + 9);
        if (m8axPlazoVencido(now, c.pausa))
        {
          c.x += c.dir * 0.45f;
          if (c.x < 18)
          {
            c.x = 18;
            c.dir = 1;
          }
          else if (c.x > 302)
          {
            c.x = 302;
            c.dir = -1;
          }
          if ((esp_random() % 500) == 0)
            c.pausa = now + 800 + esp_random() % 2500;
          if ((esp_random() % 900) == 0)
            c.dir = -c.dir;
        }
        aqAdd(r, (int)c.x - 15, AQ_CRABY - 10, (int)c.x + 16, AQ_CRABY + 9);
        d[nd++] = r;
      }

      // Algas
      if (now - aq.lastPlant >= AQ_PLANT_MS)
      {
        aq.lastPlant = now;
        aq.ph += 0.10f;
        for (int p = 0; p < AQ_NPLANT; p++)
        {
          AqRect r = {0, 0, 0, 0};
          aqAdd(r, AQ_PL[p].x - 16, (AQ_SANDY + 3) - AQ_PL[p].h - 1, AQ_PL[p].x + 20, AQ_SANDY + 4);
          d[nd++] = r;
        }
      }

      // Ya Esta Todo Movido: Ahora Se Pinta
      for (int i = 0; i < nd; i++)
        if (d[i].l < d[i].r)
          aqRect(d[i].l, d[i].t, d[i].r, d[i].b);
    }

#define AQ_LED_MS 4000 // Duracion De Una Respiracion Completa (Sube Y Baja), En ms
#define AQ_LED_MAX 255 // Brillo Maximo Del Rojo (0-255); Baja El Numero Si Te Molesta De Noche

    // Respiracion Del LED Rojo: Sube Y Baja Suave. El Cuadrado Del Seno Compensa Que El Ojo Ve Mal Los Tonos Bajos
    static uint8_t aqBrillo(unsigned long now)
    {
      float t = (float)(now % AQ_LED_MS) / (float)AQ_LED_MS;
      float s = 0.5f - 0.5f * cosf(t * 6.2831853f);
      return (uint8_t)(s * s * AQ_LED_MAX);
    }

// ===== 39 DEMOSCENE, EL MOTOR TAL CUAL ( Mi Firmware L18266-18750 ) =====
// >>> DEMOSCENE MOTOR
#define DEM_NEF 7
#define DEM_SLICE_MS 5000
#define DEM_EFECTO_MS 15000
#define DEM_FW 80
#define DEM_FH 38
#define DEM_NSTAR 90
#define DEM_TY 108 // Altura Del Scroller
#define DEM_ALTO 152

    struct DemMem
    {
      int16_t sn[256]; // Seno * 127
      uint16_t pal[256];
      uint16_t lr[160]; // Fila Logica
      uint16_t ln[320]; // Fila De Pantalla
      uint8_t fire[DEM_FW * (DEM_FH + 2)];
      uint8_t cols[110];
      int16_t mbx[5], mby[5];
      int16_t tpx[16], tpy[16];
      int16_t ex[DEM_NSTAR], ey[DEM_NSTAR], ez[DEM_NSTAR];
      int16_t q1x[DEM_NSTAR], q1y[DEM_NSTAR], q2x[DEM_NSTAR], q2y[DEM_NSTAR];
      int scroll, c0, msgCols;
      uint8_t efecto;
      bool tpOk;
      uint32_t t;
      unsigned long desde;
    };
    static DemMem *demM = NULL;
    static int demFps = 0;

    static const char DEM_MSG[] = "M8AX - YOUTUBE.COM/M8AX - OPENSEA.IO/M8AX - PAYPAL.ME/M8AX/5 - GRACIAS - ";
    static const char *const DEM_NOM[DEM_NEF] = {"PLASMA", "TUNEL", "ROTOZOOM", "FUEGO", "METABOLAS", "TESERACTO", "WARP"};
    static const uint16_t DEM_COLB[4] = {TFT_CYAN, TFT_MAGENTA, TFT_YELLOW, TFT_GREEN};
    static const bool DEM_LEDC[DEM_NEF][3] = {{1, 0, 1}, {0, 1, 1}, {1, 1, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 1}, {0, 0, 1}};

    static void demPaleta(int tipo)
    {
      DemMem &d = *demM;
      for (int i = 0; i < 256; i++)
      {
        int r, g, b;
        if (tipo == 0) // Arcoiris
        {
          r = 128 + d.sn[i];
          g = 128 + d.sn[(i + 85) & 255];
          b = 128 + d.sn[(i + 170) & 255];
        }
        else if (tipo == 1) // Fuego
        {
          if (i < 64)
          {
            r = i * 4;
            g = 0;
            b = 0;
          }
          else if (i < 128)
          {
            r = 255;
            g = (i - 64) * 4;
            b = 0;
          }
          else if (i < 192)
          {
            r = 255;
            g = 255;
            b = (i - 128) * 4;
          }
          else
            r = g = b = 255;
        }
        else // Electrico
        {
          r = (i * i) >> 8;
          g = (i >> 1) + ((i * i) >> 9);
          b = i;
        }
        if (r > 255)
          r = 255;
        if (g > 255)
          g = 255;
        if (b > 255)
          b = 255;
        d.pal[i] = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
      }
    }

    // Angulo Aproximado En 0..255 Por Vuelta ( Puede Salir Negativo, Se Usa Con & 255 )
    static inline int demAng(int y, int x)
    {
      int ax = abs(x), ay = abs(y);
      if (!ax && !ay)
        return 0;
      float a = (ax >= ay) ? (float)ay / (float)ax : (float)ax / (float)ay;
      float r = a * (0.7853982f + 0.273f * (1.0f - a));
      if (ax < ay)
        r = 1.5707963f - r;
      if (x < 0)
        r = 3.1415927f - r;
      if (y < 0)
        r = -r;
      return (int)(r * 40.7437f);
    }

    static void demEstrella(int i, bool lejos)
    {
      DemMem &d = *demM;
      d.ex[i] = (int16_t)((int)(esp_random() % 2400) - 1200);
      d.ey[i] = (int16_t)((int)(esp_random() % 1200) - 600);
      d.ez[i] = (int16_t)(lejos ? 100 + (int)(esp_random() % 924) : 900 + (int)(esp_random() % 124));
      d.q1x[i] = -1;
      d.q2x[i] = -1;
    }

    static void demEntra(int ef)
    {
      DemMem &d = *demM;
      d.efecto = ef;
      d.desde = millis();
      d.tpOk = false;
      if (ef == 3)
      {
        demPaleta(1);
        memset(d.fire, 0, sizeof(d.fire));
      }
      else if (ef == 4)
        demPaleta(2);
      else if (ef < 3)
        demPaleta(0);
      if (ef >= 5)
      {
        tft.fillRect(0, 0, 320, DEM_ALTO, TFT_BLACK);
        for (int i = 0; i < DEM_NSTAR; i++)
          demEstrella(i, true);
      }
    }

    static void demInit()
    {
      DemMem &d = *demM;
      memset(&d, 0, sizeof(DemMem));
      for (int i = 0; i < 256; i++)
        d.sn[i] = (int16_t)(sinf(i * 6.2831853f / 256.0f) * 127.0f);
      d.msgCols = (int)(sizeof(DEM_MSG) - 1) * 6;
      d.efecto = esp_random() % DEM_NEF;
    }

    // ---- Efectos De Pixeles: Cada Uno Rellena La Fila Logica d.lr ( 160 Pixeles, O 80 En El Fuego ) ----
    static void demPlasma(int ly)
    {
      DemMem &d = *demM;
      int t = (int)d.t;
      int dy = ly - 38, dy2 = dy * dy;
      int yv = d.sn[(ly * 4 + t * 2) & 255];
      int ys = ly * 2 + t * 3;
      for (int x = 0; x < 160; x++)
      {
        int dx = x - 80;
        int v = d.sn[(x * 3 + t) & 255] + yv + d.sn[(x * 2 + ys) & 255] + d.sn[(((dx * dx + dy2) >> 4) + t) & 255];
        d.lr[x] = d.pal[(((v + 508) >> 2) + t) & 255];
      }
    }

    static void demTunel(int ly)
    {
      DemMem &d = *demM;
      int t = (int)d.t;
      int dy = ly - 38;
      for (int x = 0; x < 160; x++)
      {
        int dx = x - 80;
        float dist = sqrtf((float)(dx * dx + dy * dy)) + 0.5f;
        if (dist < 4.0f)
        {
          d.lr[x] = 0;
          continue;
        }
        int di = (int)(2600.0f / dist) + t * 3;
        int ai = demAng(dy, dx) + (t >> 1) + (d.sn[(di >> 1) & 255] >> 4);
        int chk = ((di >> 3) ^ (ai >> 3)) & 1;
        int idx = ((di * 3 + ai) & 127) + chk * 128;
        d.lr[x] = d.pal[(idx + t) & 255];
      }
    }

    static void demRotozoom(int ly)
    {
      DemMem &d = *demM;
      int t = (int)d.t;
      int a = t * 2;
      int ca = d.sn[(a + 64) & 255], sa = d.sn[a & 255];
      int z = 160 + d.sn[(t * 2) & 255];
      int dy = ly - 38;
      int bu = -dy * sa, bv = dy * ca;
      for (int x = 0; x < 160; x++)
      {
        int dx = x - 80;
        int u = ((dx * ca + bu) * z) >> 12;
        int v = ((dx * sa + bv) * z) >> 12;
        d.lr[x] = d.pal[(((u ^ v) << 2) + t) & 255];
      }
    }

    static void demFuegoUpd()
    {
      DemMem &d = *demM;
      for (int x = 0; x < DEM_FW; x++)
      {
        uint32_t r = esp_random();
        uint8_t v = (r & 7) ? (uint8_t)(255 - ((r >> 3) & 63)) : 0;
        d.fire[DEM_FH * DEM_FW + x] = v;
        d.fire[(DEM_FH + 1) * DEM_FW + x] = v;
      }
      for (int y = 0; y < DEM_FH; y++)
      {
        const uint8_t *r1 = &d.fire[(y + 1) * DEM_FW];
        const uint8_t *r2 = &d.fire[(y + 2) * DEM_FW];
        uint8_t *o = &d.fire[y * DEM_FW];
        for (int x = 0; x < DEM_FW; x++)
        {
          int xl = x > 0 ? x - 1 : x, xr = x < DEM_FW - 1 ? x + 1 : x;
          int s = r1[xl] + r1[x] + r1[xr] + r2[x];
          o[x] = (uint8_t)((s * 120) >> 9);
        }
      }
    }

    static void demFuegoFila(int fy)
    {
      DemMem &d = *demM;
      const uint8_t *f = &d.fire[fy * DEM_FW];
      for (int x = 0; x < DEM_FW; x++)
        d.lr[x] = d.pal[f[x]];
    }

    static void demMetabolas(int ly)
    {
      DemMem &d = *demM;
      int t = (int)d.t;
      int d2y[5];
      for (int k = 0; k < 5; k++)
      {
        int dyy = ly - d.mby[k];
        d2y[k] = dyy * dyy + 1;
      }
      for (int x = 0; x < 160; x++)
      {
        int f = 0;
        for (int k = 0; k < 5; k++)
        {
          int dxx = x - d.mbx[k];
          f += 30000 / (dxx * dxx + d2y[k]);
        }
        int v = f > 255 ? 255 : f;
        d.lr[x] = (v < 40) ? 0 : d.pal[(v * 2 + t) & 255];
      }
    }

    // ---- Scroller Con Letras Ondulantes ----
    static uint8_t demCol(int ca)
    {
      char ch = DEM_MSG[ca / 6];
      int k = ca % 6;
      if (k == 5)
        return 0;
      for (unsigned i = 0; i < sizeof(BAN_FONT) / sizeof(BAN_FONT[0]); i++)
        if (BAN_FONT[i][0] == (uint8_t)ch)
          return BAN_FONT[i][1 + k];
      return 0;
    }

    static inline int demBit(int x, int y)
    {
      if (x < 0)
        return 0;
      DemMem &d = *demM;
      int wob = (d.sn[(x + (int)d.t * 3) & 255] * 8) >> 7;
      int ry = y - DEM_TY - wob;
      if (ry < 0 || ry >= 21)
        return 0;
      int ci = ((x + d.scroll) / 3) - d.c0;
      return (d.cols[ci] >> (ry / 3)) & 1;
    }

    static void demTexto(int y)
    {
      DemMem &d = *demM;
      for (int x = 0; x < 320; x++)
      {
        if (demBit(x, y))
          d.ln[x] = 0xFFFF;
        else if (demBit(x - 2, y - 2))
          d.ln[x] = 0x0000;
      }
    }

    static void demPixeles(int ef)
    {
      DemMem &d = *demM;
      int t = (int)d.t;
      if (ef == 3)
        demFuegoUpd();
      if (ef == 4)
        for (int k = 0; k < 5; k++)
        {
          d.mbx[k] = 80 + ((d.sn[(t * 3 + k * 51) & 255] * 55) >> 7);
          d.mby[k] = 38 + ((d.sn[(t * 2 + k * 37 + 64) & 255] * 26) >> 7);
        }
      d.scroll = (t * 4) % (d.msgCols * 3);
      d.c0 = d.scroll / 3;
      for (int ci = 0; ci < 110; ci++)
        d.cols[ci] = demCol((d.c0 + ci) % d.msgCols);

      const int xs = (ef == 3) ? 2 : 1;
      const int ys = (ef == 3) ? 4 : 2;
      const int filas = (ef == 3) ? DEM_FH : 76;

      tft.startWrite();
      tft.setAddrWindow(0, 0, 320, DEM_ALTO);
      int y = 0;
      for (int ly = 0; ly < filas; ly++)
      {
        switch (ef)
        {
        case 0:
          demPlasma(ly);
          break;
        case 1:
          demTunel(ly);
          break;
        case 2:
          demRotozoom(ly);
          break;
        case 3:
          demFuegoFila(ly);
          break;
        default:
          demMetabolas(ly);
          break;
        }
        for (int k = 0; k < ys; k++, y++)
        {
          for (int x = 0; x < 320; x++)
            d.ln[x] = d.lr[x >> xs];
          if (y >= DEM_TY - 8 && y <= DEM_TY + 30)
            demTexto(y);
          tft.pushColors(d.ln, 320, true);
        }
      }
      tft.endWrite();
    }

    // ---- Teseracto: Hipercubo 4D Girando En 4 Planos ----
    static void demTeseracto()
    {
      DemMem &d = *demM;
      float tt = d.t * 0.022f;
      float c1 = cosf(tt), s1 = sinf(tt);
      float c2 = cosf(tt * 0.73f), s2 = sinf(tt * 0.73f);
      float c3 = cosf(tt * 1.31f), s3 = sinf(tt * 1.31f);
      float c4 = cosf(tt * 0.47f), s4 = sinf(tt * 0.47f);
      int16_t nx[16], ny[16];
      for (int i = 0; i < 16; i++)
      {
        float x = (i & 1) ? 1.0f : -1.0f, y = (i & 2) ? 1.0f : -1.0f;
        float z = (i & 4) ? 1.0f : -1.0f, w = (i & 8) ? 1.0f : -1.0f;
        float a;
        a = x * c1 - w * s1;
        w = x * s1 + w * c1;
        x = a;
        a = y * c2 - z * s2;
        z = y * s2 + z * c2;
        y = a;
        a = z * c3 - w * s3;
        w = z * s3 + w * c3;
        z = a;
        a = x * c4 - y * s4;
        y = x * s4 + y * c4;
        x = a;
        float k = 1.0f / (2.6f - w);
        float m = 1.0f / (3.2f - z * k);
        int sx = 160 + (int)(x * k * m * 150.0f);
        int sy = 75 + (int)(y * k * m * 150.0f);
        nx[i] = (int16_t)constrain(sx, 3, 316);
        ny[i] = (int16_t)constrain(sy, 3, 147);
      }
      if (d.tpOk)
      {
        for (int i = 0; i < 16; i++)
          for (int b = 0; b < 4; b++)
            if (!(i & (1 << b)))
            {
              int j = i | (1 << b);
              tft.drawLine(d.tpx[i], d.tpy[i], d.tpx[j], d.tpy[j], TFT_BLACK);
            }
        for (int i = 0; i < 16; i++)
          tft.fillCircle(d.tpx[i], d.tpy[i], 2, TFT_BLACK);
      }
      for (int i = 0; i < 16; i++)
        for (int b = 0; b < 4; b++)
          if (!(i & (1 << b)))
          {
            int j = i | (1 << b);
            tft.drawLine(nx[i], ny[i], nx[j], ny[j], DEM_COLB[b]);
          }
      for (int i = 0; i < 16; i++)
      {
        tft.fillCircle(nx[i], ny[i], 2, TFT_WHITE);
        d.tpx[i] = nx[i];
        d.tpy[i] = ny[i];
      }
      d.tpOk = true;
    }

    // ---- Warp: Estrellas En 3D Con Estela Y Giro De Camara ----
    static void demWarp()
    {
      DemMem &d = *demM;
      int t = (int)d.t;
      int rot = d.sn[(t >> 1) & 255] >> 3;
      int vel = 10 + ((d.sn[t & 255] + 127) >> 4);
      for (int i = 0; i < DEM_NSTAR; i++)
      {
        if (d.q2x[i] >= 0 && d.q1x[i] >= 0)
          tft.drawLine(d.q2x[i], d.q2y[i], d.q1x[i], d.q1y[i], TFT_BLACK);
        int x = d.ex[i], y = d.ey[i], z = d.ez[i] - vel;
        int nx = x + ((y * rot) >> 10);
        int ny = y - ((x * rot) >> 10);
        d.ex[i] = (int16_t)nx;
        d.ey[i] = (int16_t)ny;
        d.ez[i] = (int16_t)z;
        if (z < 24)
        {
          demEstrella(i, false);
          continue;
        }
        int sx = 160 + (nx * 128) / z;
        int sy = 75 + (ny * 128) / z;
        if (sx < 1 || sx > 318 || sy < 1 || sy > 148)
        {
          demEstrella(i, false);
          continue;
        }
        uint16_t col = z > 640 ? 0x7BEF : (z > 320 ? 0x07FF : 0xFFFF);
        if (d.q1x[i] >= 0)
          tft.drawLine(d.q1x[i], d.q1y[i], sx, sy, col);
        else
          tft.drawPixel(sx, sy, col);
        if (z < 200)
          tft.drawPixel(sx + 1, sy, col);
        d.q2x[i] = d.q1x[i];
        d.q2y[i] = d.q1y[i];
        d.q1x[i] = (int16_t)sx;
        d.q1y[i] = (int16_t)sy;
      }
    }

    static void demFrame()
    {
      DemMem &d = *demM;
      d.t++;
      if (d.efecto == 5)
        demTeseracto();
      else if (d.efecto == 6)
        demWarp();
      else
        demPixeles(d.efecto);
    }

    static void demHud(const char *izq, const char *der)
    {
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(160);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(izq, 4, 153);
      tft.setTextPadding(150);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(der, 316, 153);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
    }
    // <<< DEMOSCENE MOTOR

    // ================= En PC: Un Paso Por Frame =================
    // Ent = Acabamos De Entrar, El hasChangedScreen De Mi Firmware. Los
    // Motores Que Soltaban Su Memoria Arrancan De Cero; El Acuario Y El
    // Record Del FlappyHash Se Quedan.

    // ---- 30 FlappyHash: Un Frame Cada FH_FRAME_MS ( 30 ms ), Pajaro = Hashrate ----
    void scr30(ScreenContext &c, bool ent, double dt, uint32_t now)
    {
      static FhMem storage;
      static double acc = 0;
      static uint32_t lastHash = 0;
      if (ent || !fhM)
      {
        fhM = &storage;
        fhInit();
        acc = 0;
        lastHash = 0;
      }
      if (ent || now - lastHash >= 1000)
      { // Cada Segundo, Como El Original
        lastHash = now;
        fhPonHash(scr::hashOrig(c).c_str()); // El Pajaro ES El Hashrate: Numero Real Sin Unidad (24.04)
      }
      acc += dt * 1000.0;
      int steps = 0;
      uint8_t estAntes = fhM->estado;
      uint32_t ptsAntes = fhM->puntos;
      while (acc >= FH_FRAME_MS && steps < 4)
      {
        fhActualizar();
        acc -= FH_FRAME_MS;
        steps++;
      }
      if (estAntes == 0 && fhM->estado == 1)
        gameLedFlash(true, false, false, 300); // Muerte: Rojo
      else if (fhM->puntos > ptsAntes)
        gameLedFlash(false, true, false, 80); // Pasa Edificio: Verde
      if (acc >= FH_FRAME_MS)
        acc = 0;
      stripBlack(0, 28);
      fhPintar();
      stripBlack(148, 22);
      fhTextos(true);
      pongDrawHud(scr::hashOrig(c).c_str(), horaAhora().c_str());
      scr::bottomBar(c); // printPoolData()
    }

    // ---- 31 Doom: Dt De Verdad ( Tope 0.1 s ) Y A Pintar Columna A Columna ----
    void scr31(ScreenContext &c, bool ent, double, uint32_t now)
    {
      static DmMem storage;
      static uint32_t tFps = 0, frames = 0, ultimo = 0;
      static int fps = 0;
      if (ent || !dmM)
      {
        dmM = &storage;
        dmInit();
        tFps = now;
        frames = 0;
        fps = 0;
        ultimo = now;
      }
      float dt = ent ? 0.0f : (now - ultimo) / 1000.0f;
      if (dt > 0.1f)
        dt = 0.1f;
      ultimo = now;
      dmUpdate(now, dt);
      // LEDs Como En La CYD: Blanco Al Matar ( 90 ms ), Verde Al Llegar
      // A Un Punto ( 70 ) Y Rojo Al Disparar ( 35 ). En Ese Orden Manda.
      if (dmM->evKill)
        gameLedFlash(true, true, true, 90);
      else if (dmM->evWp)
        gameLedFlash(false, true, false, 70);
      else if (dmM->evDisparo)
        gameLedFlash(true, false, false, 35);
      dmM->evKill = dmM->evWp = dmM->evDisparo = 0;
      dmRender(now);
      frames++;
      if (now - tFps >= 1000)
      {
        fps = (int)(frames * 1000UL / (now - tFps));
        frames = 0;
        tFps = now;
      }
      stripBlack(152, 18);
      char izq[24], der[24];
      snprintf(izq, sizeof(izq), "M8AX.DOOM %dFPS K:%u", fps, (unsigned)dmM->kills);
      snprintf(der, sizeof(der), "%s", hashDer(c).c_str());
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(1);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextPadding(150);
      tft.setTextDatum(TL_DATUM);
      tft.drawString(izq, 4, 158);
      tft.setTextDatum(TR_DATUM);
      tft.drawString(der, 316, 158);
      tft.setTextPadding(0);
      tft.setTextDatum(TL_DATUM);
      tft.setTextSize(2);
      scr::bottomBar(c);
    }

    // ---- 32 Life: Una Generacion Cada 40 ms ( 25/s ), Que Se
    // Aprecie Como Se Forma El Dibujo. Con Presupuesto Iba A Miles
    // Por Segundo Y No Se Veia Nada; En El ESP32 Iba A ~50/s. ----
    void scr32(ScreenContext &c, bool ent, double dt, uint32_t now)
    {
      static uint8_t buf[3 * LIFE_N];
      static double acc = 0;
      if (ent || !lifeBuf)
      {
        lifeBuf = buf;
        lf.age = buf;
        lf.shown = buf + LIFE_N;
        lf.nx = buf + 2 * LIFE_N;
        lf.needSeed = false;
        lifeSeed();
        acc = 0;
      }
      if (lf.needSeed && m8axPlazoVencido(now, (uint32_t)lf.pauseUntil))
      {
        lifeSeed();
        lf.needSeed = false;
        gameLedFlash(true, true, true, 80); // Destello Al Sembrar Vida Nueva
      }
      acc += dt * 1000.0;
      int steps = 0;
      while (!lf.needSeed && acc >= 40.0 && steps < 2)
      {
        acc -= 40.0;
        steps++;
        uint32_t h;
        int alive = lifeStep(h);
        bool repetido = false;
        for (int i = 0; i < lf.histN; i++)
          if (lf.hist[i] == h)
          {
            repetido = true;
            break;
          }
        lf.hist[lf.gen % LIFE_HIST] = h;
        if (lf.histN < LIFE_HIST)
          lf.histN++;
        lf.gen++;
        if (alive == 0 || repetido || lf.gen >= LIFE_MAX_GEN)
        {
          lf.needSeed = true;
          lf.pauseUntil = now + LIFE_PAUSE_MS;
        }
      }
      if (lf.needSeed || acc >= 40.0)
        acc = 0;
      // En Mi Firmware Life Solo Destella Al Sembrar Vida Nueva Y Eso Puede
      // Tardar Casi Un Minuto. Anado Un Latido Verde Corto Cada Segundo
      // Mientras Avanza. El Destello Blanco De Siembra Se Queda.
      {
        static uint32_t ledUlt = 0;
        if (!lf.needSeed && now - ledUlt >= 1000)
        {
          ledUlt = now;
          gameLedFlash(false, true, false, 90);
        }
      }
      lifeDrawCells(true);
      stripBlack(152, 18);
      char izq[24], der[24];
      snprintf(izq, sizeof(izq), "GEN %lu", (unsigned long)lf.gen);
      snprintf(der, sizeof(der), "%s", hashDer(c).c_str());
      lifeDrawHud(izq, der);
      scr::bottomBar(c);
    }

    // ---- 33 Fractales: Mismo Calculo Fila A Fila Entrelazado ( fracPaso ),
    // Con Presupuesto De CPU Por Frame, Sin Los 60 Pasos/s Del ESP32.
    // Al Acabar Se Queda FRAC_HOLD_MS ( 8 s ) Y Sale Otro ----
    void scr33(ScreenContext &c, bool ent, double dt, uint32_t now)
    {
      static uint16_t cache[FRAC_H * FRAC_W];
      static double acc = 0;
      auto nuevo = [&]()
      { fracNuevo(); memset(cache, 0, sizeof(cache)); acc = 1; };
      if (ent || !fracInit)
      {
        fracInit = true;
        nuevo();
      } // Al Entrar, Fractal Distinto
      if (fr.paso < FRAC_H)
      {
        uint32_t t0 = micros();
        while (fr.paso < FRAC_H &&
               (acc >= 1.0 || micros() - t0 < PRESUPUESTO_US))
        {
          acc = 0;
          int y, h;
          fracPaso(fr.paso, y, h);
          g_suppress = true;
          fracPintaFila(y, h); // La Fila Sale En frLinea, Con Mi Formula De Siempre
          g_suppress = false;
          for (int k = 0; k < h; k++)
            memcpy(cache + (y + k) * FRAC_W, frLinea, FRAC_W * sizeof(uint16_t));
          fr.paso++;
          if (fr.paso == FRAC_H)
          {
            fr.holdHasta = now + FRAC_HOLD_MS;
            gameLedFlash(true, true, true, 150); // Terminado: Blanco
          }
        }
      }
      else if (m8axPlazoVencido(now, (uint32_t)fr.holdHasta))
      {
        nuevo();
        gameLedFlash(true, false, true, 100); // Fractal Nuevo: Magenta
      }
      if (fr.paso < FRAC_H)
      { // fracLedEtapa Cada 260 ms, Destello 60 ms
        static uint32_t ledSigue = 0;
        if (now >= ledSigue)
        {
          ledSigue = now + 260;
          uint16_t paso = fr.paso;
          if (paso < FRAC_H / 4)
            gameLedFlash(true, false, false, 60);
          else if (paso < FRAC_H / 2)
            gameLedFlash(true, true, false, 60);
          else if (paso < 3 * FRAC_H / 4)
            gameLedFlash(false, true, false, 60);
          else
            gameLedFlash(false, true, true, 60);
        }
      }
      blit565(cache, 0, 0, FRAC_W, FRAC_H);
      stripBlack(152, 18);
      char der[24];
      snprintf(der, sizeof(der), "%s", hashDer(c).c_str());
      lifeDrawHud(fr.nombre, der);
      scr::bottomBar(c);
    }

    // ---- 34 Fractal 3D: Filas De 160 Rayos Con Presupuesto De CPU
    // Por Frame, Sin Las 30 Filas/s Del ESP32: La Esponja Y El Bulbo
    // Giran A Lo Que De La CPU. La Camara Avanza En F3Siguiente() Y
    // La Vista Cambia Cada F3_VISTA_MS ( 26 s ) ----
    void scr34(ScreenContext &c, bool ent, double dt, uint32_t now)
    {
      static F3Mem storage;
      static uint16_t cache[F3_H * F3_W];
      static double acc = 0;
      if (ent || !f3M)
      {
        f3M = &storage;
        f3Init();
        memset(cache, 0, sizeof(cache));
        acc = 1;
      }
      int n = 0;
      uint32_t t0 = micros();
      while (n == 0 || micros() - t0 < PRESUPUESTO_US)
      {
        n++;
        int j = f3M->fila;
        g_suppress = true;
        f3Fila(j); // Traza La Fila En F3M->Linea, Con Mi Formula De Siempre
        g_suppress = false;
        for (int i = 0; i < F3_W; i++)
          cache[j * F3_W + i] = f3M->linea[2 * i];
        f3M->fila++;
        if (f3M->fila >= F3_H)
          f3Siguiente();
      }
      acc = 0;
      if (now - f3M->tSeg >= 1000)
      {
        f3M->vel = (f3M->pasos - f3M->pasosPrev) / 1000UL;
        f3M->pasosPrev = f3M->pasos;
        f3M->tSeg = now;
      }
      stripBlack(0, 28);
      blit565(cache, 0, F3_Y0, F3_W, F3_H, 2);
      stripBlack(148, 22);
      f3Textos(true);
      pongDrawHud(scr::hashOrig(c).c_str(), horaAhora().c_str());
      scr::bottomBar(c);
    }

    // ---- 35 Atractores: Presupuesto De CPU Real Por Frame, Sin El
    // Bucle Del ESP32. Cambio Cada ATR_CAMBIO_MS ( 24 s ) Una Vez Que
    // Vale, Y Los Textos Nombre / K/s / M, Tal Cual ----
    void scr35(ScreenContext &c, bool ent, double dt, uint32_t now)
    {
      static AtrMem storage;
      static double acc = 0;
      if (ent || !atrM)
      {
        atrM = &storage;
        atrInit();
        acc = 3;
      }
      acc = 0;
      atrTrabajar(PRESUPUESTO_US);
      { // Latido Mientras Dibuja: En Mi Firmware Solo Destellaba Al Cambiar De
        // Atractor ( Cada 24 s ) Y Parecia Que Los LEDs No Hacian Nada. Destello
        // Corto Cada 400 ms, Un Color Por Tipo De Atractor. El Blanco De
        // Atractor Nuevo Se Queda.
        static uint32_t ledSigue = 0;
        if (now >= ledSigue)
        {
          ledSigue = now + 400;
          int t = atrM->tipo % 3;
          gameLedFlash(t == 0, t == 1, t == 2, 90);
        }
      }
      if (atrM->validado && now - atrM->tCambio >= ATR_CAMBIO_MS)
      {
        atrNuevo();
        gameLedFlash(true, true, true, 120); // Atractor Nuevo: Blanco
      }
      if (now - atrM->tSeg >= 1000)
      {
        atrM->vel = (atrM->iter - atrM->iterPrev) / 1000UL;
        atrM->iterPrev = atrM->iter;
        atrM->tSeg = now;
      }
      stripBlack(0, 28);
      atrPintar();
      stripBlack(148, 22);
      atrTextos(true);
      pongDrawHud(scr::hashOrig(c).c_str(), horaAhora().c_str());
      scr::bottomBar(c);
    }

    // ---- 36 Galaxias: La Gravedad N Cuerpos Tal Cual, Con Presupuesto
    // De CPU Por Frame, Sin Los ~100 Pasos/s Del ESP32. Camara Como
    // Siempre, Por Tiempo ----
    void scr36(ScreenContext &c, bool ent, double dt, uint32_t now)
    {
      static NbdMem storage;
      static double acc = 0;
      static uint32_t tSeg = 0, pasosSeg = 0;
      static float mint = 0;
      if (ent || !nbd)
      {
        nbd = &storage;
        nbdNueva();
        acc = 0;
        tSeg = now;
        pasosSeg = 0;
        mint = 0;
      }
      acc = 0;
      int steps = 0;
      uint32_t t0 = micros();
      while (steps < 24 && (steps == 0 || micros() - t0 < PRESUPUESTO_US))
      {
        steps++;
        nbdPaso();
        nbd->pasos++;
        pasosSeg++;
      }
      { // LED Latido Cada 400 ms, 60 ms: azul/verde/amarillo Por Tercio
        static uint32_t ledSigue = 0;
        if (now >= ledSigue)
        {
          ledSigue = now + 400;
          int fase = int((uint64_t)nbd->pasos * 3 / NBD_PASOS_MAX);
          if (fase > 2)
            fase = 2;
          gameLedFlash(fase == 2, fase >= 1, fase == 0, 60);
        }
      }
      float ddx = nbd->x[1] - nbd->x[0], ddy = nbd->y[1] - nbd->y[0], ddz = nbd->z[1] - nbd->z[0];
      float d2 = ddx * ddx + ddy * ddy + ddz * ddz;
      if (!nbd->cerca && d2 < 0.64f)
      {
        nbd->cerca = true;
        gameLedFlash(true, true, true, 80); // Pasan Muy Cerca: Blanco
      }
      else if (nbd->cerca && d2 > 1.7f)
        nbd->cerca = false;
      nbd->giro += 0.012f * (float)(dt / 0.040);
      c.gfx.fillRect(0, 0, 320, NBD_ALTO, c565(TFT_BLACK));
      for (int i = 0; i < NBD_N; i++)
        nbd->px[i] = nbd->py[i] = -1;
      nbdDibuja();
      if (nbd->pasos >= NBD_PASOS_MAX)
      {
        nbdNueva();
        gameLedFlash(true, false, false, 80); // Simulacion Nueva: Rojo
        c.gfx.fillRect(0, 0, 320, NBD_ALTO, c565(TFT_BLACK));
      }
      if (now - tSeg >= 1000)
      {
        mint = pasosSeg * (float)NBD_PARES / ((now - tSeg) * 1000.0f);
        tSeg = now;
        pasosSeg = 0;
      }
      stripBlack(152, 18);
      char izq[24], der[24];
      snprintf(izq, sizeof(izq), "%.1fM INT/S", mint);
      snprintf(der, sizeof(der), "%s", hashDer(c).c_str());
      nbdDrawHud(izq, der);
      scr::bottomBar(c);
    }

    // ---- 37 Lluvia Matrix Hex: Cada Columna A Su Aire ( nextAt/stepMs ) ----
    void scr37(ScreenContext &c, bool ent, double, uint32_t now)
    {
      if (ent || !rainInit)
      { // Al Entrar Se Vacia Y Las Gotas Entran Escalonadas
        rainInit = true;
        memset(rainCells, ' ', sizeof(rainCells));
        for (int col = 0; col < RAIN_COLS; col++)
        {
          rainCols[col].active = false;
          rainCols[col].nextAt = now + esp_random() % 3000;
        }
      }
      g_suppress = true; // rainStep Pinta Celdas Sueltas; Aqui Se Repinta Todo De Golpe
      for (int col = 0; col < RAIN_COLS; col++)
      {
        RainCol &d = rainCols[col];
        if (!m8axPlazoVencido(now, d.nextAt))
          continue;
        if (!d.active)
        {
          rainSpawn(col, now);
          continue;
        }
        rainStep(col);
        d.nextAt = now + d.stepMs;
        if (d.head - d.len >= RAIN_ROWS)
        {
          d.active = false;
          d.nextAt = now + 300 + esp_random() % 3000;
        }
      }
      g_suppress = false;
      { // LED Verde: Destello De 15 ms Cada 80 ms, Como El Firmware
        static uint32_t ledUlt = 0;
        if (now - ledUlt >= 80)
        {
          ledUlt = now;
          gameLedFlash(false, true, false, 15);
        }
      }
      c.gfx.fillRect(0, 0, 320, 152, c565(TFT_BLACK));
      tft.setFreeFont(NULL);
      tft.setTextFont(1);
      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      tft.setTextPadding(0);
      for (int col = 0; col < RAIN_COLS; col++)
      {
        RainCol &d = rainCols[col];
        if (!d.active)
          continue;
        for (int off = 0; off < d.len; off++)
        {
          int row = d.head - off;
          if (row < 0 || row >= RAIN_ROWS || rainCells[row][col] == ' ')
            continue;
          rainDrawCell(row, col, rainColor(off));
        }
      }
      stripBlack(152, 18);
      char der[24];
      snprintf(der, sizeof(der), "%s", hashDer(c).c_str());
      lifeDrawHud("LLUVIA M.HEX", der);
      scr::bottomBar(c);
    }

    // ---- 38 Acuario: Fotograma Cada AQ_FRAME_MS ( 33 ms ). El Estado Se
    // Queda Aunque Salgas De La Pantalla, Como En Mi Firmware ( aq.init ) ----
    void scr38(ScreenContext &c, bool, double dt, uint32_t now)
    {
      static double acc = 0;
      if (!aq.init)
      {
        aqInit();
        acc = 0;
      }
      acc += dt * 1000.0;
      int n = 0;
      g_suppress = true; // aqFrame Repinta Solo Lo Sucio; Aqui, Todo Entero
      while (acc >= AQ_FRAME_MS && n < 3)
      {
        acc -= AQ_FRAME_MS;
        n++;
        aqFrame(now);
      }
      g_suppress = false;
      if (acc >= AQ_FRAME_MS)
        acc = 0;
      gameLedSet(true, false, false, aqBrillo(now)); // Rojo Respirando (4 s)
      stripBlack(0, AQ_TOP);
      aqRect(0, AQ_TOP, 320, AQ_BOT);
      pongDrawHud(scr::hashOrig(c).c_str(), horaAhora().c_str());
      scr::bottomBar(c);
    }

    // ---- 39 Demoscene: 7 Efectos, Cambio Cada DEM_EFECTO_MS ( 15 s ) ----
    void scr39(ScreenContext &c, bool ent, double, uint32_t now)
    {
      static DemMem storage;
      static uint32_t tFps = 0, frames = 0;
      if (ent || !demM)
      {
        demM = &storage;
        demInit();
        demEntra(demM->efecto);
        tFps = now;
        frames = 0;
      }
      if (now - demM->desde >= DEM_EFECTO_MS)
      {
        demEntra((demM->efecto + 1) % DEM_NEF);
        gameLedFlash(true, true, true, 120); // Cambio De Efecto: Blanco
      }
      else
      { // Latido Del Color De Cada Efecto: 50 ms Cada 150 ms
        static uint32_t ledSigue = 0;
        if (now >= ledSigue)
        {
          ledSigue = now + 150;
          gameLedFlash(DEM_LEDC[demM->efecto][0], DEM_LEDC[demM->efecto][1],
                       DEM_LEDC[demM->efecto][2], 50);
        }
      }
      if (demM->efecto >= 5)
        stripBlack(0, DEM_ALTO); // teseracto/warp Dibujan Sobre Negro
      demFrame();
      frames++;
      if (now - tFps >= 1000)
      {
        demFps = (int)(frames * 1000UL / (now - tFps));
        frames = 0;
        tFps = now;
      }
      stripBlack(152, 18);
      char izq[24], der[24];
      snprintf(izq, sizeof(izq), "%s %dF", DEM_NOM[demM->efecto], demFps);
      snprintf(der, sizeof(der), "%s", hashDer(c).c_str());
      demHud(izq, der);
      scr::bottomBar(c);
    }

  } // Namespace

  bool drawBlk3(ScreenContext &c)
  {
    if (c.screenIndex < 30 || c.screenIndex > 39)
      return false;
    G = &c;
    bool ent = scr::entered(c);
    static int lastIdx = -1;
    static double lastT = -1;
    if (c.screenIndex != lastIdx || c.timeSec < lastT || c.timeSec - lastT > 1.0)
      ent = true;
    double dt = ent ? 0.0 : std::min(0.1, std::max(0.0, c.timeSec - lastT));
    lastIdx = c.screenIndex;
    lastT = c.timeSec;
    uint32_t now = (uint32_t)(c.timeSec * 1000.0);
    switch (c.screenIndex)
    {
    case 30:
      scr30(c, ent, dt, now);
      break;
    case 31:
      scr31(c, ent, dt, now);
      break;
    case 32:
      scr32(c, ent, dt, now);
      break;
    case 33:
      scr33(c, ent, dt, now);
      break;
    case 34:
      scr34(c, ent, dt, now);
      break;
    case 35:
      scr35(c, ent, dt, now);
      break;
    case 36:
      scr36(c, ent, dt, now);
      break;
    case 37:
      scr37(c, ent, dt, now);
      break;
    case 38:
      scr38(c, ent, dt, now);
      break;
    case 39:
      scr39(c, ent, dt, now);
      break;
    }
    G = nullptr;
    return true;
  }

} // Namespace M8ax