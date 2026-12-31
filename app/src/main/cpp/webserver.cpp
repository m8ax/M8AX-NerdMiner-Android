// M8AX - Servidor Web Local. Sin Clave Fija: Solo Si La Pones En config.ini.
#include "webserver.hpp"
namespace m8ax
{
    const char *screenName(int);
    constexpr int SCREEN_COUNT = 51; // 50 De La CYD + 1 Exclusiva PC Tras El Cine
}
#include "telegram.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cctype>
#include <cerrno>
#include <filesystem>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
using sock_t = SOCKET;
static void closeSock(sock_t s) { closesocket(s); }
static void apagaSock(sock_t s) { shutdown(s, SD_BOTH); }
static int errorSocket() { return WSAGetLastError(); }
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
using sock_t = int;
static void closeSock(sock_t s) { ::close(s); }
static void apagaSock(sock_t s) { shutdown(s, SHUT_RDWR); }
static int errorSocket() { return errno; }
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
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

        // Grabo los minutos sin pisar comentarios: solo cambio el numero
        // de cada_minutos y dejo el resto de la linea tal cual, que en un
        // comentario puede ir otra clave y no es cosa mia tocarla.
        bool escribeAtomico(const std::string &path, const std::string &todo)
        {
            std::string tmp;
            FILE *f = nullptr;
            for (int i = 0; i < 20 && !f; i++)
            {
                tmp = path + ".tmp" + std::to_string(i) + "-" +
                      std::to_string((unsigned long long)
                                         std::chrono::steady_clock::now()
                                             .time_since_epoch()
                                             .count());
#ifdef _WIN32
                f = fopen(tmp.c_str(), "wbx");
#else
                int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
                if (fd >= 0)
                    f = fdopen(fd, "wb");
                if (fd >= 0 && !f)
                    ::close(fd);
#endif
            }
            if (!f)
                return false;
            bool ok = fwrite(todo.data(), 1, todo.size(), f) == todo.size() &&
                      fflush(f) == 0;
#ifdef _WIN32
            if (ok)
                _commit(_fileno(f));
#else
            if (ok)
                fsync(fileno(f)); // En SdCard puede fallar, no me paro
#endif
            if (fclose(f) != 0)
                ok = false;
            if (ok)
            {
#ifdef _WIN32
                ok = MoveFileExA(tmp.c_str(), path.c_str(),
                                 MOVEFILE_REPLACE_EXISTING |
                                     MOVEFILE_WRITE_THROUGH) != 0;
#else
                ok = std::rename(tmp.c_str(), path.c_str()) == 0;
                if (ok)
                {
                    std::string dir = path.substr(0, path.find_last_of('/'));
                    int dfd = ::open(dir.empty() ? "." : dir.c_str(),
                                     O_RDONLY);
                    if (dfd >= 0)
                    {
                        fsync(dfd);
                        ::close(dfd);
                    }
                }
#endif
            }
            if (!ok)
                std::remove(tmp.c_str());
            return ok;
        }
        bool guardaMinutosTelegram(const std::string &path, int v)
        {
            if (path.empty())
                return false;
            std::string ini;
            FILE *f = fopen(path.c_str(), "rb");
            if (!f && errno != ENOENT)
                return false; // Existe pero no lo leo: no lo machaco
            if (f)
            {
                char b[8192];
                size_t n;
                while ((n = fread(b, 1, sizeof b, f)) > 0)
                {
                    ini.append(b, n);
                    if (ini.size() > size_t(1024) * 1024)
                    {
                        fclose(f);
                        return false;
                    }
                }
                bool mal = ferror(f) != 0;
                fclose(f);
                if (mal)
                    return false;
            }
            std::string salto = ini.find("\r\n") != std::string::npos
                                    ? "\r\n"
                                    : "\n";
            // Parto en lineas con su final, para no cambiar ni un salto.
            std::vector<std::string> lineas;
            for (size_t i = 0; i < ini.size();)
            {
                size_t fin = ini.find('\n', i);
                if (fin == std::string::npos)
                {
                    lineas.push_back(ini.substr(i));
                    break;
                }
                lineas.push_back(ini.substr(i, fin - i + 1));
                i = fin + 1;
            }
            std::string seccion;
            int enTelegram = -1, enOtra = -1, cabeceraTelegram = -1;
            for (size_t li = 0; li < lineas.size(); li++)
            {
                std::string sinFinal = lineas[li];
                while (!sinFinal.empty() &&
                       (sinFinal.back() == '\n' || sinFinal.back() == '\r'))
                    sinFinal.pop_back();
                std::string limpia = trimStr(sinFinal);
                if (limpia.empty() || limpia[0] == ';' || limpia[0] == '#')
                    continue; // Un comentario no es mi clave
                if (limpia.front() == '[' && limpia.back() == ']')
                {
                    seccion = minusculas(trimStr(
                        limpia.substr(1, limpia.size() - 2)));
                    if (seccion == "telegram" && cabeceraTelegram < 0)
                        cabeceraTelegram = int(li);
                    continue;
                }
                size_t eq = sinFinal.find('=');
                if (eq == std::string::npos ||
                    minusculas(trimStr(sinFinal.substr(0, eq))) !=
                        "cada_minutos")
                    continue;
                if (seccion == "telegram" && enTelegram < 0)
                    enTelegram = int(li);
                else if (enOtra < 0)
                    enOtra = int(li);
            }
            int donde = enTelegram >= 0 ? enTelegram : enOtra;
            if (donde >= 0)
            {
                std::string &linea = lineas[size_t(donde)];
                size_t eq = linea.find('=');
                size_t p = eq + 1;
                while (p < linea.size() && (linea[p] == ' ' || linea[p] == '\t'))
                    p++;
                size_t q = p;
                while (q < linea.size() &&
                       std::string(" \t\r\n;#").find(linea[q]) ==
                           std::string::npos)
                    q++;
                linea.replace(p, q - p, std::to_string(v));
            }
            else if (cabeceraTelegram >= 0)
            {
                if (lineas[size_t(cabeceraTelegram)].empty() ||
                    lineas[size_t(cabeceraTelegram)].back() != '\n')
                    lineas[size_t(cabeceraTelegram)] += salto;
                lineas.insert(lineas.begin() + cabeceraTelegram + 1,
                              "cada_minutos = " + std::to_string(v) + salto);
            }
            else
            {
                if (!ini.empty() && ini.back() != '\n')
                    lineas.push_back(salto);
                lineas.push_back(salto + "[telegram]" + salto +
                                 "cada_minutos = " + std::to_string(v) +
                                 salto);
            }
            std::string todo;
            for (auto &l : lineas)
                todo += l;
            return escribeAtomico(path, todo);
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
        std::lock_guard<std::mutex> ciclo(cicloMu_);
        auto e = estado_;
        if (e->cfg.webPort <= 0)
            return;
        if (e->running.load() &&
            e->hiloGeneracion.load() == e->generacion.load())
            return; // Ya estoy escuchando, o reintentandolo
        if (thread_.joinable())
        {
            // Mi hilo anterior murio o paro: lo junto antes de asignar
            // otro, que asignar sobre un joinable es std::terminate.
            if (thread_.get_id() == std::this_thread::get_id())
                thread_.detach();
            else
                thread_.join();
        }
        uint64_t gen;
        {
            std::lock_guard<std::mutex> lk(e->esperaMu);
            gen = ++e->generacion;
            e->running = true;
            e->hiloGeneracion = gen;
        }
        try
        {
            thread_ = std::thread(&WebServer::loop, e, gen);
        }
        catch (...)
        {
            {
                std::lock_guard<std::mutex> lk(e->esperaMu);
                e->running = false;
                e->hiloGeneracion = 0;
            }
            try
            {
                e->state.log("M8AX - Servidor Web: No Pude Crear El Hilo");
            }
            catch (...)
            {
            }
        }
    }
    void WebServer::stop()
    {
        std::lock_guard<std::mutex> ciclo(cicloMu_);
        auto e = estado_;
        {
            std::lock_guard<std::mutex> lk(e->esperaMu);
            e->running = false;
            ++e->generacion; // Lo viejo ya no vuelve a escuchar
        }
        e->esperaCv.notify_all();
        {
            // Solo apago el socket, lo cierra mi hilo una sola vez.
            // Con listenMu cogido el numero no se recicla entre medias.
            std::lock_guard<std::mutex> lk(e->listenMu);
            intptr_t s = e->listenSock.load();
            if (s >= 0)
                apagaSock(sock_t(s));
        }
        if (thread_.joinable())
        {
            if (thread_.get_id() == std::this_thread::get_id())
                thread_.detach();
            else
                thread_.join();
        }
        // Apago los clientes y espero a que acaben: al guardar config
        // no queda ningun hilo tocando el servidor viejo.
        std::unique_lock<std::mutex> lk(e->clientesMu);
        for (auto &kv : e->clientes)
            if (kv.second != std::this_thread::get_id())
                apagaSock(sock_t(kv.first));
        e->clientesCv.wait(lk, [&]
                           {
                               for (auto &kv : e->clientes)
                                   if (kv.second !=
                                       std::this_thread::get_id())
                                       return false;
                               return true;
                           });
    }

    void WebServer::loop(std::shared_ptr<Estado> e, uint64_t gen)
    {
        struct Fin
        {
            std::shared_ptr<Estado> e;
            uint64_t gen;
            ~Fin()
            {
                uint64_t esperado = gen;
                e->hiloGeneracion.compare_exchange_strong(esperado, 0);
            }
        } fin{e, gen};
        auto sigue = [&]
        { return e->running.load() && e->generacion.load() == gen; };
        auto espera = [&](int ms)
        {
            std::unique_lock<std::mutex> lk(e->esperaMu);
            e->esperaCv.wait_for(lk, std::chrono::milliseconds(ms),
                                 [&] { return !sigue(); });
        };
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        int esperaFallo = 250;
        bool avisoFallo = false;
        bool servido = false;
        while (sigue())
        {
            try
            {
                sock_t ls = socket(AF_INET, SOCK_STREAM, 0);
                if (ls == sock_t(-1))
                {
                    if (sigue() && !avisoFallo)
                    {
                        e->state.log("M8AX - Servidor Web: Sin Socket, "
                                     "Lo Reintento");
                        avisoFallo = true;
                    }
                    espera(esperaFallo);
                    esperaFallo = std::min(esperaFallo * 2, 30000);
                    continue;
                }
                // Si algo lanza a mitad, mi socket se cierra igual y
                // una sola vez, no queda el puerto cogido para siempre.
                struct CierreListener
                {
                    std::shared_ptr<Estado> e;
                    sock_t ls;
                    bool activo = true;
                    void cierra()
                    {
                        if (!activo)
                            return;
                        activo = false;
                        std::lock_guard<std::mutex> lk(e->listenMu);
                        if (e->listenSock.load() == intptr_t(ls))
                            e->listenSock = -1;
                        closeSock(ls);
                    }
                    ~CierreListener() { cierra(); }
                } cierreListener{e, ls};
                int one = 1;
                setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one,
                           sizeof one);
                sockaddr_in addr{};
                addr.sin_family = AF_INET;
                addr.sin_addr.s_addr = INADDR_ANY;
                addr.sin_port = htons(uint16_t(e->cfg.webPort));
                if (bind(ls, (sockaddr *)&addr, sizeof addr) != 0 ||
                    listen(ls, 32) != 0)
                {
                    if (sigue() && !avisoFallo)
                    {
                        e->state.log("M8AX - Servidor Web: Puerto Ocupado, "
                                     "Lo Reintento Hasta Que Quede Libre");
                        avisoFallo = true;
                    }
                    espera(esperaFallo);
                    esperaFallo = std::min(esperaFallo * 2, 30000);
                    continue;
                }
                {
                    std::lock_guard<std::mutex> lk(e->listenMu);
                    if (!sigue())
                        break;
                    e->listenSock = intptr_t(ls);
                }
                if (!servido)
                {
                    if (avisoFallo)
                        e->state.log("M8AX - Servidor Web: Puerto Libre, "
                                     "Ya Escucho Otra Vez");
                    e->state.log("M8AX - Servidor Web En http://IP-DEL-MOVIL:" +
                                 std::to_string(e->cfg.webPort));
                    servido = true;
                }
                else
                {
                    e->state.log("M8AX - Servidor Web: Socket Recreado, "
                                 "Sigo Escuchando En El Puerto " +
                                 std::to_string(e->cfg.webPort));
                }
                avisoFallo = false;
                int fallosAccept = 0;
                bool avisoAccept = false;
                while (sigue())
                {
                    sock_t cliente = accept(ls, nullptr, nullptr);
                    if (cliente == sock_t(-1))
                    {
                        if (!sigue())
                            break;
                        int err = errorSocket();
                        // Un accept que falla una vez no me mata la web:
                        // espero un poco y sigo con el mismo socket.
                        bool sinRecursos =
#ifdef _WIN32
                            err == WSAEMFILE || err == WSAENOBUFS;
#else
                            err == EMFILE || err == ENFILE ||
                            err == ENOBUFS || err == ENOMEM;
#endif
                        bool pasajero = sinRecursos ||
#ifdef _WIN32
                            err == WSAEINTR || err == WSAECONNABORTED ||
                            err == WSAEWOULDBLOCK || err == WSAETIMEDOUT ||
                            err == WSAECONNRESET;
#else
                            err == EINTR || err == ECONNABORTED ||
                            err == EAGAIN || err == EWOULDBLOCK;
#endif
                        if (pasajero)
                        {
                            if (sinRecursos && !avisoAccept)
                            {
                                e->state.log("M8AX - Servidor Web: Sin "
                                             "Recursos Para Accept, Espero "
                                             "Y Sigo");
                                avisoAccept = true;
                            }
                            espera(sinRecursos ? 500 : 20);
                            continue;
                        }
                        if (++fallosAccept < 5)
                        {
                            espera(100 * fallosAccept);
                            continue;
                        }
                        e->state.log("M8AX - Servidor Web: Accept Fallando, "
                                     "Recreo El Socket Y Sigo");
                        break;
                    }
                    fallosAccept = 0;
                    avisoAccept = false;
                    esperaFallo = 250;
                    // Tope De Conexiones: Sin Esto, Abrir Conexiones Sin
                    // Parar Era Abrir Hilos Sin Parar.
                    try
                    {
                        bool lleno = false;
                        {
                            std::lock_guard<std::mutex> lk(e->clientesMu);
                            if (e->clientes.size() >= 16)
                                lleno = true;
                            else
                                e->clientes[intptr_t(cliente)] =
                                    std::thread::id{};
                        }
                        if (lleno)
                        {
                            closeSock(cliente);
                            continue;
                        }
                        std::thread([e, cliente]
                                    {
                                        try
                                        {
                                            {
                                                std::lock_guard<std::mutex> lk(
                                                    e->clientesMu);
                                                auto it = e->clientes.find(
                                                    intptr_t(cliente));
                                                if (it != e->clientes.end())
                                                    it->second =
                                                        std::this_thread::
                                                            get_id();
                                            }
                                            handle(e, intptr_t(cliente));
                                        }
                                        catch (...)
                                        {
                                            // Nada de la web tumba el minero.
                                            // Si handle no llego a cerrar, lo
                                            // cierro aqui; si ya cerro, no
                                            // esta registrado y no se repite.
                                            {
                                                std::lock_guard<std::mutex> lk(
                                                    e->clientesMu);
                                                if (e->clientes.erase(
                                                        intptr_t(cliente)))
                                                    closeSock(cliente);
                                            }
                                            e->clientesCv.notify_all();
                                        }
                                    })
                            .detach();
                    }
                    catch (...)
                    {
                        {
                            std::lock_guard<std::mutex> lk(e->clientesMu);
                            e->clientes.erase(intptr_t(cliente));
                            closeSock(cliente);
                        }
                        e->clientesCv.notify_all();
                        espera(100);
                    }
                }
                cierreListener.cierra(); // Una sola vez, y lo cierro yo
                if (sigue())
                {
                    espera(esperaFallo);
                    esperaFallo = std::min(esperaFallo * 2, 30000);
                }
            }
            catch (...)
            {
                if (sigue())
                {
                    if (!avisoFallo)
                    {
                        e->state.log("M8AX - Servidor Web: Fallo Interno, "
                                     "Lo Reintento");
                        avisoFallo = true;
                    }
                    espera(esperaFallo);
                    esperaFallo = std::min(esperaFallo * 2, 30000);
                }
            }
        }
    }

    void WebServer::handle(std::shared_ptr<Estado> e, intptr_t raw)
    {
        sock_t s = sock_t(raw);
        // Cierro mi socket una sola vez, salga por donde salga, y me
        // quito del registro para que stop() sepa que ya acabe.
        struct Cierre
        {
            std::shared_ptr<Estado> e;
            sock_t s;
            ~Cierre()
            {
                {
                    std::lock_guard<std::mutex> lk(e->clientesMu);
                    e->clientes.erase(intptr_t(s));
                    closeSock(s);
                }
                e->clientesCv.notify_all();
            }
        } cierre{e, s};
        Config &cfg = e->cfg;
        MinerStats &stats = e->stats;
        MarketData &data = e->data;
        AppState &state = e->state;
        SdCard &sd = e->sd;
        int threads = e->threads;
        // Plazo total, no solo por trozo: un cliente a gotas no me
        // deja el hilo cogido para siempre. Cabecera 60 s, todo 300 s.
        auto inicio = std::chrono::steady_clock::now();
        auto limite = inicio + std::chrono::seconds(300);
        auto limiteCabecera = inicio + std::chrono::seconds(60);
        auto ajustaTimeout =
            [&](std::chrono::steady_clock::time_point hasta)
        {
            auto queda = std::chrono::duration_cast<std::chrono::milliseconds>(
                             hasta - std::chrono::steady_clock::now())
                             .count();
            if (queda <= 0)
                return false;
            long ms = long(std::min<long long>(60000, std::max<long long>(1, queda)));
#ifdef _WIN32
            DWORD timeoutMs = DWORD(ms);
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeoutMs,
                       sizeof timeoutMs);
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeoutMs,
                       sizeof timeoutMs);
