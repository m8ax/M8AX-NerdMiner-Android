// M8AX - NerdMiner Android: El Mismo Minero Del PC, Con Servicio En Primer Plano
#include <jni.h>
#include <android/log.h>
#include <android/bitmap.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstring>
#include <memory>
#include <random>
#include <mutex>
#include <sched.h>
#include <cstdio>
#include <dirent.h>
#include <ifaddrs.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netpacket/packet.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string>
#include "appstate.hpp"
#include "config.hpp"
#include "gfx.hpp"
#include "images.hpp"
#include "leds.hpp"
#include "miner.hpp"
#include "netdata.hpp"
#include "screens.hpp"
#include "sdcard.hpp"
#include "webserver.hpp"

using namespace m8ax;

static JavaVM *g_vm = nullptr;
static jclass g_httpClass = nullptr;

static std::string g_mac4;
static std::string g_mac;
static std::atomic<int> g_pitidoPendiente{0}; // Freq<<16 | Ms

namespace m8ax
{
    std::string androidHttpRequest(const std::string &host, const std::string &path,
                                   bool https, const std::string &postBody)
    {
        if (!g_vm || !g_httpClass) return "";
        JNIEnv *env = nullptr;
        bool detach = false;
        if (g_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK)
        {
            if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return "";
            detach = true;
        }
        std::string out;
        jmethodID m = env->GetStaticMethodID(g_httpClass, "http",
            "(Ljava/lang/String;Ljava/lang/String;ZLjava/lang/String;)Ljava/lang/String;");
        if (m)
        {
            jstring jh = env->NewStringUTF(host.c_str());
            jstring jp = env->NewStringUTF(path.c_str());
            jstring jb = env->NewStringUTF(postBody.c_str());
            auto res = (jstring)env->CallStaticObjectMethod(g_httpClass, m, jh, jp,
                                                            https ? JNI_TRUE : JNI_FALSE, jb);
            if (res)
            {
                const char *c = env->GetStringUTFChars(res, nullptr);
                if (c) { out = c; env->ReleaseStringUTFChars(res, c); }
                env->DeleteLocalRef(res);
            }
            env->DeleteLocalRef(jh); env->DeleteLocalRef(jp); env->DeleteLocalRef(jb);
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        if (detach) g_vm->DetachCurrentThread();
        return out;
    }
    // Si Java No La Saca, La Busco Yo En wlan0 Y Solo En wlan0:
    // La De Otra Interfaz No Es La MAC Wifi Del Movil.
    static bool macValida(const unsigned char *b)
    {
        bool cero = true;
        for (int i = 0; i < 6; i++) if (b[i]) cero = false;
        if (cero) return false;
        // La Aleatoria De Cada Red Wifi Lleva El Bit Local Puesto
        // En El Primer Byte. Esa No Es La De Fabrica: Fuera.
        return !(b[0] & 0x03);
    }
    static std::string macTexto(const unsigned char *b)
    {
        char t[24];
        snprintf(t, sizeof t, "%02X:%02X:%02X:%02X:%02X:%02X",
                 b[0], b[1], b[2], b[3], b[4], b[5]);
        return t;
    }
    // Pruebo getifaddrs: AF_PACKET Y La MAC De La IPv6 EUI-64.
    static std::string macGetifaddrs()
    {
        struct ifaddrs *lista = nullptr;
        if (getifaddrs(&lista) != 0 || !lista) return "";
        std::string deIpv6;
        for (struct ifaddrs *a = lista; a; a = a->ifa_next)
        {
            if (!a->ifa_addr || !a->ifa_name) continue;
            if (strcmp(a->ifa_name, "wlan0")) continue;
            if (a->ifa_addr->sa_family == AF_PACKET)
            {
                auto *ll = (struct sockaddr_ll *)a->ifa_addr;
                if (ll->sll_halen >= 6 && macValida(ll->sll_addr))
                {
                    std::string m = macTexto(ll->sll_addr);
                    freeifaddrs(lista);
                    return m;
                }
            }
            else if (a->ifa_addr->sa_family == AF_INET6)
            {
                auto *in6 = (struct sockaddr_in6 *)a->ifa_addr;
                const unsigned char *b = in6->sin6_addr.s6_addr;
                // Con FF:FE En El Medio Quito Eso Y Giro El Bit Local.
                if (b[0] == 0xFE && (b[1] & 0xC0) == 0x80 &&
                    b[11] == 0xFF && b[12] == 0xFE)
                {
                    unsigned char mac[6] = {
                        (unsigned char)(b[8] ^ 0x02), b[9], b[10],
                        b[13], b[14], b[15]};
                    if (macValida(mac) && deIpv6.empty())
                        deIpv6 = macTexto(mac);
                }
            }
        }
        freeifaddrs(lista);
        return deIpv6;
    }
    // Pruebo Netlink Tambien: En Unos Android Deja Y En Otros No.
    static std::string macNetlink()
    {
        int s = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
        if (s < 0) return "";
        struct timeval tv {0, 300000};
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        struct
        {
            struct nlmsghdr n;
            struct ifinfomsg i;
        } req {};
        req.n.nlmsg_len = NLMSG_LENGTH(sizeof req.i);
        req.n.nlmsg_type = RTM_GETLINK;
        req.n.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
        req.n.nlmsg_seq = 1;
        req.i.ifi_family = AF_UNSPEC;
        if (send(s, &req, req.n.nlmsg_len, 0) < 0) { close(s); return ""; }
        char buf[16384];
        for (;;)
        {
            ssize_t len = recv(s, buf, sizeof buf, 0);
            if (len <= 0) break;
            for (struct nlmsghdr *n = (struct nlmsghdr *)buf;
                 NLMSG_OK(n, (unsigned)len); n = NLMSG_NEXT(n, len))
            {
                if (n->nlmsg_type == NLMSG_DONE ||
                    n->nlmsg_type == NLMSG_ERROR)
                {
                    close(s);
                    return "";
                }
                if (n->nlmsg_type != RTM_NEWLINK) continue;
                auto *ifi = (struct ifinfomsg *)NLMSG_DATA(n);
                int resto = (int)n->nlmsg_len - NLMSG_LENGTH(sizeof *ifi);
                std::string nombre, mac;
                for (struct rtattr *at = IFLA_RTA(ifi);
                     RTA_OK(at, resto); at = RTA_NEXT(at, resto))
                {
                    if (at->rta_type == IFLA_IFNAME)
                        nombre = (const char *)RTA_DATA(at);
                    else if (at->rta_type == IFLA_ADDRESS &&
                             RTA_PAYLOAD(at) >= 6 &&
                             macValida((unsigned char *)RTA_DATA(at)))
                        mac = macTexto((unsigned char *)RTA_DATA(at));
                }
                if (mac.empty()) continue;
                if (nombre == "wlan0") { close(s); return mac; }
            }
        }
        close(s);
        return "";
    }
    static std::string macNativa()
    {
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s >= 0)
        {
            struct ifreq r {};
            snprintf(r.ifr_name, sizeof r.ifr_name, "wlan0");
            if (ioctl(s, SIOCGIFHWADDR, &r) == 0 &&
                macValida((unsigned char *)r.ifr_hwaddr.sa_data))
            {
                std::string m = macTexto((unsigned char *)r.ifr_hwaddr.sa_data);
                close(s);
                return m;
            }
            close(s);
        }
        // Las Vias Nuevas Antes Que /sys, Que Eso Android Lo Tapa.
        std::string m = macGetifaddrs();
        if (!m.empty()) return m;
        m = macNetlink();
        if (!m.empty()) return m;
        if (FILE *f = fopen("/sys/class/net/wlan0/address", "r"))
        {
            char linea[64] = {};
            std::string m;
            if (fgets(linea, sizeof linea, f))
            {
                unsigned int b[6];
                if (sscanf(linea, "%02x:%02x:%02x:%02x:%02x:%02x",
                           &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6)
                {
                    unsigned char bb[6];
                    for (int i = 0; i < 6; i++) bb[i] = (unsigned char)b[i];
                    if (macValida(bb)) m = macTexto(bb);
                }
            }
            fclose(f);
            if (!m.empty()) return m;
        }
        return "";
    }
    // La Misma MAC Para Telegram Y Mensaje, En Vivo. Reintento
    // Cada 5 s Como Mucho, Que Buscarla En Cada Frame Frena.
    static std::mutex g_macMu;
    static long long g_macUltimoIntento = -100000;
    std::string androidMac()
    {
        std::lock_guard<std::mutex> lk(g_macMu);
        if (g_mac.empty())
        {
            long long ahora = std::chrono::duration_cast<
                std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            if (ahora - g_macUltimoIntento < 5000) return g_mac;
            g_macUltimoIntento = ahora;
            g_mac = macNativa();
            if (!g_mac.empty())
            {
                std::string h;
                for (char c : g_mac) if (c != ':') h += c;
                if (h.size() >= 4) g_mac4 = h.substr(h.size() - 4);
            }
        }
        return g_mac;
    }
    std::string androidMac4()
    {
        androidMac();
        std::lock_guard<std::mutex> lk(g_macMu);
        return g_mac4;
    }
}

static std::mutex g_mu;
// Arrancar/Parar Se Serializan Entre Si, Pero Sin Tener g_mu
// Mientras Esperan A Los Hilos: Con g_mu Cogido El Dibujo Se
// Quedaba Congelado Y Al Guardar Config Parecia Pillado.
static std::mutex g_cicloMu;
static Config g_cfg;
static AppState g_state;
static std::unique_ptr<SdCard> g_sd;
static std::unique_ptr<StratumMiner> g_miner;
static std::unique_ptr<NetDataService> g_net;
static std::unique_ptr<WebServer> g_web;
static Gfx g_gfx;
static InputState g_input;
static LedController g_leds;
static LedOutput g_ledOut;
static int g_screen = 0;
static double g_autoTimer = 0;
static std::chrono::steady_clock::time_point g_start;
static std::atomic<bool> g_running{false};
static std::atomic<bool> g_pausedCalor{false};
// Parado A Mano Con El Boton Parar. Aparte Del Calor Y Del Horario:
// Reanudar Es Quitar Esto, Sin Reiniciar La App Ni La Pool.
static std::atomic<bool> g_pausedUser{false};
static std::string g_dir;
static bool g_assetsOk = false;
// Lo Que Pide El Hilo Principal Va En Atomicos Y Lo Aplica El Hilo
// De Dibujo: El Principal Nunca Espera El Mutex Del Render, Que
// Esperando Es Como Salia El Cartel De No Responde.
static std::atomic<int> g_nextPendiente{0};
static std::atomic<int> g_goPendiente{-1};
static std::atomic<bool> g_touchPendiente{false};
static std::atomic<int> g_touchX{0}, g_touchY{0};
static std::atomic<bool> g_pausaSucia{false};
static std::mutex g_statsMu;
static std::string g_statsCache = "Arrancando...";

static double timeSec()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
}
static void aplicaHorario()
{
    if (!g_miner) return;
    int h = g_state.horario.load();
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    bool dentro = h == 1 || (h == 2 && tm.tm_hour >= 8 && tm.tm_hour < 20) ||
                  (h == 3 && (tm.tm_hour >= 20 || tm.tm_hour < 8));
    g_miner->setPaused(!dentro || g_pausedCalor.load() || g_pausedUser.load());
}
static void nextScreen(int d)
{
    g_screen = (g_screen + d + SCREEN_COUNT) % SCREEN_COUNT;
    g_state.screen = g_screen;
    g_autoTimer = 0;
}
// Modo Auto Como En El PC Minimizado: Avanza Aunque La App Este En
// Segundo Plano O Con La Pantalla Apagada. Antes Solo Avanzaba Al
// Dibujar, Y Al Volver El dt Grande Se Tiraba: Se Quedaba En La
// Misma Pantalla Para Siempre. Lo Llaman El Render Y El Tick Del
// Servicio, Siempre Con g_mu Cogido.
static int g_pantallaAnterior = -1;
static double g_lastAutoT = -1;
static void avanzaAuto(double t)
{
    if (g_lastAutoT < 0) g_lastAutoT = t;
    double dt = t - g_lastAutoT;
    g_lastAutoT = t;
    if (dt < 0) dt = 0;
    if (g_state.screen.load() != g_screen)
    { // Cambio Manual Desde La Web En Segundo Plano: Cuenta De Cero
        g_screen = g_state.screen.load();
        g_autoTimer = 0;
        dt = 0;
    }
    if (g_screen == PANTALLA_SIMULACIONES &&
        g_pantallaAnterior != PANTALLA_SIMULACIONES)
        reiniciaSimulaciones(t);
    if (g_state.autoMode.load() && g_miner)
    {
        double queda = dt;
        while (true)
        {
            if (g_screen == PANTALLA_SIMULACIONES)
            {
                // En Las Simulaciones El Automatico No Corta Al Minuto:
                // Se Queda Hasta Que Acaban Todas Y Luego Sigue.
                if (simulacionesAcabadas(t, g_miner->stats().hashrate.load()))
                {
                    nextScreen(1);
                    if (g_screen == PANTALLA_SIMULACIONES)
                        reiniciaSimulaciones(t);
                }
                break;
            }
            g_autoTimer += queda;
            queda = 0;
            if (g_autoTimer < 60.0) break;
            double resto = g_autoTimer - 60.0;
            nextScreen(1);
            g_autoTimer = resto;
            if (g_screen == PANTALLA_SIMULACIONES)
                reiniciaSimulaciones(t - resto);
        }
    }
    g_pantallaAnterior = g_screen;
}

