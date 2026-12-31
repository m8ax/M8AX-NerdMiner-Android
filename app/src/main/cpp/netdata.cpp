// M8AX - Datos De Red: WinHTTP Para Binance, Open-Meteo, RSS Y Telegram
#include "netdata.hpp"
#include "telegram.hpp"
#include "android_bridge.hpp"
#include <random>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <chrono>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifndef NOMINMAX
#define NOMINMAX // Que windows.h No Pise Std::min/std::max Con Sus Macros
#endif
#include <windows.h>
#include <winhttp.h>
#include <iphlpapi.h> // GetAdaptersAddresses: La MAC Real Para Telegram
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

namespace m8ax
{

#ifdef _WIN32
    static std::wstring widen(const std::string &s)
    {
        return std::wstring(s.begin(), s.end());
    }
    // GET/POST Simple Con WinHTTP. Devuelve El Cuerpo, O "" Si Falla.
    static std::string httpRequest(const std::string &host, const std::string &path,
                                   bool https, const std::string &postBody = "")
    {
        std::string result;
        auto inicioHttp = std::chrono::steady_clock::now();
        HINTERNET session = WinHttpOpen(L"M8AX-NerdMiner-PC/1.0",
                                        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session)
            return result;
        WinHttpSetTimeouts(session, 5000, 5000, 8000, 8000);
        HINTERNET conn = WinHttpConnect(session, widen(host).c_str(),
                                        https ? INTERNET_DEFAULT_HTTPS_PORT
                                              : INTERNET_DEFAULT_HTTP_PORT,
                                        0);
        if (conn)
        {
            DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
            HINTERNET req = WinHttpOpenRequest(
                conn, postBody.empty() ? L"GET" : L"POST", widen(path).c_str(),
                nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (req)
            {
                const wchar_t *headers = postBody.empty()
                                             ? nullptr
                                             : L"Content-Type: application/x-www-form-urlencoded\r\n";
                BOOL ok = WinHttpSendRequest(
                    req, headers, headers ? DWORD(-1) : 0,
                    postBody.empty() ? WINHTTP_NO_REQUEST_DATA
                                     : (LPVOID)postBody.data(),
                    DWORD(postBody.size()), DWORD(postBody.size()), 0);
                if (ok && WinHttpReceiveResponse(req, nullptr))
                {
                    char buf[8192];
                    DWORD read = 0;
                    while (WinHttpReadData(req, buf, sizeof buf, &read) && read > 0)
                    {
                        // 15 s en total, no por trozo que gotee.
                        if (std::chrono::steady_clock::now() - inicioHttp >
                            std::chrono::seconds(15))
                            break;
                        result.append(buf, read);
                        if (result.size() > 2 * 1024 * 1024)
                        {
                            result.resize(2 * 1024 * 1024);
                            break;
                        }
                    }
                }
                WinHttpCloseHandle(req);
            }
            WinHttpCloseHandle(conn);
        }
        WinHttpCloseHandle(session);
        return result;
    }
#else
    static std::string httpRequest(const std::string &host, const std::string &path, bool https,
                                   const std::string &postBody = "")
    {
        std::string r = androidHttpRequest(host, path, https, postBody);
        if (r.size() > 2 * 1024 * 1024)
            r.resize(2 * 1024 * 1024);
        return r;
    }
#endif

    // Lo que me queda de plazo, en ms. 0 si ya se me acabo.
    static int64_t quedaMs(std::chrono::steady_clock::time_point fin)
    {
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      fin - std::chrono::steady_clock::now())
                      .count();
        return ms > 0 ? int64_t(ms) : 0;
    }

    // GET Directo Por IPv4 Y Sin Proxy, Como La CYD. Con Proxy O IPv6 ip-Api
    // Me Situaba En Otra Ciudad Y La Luna Salia 21 Min Antes.
    static std::string httpGetDirectoIpv4(const std::string &host,
                                          const std::string &path)
    {
#ifdef _WIN32
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo *res = nullptr;
        if (getaddrinfo(host.c_str(), "80", &hints, &res) != 0 || !res)
            return "";
        std::string out;
        // 8 s en total entre todas las direcciones, no 5 s por trozo:
        // si el servidor gotea, no me retrasa Telegram eternamente.
        auto finDirecto = std::chrono::steady_clock::now() +
                          std::chrono::seconds(8);
        for (addrinfo *ai = res; ai && out.empty() && quedaMs(finDirecto) > 0;
             ai = ai->ai_next)
        {
            SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (s == INVALID_SOCKET)
                continue;
            DWORD timeout = DWORD(std::min<int64_t>(5000, quedaMs(finDirecto)));
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout,
                       sizeof timeout);
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout,
                       sizeof timeout);
            if (connect(s, ai->ai_addr, int(ai->ai_addrlen)) == 0)
            {
                std::string req = "GET " + path + " HTTP/1.0\r\nHost: " + host +
                                  "\r\nConnection: close\r\n\r\n";
                size_t enviado = 0;
                while (enviado < req.size() && quedaMs(finDirecto) > 0)
                {
                    DWORD to = DWORD(quedaMs(finDirecto));
                    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO,
                               (const char *)&to, sizeof to);
                    int n = send(s, req.data() + enviado,
                                 int(req.size() - enviado), 0);
                    if (n <= 0)
                        break;
                    enviado += size_t(n);
                }
                if (enviado == req.size())
                {
                    char buf[4096];
                    int n;
                    while (quedaMs(finDirecto) > 0)
                    {
                        DWORD to = DWORD(quedaMs(finDirecto));
                        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO,
                                   (const char *)&to, sizeof to);
                        n = recv(s, buf, sizeof buf, 0);
                        if (n <= 0)
                            break;
                        out.append(buf, size_t(n));
                        if (out.size() > 256 * 1024)
                        {
                            out.clear(); // Parcial no me vale
                            break;
                        }
                    }
                }
            }
            closesocket(s);
        }
        freeaddrinfo(res);
        size_t sep = out.find("\r\n\r\n");
        if (sep == std::string::npos)
            return "";
        if (out.find(" 200") == std::string::npos ||
            out.find(" 200") > sep)
            return "";
        return out.substr(sep + 4);
#else
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo *res = nullptr;
        if (getaddrinfo(host.c_str(), "80", &hints, &res) != 0 || !res)
            return "";
        std::string out;
        // 8 s en total entre todas las direcciones, no 5 s por trozo:
        // si el servidor gotea, no me retrasa Telegram eternamente.
        auto finDirecto = std::chrono::steady_clock::now() +
                          std::chrono::seconds(8);
        auto ponTimeout = [](int s, int opcion, int64_t ms) {
            timeval tv{time_t(ms / 1000), suseconds_t((ms % 1000) * 1000)};
            setsockopt(s, SOL_SOCKET, opcion, &tv, sizeof tv);
        };
        for (addrinfo *ai = res; ai && out.empty() && quedaMs(finDirecto) > 0;
             ai = ai->ai_next)
        {
            int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (s < 0) continue;
            ponTimeout(s, SO_RCVTIMEO, std::min<int64_t>(5000, quedaMs(finDirecto)));
            ponTimeout(s, SO_SNDTIMEO, std::min<int64_t>(5000, quedaMs(finDirecto)));
            if (connect(s, ai->ai_addr, int(ai->ai_addrlen)) == 0)
            {
                std::string req = "GET " + path + " HTTP/1.0\r\nHost: " + host +
                                  "\r\nConnection: close\r\n\r\n";
                size_t enviado = 0;
                while (enviado < req.size() && quedaMs(finDirecto) > 0)
                {
                    ponTimeout(s, SO_SNDTIMEO, quedaMs(finDirecto));
                    ssize_t n = send(s, req.data() + enviado,
                                     req.size() - enviado, 0);
                    if (n <= 0)
                        break;
                    enviado += size_t(n);
                }
                if (enviado == req.size())
                {
                    char buf[4096];
                    while (quedaMs(finDirecto) > 0)
                    {
                        ponTimeout(s, SO_RCVTIMEO, quedaMs(finDirecto));
                        int n = recv(s, buf, sizeof buf, 0);
                        if (n <= 0)
                            break;
                        out.append(buf, size_t(n));
                        if (out.size() > 256 * 1024)
                        {
                            out.clear(); // Parcial no me vale
                            break;
                        }
                    }
                }
            }
            close(s);
        }
        freeaddrinfo(res);
        size_t sep = out.find("\r\n\r\n");
        if (sep == std::string::npos) return "";
        if (out.find(" 200") == std::string::npos || out.find(" 200") > sep) return "";
        return out.substr(sep + 4);
