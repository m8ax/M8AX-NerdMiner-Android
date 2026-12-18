// M8AX - Servidor Web Local. Sin Clave Fija: Solo Si La Pones En config.ini.
#include "webserver.hpp"
namespace m8ax
{
    const char *screenName(int);
    constexpr int SCREEN_COUNT = 51; // 50 De La CYD + 1 Exclusiva PC Tras El Cine
}
#include "telegram.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cctype>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
static void closeSock(sock_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
static void closeSock(sock_t s) { ::close(s); }
#endif

namespace m8ax
{
    namespace
    {

        std::string urlDecode(const std::string &s)
        {
            std::string o;
            for (size_t i = 0; i < s.size(); i++)
            {
                if (s[i] == '%' && i + 2 < s.size())
                {
                    auto hex = [](char c)
                    {
                        if (c >= '0' && c <= '9')
                            return c - '0';
                        if (c >= 'a' && c <= 'f')
                            return c - 'a' + 10;
                        if (c >= 'A' && c <= 'F')
                            return c - 'A' + 10;
                        return -1;
                    };
                    int a = hex(s[i + 1]), b = hex(s[i + 2]);
                    if (a >= 0 && b >= 0)
                    {
                        o += char(a * 16 + b);
                        i += 2;
                        continue;
                    }
                }
                o += (s[i] == '+') ? ' ' : s[i];
            }
            return o;
        }
        // Las Cabeceras HTTP No Distinguen Mayusculas, Hay Que Buscarlas Asi.
        size_t buscaCabecera(const std::string &head, const std::string &nombre)
        {
            std::string h = head, n = nombre;
            for (char &c : h)
                c = char(std::tolower((unsigned char)c));
            for (char &c : n)
                c = char(std::tolower((unsigned char)c));
            return h.find(n);
        }
        std::string cabecera(const std::string &head, const std::string &nombre)
        {
            size_t p = buscaCabecera(head, "\r\n" + nombre + ":");
            size_t ini = p == std::string::npos ? std::string::npos
                                                : p + nombre.size() + 3;
            if (p == std::string::npos &&
                buscaCabecera(head.substr(0, nombre.size() + 1),
                              nombre + ":") == 0)
                ini = nombre.size() + 1;
            if (ini == std::string::npos)
                return "";
            size_t e = head.find("\r\n", ini);
            std::string v = head.substr(ini, e == std::string::npos ? e : e - ini);
            size_t a = v.find_first_not_of(" \t");
            size_t b = v.find_last_not_of(" \t");
            return a == std::string::npos ? "" : v.substr(a, b - a + 1);
        }
        std::string minusculas(std::string s)
        {
            for (char &c : s)
                c = char(std::tolower((unsigned char)c));
            return s;
        }
        // Nombre Y Puerto De Un Host O De Una URL, Sin Esquema Ni Ruta.
        bool parteHost(const std::string &v, std::string &nombre, int &puerto)
        {
            std::string s = v;
            size_t esq = s.find("://");
            if (esq != std::string::npos)
                s = s.substr(esq + 3);
            s = s.substr(0, s.find_first_of("/?#"));
            size_t arroba = s.rfind('@');
            if (arroba != std::string::npos)
                s = s.substr(arroba + 1);
            puerto = -1;
            if (!s.empty() && s[0] == '[')
            {
                size_t c = s.find(']');
                if (c == std::string::npos)
                    return false;
                nombre = minusculas(s.substr(1, c - 1));
                if (c + 1 < s.size())
                {
                    if (s[c + 1] != ':')
                        return false;
                    puerto = std::atoi(s.c_str() + c + 2);
                }
                return !nombre.empty();
            }
            size_t dp = s.rfind(':');
            if (dp != std::string::npos)
            {
                std::string p = s.substr(dp + 1);
                if (p.empty() ||
                    p.find_first_not_of("0123456789") != std::string::npos)
                    return false;
                puerto = std::atoi(p.c_str());
                s = s.substr(0, dp);
            }
            nombre = minusculas(s);
            return !nombre.empty() &&
                   nombre.find_first_of(" \t/\\@") == std::string::npos;
        }

        // Sin Codificar, Un Nombre Con Espacios O Acentos Rompe El Enlace.
        std::string urlEncode(const std::string &s)
        {
            std::string o;
            for (unsigned char c : s)
            {
                if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
                    c == '/' || c == '~')
                    o += char(c);
                else
                {
                    char b[4];
                    snprintf(b, sizeof b, "%%%02X", c);
                    o += b;
                }
            }
            return o;
        }
        // Mando filename En ASCII Y filename* En UTF-8. Con Uno Solo Y Acentos,
        // El Navegador Guardaba El Fichero Como «f».
        std::string contentDisposition(const std::string &name)
        {
            std::string ascii, utf8;
            for (unsigned char c : name)
            {
                bool seguro = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                              (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                              c == '.' || c == ' ' || c == '(' || c == ')';
                ascii += seguro ? char(c) : '_';
                bool attr = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                            c == '.' || c == '~' || c == '!' || c == '#' ||
                            c == '$' || c == '&' || c == '+' || c == '^' ||
                            c == '`' || c == '|';
                if (attr)
                    utf8 += char(c);
                else
                {
                    char b[4];
                    snprintf(b, sizeof b, "%%%02X", c);
                    utf8 += b;
                }
            }
            if (ascii.empty())
                ascii = "fichero";
            return "Content-Disposition: attachment; filename=\"" + ascii +
                   "\"; filename*=UTF-8''" + utf8 + "\r\n";
        }
        std::string htmlEsc(const std::string &s)
        {
            std::string o;
            for (char c : s)
            {
                if (c == '&')
                    o += "&amp;";
                else if (c == '<')
                    o += "&lt;";
                else if (c == '>')
                    o += "&gt;";
                else if (c == '"')
                    o += "&quot;";
                else
                    o += c;
            }
            return o;
        }
        std::string param(const std::string &query, const std::string &key)
        {
            size_t p = 0;
            while (p < query.size())
            {
                size_t e = query.find('&', p);
                std::string kv = query.substr(p, e == std::string::npos ? e : e - p);
                size_t eq = kv.find('=');
                if (eq != std::string::npos && kv.substr(0, eq) == key)
                    return urlDecode(kv.substr(eq + 1));
                if (e == std::string::npos)
                    break;
                p = e + 1;
            }
            return "";
        }
        bool hasParam(const std::string &query, const std::string &key)
        {
            return ("&" + query).find("&" + key + "=") != std::string::npos;
        }
        std::string base64Decode(const std::string &in)
        {
            static const std::string T =
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            std::string o;
            int val = 0, bits = -8;
            for (char c : in)
            {
                size_t p = T.find(c);
                if (p == std::string::npos)
                    continue;
                val = (val << 6) | int(p);
                bits += 6;
                if (bits >= 0)
                {
                    o += char((val >> bits) & 0xFF);
                    bits -= 8;
                }
            }
            return o;
        }
        std::string tamTexto(uint64_t b)
        {
            char buf[32];
            if (b < 1024)
                snprintf(buf, sizeof buf, "%llu B", (unsigned long long)b);
            else if (b < 1048576)
                snprintf(buf, sizeof buf, "%.1f KB", b / 1024.0);
            else if (b < 1073741824)
                snprintf(buf, sizeof buf, "%.1f MB", b / 1048576.0);
            else
                snprintf(buf, sizeof buf, "%.2f GB", b / 1073741824.0);
            return buf;
        }
        std::string sdTexto(std::string t)
        {
            // En Android Es La SdCard, Nada De SSD Como En El PC.
            for (const char *de : {"MicroSD", "microSD", "SSD"})
            {
                size_t p = 0;
                while ((p = t.find(de, p)) != std::string::npos)
                {
                    t.replace(p, std::string(de).size(), "SdCard");
                    p += 6;
                }
            }
            return t;
        }
        const uint32_t M46_RGB[16] = {0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00,
                                      0x00FFFF, 0xFF00FF, 0xFF8000, 0xFF80C0, 0x8000FF, 0x804000,
                                      0x808080, 0x80FF80, 0x80C0FF, 0x000000};

    }

    bool webHostValido(const std::string &host, int puerto)
    {
        std::string nombre;
        int p = -1;
        if (!parteHost(host, nombre, p) || (p >= 0 && p != puerto))
            return false;
        if (nombre == "localhost" || nombre.find('.') == std::string::npos)
            return true; // Nombre Del PC En Casa, Sin Dominio
        // IP Tal Cual ( V4 O V6 Entre Corchetes Ya Sin Ellos )
        bool ip = nombre.find_first_not_of("0123456789.") ==
                      std::string::npos ||
                  nombre.find(':') != std::string::npos;
        if (ip)
            return true;
        for (const char *suf : {".local", ".lan", ".home", ".internal"})
        {
            std::string s = suf;
            if (nombre.size() > s.size() &&
                nombre.compare(nombre.size() - s.size(), s.size(), s) == 0)
                return true;
        }
        return false;
    }
    bool webOrigenValido(const std::string &origen, const std::string &host,
                         int puerto)
    {
        std::string n1, n2;
        int p1 = -1, p2 = -1;
        if (!parteHost(origen, n1, p1) || !parteHost(host, n2, p2))
            return false;
        return n1 == n2 && (p1 < 0 || p1 == puerto);
    }

    void WebServer::start()
    {
        if (cfg_.webPort <= 0 || running_.exchange(true))
            return;
        thread_ = std::thread(&WebServer::loop, this);
    }
    void WebServer::stop()
    {
        if (!running_.exchange(false))
            return;
        intptr_t s = listenSock_.exchange(-1);
        if (s >= 0)
        {
            // En Linux/Android Cerrar El Socket Desde Otro Hilo No
            // Despierta El accept(): Se Quedaba Esperando Para
            // Siempre, Parar No Volvia Y Al Guardar Config El
            // Minero No Rearrancaba Nunca. shutdown Si Lo Despierta.
#ifdef _WIN32
            shutdown(sock_t(s), SD_BOTH);
#else
            shutdown(sock_t(s), SHUT_RDWR);
#endif
            closeSock(sock_t(s));
        }
        if (thread_.joinable())
            thread_.join();
    }

    void WebServer::loop()
    {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        sock_t ls = socket(AF_INET, SOCK_STREAM, 0);
        if (ls == sock_t(-1))
        {
            running_ = false;
            return;
        }
        int one = 1;
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(uint16_t(cfg_.webPort));
        if (bind(ls, (sockaddr *)&addr, sizeof addr) != 0 || listen(ls, 8) != 0)
        {
            closeSock(ls);
            running_ = false;
            state_.log("M8AX - Servidor Web: Puerto Ocupado, No Arranca");
            return;
        }
        listenSock_ = intptr_t(ls);
        state_.log("M8AX - Servidor Web En http://IP-DEL-MOVIL:" +
                   std::to_string(cfg_.webPort));
        while (running_)
        {
            sock_t c = accept(ls, nullptr, nullptr);
            if (c == sock_t(-1))
                break;
            // Tope De Conexiones: Sin Esto, Abrir Conexiones Sin Parar
            // Era Abrir Hilos Sin Parar.
            if (conexiones_.fetch_add(1) >= 16)
            {
                conexiones_--;
                closeSock(c);
                continue;
            }
            std::thread([this, c]
                        {
                            try
                            {
                                handle(intptr_t(c));
                            }
                            catch (...)
                            {
                                closeSock(c); // Nada De La Web Tumba El Minero
                            }
                            conexiones_--;
                        })
                .detach();
        }
        closeSock(ls);
    }

    void WebServer::handle(intptr_t raw)
    {
        sock_t s = sock_t(raw);
        // 60 s De Timeout, Que Un Cliente A Medias No Me Cuelgue El Hilo.
#ifdef _WIN32
        DWORD timeoutMs = 60000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeoutMs,
                   sizeof timeoutMs);
#else
        timeval tv{60, 0};
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
        auto send = [&](int code, const std::string &type, const std::string &data,
                        const std::string &extra = "")
        {
            char h[512];
            snprintf(h, sizeof h,
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n%s\r\n",
                     code, code == 200 ? "OK" : code == 401 ? "Unauthorized"
                                                            : "Error",
                     type.c_str(), data.size(), extra.c_str());
            std::string out = std::string(h) + data;
            size_t sent = 0;
            while (sent < out.size())
            {
                int n = int(::send(s, out.data() + sent, int(out.size() - sent), 0));
                if (n <= 0)
                    break;
                sent += size_t(n);
            }
            closeSock(s);
        };
        auto text = [&](int code, const std::string &data)
        {
            send(code, "text/plain; charset=utf-8", data);
        };

        // Primero Solo La Cabecera ( Tope 64 KB ). Antes Me Tragaba Hasta
        // 66 MB Por Conexion Antes De Mirar Ni La Clave Ni De Donde Venia.
        std::string req;
        char buf[65536];
        size_t headerEnd = std::string::npos;
        while (req.size() < size_t(64) * 1024)
        {
            int n = int(recv(s, buf, sizeof buf, 0));
            if (n <= 0)
                break;
            req.append(buf, size_t(n));
            headerEnd = req.find("\r\n\r\n");
            if (headerEnd != std::string::npos)
                break;
        }
        if (headerEnd == std::string::npos)
        {
            closeSock(s);
            return;
        }
        std::string head = req.substr(0, headerEnd);
        std::string method, target;
        {
            size_t sp1 = head.find(' '), sp2 = head.find(' ', sp1 + 1);
            if (sp1 == std::string::npos || sp2 == std::string::npos)
                return text(400, "Peticion No Valida");
            method = head.substr(0, sp1);
            target = head.substr(sp1 + 1, sp2 - sp1 - 1);
        }
        std::string path = target, query;
        size_t q = target.find('?');
        if (q != std::string::npos)
        {
            path = target.substr(0, q);
            query = target.substr(q + 1);
        }
        // Host De Casa Y, En Los POST, Origin O Referer De Mi Propia
        // Pagina. Asi Una Web Maliciosa Que Visites No Puede Mandar
        // Formularios A Mi Minero Ni Un Dominio De Fuera Apuntar A El.
        // Sin Clave Sigue Valiendo En Tu Red, Como Siempre.
        std::string host = cabecera(head, "Host");
        if (!webHostValido(host, cfg_.webPort))
            return text(403, "Host No Valido");
        std::string origen = cabecera(head, "Origin");
        if (origen.empty())
            origen = cabecera(head, "Referer");
        if (!origen.empty() && !webOrigenValido(origen, host, cfg_.webPort))
            return text(403, "Origen No Valido");
        if (method == "POST" && origen.empty())
            return text(403, "Origen No Valido");
        // Clave Opcional De config.ini, Nunca Una Fija Del Firmware.
        // Se Mira Antes De Leer El Cuerpo, No Despues De 50 MB.
        if (!cfg_.webPassword.empty())
        {
            std::string auth;
            size_t ap = buscaCabecera(head, "Authorization: Basic ");
            if (ap != std::string::npos)
            {
                size_t e = head.find("\r\n", ap);
                auth = base64Decode(head.substr(ap + 21, e - ap - 21));
            }
            std::string want = cfg_.webUser + ":" + cfg_.webPassword;
            if (auth != want)
            {
                send(401, "text/plain; charset=utf-8", "Clave Necesaria",
                     "WWW-Authenticate: Basic realm=\"M8AX\"\r\n");
                return;
            }
        }
        if (buscaCabecera(head, "Transfer-Encoding:") != std::string::npos)
            return text(400, "Peticion No Valida");
        int64_t contentLength = 0;
        {
            std::string cl = cabecera(head, "Content-Length");
            if (!cl.empty())
            {
                char *fin = nullptr;
                contentLength = std::strtoll(cl.c_str(), &fin, 10);
                if (!fin || *fin || contentLength < 0)
                    return text(400, "Peticion No Valida");
            }
        }
        // Subir Ficheros Hasta 50 MB Como Siempre ( Mas El multipart ).
        // Todo Lo Demas Cabe En 1 MB De Sobra: El Dibujo Son 19 KB.
        int64_t topeCuerpo = path == "/u" ? int64_t(52) * 1024 * 1024
                                          : int64_t(1024) * 1024;
        if (contentLength > topeCuerpo)
            return text(413, "Fichero Demasiado Grande ( Max 50 MB )");
        if (buscaCabecera(head, "Expect:") != std::string::npos &&
            buscaCabecera(head, "100-continue") != std::string::npos)
        {
            const char *ok = "HTTP/1.1 100 Continue\r\n\r\n";
            ::send(s, ok, int(std::strlen(ok)), 0);
        }
        std::string body = req.substr(headerEnd + 4);
        while (int64_t(body.size()) < contentLength)
        {
            int n = int(recv(s, buf, sizeof buf, 0));
            if (n <= 0)
                break;
            body.append(buf, size_t(n));
        }
        if (int64_t(body.size()) > contentLength)
            body.resize(size_t(contentLength));
        // POST De Formulario: Los Parametros Pueden Venir En El Cuerpo
        std::string params = query;
        if (method == "POST" && body.find('=') != std::string::npos &&
            buscaCabecera(head, "multipart") == std::string::npos)
        {
            if (!params.empty())
                params += "&";
            params += body;
        }

        // El Bloque De Estado En Un Solo Sitio: La Pagina Lo Pide A /estado Cada 2 s.
        // Antes Solo Refrescaba El Hashrate Y Lo Demas Se Quedaba Viejo.
        auto estadoHtml = [&]()
        {
            double btc = 0, temp = 0;
            std::string city;
            int64_t height = 0;
            {
                std::lock_guard<std::mutex> lk(data_.mutex);
                btc = data_.btcUsd;
                temp = data_.temperature;
                city = data_.city;
                height = data_.blockHeight;
            }
            std::string workerName, engineName;
            {
                std::lock_guard<std::mutex> lk(stats_.textMutex);
                workerName = stats_.workerName;
                engineName = stats_.engineName;
            }
            static const char *NOCHE_TXT[3] = {"Noche: Off (Normal)",
                                               "Noche: Atenuada Al 25%",
                                               "Noche: Pantalla Apagada"};
            static const char *HORARIO_TXT[4] = {"", "Minar Todo El Tiempo",
                                                 "Minar Por El Día De 8h A 20h",
                                                 "Minar De 20h A 8h Por La Noche"};
            int horario = state_.horario.load();
            if (horario < 1 || horario > 3)
                horario = 1;
            char b[1536];
            snprintf(b, sizeof b,
                     "<b style='font-size:30px;color:#f7931a' id=hr>%s</b><br>"
                     "Pool %s:%d | Worker %s | %s<br>"
                     "32-Bit Shares %llu | Shares Enviados %llu, Aceptados %llu, "
                     "Rechazados %llu | Mejor Dificultad %.4f<br>"
                     "Dificultad Pool %.6g | Sugerida %.6g | Plantillas %llu<br>"
                     "Modo Auto %s | Pantalla %d/51 | Pantalla %s | LEDs %s | "
                     "Brillo %d | Hilos %d - Motor SHA %s | "
                     "<span id=nocheEstado>%s</span> | Horario: "
                     "<span data-horario=%d>%s</span><br>"
                     "BTC $%.0f | Bloque %lld | %s %.1f C",
                     formatHashrate(stats_.hashrate.load()).c_str(),
                     htmlEsc(cfg_.pool).c_str(), cfg_.port,
                     htmlEsc(workerName).c_str(),
                     stats_.authorized.load()  ? "Autorizado"
                     : stats_.connected.load() ? "Conectado, Sin Autorizar"
                                               : "Sin Conexion",
                     (unsigned long long)stats_.shares32bit.load(),
                     (unsigned long long)stats_.sharesSent.load(),
                     (unsigned long long)stats_.sharesAccepted.load(),
                     (unsigned long long)stats_.sharesRejected.load(),
                     stats_.bestDifficulty.load(), stats_.poolDifficulty.load(),
                     stats_.suggestedDifficulty.load(),
                     (unsigned long long)stats_.templates.load(),
                     state_.autoMode.load() ? "On" : "Off",
                     state_.screen.load() + 1,
                     state_.screenOn.load() ? "On" : "Off",
                     state_.ledsOff.load() ? "Off" : "On",
                     state_.brightness.load(), threads_,
                     htmlEsc(engineName).c_str(),
                     NOCHE_TXT[state_.nightMode.load() % 3], horario,
                     HORARIO_TXT[horario], btc,
                     (long long)height, htmlEsc(city).c_str(), temp);
            return std::string(b);
        };
        if (path == "/estado")
            return send(200, "text/html; charset=utf-8", estadoHtml());
        if (path == "/h")
            return text(200, formatHashrate(stats_.hashrate.load()));
        if (path == "/e")
        {
            char r[32];
            snprintf(r, sizeof r, "%d,%d,%d,%d,%d", state_.screenOn.load() ? 1 : 0,
                     nowEpoch() < state_.blinkUntilEpoch.load() ? 1 : 0,
                     state_.ledsOff.load() ? 0 : 1, state_.screen.load(),
                     state_.autoMode.load() ? 1 : 0);
            return text(200, r);
        }
        if (path == "/s" && method == "POST")
        {
            if (!hasParam(params, "n"))
                return text(400, "Pantalla No Valida");
            int n = std::atoi(param(params, "n").c_str());
            if (n < 0 || n >= SCREEN_COUNT)
                return text(400, "Pantalla No Valida");
            state_.screen = n;
            state_.log("M8AX - Pantalla Web: " + std::string(screenName(n)));
            return text(200, "OK");
        }
        if (path == "/a" && method == "POST")
        {
            bool v = hasParam(params, "v") ? std::atoi(param(params, "v").c_str()) != 0
                                           : !state_.autoMode.load();
            state_.autoMode = v;
            state_.avisaModoAuto(v);
            state_.log(std::string("M8AX - Web: Modo Auto ") + (v ? "On" : "Off"));
            return text(200, v ? "Modo Auto: On" : "Modo Auto: Off");
        }
        if (path == "/t" && method == "POST")
        {
            int v = std::atoi(param(params, "v").c_str());
            if (v < 5 || v > 1440)
                return text(400, "Tiempo No Valido (5 a 1440)");
            if (v != state_.telegramMinutes.load())
            {
                state_.telegramMinutes = v;
                state_.telegramIntervalChanged = true;
                // Se Guarda En config.ini, Que En El PC Hace De NVS Del Firmware
                std::string ini;
                FILE *f = fopen(cfg_.path.c_str(), "rb");
                if (f)
                {
                    char b2[8192];
                    size_t n;
                    while ((n = fread(b2, 1, sizeof b2, f)) > 0)
                        ini.append(b2, n);
                    fclose(f);
                }
                size_t kp = ini.find("cada_minutos");
                if (kp != std::string::npos)
                {
                    size_t eq = ini.find('=', kp);
                    size_t eol = ini.find('\n', kp);
                    if (eq != std::string::npos)
                        ini.replace(eq + 1, (eol == std::string::npos ? ini.size() : eol) - eq - 1,
                                    " " + std::to_string(v));
                }
                else
                {
                    ini += "\n[telegram]\ncada_minutos = " + std::to_string(v) + "\n";
                }
                f = fopen(cfg_.path.c_str(), "wb");
                if (f)
                {
                    fwrite(ini.data(), 1, ini.size(), f);
                    fclose(f);
                }
            }
            state_.log("M8AX - Web: Telegram/SdCard Cada " + std::to_string(v) + " Minutos");
            return text(200, "Telegram/SdCard Cada " + telegramMinutesText(v));
        }
        if (path == "/horario" && method == "POST")
        {
            int v = std::atoi(param(params, "v").c_str());
            if (v < 1 || v > 3)
                return text(400, "Horario No Valido");
            state_.horario = v;
            // Se Graba En config.ini Igual Que Desde El Menu, Que Si
            // Reinicia Siga Como Lo Dejo.
            guardaHorarioEnConfig(cfg_.path, v);
            static const char *HORARIO[4] = {"", "Minar Todo El Tiempo",
                                             "Minar Por El Día De 8h A 20h",
                                             "Minar De 20h A 8h Por La Noche"};
            state_.log(std::string("M8AX - Web: Horario ") + HORARIO[v]);
            return text(200, std::string("Horario: ") + HORARIO[v]);
        }
        if (path == "/l" && method == "POST")
        {
            state_.screenOn = !state_.screenOn.load();
            state_.log(std::string("M8AX - Web: Pantalla ") +
                       (state_.screenOn.load() ? "On" : "Off"));
            return text(200, state_.screenOn.load() ? "Pantalla: On" : "Pantalla: Off");
        }
        if (path == "/p" && method == "POST")
        {
            bool on = nowEpoch() < state_.blinkUntilEpoch.load();
            state_.blinkUntilEpoch = on ? 0 : nowEpoch() + 60;
            state_.log(std::string("M8AX - Web: Parpadeo ") + (on ? "Off" : "60 S"));
            return text(200, on ? "Parpadeo: Off" : "Parpadeo: 60 S");
        }
        if (path == "/led" && method == "POST")
        {
            state_.ledsOff = !state_.ledsOff.load();
            state_.log(std::string("M8AX - Web: LEDs ") +
                       (state_.ledsOff.load() ? "Off" : "On"));
            return text(200, state_.ledsOff.load() ? "LEDs: Off" : "LEDs: On");
        }
        if (path == "/n" && method == "POST")
        {
            // 0 Normal, 1 Al 25%, 2 Apagada Y Vuelta A 0. Lo Aplica Main.
            state_.nightMode = (state_.nightMode.load() + 1) % 3;
            static const char *NOCHE[3] = {"Noche: Off (Normal)",
                                           "Noche: Atenuada Al 25%",
                                           "Noche: Pantalla Apagada"};
            state_.log(std::string("M8AX - Web: ") + NOCHE[state_.nightMode.load()]);
            return text(200, NOCHE[state_.nightMode.load()]);
        }
        if (path == "/b" && method == "POST")
        {
            if (!hasParam(params, "v"))
                return text(400, "Falta El Valor");
            int old = state_.brightness.load();
            state_.brightness = std::clamp(std::atoi(param(params, "v").c_str()), 10, 255);
            if (std::abs(state_.brightness.load() - old) >= 16)
                state_.log("M8AX - Web: Brillo " +
                           std::to_string(state_.brightness.load()));
            return text(200, "Brillo: " + std::to_string(state_.brightness.load()));
        }
        if (path == "/m" && method == "POST")
        {
            // Dibujo 160x120 En Hex: Cuerpo Directo O multipart Con El Fichero 'd'.
            std::string hex;
            for (char c : body)
                if (std::isxdigit((unsigned char)c))
                    hex += c;
            // En multipart El Hex Es La Parte Larga; Si Sobra, Quedarse Con El Final
            const size_t need = size_t(AppState::MSG_W * AppState::MSG_H);
            if (hex.size() > need)
                hex = hex.substr(hex.size() - need);
            if (hex.size() != need)
                return text(400, "Mensaje No Valido");
            std::lock_guard<std::mutex> lk(state_.msgMutex);
            state_.msgPixels.assign(need, 0);
            for (size_t i = 0; i < need; i++)
            {
                char c = hex[i];
                state_.msgPixels[i] = uint8_t(c >= '0' && c <= '9'   ? c - '0'
                                              : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                                     : c - 'A' + 10);
            }
            std::string f = param(params, "f");
            if (f.size() == 6)
                state_.msgBackground = uint32_t(std::strtoul(f.c_str(), nullptr, 16));
            if (state_.screen.load() != 49)
            {
                state_.msgPrevScreen = state_.screen.load();
                state_.msgPrevAuto = state_.autoMode.load();
            }
            state_.msgHay = true;
            state_.autoMode = false;
            state_.screen = 49; // Mensaje, Tras El Gracias
            state_.log("M8AX - Mensaje Dibujado Recibido Desde La Web");
            return text(200, "OK");
        }
        if (path == "/consola")
        {
            return send(200, "text/html; charset=utf-8",
                        "<!doctype html><meta charset=utf-8><title>Consola M8AX</title>"
                        "<meta name=viewport content='width=device-width,initial-scale=1'>"
                        "<style>body{margin:0;background:#0c0c0c;color:#33ff66;"
                        "font:14px Consolas,monospace}#o{padding:8px;white-space:pre-wrap}</style>"
                        "<pre id=o></pre><script>var pos=0;"
                        "function pide(){fetch('/c?d='+pos).then(r=>r.text().then(t=>{"
                        "pos=parseInt(r.headers.get('X-Pos'));if(t)o.textContent+=t;"
                        "window.scrollTo(0,document.body.scrollHeight);"
                        "setTimeout(pide,800)})).catch(()=>setTimeout(pide,2000))}pide()</script>");
        }
        if (path == "/c")
        {
            uint64_t desde = std::strtoull(param(params, "d").c_str(), nullptr, 10);
            std::lock_guard<std::mutex> lk(state_.consoleMutex);
            uint64_t total = state_.consolePos;
            uint64_t base = total - state_.consoleLog.size();
            std::string out;
            if (desde < total)
                out = state_.consoleLog.substr(size_t(std::max<uint64_t>(desde, base) - base));
            return send(200, "text/plain; charset=utf-8", out,
                        "X-Pos: " + std::to_string(total) + "\r\n");
        }
        if (path == "/f")
        {
            std::string rel = param(params, "p");
            std::string data;
            if (!sd_.readFile(rel, data))
                return text(404, "No Existe");
            std::string name = rel.substr(rel.find_last_of("/\\") + 1);
            if (hasParam(params, "dl"))
                return send(200, "application/octet-stream", data,
                            contentDisposition(name));
            return send(200, "text/plain; charset=utf-8", data);
        }
        if (path == "/x" && method == "POST")
        {
            std::string rel = param(params, "p");
            bool ok = sd_.removePath(rel);
            state_.log("M8AX - Web: Borrar De La SdCard " + rel + (ok ? " OK" : " Fallo"));
            return text(ok ? 200 : 404, ok ? "Borrado De La SdCard: " + rel
                                           : "No Se Pudo Borrar: " + rel);
        }
        if (path == "/u" && method == "POST")
        {
            // Subida multipart: Busco La Parte Con filename Y Devuelvo Nombre Y Tamano,
            // Que Con Un "OK" No Sabias Ni Que Habia Subido.
            if (contentLength > int64_t(50) * 1024 * 1024)
                return text(413, "Fichero Demasiado Grande ( Max 50 MB )");
            std::string boundary;
            size_t bp = buscaCabecera(head, "boundary=");
            if (bp != std::string::npos)
            {
                size_t e = head.find_first_of("\r\n;", bp + 9);
                boundary = head.substr(bp + 9, e - bp - 9);
                if (!boundary.empty() && boundary.front() == '"')
                    boundary = boundary.substr(1, boundary.size() - 2);
            }
            size_t fn = body.find("filename=\"");
            std::string name;
            size_t nameEnd = std::string::npos;
            if (fn != std::string::npos)
            {
                nameEnd = body.find('"', fn + 10);
                if (nameEnd == std::string::npos)
                    return text(400, "Subida No Valida: Nombre Ilegible");
                name = body.substr(fn + 10, nameEnd - fn - 10);
            }
            else
            {
                // filename*=UTF-8''... Cuando El Nombre Lleva Acentos.
                size_t fs = body.find("filename*=");
                if (fs == std::string::npos)
                    return text(400, "Subida No Valida: Falta El Fichero");
                size_t e = body.find_first_of("\r\n;", fs + 10);
                std::string v = body.substr(fs + 10, e - fs - 10);
                size_t comillas = v.find("''");
                if (comillas != std::string::npos)
                    v = v.substr(comillas + 2);
                name = urlDecode(v);
                nameEnd = fs;
            }
            name = name.substr(name.find_last_of("/\\") + 1);
            if (name.empty() || name == "." || name == "..")
                return text(400, "Elige Un Fichero Antes De Subir");
            size_t dataStart = body.find("\r\n\r\n", nameEnd);
            if (dataStart == std::string::npos)
                return text(400, "Subida No Valida: Sin Contenido");
            dataStart += 4;
            std::string delim = boundary.empty() ? "\r\n--" : "\r\n--" + boundary;
            // El Final Es Delim+"--" O Delim+CRLF. Solo Delim Pilla Tambien
            // Esa Cadena Dentro Del Propio Fichero.
            size_t dataEnd = body.rfind(delim + "--");
            if (dataEnd == std::string::npos)
                dataEnd = body.rfind(delim + "\r\n");
            if (dataEnd == std::string::npos)
                dataEnd = body.rfind(delim);
            if (dataEnd == std::string::npos || dataEnd < dataStart)
                return text(400, "Subida Incompleta, Intentalo Otra Vez");
            std::string data = body.substr(dataStart, dataEnd - dataStart);
            // Todo Sube A Uploads, Estes Donde Estes En El Gestor, Sin Mezclarse
            // Con Los Logs.
            std::string rel = "Uploads/" + name;
            if (!sd_.writeFile(rel, data))
            {
                state_.log("M8AX - Web: Subida A La SdCard Fallo " + rel);
                return text(500, "No Se Pudo Guardar En La SdCard: " + rel);
            }
            state_.log("M8AX - Web: Subido A La SdCard " + rel + " (" +
                       std::to_string(data.size()) + " Bytes)");
            return text(200, "Subido A La SdCard: " + rel + " (" +
                                 tamTexto(data.size()) + ", " +
                                 std::to_string(data.size()) + " Bytes)");
        }
        if (path != "/")
            return text(404, "M8AX - Esta Direccion No Existe: " + path);

        std::string dir = param(params, "d");
        char b[1024];
        std::string h =
            "<!doctype html><html lang=es><meta charset=utf-8>"
            "<meta name=viewport content='width=device-width,initial-scale=1'>"
            "<title>M8AX NerdMiner Android</title><style>"
            "body{font-family:system-ui;background:#0f1419;color:#eee;margin:16px}"
            ".m{background:#1a222c;border-radius:10px;padding:12px;margin:10px 0}"
            ".b{display:inline-block;background:#f7931a;color:#0f1419;border:0;"
            "border-radius:8px;padding:8px 14px;margin:4px;cursor:pointer;font-weight:600}"
            "select,input{padding:8px;border-radius:6px}table{width:100%}"
            "a{color:#f7931a}canvas{background:#000;border:1px solid #f7931a;"
            "border-radius:6px;touch-action:none;image-rendering:pixelated}</style>"
            "<h1>M8AX - NerdMiner Android</h1>";
        h += "<div class=m id=estado>" + estadoHtml() + "</div>";
        h += "<div class=m><div id=estadoWeb style='font-weight:700;color:#f7931a;"
             "min-height:1.2em'></div>"
             // Al Pulsar Pido El Estado Al Momento. Cada Peticion Lleva Su Numero,
             // Que Una Respuesta Vieja No Pise La Nueva.
             "<script>var estadoGen=0;"
             "function refrescaEstado(){var g=++estadoGen;"
             "fetch('/estado',{cache:'no-store'}).then(r=>r.text()).then(t=>{"
             "if(g!==estadoGen)return;var e=document.getElementById('estado');"
             "if(e)e.innerHTML=t;var he=document.querySelector('[data-horario]');"
             "var hs=document.getElementById('horarioSel');"
             "if(he&&hs)hs.value=he.dataset.horario}).catch(function(){})}"
             "function pulsa(u,b){fetch(u,{method:'POST',body:b||'',cache:'no-store'})"
             ".then(r=>r.text()).then(t=>{document.getElementById('estadoWeb')"
             ".textContent=t;refrescaEstado()}).catch(()=>{document.getElementById('estadoWeb')"
             ".textContent='Sin Respuesta Del Minero'})}</script>"
             "<select id=ps onchange=\"pulsa('/s','n='+this.value)\">";
        for (int i = 0; i < SCREEN_COUNT; i++)
        {
            snprintf(b, sizeof b, "<option value=%d%s>%02d - %s</option>", i,
                     i == state_.screen.load() ? " selected" : "", i + 1, screenName(i));
            h += b;
        }
        // El Selector En Su Linea Y Modo Auto Con Los Demas Botones.
        h += "</select><br><button class=b onclick=\"pulsa('/a')\">Modo Auto On/Off</button>"
             "<button class=b onclick=\"pulsa('/l')\">Pantalla On/Off</button>"
             "<button class=b onclick=\"pulsa('/p')\">Parpadear 60 S</button>"
             "<button class=b onclick=\"pulsa('/led')\">LEDs</button>"
             "<button class=b onclick=\"pulsa('/n')\">Noche</button>"
             "<a class=b href=/consola target=_blank>Ver Consola</a><br>"
             "Brillo <input type=range min=10 max=255 value=" +
             std::to_string(state_.brightness.load()) +
             " oninput=\"pulsa('/b','v='+this.value)\"><br>Horario De Minar "
             "<select id=horarioSel onchange=\"pulsa('/horario','v='+this.value)\">";
        {
            static const char *HORARIO_OPC[4] = {"", "Minar Todo El Tiempo",
                                                 "Minar Por El Día De 8h A 20h",
                                                 "Minar De 20h A 8h Por La Noche"};
            for (int v = 1; v <= 3; v++)
            {
                snprintf(b, sizeof b, "<option value=%d%s>%s</option>", v,
                         v == state_.horario.load() ? " selected" : "",
                         HORARIO_OPC[v]);
                h += b;
            }
        }
        h += "</select></div>";
        bool botOk = !cfg_.telegramToken.empty() && !cfg_.telegramChatId.empty();
        h += "<div class=m>Enviar A Telegram / SdCard Cada<br>";
        h += botOk ? "Telegram: Configurado" : "Telegram: No Configurado ( Solo SdCard )";
        h += "<br><select onchange=\"pulsa('/t','v='+this.value)\">";
        static const int TG_MINUTOS[] = {5, 10, 15, 30, 45, 60, 90, 120, 180, 240, 360, 480, 720, 1440};
        for (int m : TG_MINUTOS)
        {
            snprintf(b, sizeof b, "<option value=%d%s>%s</option>", m,
                     m == state_.telegramMinutes.load() ? " selected" : "",
                     telegramMinutesText(m).c_str());
            h += b;
        }
        h += "</select></div>";
        h += "<div class=m>Dejar Mensaje En El Minero<br>"
             "<canvas id=pz width=160 height=120 style='width:100%;max-width:480px;"
             "aspect-ratio:4/3'></canvas><br>Tinta <span id=pp></span><br>"
             "Fondo <input type=color id=pf value=#000000> Grosor "
             "<input type=range id=pg min=0 max=7 value=3 style='width:90px' "
             "oninput=document.getElementById('pgt').textContent="
             "['1','2','3','5','7','10','14','20'][this.value]+' px'> "
             "<span id=pgt>5 px</span><br>"
             "<button class=b onclick=pb()>Borrar</button>"
             "<button class=b onclick=pe()>Enviar A La Pantalla</button></div>"
             "<script>var PAL=[";
        for (int i = 0; i < 16; i++)
        {
            snprintf(b, sizeof b, "'#%06x'%s", M46_RGB[i], i < 15 ? "," : "");
            h += b;
        }
        h += "],tinta=1,pz=document.getElementById('pz'),cx=pz.getContext('2d'),"
             "dib=new Uint8Array(160*120),pintando=false;"
             "PAL.forEach(function(c,i){if(!i)return;var s=document.createElement('span');"
             "s.style.cssText='display:inline-block;width:22px;height:22px;margin:2px;"
             "border:1px solid #888;background:'+c;s.onclick=function(){tinta=i};"
             "document.getElementById('pp').appendChild(s)});"
             "function pinta(e){var r=pz.getBoundingClientRect(),"
             "x=Math.floor((e.clientX-r.left)/r.width*160),"
             "y=Math.floor((e.clientY-r.top)/r.height*120),"
             "d=[1,2,3,5,7,10,14,20][+document.getElementById('pg').value],"
             "a=-Math.floor(d/2),b=a+d-1,c=(a+b)/2;"
             "for(var dy=a;dy<=b;dy++)for(var dx=a;dx<=b;dx++){"
             "if((dx-c)*(dx-c)+(dy-c)*(dy-c)>d*d/4)continue;"
             "var X=x+dx,Y=y+dy;"
             "if(X>=0&&X<160&&Y>=0&&Y<120){dib[Y*160+X]=tinta;cx.fillStyle=PAL[tinta];"
             "cx.fillRect(X,Y,1,1)}}}"
             "pz.onpointerdown=function(e){pintando=true;pinta(e)};"
             "pz.onpointermove=function(e){if(pintando)pinta(e)};"
             "window.onpointerup=function(){pintando=false};"
             "function pb(){dib.fill(0);cx.clearRect(0,0,160,120)}"
             "function pe(){var hex='';for(var i=0;i<dib.length;i++)hex+=dib[i].toString(16);"
             "var f=document.getElementById('pf').value.slice(1);"
             "fetch('/m?f='+f,{method:'POST',body:hex,cache:'no-store'})"
             ".then(r=>r.text()).then(t=>{document.getElementById('estadoWeb')"
             ".textContent=(t=='OK'?'Mensaje Enviado':t);refrescaEstado()})"
             ".catch(()=>{document.getElementById('estadoWeb')"
             ".textContent='Sin Respuesta Del Minero'})}"
             "setInterval(refrescaEstado,2000)</script>";
        h += "<div class=m><b>SdCard ( M8AX-NerdMiner/-M8AX-NerdMinerV2-PG-M8AX-Logs )</b> - " +
             htmlEsc(sdTexto(sd_.espacioTexto())) + "<br>Carpeta: /" +
             htmlEsc(dir) + "<table>";
        if (!dir.empty())
        {
            std::string up = dir.substr(0, dir.find_last_of('/'));
            if (up == dir)
                up = "";
            h += "<tr><td><a href='/?d=" + urlEncode(up) + "'>..</a></td></tr>";
        }
        std::vector<SdCard::Entry> entries;
        if (sd_.list(dir, entries))
        {
            std::sort(entries.begin(), entries.end(),
                      [](const SdCard::Entry &a, const SdCard::Entry &c)
                      {
                          return a.isDir != c.isDir ? a.isDir : a.name < c.name;
                      });
            for (auto &e : entries)
            {
                std::string rel = dir.empty() ? e.name : dir + "/" + e.name;
                char fecha[32] = "";
                if (e.mtime > 0)
                {
                    std::time_t t = std::time_t(e.mtime);
                    std::tm tm{};
#ifdef _WIN32
                    localtime_s(&tm, &t);
#else
                    localtime_r(&t, &tm);
#endif
                    strftime(fecha, sizeof fecha, "%d/%m/%Y %H:%M", &tm);
                }
                h += "<tr><td>";
                if (e.isDir)
                    h += "<a href='/?d=" + urlEncode(rel) + "'>" + htmlEsc(e.name) + "/</a>";
                else
                    h += "<a href='/f?p=" + urlEncode(rel) + "'>" + htmlEsc(e.name) + "</a>";
                h += "</td><td>" + (e.isDir ? std::string("") : tamTexto(e.size)) +
                     "</td><td>" + fecha + "</td><td>";
                if (!e.isDir)
                    h += "<a href='/f?dl=1&p=" + urlEncode(rel) + "'>Descargar</a> ";
                h += "<a href='#' onclick=\"if(confirm('Borrar?'))fetch('/x',"
                     "{method:'POST',body:'p=" +
                     urlEncode(rel) + "',cache:'no-store'}).then(()=>location.reload());"
                                      "return false\">Borrar</a></td></tr>";
            }
        }
        h += "</table><form id=subeForm method=post action='/u?d=" + urlEncode(dir) +
             "' enctype=multipart/form-data><input type=file name=d id=subeFile>"
             "<button class=b type=submit>Subir A La SdCard</button></form>"
             "<div id=subeEstado style='font-weight:700;color:#f7931a'></div></div>"
             "<script>document.getElementById('subeForm').onsubmit=function(e){"
             "e.preventDefault();var f=document.getElementById('subeFile');"
             "var est=document.getElementById('subeEstado');"
             "if(!f.files.length){est.textContent='Elige Un Fichero Primero';return}"
             "est.textContent='Subiendo '+f.files[0].name+'...';"
             "fetch(this.action,{method:'POST',body:new FormData(this)})"
             ".then(r=>r.text().then(t=>{est.textContent=t;"
             "if(r.ok)setTimeout(()=>location.reload(),1500)}))"
             ".catch(()=>{est.textContent='Fallo Al Subir, Sin Respuesta'})}</script>"
             "</html>";
        send(200, "text/html; charset=utf-8", h);
    }
}