// LEDs y pitidos con g_mu cogido, igual dibujando que en segundo
// plano: si mino un bloque minimizado, la fiesta y el pi pi pi no
// esperan a que vuelvas a abrir la app. Los toca Java, que aqui
// no hay altavoz.
static void tickLeds(double t, bool touched)
{
    LedClock lc;
    lc.nowMs = int64_t(t * 1000);
    lc.epochSec = nowEpoch();
    std::time_t tt = (std::time_t)lc.epochSec;
    std::tm tm{}; localtime_r(&tt, &tm);
    lc.hour = tm.tm_hour; lc.minute = tm.tm_min; lc.second = tm.tm_sec;
    lc.wday = tm.tm_wday; lc.month = tm.tm_mon + 1; lc.mday = tm.tm_mday;
    g_ledOut = g_leds.tick(lc, g_miner->stats().hashrate.load(),
                           g_miner->stats().valids.load(), g_screen,
                           g_state.ledsOff.load(), touched);
    if (g_ledOut.beepMs > 0 && g_cfg.sound)
        g_pitidoPendiente = (g_ledOut.beepFreq << 16) | g_ledOut.beepMs;
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *)
{
    g_vm = vm;
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_initAssets(JNIEnv *env, jclass, jbyteArray images, jbyteArray font)
{
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_assetsOk) return;
    jsize ni = env->GetArrayLength(images);
    std::vector<uint8_t> bi(ni);
    env->GetByteArrayRegion(images, 0, ni, reinterpret_cast<jbyte *>(bi.data()));
    loadImagesFromMemory(bi.data(), bi.size());
    jsize nf = env->GetArrayLength(font);
    std::vector<uint8_t> bf(nf);
    env->GetByteArrayRegion(font, 0, nf, reinterpret_cast<jbyte *>(bf.data()));
    g_gfx.initAndroid();
    g_gfx.setFontData(bf.data(), bf.size());
    g_assetsOk = true;
}

extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_start(JNIEnv *env, jclass clazz, jstring dir)
{
    std::lock_guard<std::mutex> ciclo(g_cicloMu);
    if (!g_httpClass) g_httpClass = (jclass)env->NewGlobalRef(clazz);
    if (g_running) return;
    const char *d = env->GetStringUTFChars(dir, nullptr);
    std::string dirStr = d ? d : ".";
    env->ReleaseStringUTFChars(dir, d);
    Config cfg = loadConfig(dirStr + "/config.ini");
    if (cfg.worker == "M8AX-PC") cfg.worker = "M8AX-Android";
    auto sd = std::make_unique<SdCard>(dirStr);
    sd->init();
    auto miner = std::make_unique<StratumMiner>(cfg);
    miner->setConsoleSink([](const std::string &s) { g_state.log(s); });
    auto net = std::make_unique<NetDataService>(cfg, miner->stats(), g_state, *sd);
    std::unique_ptr<WebServer> web;
    if (cfg.webPort > 0)
        web = std::make_unique<WebServer>(cfg, miner->stats(), net->data(),
                                          g_state, *sd, miner->threadCount());
    miner->start();
    net->start();
    if (web) web->start();
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_dir = dirStr;
        g_cfg = cfg;
        g_state.horario = cfg.horario;
        g_state.autoMode = cfg.autoScreen;
        g_state.telegramMinutes = cfg.telegramMinutes;
        g_state.screen = 0;
        g_screen = 0;
        g_start = std::chrono::steady_clock::now();
        g_lastAutoT = -1;
        g_pantallaAnterior = -1;
        g_autoTimer = 0;
        g_leds.reiniciaBloque();
        g_ledOut = LedOutput{};
        g_pitidoPendiente = 0;
        g_sd = std::move(sd);
        g_miner = std::move(miner);
        g_net = std::move(net);
        g_web = std::move(web);
        aplicaHorario();
        g_running = true;
    }
    __android_log_print(ANDROID_LOG_INFO, "M8AX", "Minero Android Arrancado, Motor %s",
                        g_miner->engineName());
}

extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_stop(JNIEnv *, jclass)
{
    std::lock_guard<std::mutex> ciclo(g_cicloMu);
    std::unique_ptr<StratumMiner> miner;
    std::unique_ptr<WebServer> web;
    std::unique_ptr<NetDataService> net;
    std::unique_ptr<SdCard> sd;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (!g_running) return;
        g_running = false;
        g_pitidoPendiente = 0;
        miner = std::move(g_miner);
        web = std::move(g_web);
        net = std::move(g_net);
        sd = std::move(g_sd);
    }
    // Esperar A Los Hilos Sin g_mu: El Dibujo Sigue Y La App
    // Responde Mientras Para.
    if (miner) miner->stop();
    if (web) web->stop();
    if (net)
    {
        // Precios/Clima/Telegram Pueden Estar En Una Peticion HTTP
        // De Segundos: Que Eso No Retrase El Rearranque Al Guardar
        // Config. El Viejo Se Apaga En Su Hilo Y Se Tira Solo; El
        // Nuevo Ya Mina Con La Config Nueva.
        // No quiero que un fallo parando lo viejo se lleve la app
        // por delante: ese hilo se traga lo que salga.
        try
        {
            std::thread([net = std::move(net), sd = std::move(sd),
                         miner = std::move(miner)]() mutable {
                try { net->stop(); } catch (...) {}
            }).detach();
        }
        catch (...) {}
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_m8ax_nerdminer_Native_running(JNIEnv *, jclass) { return g_running ? JNI_TRUE : JNI_FALSE; }

extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_setPaused(JNIEnv *, jclass, jboolean p)
{
    g_pausedCalor = p;
    g_pausaSucia = true;
    // Si El Mutex Esta Libre Lo Aplico Ya ( Parar Desde La
    // Notificacion Con La App En Fondo ); Si No, Lo Aplica El
    // Siguiente Frame. Nunca Espero.
    std::unique_lock<std::mutex> lk(g_mu, std::try_to_lock);
    if (lk.owns_lock()) { aplicaHorario(); g_pausaSucia = false; }
}

extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_setUserPaused(JNIEnv *, jclass, jboolean p)
{
    g_pausedUser = p;
    g_pausaSucia = true;
    std::unique_lock<std::mutex> lk(g_mu, std::try_to_lock);
    if (lk.owns_lock()) { aplicaHorario(); g_pausaSucia = false; }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_m8ax_nerdminer_Native_userPaused(JNIEnv *, jclass)
{
    return g_pausedUser.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_setMac4(JNIEnv *env, jclass, jstring mac)
{
    if (!mac) return;
    const char *m = env->GetStringUTFChars(mac, nullptr);
    if (m && *m)
    {
        std::string h;
        for (const char *p = m; *p; p++)
            if ((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'F') ||
                (*p >= 'a' && *p <= 'f'))
                h += char(std::toupper((unsigned char)*p));
        // Java Manda La MAC Entera; Para Telegram Solo Los Ultimos 4.
        // Un Vacio No Pisa La Que Ya Tenia, Y La Aleatoria De La Red
        // Wifi Tampoco Entra, Que Esa No Es La De Fabrica.
        unsigned int primero = 0;
        if (h.size() >= 12 &&
            sscanf(h.c_str(), "%02x", &primero) == 1 && !(primero & 0x03))
        {
            std::lock_guard<std::mutex> lk(m8ax::g_macMu);
            g_mac = m;
            g_mac4 = h.substr(h.size() - 4);
        }
    }
    env->ReleaseStringUTFChars(mac, m);
}
extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_touch(JNIEnv *, jclass, jint x, jint y)
{
    g_touchX = x; g_touchY = y; g_touchPendiente = true;
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_m8ax_nerdminer_Native_newsLink(JNIEnv *env, jclass, jint x, jint y)
{
    return env->NewStringUTF(noticiaEnlaceEn(x, y).c_str());
}
extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_next(JNIEnv *, jclass, jint d)
{
    g_nextPendiente += d;
}
extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_setAuto(JNIEnv *, jclass, jboolean on)
{
    g_state.autoMode = on;
    g_state.avisaModoAuto(on);
    g_autoTimer = 0;
    if (g_running.load()) g_lastAutoT = timeSec();
}
extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_tickAuto(JNIEnv *, jclass)
{
    // El Servicio Lo Llama Cada 200 ms Aunque No Se Dibuje Nada.
    // Aqui hago lo que no puede esperar al render: el horario, la
    // fiesta de bloque con sus pitidos y el modo auto.
    if (!g_running.load()) return;
    std::unique_lock<std::mutex> lk(g_mu, std::try_to_lock);
    if (!lk.owns_lock()) return; // Dibujando: Ya Lo Hace El Render
    if (!g_running.load() || !g_miner) return;
    double t = timeSec();
    if (g_state.autoMode.load()) avanzaAuto(t);
    tickLeds(t, false);
    static int64_t ultimoHorarioMs = 0;
    int64_t ahoraMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now().time_since_epoch())
                          .count();
    if (g_pausaSucia.exchange(false) || ahoraMs - ultimoHorarioMs >= 2000)
    {
        ultimoHorarioMs = ahoraMs;
        aplicaHorario();
    }
}
extern "C" JNIEXPORT jboolean JNICALL
Java_com_m8ax_nerdminer_Native_auto(JNIEnv *, jclass) { return g_state.autoMode ? JNI_TRUE : JNI_FALSE; }
extern "C" JNIEXPORT jint JNICALL
Java_com_m8ax_nerdminer_Native_screen(JNIEnv *, jclass) { return g_screen; }
extern "C" JNIEXPORT jboolean JNICALL
Java_com_m8ax_nerdminer_Native_quieta(JNIEnv *, jclass)
{
    // Las Mismas Pantallas Quietas Que En El PC: Cambian Una Vez Por
    // Segundo Como Mucho Y A 15 fps Se Ven Igual. El Resto Se Mueve Y
    // Va A 60 Con El Vsync, Que A 5 Iba Todo A Saltos.
    static const bool pantallaQuieta[SCREEN_COUNT] = {
        false, true, true, true, false, true, true, false, false, false,
        false, true, true, true, false, true, true, true, false, false,
        false, false, false, false, false, false, false, false, false, false,
        false, false, false, false, false, false, false, false, false, false,
        false, false, false, false, false, true, false, false, true, true,
        false};
    int i = g_state.screen.load();
    return (i >= 0 && i < SCREEN_COUNT && pantallaQuieta[i]) ? JNI_TRUE : JNI_FALSE;
}
extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_fijaDibujo(JNIEnv *, jclass)
{
    // El Hilo De Dibujo A Los Dos Nucleos Mas Pequenos Segun El
    // Kernel: Uno Lo Deja Libre El Minero Y El Otro Lo Cede Por
    // Prioridad Baja Cuando Dibujar Lo Necesita. En Uno Solo, Con
    // El Sistema Ahi Tambien, Las Animaciones Iban Lentas.
    long khzCpu[64];
    int nCpu = 0;
    for (int i = 0; i < 64; i++)
    {
        char ruta[128];
        snprintf(ruta, sizeof ruta,
                 "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", i);
        FILE *f = fopen(ruta, "r");
        if (!f) break;
        long khz = 0;
        if (fscanf(f, "%ld", &khz) != 1) khz = 0;
        fclose(f);
        khzCpu[nCpu++] = khz;
    }
    if (nCpu == 0) return;
    cpu_set_t set;
    CPU_ZERO(&set);
    for (int k = 0; k < 2 && k < nCpu; k++)
    {
        int mejor = -1;
        for (int i = 0; i < nCpu; i++)
            if (!CPU_ISSET(i, &set) &&
                (mejor < 0 || khzCpu[i] < khzCpu[mejor]))
                mejor = i;
        if (mejor >= 0) CPU_SET(mejor, &set);
    }
    sched_setaffinity(0, sizeof set, &set);
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_m8ax_nerdminer_Native_screenName(JNIEnv *env, jclass, jint i)
{
    return env->NewStringUTF(screenName(i));
}
extern "C" JNIEXPORT void JNICALL
Java_com_m8ax_nerdminer_Native_goScreen(JNIEnv *, jclass, jint i)
{
    if (i >= 0 && i < SCREEN_COUNT) g_goPendiente = i;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_m8ax_nerdminer_Native_stats(JNIEnv *env, jclass)
{
    // La Notificacion Lo Pide Desde El Hilo Principal: Si El Render
    // Tiene El Mutex, Devuelvo El Ultimo Texto Y No Espero Nada.
    std::unique_lock<std::mutex> lk(g_mu, std::try_to_lock);
    if (lk.owns_lock() && g_miner)
    {
        auto &st = g_miner->stats();
        char buf[256];
        snprintf(buf, sizeof buf, "%s%s | %s | Shares %llu/%llu | %s",
                 g_pausedUser.load() ? "Parado | " : "",
                 formatHashrate(st.hashrate.load()).c_str(), g_miner->engineName(),
                 (unsigned long long)st.sharesAccepted.load(),
                 (unsigned long long)st.sharesSent.load(),
                 st.authorized.load() ? "Pool Conectada" : "Conectando...");
        std::lock_guard<std::mutex> lk2(g_statsMu);
        g_statsCache = buf;
    }
    std::lock_guard<std::mutex> lk2(g_statsMu);
    return env->NewStringUTF(g_statsCache.c_str());
}

static void dibujaAnimo(uint32_t n, uint16_t color565, double ta)
{
    // Fondo Todo Negro: Fuera La Letra Encolada De La Pantalla De
    // Debajo, Que Si No Se Veia Encima De La Cara Y El Mensaje.
    g_gfx.beginTextOverlay(true);
    const Color negro = col(0, 0, 0), blanco = col(255, 255, 255);
    const Color amarillo = c565(0xFFE0), naranja = c565(0xFD20);
    g_gfx.fillRect(0, 0, FB_W, FB_H, negro);
    int v = int(n % 6);
    if (v >= 4)
    {
        auto ojo = [&](int x, int y)
        {
            g_gfx.fillCircle(x, y, 20, blanco);
            g_gfx.drawCircle(x, y, 20, negro);
            g_gfx.fillCircle(x + 4, y + 3, 9, negro);
            g_gfx.fillCircle(x + 7, y - 1, 3, blanco);
        };
        auto arco = [&](int cx, int cy, int r, int a0, int a1, int grosor,
                        Color c)
        {
            for (int a = a0; a <= a1; a += 3)
            {
                double rad = a * 0.0174533;
                g_gfx.fillCircle(cx + int(std::lround(r * std::cos(rad))),
                                 cy + int(std::lround(r * std::sin(rad))),
                                 grosor, c);
            }
        };
        auto sonrisa = [&] { arco(160, 100, 62, 25, 155, 4, negro); };
        g_gfx.fillCircle(160, 106, 102, naranja);
        g_gfx.fillCircle(160, 106, 98, amarillo);
        ojo(122, 84);
        ojo(198, 84);
        sonrisa();
        g_gfx.text(160, 214, "... By M8AX ...", 16, blanco, 1);
        if (v == 4)
        {
            bool abierto = ta < 0.6 || (ta >= 1.2 && ta < 1.7) || ta >= 2.3;
            if (!abierto)
            {
                g_gfx.fillCircle(198, 84, 24, amarillo);
                arco(198, 96, 18, 200, 340, 4, negro);
            }
        }
        else
        {
            bool fuera = (ta >= 0.5 && ta < 1.3) || (ta >= 1.7 && ta < 2.5);
            if (fuera)
            {
                g_gfx.fillRoundRect(140, 152, 40, 42, 16, c565(0xF800));
                g_gfx.drawFastVLine(160, 160, 24, c565(0x8000));
            }
        }
        return;
    }
    static const char *const textos[4][6] = {
        {"La Esperanza Es", "Lo Ultimo Que", "Se Pierde...",
         "Lo Conseguiremos!", "", "VAMOS !"},
        {"Hope Is The Last", "Thing To Lose, We", "Will Achieve It!", "",
         "COME ON !", ""},
        {"Paciencia, Que Un", "Dia Seremos Ricos", "Y Lo Celebraremos", "",
         "ANIMO !", ""},
        {"Someday We Will", "Be Rich, Keep", "Mining, Friend!", "",
         "NEVER GIVE UP !", ""}};
    int nl = v == 0 ? 6 : 5;
    int y = (240 - (nl * 24 + 8 + 16)) / 2;
    for (int i = 0; i < nl; i++, y += 24)
        if (textos[v][i][0])
            g_gfx.text(160, y, textos[v][i], 24, c565(color565), 1);
    g_gfx.text(160, y + 8, "... By M8AX ...", 16, blanco, 1);
}


// Navidad Y Animo Como En El PC: Nieve 5 s Y Texto 1,5 s Del 20 Dic
// Al 6 Ene Al Arrancar Y Dias Pares A Y Media En Horas Pares, Y
// mensajeAnimo Con Sus 4 Textos Y 2 Caritas, 3 Segundos. Bloque
// Manda Antes Que Esto Y El 10 De Marzo El Animo No Sale.
static bool dibujaNavidadAnimo(double timeSec)
{
    static bool arranqueHecho = false;
    static int claveHecha = -1;
    static double navDesde = -100.0;
    static int navCopos = 100;
    static float copoX[200], copoY[200];
    static double ultimoT = 0;
    double dt = timeSec - ultimoT;
    ultimoT = timeSec;
    static int64_t epochCache = -1;
    static std::tm tmvCache{};
    int64_t epochAhora = nowEpoch();
    if (epochAhora != epochCache)
    {
        epochCache = epochAhora;
        std::time_t tt = (std::time_t)epochAhora;
        localtime_r(&tt, &tmvCache);
    }
    std::tm tmv = tmvCache;
    int mes = tmv.tm_mon + 1, dia = tmv.tm_mday;
    int clave = mes * 10000 + dia * 100 + tmv.tm_hour;
    bool toca = false;
    if (!arranqueHecho)
    {
        arranqueHecho = true;
        toca = esEpocaNavidad(mes, dia);
    }
    if (navidadHorario(mes, dia, tmv.tm_hour, tmv.tm_min) && clave != claveHecha)
        toca = true;
    if (toca && timeSec - navDesde > 10.0)
    {
        claveHecha = clave;
        navDesde = timeSec;
        navCopos = mes == 12 ? 100 : 200;
        uint32_t r = (uint32_t)(timeSec * 1000.0) ^ 0x4D384158u;
        for (int i = 0; i < navCopos; i++)
        {
            r = r * 1664525u + 1013904223u;
            copoX[i] = float((r >> 8) % 318);
            r = r * 1664525u + 1013904223u;
            copoY[i] = float((r >> 8) % 240);
        }
    }
    double t = timeSec - navDesde;
    bool navActiva = t >= 0 && t < 6.5;
    {
        static double animoDesde = -100.0;
        static uint32_t animoRnd = 0;
        static uint16_t animoColor = 0xFFFF;
        static std::mt19937 rng{std::random_device{}() ^
                                uint32_t(nowEpoch())};
        double ta = timeSec - animoDesde;
        bool cumple = mes == 3 && dia == 10;
        if (!navActiva && !cumple && ta >= 3.0)
        {
            uint32_t rnd = rng();
            if (animoToca(rnd, tmv.tm_sec, dia))
            {
                animoDesde = timeSec;
                animoRnd = rnd;
                static const uint16_t colores[15] = {
                    0xFFFF, 0xF800, 0x07E0, 0x001F, 0xFFE0, 0x07FF, 0xF81F,
                    0xFD20, 0xAFE5, 0xFC9F, 0x915C, 0x867D, 0x04FF, 0xFEA0,
                    0xF810};
                animoColor = colores[rng() % 15];
                ta = 0;
            }
        }
        if (!navActiva && ta >= 0 && ta < 3.0)
        {
            dibujaAnimo(animoRnd, animoColor, ta);
            return true;
        }
    }
    if (!navActiva)
        return false;
    g_gfx.beginTextOverlay(true); // Negro Limpio, Sin Letra De Debajo
    g_gfx.fillRect(0, 0, FB_W, FB_H, col(0, 0, 0));
    if (t < 5.0)
    {
        float vel = navCopos > 100 ? 200.0f : 114.0f;
        for (int i = 0; i < navCopos; i++)
        {
            copoY[i] += vel * float(dt > 0.1 ? 0.1 : dt);
            if (copoY[i] > 238)
                copoY[i] -= 240;
            g_gfx.fillRect(int(copoX[i]), int(copoY[i]), 2, 2, col(255, 255, 255));
        }
    }
    else
    {
        static const Color pal[] = {col(255, 60, 60), col(60, 255, 60),
                                    col(255, 255, 60), col(60, 255, 255), col(255, 60, 255),
                                    col(255, 160, 40), col(255, 255, 255)};
        Color c = pal[int(timeSec * 2) % 7];
        g_gfx.text(160, 85, mes == 12 ? "FELIZ NAVIDAD" : "HAPPY NEW YEAR",
                   24, c, 1);
    }
    return true;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_m8ax_nerdminer_Native_pitido(JNIEnv *, jclass)
{
    return g_pitidoPendiente.exchange(0);
}
extern "C" JNIEXPORT jboolean JNICALL
Java_com_m8ax_nerdminer_Native_render(JNIEnv *env, jclass, jobject bmp,
                                      jint dstW, jint dstH)
{
    std::lock_guard<std::mutex> lk(g_mu);
    if (dstW <= 0 || dstH <= 0 || !bmp) return JNI_FALSE;
    // Directo A La Memoria Del Bitmap: Ni Array De Pixeles Ni Copias
    // Del Frame Entero En Cada Vsync.
    AndroidBitmapInfo info{};
    void *memBmp = nullptr;
    if (AndroidBitmap_getInfo(env, bmp, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
        int(info.width) != dstW || int(info.height) != dstH ||
        AndroidBitmap_lockPixels(env, bmp, &memBmp) != ANDROID_BITMAP_RESULT_SUCCESS ||
        !memBmp)
        return JNI_FALSE;
    struct Desbloquea
    {
        JNIEnv *env; jobject bmp;
        ~Desbloquea() { AndroidBitmap_unlockPixels(env, bmp); }
    } desbloquea{env, bmp};
    uint32_t *dstBmp = static_cast<uint32_t *>(memBmp);
    if (!g_miner || !g_net)
        // Rearrancando Tras Guardar Config: Dejo El Ultimo Frame En
        // Pantalla En Vez De Negro O Congelado, Y En Cuanto El
        // Minero Nuevo Esta, Sigue Dibujando Y Minando.
        return JNI_FALSE;
    // Lo Que Pidió El Hilo Principal Sin Esperar, Aplicado Aqui.
    int go = g_goPendiente.exchange(-1);
    if (go >= 0 && go < SCREEN_COUNT)
    { g_screen = go; g_state.screen = go; g_autoTimer = 0; }
    int nxt = g_nextPendiente.exchange(0);
    if (nxt != 0) nextScreen(nxt);
    if (g_touchPendiente.exchange(false))
    {
        g_pitidoPendiente = 0; // Un toque y a callar, tambien el que ya esperaba
        g_input.clicked = true;
        g_input.clickX = g_touchX.load(); g_input.clickY = g_touchY.load();
        g_input.mouseX = g_touchX.load(); g_input.mouseY = g_touchY.load();
        g_input.mouseDown = true;
    }
    if (g_pausaSucia.exchange(false)) aplicaHorario();
    double t = timeSec();
    static double lastT = 0;
    lastT = t;
    avanzaAuto(t);
    static double lastHorario = 0;
    if (t - lastHorario > 2.0 || t < lastHorario) { lastHorario = t; aplicaHorario(); }

    tickLeds(t, g_input.clicked);

    // Como En El PC: La Letra Se Encola Y Se Dibuja Despues De Componer,
    // A Resolucion De Panel. Directo Al 320x240 Salia Blanda Al Escalar.
    g_gfx.beginTextOverlay(true);
    g_gfx.beginFrame();
    ScreenContext ctx{g_gfx, g_miner->stats(), g_net->data(), g_cfg, g_input,
                      t, g_screen, g_state.autoMode.load(), g_miner->threadCount(), &g_state};
    drawScreen(ctx);

    bool ingles = false;
    bool avisoVisible = false;
    bool bloqueVisible = g_leds.avisoBloqueVisible(int64_t(t * 1000), ingles);
    if (bloqueVisible)
    {
        avisoVisible = true;
        // Igual Que En El PC: Color Que Rota Cada Segundo Y Mi Canal.
        static const Color pal[] = {col(255, 60, 60), col(60, 255, 60),
                                    col(255, 255, 60), col(60, 255, 255), col(255, 60, 255),
                                    col(255, 160, 40), col(255, 255, 255)};
        Color c = pal[int(t) % 7];
        g_gfx.beginTextOverlay(true); // Negro Limpio, Sin Letra De Debajo
        g_gfx.fillRect(0, 0, FB_W, FB_H, col(0, 0, 0));
        g_gfx.text(160, 45, ingles ? "YOU MINED A" : "HAS MINADO UN", 24, c, 1);
        g_gfx.text(160, 80, ingles ? "BLOCK CHAMPION" : "BLOQUE CAMPEON", 24, c, 1);
        g_gfx.text(160, 115, ingles ? "CONGRATULATIONS!" : "ENHORABUENA!", 24, c, 1);
        g_gfx.text(160, 160, "... By M8AX...", 16, palette::WHITE, 1);
        g_gfx.text(160, 185, "youtube.com/m8ax", 16, palette::WHITE, 1);
    }
    else
        avisoVisible = dibujaNavidadAnimo(t);
    // Brillo Y Noche De La Web, Como En El PC
    double factor = g_state.brightness.load() / 255.0;
    if (g_state.nightMode.load() == 1) factor *= 0.25;
    int64_t epochAhora = int64_t(std::time(nullptr));
    // El aviso de bloque manda sobre el negro de la web, la noche
    // apagada y el parpadeo: para eso esta, para que lo veas.
    bool blank = !bloqueVisible &&
                 (!g_state.screenOn.load() || g_state.nightMode.load() == 2 ||
                  (epochAhora < g_state.blinkUntilEpoch.load() &&
                   (epochAhora % 2) == 0));
    uint32_t *px = g_gfx.pixels();
    if (blank) std::memset(px, 0, size_t(FB_W) * FB_H * 4);
    else if (factor < 0.999)
        for (int i = 0; i < FB_W * FB_H; i++)
        {
            uint32_t v = px[i];
            px[i] = (uint32_t(((v >> 16) & 255) * factor) << 16) |
                    (uint32_t(((v >> 8) & 255) * factor) << 8) |
                    uint32_t((v & 255) * factor);
        }
    // Los LEDs Debajo De Las Caras Y Los Mensajes, Como En El PC:
    // Con Aviso En Pantalla No Se Pintan Encima De La Cara.
    if (!avisoVisible && !g_state.ledsOff.load())
    {
        const uint8_t br[3] = {g_ledOut.r, g_ledOut.g, g_ledOut.b};
        const Color base[3] = {col(255, 0, 0), col(0, 255, 0), col(0, 90, 255)};
        LedPos lp = ledPosicion(g_screen);
        if (g_screen == 0 && g_cfg.walletIsExample()) lp = {302, 8};
        for (int i = 0; i < 3; i++)
        {
            int cx = lp.x - 12 + i * 12, cy = lp.y, rad = 5;
            for (int y = -7; y <= 7; y++)
                for (int x = -7; x <= 7; x++)
                {
                    int d2 = x * x + y * y;
                    if (d2 > 49) continue;
                    Color c;
                    if (d2 > rad * rad) c = d2 > 36 ? col(90, 90, 90) : col(10, 10, 10);
                    else if (br[i] == 0)
                        c = (d2 > (rad - 1) * (rad - 1))
                                ? col(base[i].r / 2, base[i].g / 2, base[i].b / 2)
                                : col(22, 22, 22);
                    else
                    {
                        int v = br[i] <= 15 ? 150 + int(br[i]) * 3
                                            : 195 + (int(br[i]) - 15) * 60 / 240;
                        c = col(uint8_t(base[i].r * v / 255), uint8_t(base[i].g * v / 255),
                                uint8_t(base[i].b * v / 255));
                        if (x == -2 && y == -2) c = col(255, 255, 255);
                    }
                    g_gfx.pixel(cx + x, cy + y, c);
                }
        }
    }
    if (!blank && !bloqueVisible && g_state.cartelModoAutoVisible())
    {
        g_gfx.fillRect(60, 97, 200, 46, col(8, 16, 48));
        g_gfx.rect(60, 97, 200, 46, palette::ORANGE);
        g_gfx.text(160, 108, g_state.autoCartelOn.load() ? "Modo Auto On" : "Modo Auto Off",
                   22, palette::WHITE, 1);
    }
    // Parado A Mano Se Ve En Pantalla, Que Antes Paraba Y No Se
    // Sabia Ni Como Reanudar.
    // El Letrero Solo 3 Segundos: Ya Pone Reanudar En El Boton.
    static double paradoDesde = -1;
    if (!g_pausedUser.load()) paradoDesde = -1;
    else if (paradoDesde < 0 || paradoDesde > t) paradoDesde = t;
    // Pausado Por Calor: Aviso En Pantalla Hasta Que Java Lo
    // Reactiva Solo ( 30 Minutos Y Bateria Por Debajo De 45 ).
    if (!blank && !bloqueVisible && g_pausedCalor.load())
    {
        g_gfx.fillRect(40, 92, 240, 56, col(48, 8, 8));
        g_gfx.rect(40, 92, 240, 56, palette::ORANGE);
        g_gfx.text(160, 100, "Pausado Por Calor", 22, palette::WHITE, 1);
        g_gfx.text(160, 128, "Se Reactiva Solo", 13, palette::YELLOW, 1);
    }
    if (!blank && !bloqueVisible && g_pausedUser.load() && t - paradoDesde < 3.0)
    {
        g_gfx.fillRect(50, 92, 220, 56, col(48, 8, 8));
        g_gfx.rect(50, 92, 220, 56, palette::ORANGE);
        g_gfx.text(160, 100, "Minero Parado", 22, palette::WHITE, 1);
        g_gfx.text(160, 128, "Toca Reanudar Para Seguir", 13, palette::YELLOW, 1);
    }
    g_input.clicked = false;
    g_input.mouseDown = false;
    g_input.typed = 0;
    g_input.backspace = false;

    // Como En El PC: Si El Frame Es El Mismo Que Ya Esta En Pantalla,
    // No Repinto Nada. A 60 fps En Pantallas Que Cambian Poco Pasa
    // Mucho, Y Esa CPU Mina. Comparar Es Mas Barato Que Recomponer.
    static std::vector<uint32_t> fbAntes;
    static uint32_t *antesDst = nullptr;
    static std::vector<uint8_t> maskAntes;
    static uint64_t textoAntes = 0, fondoAntes = 0;
    static bool antesValido = false, antesBlank = false, antesCompuesto = false;
    static int antesW = 0, antesH = 0;
    static double antesFactor = -1.0;
    uint64_t textoHash = g_gfx.textQueueHash();
    uint64_t fondoHash = g_gfx.bgPlacements().size();
    for (const auto &pl : g_gfx.bgPlacements())
        fondoHash = fondoHash * 1099511628211ull ^
                    uint64_t(uint32_t(pl.img) | (uint32_t(pl.x) << 8) |
                             (uint32_t(pl.y) << 16) | (uint32_t(pl.w) << 24));
    bool mismoTamano = dstW == antesW && dstH == antesH;
    // Identico: Java Sigue Ensenyando El Bitmap De Delante, No Toco Nada.
    bool identico = antesValido && mismoTamano && blank == antesBlank &&
                    factor == antesFactor && textoHash == textoAntes &&
                    fondoHash == fondoAntes &&
                    fbAntes.size() == size_t(FB_W) * FB_H &&
                    std::memcmp(fbAntes.data(), px,
                                size_t(FB_W) * FB_H * sizeof(uint32_t)) == 0 &&
                    maskAntes.size() == g_gfx.bgMask().size() &&
                    std::memcmp(maskAntes.data(), g_gfx.bgMask().data(),
                                maskAntes.size()) == 0;
    if (identico) return JNI_FALSE;
    // Solo Rehago El Frame Entero Si Hay Que Borrar Lo De Antes: La
    // Letra Se Ha Movido, Vengo De Negro O Ha Cambiado El Tamano.
    bool entero = !antesValido || !mismoTamano || blank != antesBlank ||
                  textoHash != textoAntes || !antesCompuesto;
    // Composicion Como En El PC: Fondo De Su Version x4, Dibujo Encima
    // Tal Cual Y Letra Nitida Al Final, Todo A Tamano De Panel. Antes
    // Se Escalaba El 320x240 Entero Con Filtro Y La Letra Salia Blanda.
    // Si El Bitmap Trae Relleno Por Fila, Compongo En Un Buffer
    // Seguido Y Copio Fila A Fila Al Final. En El POCO No Pasa,
    // Pero En Otros Moviles El Stride Puede Ser Mayor Que El Ancho.
    static std::vector<uint32_t> bufferSeguido;
    bool strideOk = info.stride == uint32_t(dstW) * 4;
    if (!strideOk && bufferSeguido.size() != size_t(dstW) * dstH)
        bufferSeguido.assign(size_t(dstW) * dstH, 0xFF000000u);
    uint32_t *compuesto = strideOk ? dstBmp : bufferSeguido.data();
    if (!strideOk) entero = true;
    // Estado Para Cada Buffer Del Doble Buffer: La Letra De Este
    // Frame Y Una Generacion Que Sube Al Entrar O Salir De Negro,
    // Cambiar De Tamano O De Brillo. Si En El Buffer Que Toca La
    // Letra Era Otra, Componer Rehace El Frame Entero; Si No, Los
    // Numeros Viejos Quedaban Debajo De Los Nuevos Sobrepuestos.
    static uint64_t generacion = 0;
    static bool genBlank = false;
    static int genW = 0, genH = 0;
    static double genFactor = -1.0;
    if (blank != genBlank || dstW != genW || dstH != genH ||
        factor != genFactor)
    {
        generacion++;
        genBlank = blank; genW = dstW; genH = dstH; genFactor = factor;
    }
    uint64_t estadoHash = textoHash ^ (generacion * 0x9E3779B97F4A7C15ull);
    bool ok = false;
    if (!blank)
        ok = compositeHiResBackground(g_gfx, compuesto, dstW, dstH,
                                      0, 0, dstW, dstH, factor, entero,
                                      estadoHash);
    if (!ok)
    {
        // Sin Fondo Hi-Res ( SOS, Cine, Gracias... ): Cada Pixel Del
        // Framebuffer Es Un Rectangulo En El Panel, Como Pinta La
        // Composicion Hi-Res Lo Que No Es Fondo. Antes Era Un
        // Bilineal Flotante Del Frame Entero: 32 ms Por Frame En
        // Esta Maquina Y Mas En El Nucleo Pequeno Del Movil, Y Los
        // Destellos Del SOS De 150 ms Salian A Destiempo. Asi Son
        // ~1 ms Y El Morse Va A Su Tiempo, Como En El PC.
        for (int fy = 0; fy < FB_H; fy++)
        {
            int y0 = fy * dstH / FB_H, y1 = (fy + 1) * dstH / FB_H;
            const uint32_t *fila = px + fy * FB_W;
            for (int fx = 0; fx < FB_W; fx++)
            {
                uint32_t v = fila[fx];
                // RGBA En Memoria, Rojo En El Byte Bajo
                uint32_t outPx = 0xFF000000u | ((v & 255) << 16) |
                                 (v & 0xFF00u) | ((v >> 16) & 255);
                int x0 = fx * dstW / FB_W, x1 = (fx + 1) * dstW / FB_W;
                for (int y = y0; y < y1; y++)
                    std::fill(compuesto + size_t(y) * dstW + x0,
                              compuesto + size_t(y) * dstW + x1, outPx);
            }
        }
    }
    if (!blank)
        g_gfx.flushTextOverlayAndroid(compuesto, dstW, dstH,
                                      double(dstH) / FB_H, factor);
    else
        g_gfx.beginTextOverlay(true); // Tira La Cola, Pantalla Negra

    // El Alfa Ya Va Puesto Al Componer Y Al Dibujar La Letra: Nada
    // De Recorrer El Frame Entero Otra Vez Solo Para Eso.
    if (blank)
        std::fill(compuesto, compuesto + size_t(dstW) * dstH, 0xFF000000u);
    if (!strideOk)
        for (int y = 0; y < dstH; y++)
            std::memcpy(reinterpret_cast<char *>(memBmp) + size_t(y) * info.stride,
                        compuesto + size_t(y) * dstW, size_t(dstW) * 4);
    if (fbAntes.size() != size_t(FB_W) * FB_H)
        fbAntes.resize(size_t(FB_W) * FB_H);
    std::memcpy(fbAntes.data(), px, size_t(FB_W) * FB_H * sizeof(uint32_t));
    if (maskAntes.size() != g_gfx.bgMask().size())
        maskAntes.resize(g_gfx.bgMask().size());
    std::memcpy(maskAntes.data(), g_gfx.bgMask().data(), maskAntes.size());
    textoAntes = textoHash;
    fondoAntes = fondoHash;
    antesValido = true;
    antesBlank = blank;
    antesCompuesto = ok;
    antesW = dstW;
    antesH = dstH;
    antesDst = compuesto;
    antesFactor = factor;
    return JNI_TRUE;
}