#endif
    }

#ifdef _WIN32
    // Ultimos 4 Hex De La MAC Real, Como WiFi.macAddress() En Mi Firmware.
    // Prefiero El Adaptador Con Puerta De Enlace. Si No Hay Ninguno, "PC00".
    static std::string mac4Real()
    {
        ULONG size = 15000;
        std::vector<BYTE> buf;
        DWORD rc = ERROR_BUFFER_OVERFLOW;
        for (int intento = 0; intento < 3 && rc == ERROR_BUFFER_OVERFLOW;
             intento++)
        {
            buf.assign(size, 0);
            rc = GetAdaptersAddresses(
                AF_UNSPEC,
                GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST |
                    GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buf.data()),
                &size);
        }
        if (rc != NO_ERROR)
            return "PC00";
        const IP_ADAPTER_ADDRESSES *mejor = nullptr;
        int mejorPuntos = -1;
        for (const IP_ADAPTER_ADDRESSES *a =
                 reinterpret_cast<const IP_ADAPTER_ADDRESSES *>(buf.data());
             a; a = a->Next)
        {
            if (a->OperStatus != IfOperStatusUp ||
                a->IfType == IF_TYPE_SOFTWARE_LOOPBACK ||
                a->IfType == IF_TYPE_TUNNEL || a->IfType == IF_TYPE_PPP ||
                a->PhysicalAddressLength < 6)
                continue;
            bool macCero = true;
            for (DWORD k = 0; k < a->PhysicalAddressLength; k++)
                if (a->PhysicalAddress[k])
                    macCero = false;
            if (macCero)
                continue;
            int puntos = 0;
            if (a->FirstGatewayAddress)
                puntos += 4;
            for (const IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress;
                 u; u = u->Next)
                if (u->Address.lpSockaddr &&
                    u->Address.lpSockaddr->sa_family == AF_INET)
                {
                    puntos += 2;
                    break;
                }
            if (a->IfType == IF_TYPE_ETHERNET_CSMACD ||
                a->IfType == IF_TYPE_IEEE80211)
                puntos += 1;
            if (puntos > mejorPuntos)
            {
                mejorPuntos = puntos;
                mejor = a;
            }
        }
        if (!mejor)
            return "PC00";
        char mac[8];
        snprintf(mac, sizeof mac, "%02X%02X",
                 mejor->PhysicalAddress[mejor->PhysicalAddressLength - 2],
                 mejor->PhysicalAddress[mejor->PhysicalAddressLength - 1]);
        return mac;
    }
#endif

    // RAM Para La Pantalla 1. En Windows GlobalMemoryStatusEx, En Linux
    // /proc/meminfo Y Si No, Sysinfo().
    static void leerRamMB(uint64_t &libreMB, uint64_t &totalMB)
    {
        libreMB = 0;
        totalMB = 0;
#ifdef _WIN32
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof ms;
        if (GlobalMemoryStatusEx(&ms))
        {
            libreMB = ms.ullAvailPhys / (1024ULL * 1024ULL);
            totalMB = ms.ullTotalPhys / (1024ULL * 1024ULL);
        }
#else
        if (FILE *f = std::fopen("/proc/meminfo", "r"))
        {
            char linea[128];
            unsigned long long kb = 0;
            while (std::fgets(linea, sizeof linea, f))
            {
                if (std::sscanf(linea, "MemAvailable: %llu kB", &kb) == 1)
                    libreMB = kb / 1024ULL;
                else if (std::sscanf(linea, "MemTotal: %llu kB", &kb) == 1)
                    totalMB = kb / 1024ULL;
            }
            std::fclose(f);
        }
        if (libreMB == 0 || totalMB == 0)
        {
            struct sysinfo si{};
            if (sysinfo(&si) == 0 && si.mem_unit > 0)
            {
                if (libreMB == 0)
                    libreMB = uint64_t(si.freeram) * si.mem_unit / (1024ULL * 1024ULL);
                if (totalMB == 0)
                    totalMB = uint64_t(si.totalram) * si.mem_unit / (1024ULL * 1024ULL);
            }
        }
#endif
    }
    uint64_t leerRamLibreMB()
    {
        uint64_t libre = 0, total = 0;
        leerRamMB(libre, total);
        return libre;
    }
    uint64_t leerRamTotalMB()
    {
        uint64_t libre = 0, total = 0;
        leerRamMB(libre, total);
        return total;
    }

    static bool jsonNum(const std::string &s, const std::string &key, double &out,
                        size_t from = 0)
    {
        size_t p = s.find(key, from);
        if (p == std::string::npos)
            return false;
        p = s.find_first_of("-0123456789.", p + key.size());
        if (p == std::string::npos)
            return false;
        char *finNum = nullptr;
        double v = std::strtod(s.c_str() + p, &finNum);
        if (finNum == s.c_str() + p || !std::isfinite(v))
            return false;
        out = v;
        return true;
    }
    static std::string jsonStr(const std::string &s, const std::string &key)
    {
        size_t p = s.find(key);
        if (p == std::string::npos)
            return "";
        p = s.find('"', p + key.size());
        if (p == std::string::npos)
            return "";
        size_t e = s.find('"', p + 1);
        if (e == std::string::npos)
            return "";
        return s.substr(p + 1, e - p - 1);
    }
    // Como jsonStr, Pero Respetando Los Escapes: Las Citas Traen Comillas Dentro.
    static std::string jsonStrEscaped(const std::string &s, const std::string &key)
    {
        size_t p = s.find(key);
        if (p == std::string::npos)
            return "";
        p = s.find(':', p + key.size());
        if (p == std::string::npos)
            return "";
        p = s.find('"', p);
        if (p == std::string::npos)
            return "";
        std::string out;
        for (size_t i = p + 1; i < s.size(); i++)
        {
            char c = s[i];
            if (c == '"')
                return out;
            if (c == '\\' && i + 1 < s.size())
            {
                char e = s[++i];
                if (e == 'n')
                    out += '\n';
                else if (e == 't')
                    out += '\t';
                else if (e == 'r')
                    out += '\r';
                else if (e == 'u' && i + 4 < s.size())
                {
                    unsigned cp = unsigned(std::strtoul(
                        s.substr(i + 1, 4).c_str(), nullptr, 16));
                    i += 4;
                    if (cp < 0x80)
                        out += char(cp);
                    else if (cp < 0x800)
                    {
                        out += char(0xC0 | (cp >> 6));
                        out += char(0x80 | (cp & 0x3F));
                    }
                    else
                    {
                        out += char(0xE0 | (cp >> 12));
                        out += char(0x80 | ((cp >> 6) & 0x3F));
                        out += char(0x80 | (cp & 0x3F));
                    }
                }
                else
                    out += e;
            }
            else
                out += c;
            if (out.size() > 4096)
                return out.substr(0, 4096);
        }
        return "";
    }
    // IP LAN Del Movil Para La Pagina De Mensaje. En Android El
    // Hostname No Da La IP Del Wifi ( Sale Loopback O Nada ), Por
    // Eso En Su Movil No Salia: Miro Las Interfaces De Verdad,
    // Primero wlan0 Y Las Privadas, Y Si No, La Ruta Por Defecto
    // Con Un Socket UDP Sin Enviar Nada.
    static std::string getLocalIp()
    {
#ifndef _WIN32
        ifaddrs *ifs = nullptr;
        if (getifaddrs(&ifs) == 0 && ifs)
        {
            std::string mejor;
            int mejorPuntos = -1;
            for (ifaddrs *i = ifs; i; i = i->ifa_next)
            {
                if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET ||
                    !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK))
                    continue;
                char buf[64] = "";
                auto *in = reinterpret_cast<sockaddr_in *>(i->ifa_addr);
                inet_ntop(AF_INET, &in->sin_addr, buf, sizeof buf);
                std::string ip = buf;
                if (ip.empty() || ip.rfind("127.", 0) == 0 ||
                    ip.rfind("169.254.", 0) == 0)
                    continue;
                std::string nombre = i->ifa_name ? i->ifa_name : "";
                int puntos = 0;
                if (nombre.rfind("wlan", 0) == 0) puntos += 4;
                else if (nombre.rfind("eth", 0) == 0) puntos += 2;
                if (ip.rfind("192.168.", 0) == 0 || ip.rfind("10.", 0) == 0 ||
                    (ip.rfind("172.", 0) == 0 && ip.size() > 6 &&
                     std::atoi(ip.c_str() + 4) >= 16 &&
                     std::atoi(ip.c_str() + 4) <= 31))
                    puntos += 2;
                if (puntos > mejorPuntos) { mejorPuntos = puntos; mejor = ip; }
            }
            freeifaddrs(ifs);
            if (!mejor.empty())
                return mejor;
        }
        int sk = socket(AF_INET, SOCK_DGRAM, 0);
        if (sk >= 0)
        {
            sockaddr_in destino{};
            destino.sin_family = AF_INET;
            destino.sin_port = htons(53);
            inet_pton(AF_INET, "8.8.8.8", &destino.sin_addr);
            std::string ip;
            if (connect(sk, reinterpret_cast<sockaddr *>(&destino),
                        sizeof destino) == 0)
            {
                sockaddr_in mio{};
                socklen_t len = sizeof mio;
                if (getsockname(sk, reinterpret_cast<sockaddr *>(&mio),
                                &len) == 0)
                {
                    char buf[64] = "";
                    inet_ntop(AF_INET, &mio.sin_addr, buf, sizeof buf);
                    ip = buf;
                }
            }
            close(sk);
            if (!ip.empty() && ip.rfind("127.", 0) != 0)
                return ip;
        }
        return "";