#else
            timeval tv{ms / 1000, (ms % 1000) * 1000};
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
            return true;
        };
        auto enviaTodo = [&](const char *datos, size_t tam)
        {
            size_t enviado = 0;
            while (enviado < tam)
            {
                if (!ajustaTimeout(limite))
                    return false;
                int trozo = int(std::min<size_t>(tam - enviado, 65536));
                int n = int(::send(s, datos + enviado, trozo, MSG_NOSIGNAL));
                if (n < 0 &&
#ifdef _WIN32
                    errorSocket() == WSAEINTR
#else
                    errorSocket() == EINTR
#endif
                )
                    continue;
                if (n <= 0)
                    return false;
                enviado += size_t(n);
            }
            return true;
        };
        auto recibe = [&](char *datos, size_t tam,
                          std::chrono::steady_clock::time_point hasta)
        {
            while (true)
            {
                if (!ajustaTimeout(hasta))
                    return -1;
                int n = int(recv(s, datos, int(tam), 0));
                if (n < 0 &&
#ifdef _WIN32
                    errorSocket() == WSAEINTR
#else
                    errorSocket() == EINTR
#endif
                )
                    continue;
                return n;
            }
        };
        // Reserva de memoria entre todos los clientes: 16 subidas de
        // 50 MB a la vez me dejaban el movil sin RAM.
        struct Reserva
        {
            std::shared_ptr<Estado> e;
            int64_t n;
            bool ok;
            Reserva(std::shared_ptr<Estado> estado, int64_t bytes)
                : e(estado), n(bytes), ok(true)
            {
                if (n > 0 &&
                    e->memoriaReservada.fetch_add(n) + n >
                        int64_t(112) * 1024 * 1024)
                {
                    e->memoriaReservada -= n;
                    ok = false;
                }
            }
            ~Reserva()
            {
                if (ok && n > 0)
                    e->memoriaReservada -= n;
            }
        };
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
            enviaTodo(h, std::strlen(h));
            enviaTodo(data.data(), data.size());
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
            int n = recibe(buf,
                           std::min(sizeof buf, size_t(64) * 1024 - req.size()),
                           limiteCabecera);
            if (n <= 0)
                break;
            req.append(buf, size_t(n));
            headerEnd = req.find("\r\n\r\n");
            if (headerEnd != std::string::npos)
                break;
        }
        if (headerEnd == std::string::npos)
            return;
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
        if (!webHostValido(host, cfg.webPort))
            return text(403, "Host No Valido");
        std::string origen = cabecera(head, "Origin");
        if (origen.empty())
            origen = cabecera(head, "Referer");
        if (!origen.empty() && !webOrigenValido(origen, host, cfg.webPort))
            return text(403, "Origen No Valido");
        if (method == "POST" && origen.empty())
            return text(403, "Origen No Valido");
        // Clave Opcional De config.ini, Nunca Una Fija Del Firmware.
        // Se Mira Antes De Leer El Cuerpo, No Despues De 50 MB.
        if (!cfg.webPassword.empty())
        {
            std::string auth;
            size_t ap = buscaCabecera(head, "Authorization: Basic ");
            if (ap != std::string::npos)
            {
                size_t e = head.find("\r\n", ap);
                auth = base64Decode(head.substr(ap + 21, e - ap - 21));
            }
            std::string want = cfg.webUser + ":" + cfg.webPassword;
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
        // Cuento el cuerpo y su copia al procesarlo, que es lo que
        // de verdad ocupa una subida en memoria.
        Reserva reserva(e, contentLength * 2);
        if (!reserva.ok)
            return text(503, "Servidor Web Ocupado, Intentalo Otra Vez");
        if (buscaCabecera(head, "Expect:") != std::string::npos &&
            buscaCabecera(head, "100-continue") != std::string::npos)
        {
            const char *ok = "HTTP/1.1 100 Continue\r\n\r\n";
            enviaTodo(ok, std::strlen(ok));
        }
        std::string body = req.substr(headerEnd + 4);
        if (int64_t(body.size()) > contentLength)
            body.resize(size_t(contentLength));
        while (int64_t(body.size()) < contentLength)
        {
            int n = recibe(buf,
                           std::min(sizeof buf,
                                    size_t(contentLength - int64_t(body.size()))),
                           limite);
            if (n <= 0)
                break;
            body.append(buf, size_t(n));
        }
        // Cuerpo a medias no se procesa: ni un POST cortado me cambia
        // una pantalla ni una subida cortada me guarda medio fichero.
        if (int64_t(body.size()) < contentLength)
            return text(400, "Peticion No Valida");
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
                std::lock_guard<std::mutex> lk(data.mutex);
                btc = data.btcUsd;
                temp = data.temperature;
                city = data.city;
                height = data.blockHeight;
            }
            std::string workerName, engineName;
            {
                std::lock_guard<std::mutex> lk(stats.textMutex);
                workerName = stats.workerName;
                engineName = stats.engineName;
            }
            static const char *NOCHE_TXT[3] = {"Noche: Off (Normal)",
                                               "Noche: Atenuada Al 25%",
                                               "Noche: Pantalla Apagada"};
            static const char *HORARIO_TXT[4] = {"", "Minar Todo El Tiempo",
                                                 "Minar Por El Día De 8h A 20h",
                                                 "Minar De 20h A 8h Por La Noche"};
            int horario = state.horario.load();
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
                     formatHashrate(stats.hashrate.load()).c_str(),
                     htmlEsc(cfg.pool).c_str(), cfg.port,
                     htmlEsc(workerName).c_str(),
                     stats.authorized.load()  ? "Autorizado"
                     : stats.connected.load() ? "Conectado, Sin Autorizar"
                                               : "Sin Conexion",
                     (unsigned long long)stats.shares32bit.load(),
                     (unsigned long long)stats.sharesSent.load(),
                     (unsigned long long)stats.sharesAccepted.load(),
                     (unsigned long long)stats.sharesRejected.load(),
                     stats.bestDifficulty.load(), stats.poolDifficulty.load(),
                     stats.suggestedDifficulty.load(),
                     (unsigned long long)stats.templates.load(),
                     state.autoMode.load() ? "On" : "Off",
                     state.screen.load() + 1,
                     state.screenOn.load() ? "On" : "Off",
                     state.ledsOff.load() ? "Off" : "On",
                     state.brightness.load(), threads,
                     htmlEsc(engineName).c_str(),
                     NOCHE_TXT[state.nightMode.load() % 3], horario,
                     HORARIO_TXT[horario], btc,
                     (long long)height, htmlEsc(city).c_str(), temp);
            return std::string(b);
        };
        if (path == "/estado")
            return send(200, "text/html; charset=utf-8", estadoHtml());
        if (path == "/h")
            return text(200, formatHashrate(stats.hashrate.load()));
        if (path == "/e")
        {
            char r[32];
            snprintf(r, sizeof r, "%d,%d,%d,%d,%d", state.screenOn.load() ? 1 : 0,
                     nowEpoch() < state.blinkUntilEpoch.load() ? 1 : 0,
                     state.ledsOff.load() ? 0 : 1, state.screen.load(),
                     state.autoMode.load() ? 1 : 0);
            return text(200, r);
        }
        if (path == "/s" && method == "POST")
        {
            if (!hasParam(params, "n"))
                return text(400, "Pantalla No Valida");
            int n = std::atoi(param(params, "n").c_str());
            if (n < 0 || n >= SCREEN_COUNT)
                return text(400, "Pantalla No Valida");
            state.screen = n;
            state.log("M8AX - Pantalla Web: " + std::string(screenName(n)));
            return text(200, "OK");
        }
        if (path == "/a" && method == "POST")
        {
            bool v = hasParam(params, "v") ? std::atoi(param(params, "v").c_str()) != 0
                                           : !state.autoMode.load();
            state.autoMode = v;
            state.avisaModoAuto(v);
            state.log(std::string("M8AX - Web: Modo Auto ") + (v ? "On" : "Off"));
            return text(200, v ? "Modo Auto: On" : "Modo Auto: Off");
        }
        if (path == "/t" && method == "POST")
        {
            int v = std::atoi(param(params, "v").c_str());
            if (v < 5 || v > 1440)
                return text(400, "Tiempo No Valido (5 a 1440)");
            if (v != state.telegramMinutes.load())
            {
                state.telegramMinutes = v;
                state.telegramIntervalChanged = true;
                // Se Guarda En config.ini, Que En El PC Hace De NVS Del Firmware
                bool guardado;
                {
                    std::lock_guard<std::mutex> lk(e->configMu);
                    guardado = guardaMinutosTelegram(cfg.path, v);
                }
                if (!guardado)
                    state.log("M8AX - Web: No Pude Guardar Telegram En "
                              "config.ini");
            }
            state.log("M8AX - Web: Telegram/SdCard Cada " + std::to_string(v) + " Minutos");
            return text(200, "Telegram/SdCard Cada " + telegramMinutesText(v));
        }
        if (path == "/horario" && method == "POST")
        {
            int v = std::atoi(param(params, "v").c_str());
            if (v < 1 || v > 3)
                return text(400, "Horario No Valido");
            state.horario = v;
            // Se Graba En config.ini Igual Que Desde El Menu, Que Si
            // Reinicia Siga Como Lo Dejo.
            {
                std::lock_guard<std::mutex> lk(e->configMu);
                guardaHorarioEnConfig(cfg.path, v);
            }
            static const char *HORARIO[4] = {"", "Minar Todo El Tiempo",
                                             "Minar Por El Día De 8h A 20h",
                                             "Minar De 20h A 8h Por La Noche"};
            state.log(std::string("M8AX - Web: Horario ") + HORARIO[v]);
            return text(200, std::string("Horario: ") + HORARIO[v]);
        }
        if (path == "/l" && method == "POST")
        {
            state.screenOn = !state.screenOn.load();
            state.log(std::string("M8AX - Web: Pantalla ") +
                       (state.screenOn.load() ? "On" : "Off"));
            return text(200, state.screenOn.load() ? "Pantalla: On" : "Pantalla: Off");
        }
        if (path == "/p" && method == "POST")
        {
            bool on = nowEpoch() < state.blinkUntilEpoch.load();
            state.blinkUntilEpoch = on ? 0 : nowEpoch() + 60;
            state.log(std::string("M8AX - Web: Parpadeo ") + (on ? "Off" : "60 S"));
            return text(200, on ? "Parpadeo: Off" : "Parpadeo: 60 S");
        }
        if (path == "/led" && method == "POST")
        {
            state.ledsOff = !state.ledsOff.load();
            state.log(std::string("M8AX - Web: LEDs ") +
                       (state.ledsOff.load() ? "Off" : "On"));
            return text(200, state.ledsOff.load() ? "LEDs: Off" : "LEDs: On");
        }
        if (path == "/n" && method == "POST")
        {
            // 0 Normal, 1 Al 25%, 2 Apagada Y Vuelta A 0. Lo Aplica Main.
            state.nightMode = (state.nightMode.load() + 1) % 3;
            static const char *NOCHE[3] = {"Noche: Off (Normal)",
                                           "Noche: Atenuada Al 25%",
                                           "Noche: Pantalla Apagada"};
            state.log(std::string("M8AX - Web: ") + NOCHE[state.nightMode.load()]);
            return text(200, NOCHE[state.nightMode.load()]);
        }
        if (path == "/b" && method == "POST")
        {
            if (!hasParam(params, "v"))
                return text(400, "Falta El Valor");
            int old = state.brightness.load();
            state.brightness = std::clamp(std::atoi(param(params, "v").c_str()), 10, 255);
            if (std::abs(state.brightness.load() - old) >= 16)
                state.log("M8AX - Web: Brillo " +
                           std::to_string(state.brightness.load()));
            return text(200, "Brillo: " + std::to_string(state.brightness.load()));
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
            std::lock_guard<std::mutex> lk(state.msgMutex);
            state.msgPixels.assign(need, 0);
            for (size_t i = 0; i < need; i++)
            {
                char c = hex[i];
                state.msgPixels[i] = uint8_t(c >= '0' && c <= '9'   ? c - '0'
                                              : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                                     : c - 'A' + 10);
            }
            std::string f = param(params, "f");
            if (f.size() == 6)
                state.msgBackground = uint32_t(std::strtoul(f.c_str(), nullptr, 16));
            if (state.screen.load() != 49)
            {
                state.msgPrevScreen = state.screen.load();
                state.msgPrevAuto = state.autoMode.load();
            }
            state.msgHay = true;
            state.autoMode = false;
            state.screen = 49; // Mensaje, Tras El Gracias
            state.log("M8AX - Mensaje Dibujado Recibido Desde La Web");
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
            std::lock_guard<std::mutex> lk(state.consoleMutex);
            uint64_t total = state.consolePos;
            uint64_t base = total - state.consoleLog.size();
            std::string out;
            if (desde < total)
                out = state.consoleLog.substr(size_t(std::max<uint64_t>(desde, base) - base));
            return send(200, "text/plain; charset=utf-8", out,
                        "X-Pos: " + std::to_string(total) + "\r\n");
        }
        if (path == "/f")
        {
            std::string rel = param(params, "p");
            // Miro el tamano antes de cargarlo entero en memoria, que
            // un log gigante me tumbaba la web y de paso el minero.
            std::error_code ec;
            std::string resuelta = sd.resolve(rel);
            uint64_t tam = resuelta.empty()
                               ? 0
                               : std::filesystem::file_size(
                                     std::filesystem::u8path(resuelta), ec);
            if (ec || resuelta.empty() ||
                !std::filesystem::is_regular_file(
                    std::filesystem::u8path(resuelta), ec))
                return text(404, "No Existe");
            if (tam > uint64_t(50) * 1024 * 1024)
                return text(413, "Fichero Demasiado Grande ( Max 50 MB )");
            Reserva reservaFichero(e, int64_t(tam));
            if (!reservaFichero.ok)
                return text(503, "Servidor Web Ocupado, Intentalo Otra Vez");
            std::string data;
            if (!sd.readFile(rel, data))
                return text(404, "No Existe");
            if (data.size() > size_t(50) * 1024 * 1024)
                return text(413, "Fichero Demasiado Grande ( Max 50 MB )");
            std::string name = rel.substr(rel.find_last_of("/\\") + 1);
            if (hasParam(params, "dl"))
                return send(200, "application/octet-stream", data,
                            contentDisposition(name));
            return send(200, "text/plain; charset=utf-8", data);
        }
        if (path == "/x" && method == "POST")
        {
            std::string rel = param(params, "p");
            bool ok = sd.removePath(rel);
            state.log("M8AX - Web: Borrar De La SdCard " + rel + (ok ? " OK" : " Fallo"));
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
            if (!sd.writeFile(rel, data))
            {
                state.log("M8AX - Web: Subida A La SdCard Fallo " + rel);
                return text(500, "No Se Pudo Guardar En La SdCard: " + rel);
            }
            state.log("M8AX - Web: Subido A La SdCard " + rel + " (" +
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
                     i == state.screen.load() ? " selected" : "", i + 1, screenName(i));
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
             std::to_string(state.brightness.load()) +
             " oninput=\"pulsa('/b','v='+this.value)\"><br>Horario De Minar "
             "<select id=horarioSel onchange=\"pulsa('/horario','v='+this.value)\">";
        {
            static const char *HORARIO_OPC[4] = {"", "Minar Todo El Tiempo",
                                                 "Minar Por El Día De 8h A 20h",
                                                 "Minar De 20h A 8h Por La Noche"};
            for (int v = 1; v <= 3; v++)
            {
                snprintf(b, sizeof b, "<option value=%d%s>%s</option>", v,
                         v == state.horario.load() ? " selected" : "",
                         HORARIO_OPC[v]);
                h += b;
            }
        }
        h += "</select></div>";
        bool botOk = !cfg.telegramToken.empty() && !cfg.telegramChatId.empty();
        h += "<div class=m>Enviar A Telegram / SdCard Cada<br>";
        h += botOk ? "Telegram: Configurado" : "Telegram: No Configurado ( Solo SdCard )";
        h += "<br><select onchange=\"pulsa('/t','v='+this.value)\">";
        static const int TG_MINUTOS[] = {5, 10, 15, 30, 45, 60, 90, 120, 180, 240, 360, 480, 720, 1440};
        for (int m : TG_MINUTOS)
        {
            snprintf(b, sizeof b, "<option value=%d%s>%s</option>", m,
                     m == state.telegramMinutes.load() ? " selected" : "",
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
             htmlEsc(sdTexto(sd.espacioTexto())) + "<br>Carpeta: /" +
             htmlEsc(dir) + "<table>";
        if (!dir.empty())
        {
            std::string up = dir.substr(0, dir.find_last_of('/'));
            if (up == dir)
                up = "";
            h += "<tr><td><a href='/?d=" + urlEncode(up) + "'>..</a></td></tr>";
        }
        std::vector<SdCard::Entry> entries;
        if (sd.list(dir, entries))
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