#else
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        char host[256] = "";
        if (gethostname(host, sizeof host) != 0)
            return "";
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo *res = nullptr;
        if (getaddrinfo(host, nullptr, &hints, &res) != 0 || !res)
            return "";
        std::string fallback;
        for (addrinfo *ai = res; ai; ai = ai->ai_next)
        {
            auto *in = reinterpret_cast<sockaddr_in *>(ai->ai_addr);
            char buf[64] = "";
            InetNtopA(AF_INET, &in->sin_addr, buf, sizeof buf);
            std::string ip = buf;
            if (ip.empty() || ip.rfind("127.", 0) == 0)
                continue;
            if (ip.rfind("169.254.", 0) == 0)
            {
                fallback = ip;
                continue;
            }
            freeaddrinfo(res);
            return ip;
        }
        freeaddrinfo(res);
        return fallback;
#endif
    }
    static std::string urlEncode(const std::string &s)
    {
        std::string o;
        char buf[4];
        for (unsigned char c : s)
        {
            if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
                o += char(c);
            else
            {
                snprintf(buf, sizeof buf, "%%%02X", c);
                o += buf;
            }
        }
        return o;
    }

    NetDataService::NetDataService(const Config &cfg, MinerStats &stats, AppState &state, SdCard &sd)
        : cfg_(cfg), stats_(stats), state_(state), sd_(sd),
          validsSeen_(uint64_t(stats.valids.load())) {}
    NetDataService::~NetDataService() { stop(); }

    void NetDataService::refreshLocalIp()
    {
#ifndef _WIN32
        {
            std::lock_guard<std::mutex> lk(data_.mutex);
            data_.mac = androidMac();
        }
#endif
        std::string ip = getLocalIp();
        if (ip.empty())
            return;
        bool changed = false;
        {
            std::lock_guard<std::mutex> lk(data_.mutex);
            changed = data_.localIp != ip;
            if (changed)
                data_.localIp = ip;
        }
        if (changed)
            state_.log("M8AX - IP Local Del Movil: " + ip + " ( Web En http://" + ip +
                       ":" + std::to_string(cfg_.webPort) + ")");
    }
    void NetDataService::start()
    {
        std::lock_guard<std::mutex> lkArranque(startStopMutex_);
        if (running_.exchange(true))
            return;
        // RAM Ya Desde El Primer Frame De La Pantalla 1, Sin Esperar Al Hilo.
        state_.ramLibreMB.store(leerRamLibreMB());
        state_.ramTotalMB.store(leerRamTotalMB());
        refreshLocalIp();
        // Solo la primera vez: si guardo config y esto rearranca,
        // no reinicio la cuenta ni duplico el Telegram.
        if (startEpoch_ == 0)
        {
            lastTelegram_ = nowEpoch();
            startEpoch_ = lastTelegram_;
        }
        thread_ = std::thread(&NetDataService::loop, this);
    }
    void NetDataService::stop()
    {
        std::lock_guard<std::mutex> lkArranque(startStopMutex_);
        if (!running_.exchange(false))
            return;
        if (thread_.joinable())
            thread_.join();
    }

    void NetDataService::loop()
    {
        int tick = 0;
        while (running_)
        {
            state_.ramLibreMB.store(leerRamLibreMB());
            state_.ramTotalMB.store(leerRamTotalMB());
            // Telegram primero y entre tandas: una tanda que gotea
            // no me lo deja esperando detras de todas las demas.
            maybeSendTelegram();
            maybeSendBlockTelegram();
            if (tick % 6 == 0)
            {
                fetchPrices();
                maybeSendTelegram();
                maybeSendBlockTelegram();
                fetchBlockHeight();
                maybeSendTelegram();
                maybeSendBlockTelegram();
            }
            // Cada 10 Min Mas O Menos: Clima Y Geo, Cita Nueva E IP Local.
            if (tick % 60 == 0)
            {
                refreshLocalIp();
                fetchWeather();
                maybeSendTelegram();
                maybeSendBlockTelegram();
                fetchQuote();
                maybeSendTelegram();
                maybeSendBlockTelegram();
            }
            // Noticias Cada 10 Min, Pero Sin Ninguna Reintento Cada 60 s.
            bool sinNoticias;
            {
                std::lock_guard<std::mutex> lk(data_.mutex);
                sinNoticias = data_.news.empty();
            }
            if (tick % 60 == 0 || (sinNoticias && tick % 6 == 0))
                fetchNews();
            maybeSendTelegram();
            tick++;
            for (int i = 0; i < 100 && running_; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    void NetDataService::fetchPrices()
    {
        // Mismo Orden Que Criptos[] Del Firmware ( Bloque Telegram 6x3 )
        static const char *symbols[] = {"BTC", "ETH", "XRP", "ADA", "SOL", "BNB",
                                        "DOGE", "TRX", "AVAX", "LINK", "SUI", "DOT",
                                        "LTC", "BCH", "XLM", "UNI", "NEAR", "ATOM"};
        std::string body = httpRequest(
            "api.binance.com",
            "/api/v3/ticker/24hr?symbols=%5B%22BTCUSDT%22%2C%22ETHUSDT%22%2C%22XRPUSDT%22%2C"
            "%22ADAUSDT%22%2C%22SOLUSDT%22%2C%22BNBUSDT%22%2C%22DOGEUSDT%22%2C%22TRXUSDT%22%2C"
            "%22AVAXUSDT%22%2C%22LINKUSDT%22%2C%22SUIUSDT%22%2C%22DOTUSDT%22%2C%22LTCUSDT%22%2C"
            "%22BCHUSDT%22%2C%22XLMUSDT%22%2C%22UNIUSDT%22%2C%22NEARUSDT%22%2C%22ATOMUSDT%22%5D",
            true);
        if (body.empty())
            return;
        std::vector<std::pair<std::string, double>> prices, changes;
        size_t pos = 0;
        for (const char *sym : symbols)
        {
            std::string needle = std::string("\"symbol\":\"") + sym + "USDT\"";
            size_t p = body.find(needle, pos);
            if (p == std::string::npos)
                p = body.find(needle);
            double price = 0, change = 0;
            if (p != std::string::npos)
            {
                jsonNum(body, "\"lastPrice\"", price, p);
                jsonNum(body, "\"priceChangePercent\"", change, p);
            }
            prices.emplace_back(sym, price);
            changes.emplace_back(sym, change);
        }
        if (!running_)
            return;
        std::string klines = httpRequest(
            "api.binance.com",
            "/api/v3/klines?symbol=BTCUSDT&interval=1h&limit=24", true);
        std::vector<double> history;
        if (!klines.empty())
        {
            // Cada Vela: [Tiempo,"Open","High","Low","Close",...]
            size_t p = 0;
            while (true)
            {
                p = klines.find('[', p);
                if (p == std::string::npos)
                    break;
                size_t q = p;
                std::string close;
                for (int i = 0; i < 5; i++)
                {
                    q = klines.find('"', q);
                    if (q == std::string::npos)
                        break;
                    size_t e = klines.find('"', q + 1);
                    if (e == std::string::npos)
                        break;
                    if (i == 3)
                        close = klines.substr(q + 1, e - q - 1);
                    q = e + 1;
                }
                double cierre = close.empty() ? 0 : std::atof(close.c_str());
                if (cierre > 0 && std::isfinite(cierre))
                    history.push_back(cierre);
                p = q;
                if (history.size() > 30)
                    break;
            }
        }
        if (!running_)
            return;
        std::string eur = httpRequest("api.binance.com",
                                      "/api/v3/ticker/price?symbol=BTCEUR", true);
        double btcEur = 0;
        jsonNum(eur, "\"price\"", btcEur);

        // Variaciones De BTC De 1 Dia Y 1 Semana ( Velas Diarias ), Como El Firmware
        std::string varDay, varWeek;
        if (!running_)
            return;
        std::string daily = httpRequest(
            "api.binance.com", "/api/v3/klines?symbol=BTCUSDT&interval=1d&limit=8", true);
        if (!daily.empty() && !prices.empty() && prices[0].second > 0)
        {
            std::vector<double> closes;
            size_t p = 0;
            while (true)
            {
                p = daily.find('[', p);
                if (p == std::string::npos)
                    break;
                size_t q = p;
                std::string close;
                for (int i = 0; i < 5; i++)
                {
                    q = daily.find('"', q);
                    if (q == std::string::npos)
                        break;
                    size_t e = daily.find('"', q + 1);
                    if (e == std::string::npos)
                        break;
                    if (i == 3)
                        close = daily.substr(q + 1, e - q - 1);
                    q = e + 1;
                }
                double cierre = close.empty() ? 0 : std::atof(close.c_str());
                if (cierre > 0 && std::isfinite(cierre))
                    closes.push_back(cierre);
                p = q;
                if (closes.size() > 10)
                    break;
            }
            char vb[32];
            if (closes.size() >= 2 && closes[closes.size() - 2] > 0)
            {
                snprintf(vb, sizeof vb, "%.2f%%",
                         (prices[0].second / closes[closes.size() - 2] - 1) * 100);
                varDay = vb;
            }
            if (closes.size() >= 8 && closes[0] > 0)
            {
                snprintf(vb, sizeof vb, "%.2f%%",
                         (prices[0].second / closes[0] - 1) * 100);
                varWeek = vb;
            }
        }

        std::lock_guard<std::mutex> lk(data_.mutex);
        if (!varDay.empty())
            data_.variationDay = varDay;
        if (!varWeek.empty())
            data_.variationWeek = varWeek;
        // Fusiono: el simbolo que no venga o venga a 0 conserva
        // el precio bueno anterior, no se pone a cero.
        if (data_.prices.size() != prices.size())
            data_.prices.resize(prices.size());
        if (data_.priceChanges.size() != changes.size())
            data_.priceChanges.resize(changes.size());
        bool algunoBueno = false;
        for (size_t i = 0; i < prices.size(); i++)
        {
            if (prices[i].second > 0 && std::isfinite(prices[i].second))
            {
                data_.prices[i] = prices[i];
                data_.priceChanges[i] = changes[i];
                algunoBueno = true;
            }
            else if (data_.prices[i].first.empty())
                data_.prices[i] = prices[i];
        }
        if (!prices.empty() && prices[0].second > 0)
        {
            data_.btcUsd = prices[0].second;
            data_.btcChange24h = changes[0].second;
            data_.online = true;
        }
        if (btcEur > 0)
            data_.btcEur = btcEur;
        if (algunoBueno)
            data_.cryptoOkEpoch = nowEpoch();
        if (history.size() >= 2)
            data_.btcHistory24h = history;
    }

    void NetDataService::fetchBlockHeight()
    {
        std::string body = httpRequest("mempool.space", "/api/blocks/tip/height", true);
        if (!body.empty())
        {
            size_t ini = body.find_first_not_of(" \t\r\n");
            int64_t h = ini == std::string::npos
                            ? 0
                            : std::atoll(body.c_str() + ini);
            if (ini != std::string::npos &&
                std::isdigit((unsigned char)body[ini]) && h > 0)
            {
                std::lock_guard<std::mutex> lk(data_.mutex);
                data_.blockHeight = h;
            }
        }
    }

    // Salida Y Puesta De Sol Como Mi calcSol() Del Firmware, Calculado
    // Aqui. Antes Venian De Open-Meteo Y Salia Un Minuto Distinto Que
    // En La CYD, Y Eso No Puede Ser.
    static bool calcSolM8AX(double lat, double lng, int utcOffset,
                            std::string &sale, std::string &pone)
    {
        const double D2R = 3.141592653589793 / 180.0;
        const double R2D = 180.0 / 3.141592653589793;
        std::time_t t = std::time(nullptr);
        std::tm ti{};
#ifdef _WIN32
        localtime_s(&ti, &t);
#else
        localtime_r(&t, &ti);
#endif
        int year = ti.tm_year + 1900, month = ti.tm_mon + 1, day = ti.tm_mday;
        int a = (14 - month) / 12;
        int y = year + 4800 - a;
        int m = month + 12 * a - 3;
        double jd = day + (153 * m + 2) / 5 + 365.0 * y + y / 4 - y / 100 +
                    y / 400 - 32045;
        double T = (jd - 2451545.0) / 36525.0;
        double L0 = std::fmod(280.46646 + T * (36000.76983 + T * 0.0003032), 360.0);
        double M = 357.52911 + T * (35999.05029 - 0.0001537 * T);
        double e = 0.016708634 - T * (0.000042037 + 0.0000001267 * T);
        double Mr = M * D2R;
        double C = std::sin(Mr) * (1.914602 - T * (0.004817 + 0.000014 * T)) +
                   std::sin(2 * Mr) * (0.019993 - 0.000101 * T) +
                   0.000289 * std::sin(3 * Mr);
        double omega = 125.04 - 1934.136 * T;
        double appLong = L0 + C - 0.00569 - 0.00478 * std::sin(omega * D2R);
        double seconds = 21.448 - T * (46.815 + T * (0.00059 - T * 0.001813));
        double eps = 23.0 + (26.0 + seconds / 60.0) / 60.0 +
                     0.00256 * std::cos(omega * D2R);
        double decl = std::asin(std::sin(eps * D2R) * std::sin(appLong * D2R));
        double yy = std::tan(eps / 2.0 * D2R);
        yy = yy * yy;
        double L0r = L0 * D2R;
        double eot = 4.0 * R2D *
                     (yy * std::sin(2 * L0r) - 2 * e * std::sin(Mr) +
                      4 * e * yy * std::sin(Mr) * std::cos(2 * L0r) -
                      0.5 * yy * yy * std::sin(4 * L0r) -
                      1.25 * e * e * std::sin(2 * Mr));
        double cosH = std::cos(90.833 * D2R) /
                          (std::cos(lat * D2R) * std::cos(decl)) -
                      std::tan(lat * D2R) * std::tan(decl);
        if (cosH > 1 || cosH < -1)
            return false; // Noche O Dia Polar, Como En Mi Firmware
        double H = std::acos(cosH) * R2D / 15.0;
        double noon = (720.0 - 4.0 * lng - eot) / 60.0;
        auto hora = [](double th) {
            th = std::fmod(th, 24.0);
            if (th < 0)
                th += 24.0;
            int hh = int(th);
            int mi = int((th - hh) * 60.0 + 0.5);
            if (mi >= 60)
            {
                mi = 0;
                hh = (hh + 1) % 24;
            }
            char b[16];
            snprintf(b, sizeof b, "%02d:%02d", hh, mi);
            return std::string(b);
        };
        sale = hora(noon - H + utcOffset);
        pone = hora(noon + H + utcOffset);
        return true;
    }

    void NetDataService::fetchWeather()
    {
        // Localidad Como En Mi Firmware, Automatica: ipify Para La IP Publica,
        // ip-api Para Ciudad Y lat/lon, ipwho.is Para La Zona Horaria.
        // Todo Por IPv4 Sin Proxy. La Refresco Cada 6 H, El Clima Cada 10 Min.
        double lat = 0, lon = 0;
        std::string city, publicIp;
        int utcOffset = 999;
        const int64_t ahora = nowEpoch();
        if (geoEpoch_ && ahora - geoEpoch_ < 21600 && !cfg_.lugarFijo())
        {
            lat = geoLat_;
            lon = geoLon_;
            city = geoCity_;
            publicIp = geoPublicIp_;
            utcOffset = geoUtcOffset_;
        }
        else
        {
            std::string ip = httpGetDirectoIpv4("api.ipify.org", "/");
            // Trim Como getPublicIP(), Y Si No Parece IPv4 Se Descarta
            ip.erase(0, ip.find_first_not_of(" \t\r\n"));
            if (!ip.empty())
                ip.erase(ip.find_last_not_of(" \t\r\n") + 1);
            if (ip.size() < 7 || ip.size() > 15 ||
                ip.find('.') == std::string::npos ||
                ip.find_first_not_of("0123456789.") != std::string::npos)
                ip.clear();
            publicIp = ip;
            std::string geo = httpGetDirectoIpv4(
                "ip-api.com", "/json/" + ip +
                                  "?fields=status,city,lat,lon&lang=es");
            if (!geo.empty() &&
                geo.find("\"success\"") != std::string::npos)
            {
                city = jsonStrEscaped(geo, "\"city\"");
                jsonNum(geo, "\"lat\"", lat);
                jsonNum(geo, "\"lon\"", lon);
            }
            if (!ip.empty())
            {
                // obtenHoraPorIP(): Hasta 5 Intentos, timezone.utc "+01:00"
                for (int intento = 1;
                     intento <= 5 && utcOffset == 999 && running_; intento++)
                {
                    std::string tz = httpGetDirectoIpv4("ipwho.is", "/" + ip);
                    size_t u = tz.find("\"utc\"");
                    if (u != std::string::npos)
                    {
                        size_t q = tz.find('"', tz.find(':', u) + 1);
                        if (q != std::string::npos && q + 3 < tz.size() &&
                            (tz[q + 1] == '+' || tz[q + 1] == '-') &&
                            std::isdigit((unsigned char)tz[q + 2]) &&
                            std::isdigit((unsigned char)tz[q + 3]))
                        {
                            utcOffset = (tz[q + 2] - '0') * 10 +
                                        (tz[q + 3] - '0');
                            if (tz[q + 1] == '-')
                                utcOffset = -utcOffset;
                        }
                    }
                }
            }
            if (lat < -90 || lat > 90 || lon < -180 || lon > 180)
                lat = lon = 0;
            if (city.size() > 128)
                city.resize(128);
            if (lat != 0 || lon != 0)
            {
                geoEpoch_ = ahora;
                geoLat_ = lat;
                geoLon_ = lon;
                geoCity_ = city;
                geoPublicIp_ = publicIp;
                geoUtcOffset_ = utcOffset;
            }
            else if (geoEpoch_)
            {
                // Como El Firmware Si wxGeo Falla: Se Queda El Lugar Anterior
                lat = geoLat_;
                lon = geoLon_;
                city = geoCity_;
                publicIp = geoPublicIp_;
                utcOffset = geoUtcOffset_;
            }
        }
        // [Lugar] En config.ini Es Opcion No Anunciada. Va Solo, No Lo Toques.
        if (cfg_.lugarFijo())
        {
            lat = cfg_.latFija;
            lon = cfg_.lonFija;
            if (!cfg_.ciudadFija.empty())
                city = cfg_.ciudadFija;
        }
        if (lat == 0 && lon == 0)
        {
            state_.log("M8AX - Tiempo: Sin Geolocalizacion Por IP, Reintento En 10 Min");
            return;
        }
        {
            std::lock_guard<std::mutex> lk(data_.mutex);
            data_.latitude = lat;
            data_.longitude = lon;
            data_.geoOk = true;
            if (utcOffset != 999)
                data_.utcOffsetHours = utcOffset;
            if (!city.empty())
                data_.city = city;
            if (!publicIp.empty())
                data_.publicIp = publicIp;
        }
        char geoLog[192];
        snprintf(geoLog, sizeof geoLog,
                 "M8AX - Tiempo: Localidad %s ( %.4f, %.4f ) IP %s UTC %+d",
                 city.empty() ? "?" : city.c_str(), lat, lon,
                 publicIp.empty() ? "?" : publicIp.c_str(),
                 utcOffset == 999 ? 0 : utcOffset);
        state_.log(geoLog);
        char path[640];
        snprintf(path, sizeof path,
                 "/v1/forecast?latitude=%.4f&longitude=%.4f"
                 "&current=temperature_2m,relative_humidity_2m,apparent_temperature,"
                 "surface_pressure,cloud_cover,wind_speed_10m,wind_direction_10m,"
                 "wind_gusts_10m,precipitation,rain,weather_code"
                 "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
                 "precipitation_probability_max,uv_index_max,sunrise,sunset&timezone=auto&forecast_days=4",
                 lat, lon);
        // Open-Meteo: Primero HTTPS Y, Si Falla, HTTP. El Firmware Prueba Los Dos.
        std::string body = httpRequest("api.open-meteo.com", path, true);
        if (body.empty())
            body = httpRequest("api.open-meteo.com", path, false);
        if (body.empty())
        {
            state_.log("M8AX - Tiempo: Open-Meteo No Contesta (La Localidad Si Esta Guardada)");
            return;
        }
        double temp = 0, hum = 0, pres = 0, wind = 0, code = -1, uv = 0;
        // -1 = Sin Dato. La Pantalla 6 Ensena "---" Solo Si Sigue En -1.
        double sens = -1, nubes = -1, vientoDir = -1, racha = -1;
        double precip = -1, lluvia = -1;
        size_t cur = body.find("\"current\"");
        bool okTemp = false, okHum = false, okSens = false, okPres = false;
        bool okNubes = false, okWind = false, okDir = false, okRacha = false;
        bool okPrecip = false, okLluvia = false, okCode = false, okUv = false;
        if (cur != std::string::npos)
        {
            okTemp = jsonNum(body, "\"temperature_2m\"", temp, cur);
            okHum = jsonNum(body, "\"relative_humidity_2m\"", hum, cur);
            okSens = jsonNum(body, "\"apparent_temperature\"", sens, cur);
            okPres = jsonNum(body, "\"surface_pressure\"", pres, cur);
            okNubes = jsonNum(body, "\"cloud_cover\"", nubes, cur);
            okWind = jsonNum(body, "\"wind_speed_10m\"", wind, cur);
            okDir = jsonNum(body, "\"wind_direction_10m\"", vientoDir, cur);
            okRacha = jsonNum(body, "\"wind_gusts_10m\"", racha, cur);
            okPrecip = jsonNum(body, "\"precipitation\"", precip, cur);
            okLluvia = jsonNum(body, "\"rain\"", lluvia, cur);
            okCode = jsonNum(body, "\"weather_code\"", code, cur);
        }
        if (!okTemp)
        {
            // Basura o error: me quedo con el clima bueno anterior
            state_.log("M8AX - Tiempo: Open-Meteo No Contesta (La Localidad Si Esta Guardada)");
            return;
        }
        std::vector<std::string> forecast;
        size_t daily = body.find("\"daily\"");
        if (daily != std::string::npos)
        {
            okUv = jsonNum(body, "\"uv_index_max\"", uv, daily);
            auto parseArray = [&](const char *key)
            {
                std::vector<double> vals;
                size_t p = body.find(key, daily);
                if (p == std::string::npos)
                    return vals;
                p = body.find('[', p);
                size_t e = body.find(']', p);
                if (p == std::string::npos || e == std::string::npos)
                    return vals;
                std::string arr = body.substr(p, e - p);
                const char *s = arr.c_str();
                while (*s && vals.size() < 8)
                {
                    if (std::isdigit((unsigned char)*s) || *s == '-')
                    {
                        char *end = nullptr;
                        double v = std::strtod(s, &end);
                        if (end == s)
                        {
                            s++;
                            continue;
                        }
                        vals.push_back(v);
                        s = end;
                    }
                    else
                        s++;
                }
                return vals;
            };
            auto maxs = parseArray("\"temperature_2m_max\"");
            auto mins = parseArray("\"temperature_2m_min\"");
            auto rains = parseArray("\"precipitation_probability_max\"");
            static const char *days[] = {"Hoy", "Manana", "Pasado", "En 3 dias"};
            for (size_t i = 0; i < maxs.size() && i < 4; i++)
            {
                char line[96];
                snprintf(line, sizeof line, "%-8s %5.1f / %5.1f C   lluvia %3.0f%%",
                         days[i], i < mins.size() ? mins[i] : 0, maxs[i],
                         i < rains.size() ? rains[i] : 0);
                forecast.emplace_back(line);
            }
        }
        std::lock_guard<std::mutex> lk(data_.mutex);
        if (!city.empty())
            data_.city = city;
        // Solo piso lo que ha venido; lo demas se queda como estaba
        data_.temperature = temp;
        if (okHum) data_.humidity = hum;
        if (okSens) data_.apparentTemperature = sens;
        if (okPres) data_.pressure = pres;
        if (okNubes) data_.cloudCover = nubes;
        if (okWind) data_.wind = wind;
        if (okDir) data_.windDirection = vientoDir;
        if (okRacha) data_.windGusts = racha;
        if (okPrecip) data_.precipitation = precip;
        if (okLluvia) data_.rain = lluvia;
        if (okUv) data_.uv = uv;
        if (okCode) data_.weatherCode = int(code);
        if (!forecast.empty())
            data_.forecast = forecast;
        data_.weatherOk = true;
        data_.weatherUpdatedEpoch = int64_t(std::time(nullptr));
        if (!publicIp.empty())
            data_.publicIp = publicIp;
        auto hhmm = [&](const char *key)
        {
            size_t p = body.find(key, daily);
            if (p == std::string::npos)
                return std::string();
            p = body.find('T', p);
            return p == std::string::npos ? std::string() : body.substr(p + 1, 5);
        };
        (void)hhmm;
        {
            std::string sr, ss;
            int off = utcOffset != 999 ? utcOffset : data_.utcOffsetHours;
            if (off == 999)
                off = 0;
            if (calcSolM8AX(lat, lon, off, sr, ss))
            {
                data_.sunrise = sr;
                data_.sunset = ss;
            }
        }
        data_.online = true;
        char wxLog[256];
        snprintf(wxLog, sizeof wxLog,
                 "M8AX - Tiempo: %s %.1fC Hum %.0f%% Nubes %.0f%% Viento %.0f km/h "
                 "Dir %.0f Racha %.0f Lluvia %.1f mm Pres %.0f hPa",
                 data_.city.c_str(), data_.temperature, data_.humidity,
                 data_.cloudCover, data_.wind, data_.windDirection,
                 data_.windGusts, data_.precipitation, data_.pressure);
        state_.log(wxLog);
    }

    void NetDataService::fetchQuote()
    {
        // Cita De Dummyjson, Hasta 5 Intentos Como getQuote() En Mi Firmware.
        // Solo Si Falla De Verdad Sale El Lema De Reserva.
        static const char *RESERVA =
            "ERROR AL OBTENER LA CITA... Mi Lema Es - ( ... Por Muchas Vueltas "
            "Que Demos, Siempre Tendremos El Culo Atras ... )\n\n- M8AX";
        for (int intento = 1; intento <= 5 && running_; intento++)
        {
            std::string body = httpRequest("dummyjson.com", "/quotes/random", true);
            std::string text = jsonStrEscaped(body, "\"quote\"");
            std::string author = jsonStrEscaped(body, "\"author\"");
            if (!text.empty())
            {
                std::string formatted = "\"" + text + "\"\n\n- " +
                                        (author.empty() ? "?" : author);
                {
                    std::lock_guard<std::mutex> lk(data_.mutex);
                    data_.quote = formatted;
                    data_.quoteOk = true;
                }
                state_.log("M8AX - Cita Obtenida De dummyjson (" +
                           std::to_string(text.size()) + " Caracteres, Autor " +
                           (author.empty() ? std::string("?") : author) + ")");
                return;
            }
            if (intento < 5)
                for (int i = 0; i < 10 && running_; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        {
            std::lock_guard<std::mutex> lk(data_.mutex);
            if (!data_.quoteOk)
                data_.quote = RESERVA; // Si Hay Una Buena, Se Conserva
        }
        state_.log("M8AX - Cita: dummyjson No Contesta, Se Muestra El Lema De Reserva");
    }

    void NetDataService::fetchNews()
    {
        // 9 Feeds RSS De Cointelegraph, Empiezo Por Uno Al Azar, Como En Mi
        // Firmware. Guardo 12 Titulares Y Se Rotan De 5 En 5 Cada 61 s.
        static const char *feeds[] = {
            "/rss", "/rss/tag/altcoins", "/rss/tag/defi",
            "/rss/tag/regulation", "/rss/tag/bitcoin",
            "/rss/tag/blockchain", "/rss/tag/ethereum", "/rss/tag/nft",
            "/rss/tag/stablecoin"};
        const int total = 9;
        std::mt19937 rng(unsigned(nowEpoch()) ^ 0x4D384158u);
        int inicio = int(rng() % total);
        std::vector<std::string> mejor, mejorLinks;
        for (int intento = 0; intento < total && running_; intento++)
        {
            int indice = (inicio + intento) % total;
            std::string body = httpRequest("cointelegraph.com", feeds[indice], true);
            if (body.empty())
                continue;
            std::vector<std::string> news, links;
            size_t p = 0;
            while (news.size() < 12)
            {
                p = body.find("<item>", p);
                if (p == std::string::npos)
                    break;
                size_t item = p;
                size_t t = body.find("<title>", p);
                if (t == std::string::npos)
                    break;
                size_t e = body.find("</title>", t);
                if (e == std::string::npos)
                    break;
                std::string title = body.substr(t + 7, e - t - 7);
                p = e + 8;
                size_t cd = title.find("<![CDATA[");
                if (cd != std::string::npos)
                {
                    size_t ce = title.find("]]>", cd);
                    if (ce != std::string::npos)
                        title = title.substr(cd + 9, ce - cd - 9);
                }
                // Entidades XML Basicas De Los Titulares RSS, A Texto Normal.
                for (size_t a = 0; (a = title.find('&', a)) != std::string::npos;)
                {
                    size_t semi = title.find(';', a);
                    if (semi == std::string::npos || semi - a > 10)
                        break;
                    std::string ent = title.substr(a + 1, semi - a - 1);
                    const char *rep = nullptr;
                    if (ent == "amp")
                        rep = "&";
                    else if (ent == "quot")
                        rep = "\"";
                    else if (ent == "apos" || ent == "#39")
                        rep = "'";
                    else if (ent == "lt")
                        rep = "<";
                    else if (ent == "gt")
                        rep = ">";
                    if (!rep)
                    {
                        a = semi + 1;
                        continue;
                    }
                    title.replace(a, semi - a + 1, rep);
                    a++;
                }
                if (title.find("Cointelegraph.com News") != std::string::npos)
                    continue;
                if (title.size() > 512)
                    title.resize(512);
                if (title.size() > 12)
                {
                    // El Enlace De Esta Noticia, Para Abrirla En El
                    // Navegador Al Pincharla En La Pantalla.
                    std::string link;
                    size_t finItem = body.find("<item>", item + 6);
                    if (finItem == std::string::npos)
                        finItem = body.size();
                    size_t l = body.find("<link>", item);
                    if (l != std::string::npos && l < finItem)
                    {
                        size_t le = body.find("</link>", l);
                        if (le != std::string::npos && le < finItem)
                            link = body.substr(l + 6, le - l - 6);
                    }
                    size_t cd2 = link.find("<![CDATA[");
                    if (cd2 != std::string::npos)
                    {
                        size_t ce2 = link.find("]]>", cd2);
                        if (ce2 != std::string::npos)
                            link = link.substr(cd2 + 9, ce2 - cd2 - 9);
                    }
                    for (size_t a = 0;
                         (a = link.find("&amp;", a)) != std::string::npos;)
                        link.replace(a, 5, "&");
                    size_t b0 = link.find_first_not_of(" \t\r\n");
                    size_t b1 = link.find_last_not_of(" \t\r\n");
                    link = b0 == std::string::npos
                               ? ""
                               : link.substr(b0, b1 - b0 + 1);
                    bool vale = link.size() <= 2048 &&
                                (link.rfind("https://", 0) == 0 ||
                                 link.rfind("http://", 0) == 0) &&
                                link.find_first_of(" \t\r\n<>\"") ==
                                    std::string::npos;
                    news.push_back(title);
                    links.push_back(vale ? link : "");
                }
            }
            if (news.size() > mejor.size())
            {
                mejor = news;
                mejorLinks = links;
            }
            if (news.size() >= 5)
                break; // Como El Original: 5 Y Vale
        }
        if (!mejor.empty())
        {
            {
                std::lock_guard<std::mutex> lk(data_.mutex);
                data_.news = mejor;
                data_.newsLinks = mejorLinks;
            }
            state_.log("M8AX - Noticias Obtenidas De Cointelegraph (" +
                       std::to_string(mejor.size()) + " Titulares)");
            return;
        }
        // Sin Noticias Nuevas Dejo Las Anteriores.
        state_.log("M8AX - Ningun Feed Ha Dado Noticias (Cointelegraph)");
    }

    // Si mino un bloque aviso ya, no espero al mensaje de las horas.
    // Una sola vez por bloque: validsSeen_ guarda los ya avisados.
    void NetDataService::maybeSendBlockTelegram()
    {
        uint64_t valids = uint64_t(stats_.valids.load());
        if (valids < validsSeen_)
            validsSeen_ = valids; // Contador reiniciado al rearrancar
        if (valids == validsSeen_)
            return;
        if (cfg_.telegramToken.empty() || cfg_.telegramChatId.empty())
        {
            validsSeen_ = valids; // Sin bot no hay aviso que dar
            return;
        }
        int64_t now = nowEpoch();
        if (lastBlockTelegramTry_ && now - lastBlockTelegramTry_ < 300)
            return; // Reintento a los 5 min, como el mensaje normal
        lastBlockTelegramTry_ = now;
        state_.log("M8AX - Enviando Mensaje A Telegram...");
        std::string path = "/bot" + cfg_.telegramToken + "/sendMessage";
        std::string post =
            "chat_id=" + urlEncode(cfg_.telegramChatId) +
            "&text=" + urlEncode("||| ¡ BLOQUE MINADO ! ¡ A COBRAR ! :) |||");
        std::string resp = httpRequest("api.telegram.org", path, true, post);
        bool sent = resp.find("\"ok\":true") != std::string::npos;
        if (sent)
            validsSeen_ = valids;
        state_.log(sent ? "M8AX - Mensaje Enviado A Telegram..."
                        : "M8AX - Telegram No Lo Acepto O No Contesto");
    }

    void NetDataService::maybeSendTelegram()
    {
        // El Primer Mensaje Al Pasar El Intervalo Desde El Arranque, Como En Mi Firmware.
        int minutes = clampTelegramMinutes(state_.telegramMinutes.load());
        int64_t interval = int64_t(minutes) * 60;
        int64_t now = nowEpoch();
        if (state_.telegramIntervalChanged.exchange(false))
        {
            lastTelegram_ = now;
            telegramFailures_ = 0;
            state_.log("M8AX - Telegram / SdCard Ahora Cada " + std::to_string(minutes) + " Minutos");
            return;
        }
        if (now - startEpoch_ < interval || now - lastTelegram_ < interval)
            return;

        // Si hay pendiente de un reintento mando ese mismo:
        // ni otra partida de cifras ni otro guardado.
        if (pendingTelegram_.empty())
        {
            TelegramData d;
            d.nowEpoch = now;
            d.messageNumber = telegramNumber_;
            d.telegramMinutes = minutes;
            d.startEpoch = startEpoch_;
            d.miningSeconds = now - startEpoch_;
            {
                std::lock_guard<std::mutex> lk(data_.mutex);
                d.city = data_.weatherOk ? data_.city : "Quien Sabe Donde";
                char tb[32];
                if (data_.weatherOk)
                {
                    snprintf(tb, sizeof tb, "%+d\xC2\xB0" "C",
                             int(std::lround(data_.temperature)));
                    d.temperatureText = tb;
                }
                if (!data_.sunrise.empty() && !data_.sunset.empty())
                    d.sunriseSunset = "Sol ^ - " + data_.sunrise + " | Sol v - " + data_.sunset;
                if (data_.btcUsd > 0)
                {
                    char pb[32];
                    snprintf(pb, sizeof pb, "%d$", int(data_.btcUsd));
                    d.btcPriceText = pb;
                }
                d.variationDay = data_.variationDay;
                d.variationWeek = data_.variationWeek;
                d.blockHeight = data_.blockHeight;
                d.publicIp = data_.publicIp.empty() ? "ERROR" : data_.publicIp;
                d.cryptoPrices = data_.prices;
                d.cryptoOk = data_.cryptoOkEpoch > 0;
                d.cryptoStaleMinutes = d.cryptoOk ? int((now - data_.cryptoOkEpoch) / 60) : -1;
            }
            // Zona Horaria Local, En Horas Enteras Como El Firmware
            {
                std::time_t t = std::time_t(now);
                std::tm lt{}, gt{};
    #ifdef _WIN32
                localtime_s(&lt, &t);
                gmtime_s(&gt, &t);
    #else
                localtime_r(&t, &lt);
                gmtime_r(&t, &gt);
    #endif
                int diff = (lt.tm_hour - gt.tm_hour) * 60 + (lt.tm_min - gt.tm_min);
                if (lt.tm_mday != gt.tm_mday)
                    diff += (lt.tm_mday > gt.tm_mday ? 1440 : -1440);
                d.utcOffsetHours = diff / 60;
            }
            // Que Nunca Salga Actual Por Debajo Del MIN Ni Por Encima
            // Del MAX, Ni En El Arranque Con El MIN Aun A Cero.
            double hrAhora = stats_.hashrate.load();
            double hrMax = std::max(stats_.hashrateMax.load(), hrAhora);
            double hrMin = stats_.hashrateMin.load();
            if (hrMin == 0 || hrMin > hrAhora) hrMin = hrAhora;
            d.hashrateText = formatHashrate(hrAhora);
            d.hashrateMaxText = formatHashrate(hrMax);
            d.hashrateMinText = formatHashrate(hrMin);
            d.sdSpaceText = sd_.espacioTexto();
            d.templates = stats_.templates.load();
            d.shares32bit = stats_.shares32bit.load();
            d.sharesSent = stats_.sharesSent.load();
            d.sharesRejected = stats_.sharesRejected.load();
            char bb[64];
            snprintf(bb, sizeof bb, "%.4f", stats_.bestDifficulty.load());
            d.bestDiffText = bb;
            d.totalKHashes = double(stats_.totalHashes.load()) / 1000.0;
            d.pool = cfg_.pool;
            d.poolPort = cfg_.port;
            d.wallet = cfg_.wallet;
            d.worker = cfg_.worker;
            d.wifiText = std::string("Red - Android | Pool ") +
                         (stats_.connected.load() ? "Conectada" : "Sin Conexion");
            uint64_t validsAlMontar = uint64_t(stats_.valids.load());
            d.blockMined = validsAlMontar > 0;
            d.cifrasGame = cifrasGame_;
            d.cifrasHits = cifrasHits_;
            d.cifrasMisses = cifrasMisses_;
            std::random_device rd;
            d.random1 = rd();
            d.random2 = rd();
            d.random3 = rd();
            d.cifrasSeed = rd();
            d.urlIndex = int(rd() % 6);
    #ifdef _WIN32
            d.mac4 = mac4Real();
    #else
            d.mac4 = androidMac4();
    #endif
            pendingTelegram_ = buildTelegramMessage(d);
            cifrasGame_ = d.cifrasGame;
            cifrasHits_ = d.cifrasHits;
            cifrasMisses_ = d.cifrasMisses;
            pendingTelegramSaved_ = false;
            pendingTelegramValids_ = validsAlMontar;

        }

        // Grabo Siempre En La SdCard, Haya Telegram Configurado O No.
        // Una sola vez por mensaje, aunque luego reintente el envio.
        if (!pendingTelegramSaved_)
        {
            bool saved = sd_.guardaTelegram(pendingTelegram_);
            pendingTelegramSaved_ = saved;
            state_.log(saved ? "M8AX - Telegram Guardado En La SdCard ( -M8AX-NerdMinerV2-PG-M8AX-Logs )..."
                             : "M8AX - No Se Pudo Guardar En La SdCard");
        }

        bool botOk = !cfg_.telegramToken.empty() && !cfg_.telegramChatId.empty();
        bool sent = true;
        if (botOk)
        {
            state_.log("M8AX - Enviando Mensaje A Telegram...");
            std::string path = "/bot" + cfg_.telegramToken + "/sendMessage";
            std::string post = "chat_id=" + urlEncode(cfg_.telegramChatId) +
                               "&text=" + urlEncode(pendingTelegram_);
            std::string resp = httpRequest("api.telegram.org", path, true, post);
            sent = resp.find("\"ok\":true") != std::string::npos;
            state_.log(sent ? "M8AX - Mensaje Enviado A Telegram..."
                            : "M8AX - Telegram No Lo Acepto O No Contesto");
        }
        if (sent)
        {
            // El mensaje ya llevaba la linea de bloque si lo habia:
            // que el aviso inmediato no lo repita.
            if (pendingTelegramValids_ > validsSeen_)
                validsSeen_ = pendingTelegramValids_;
            pendingTelegram_.clear();
            telegramNumber_++;
            telegramFailures_ = 0;
            lastTelegram_ = now;
            // Sin Pitido Al Enviar: El Altavoz Solo Suena A La Hora, A Y Media Y Si Mino Un Bloque.
        }
        else if (++telegramFailures_ < 4)
        {
            // Reintento A Los 5 Min, Como El Firmware
            lastTelegram_ = now - interval + std::min<int64_t>(300, interval);
        }
        else
        {
            // Lo dejo por imposible. El numero ya se gasto en la
            // SdCard, el siguiente mensaje lleva el siguiente.
            pendingTelegram_.clear();
            telegramNumber_++;
            telegramFailures_ = 0;
            lastTelegram_ = now;
        }
    }
}