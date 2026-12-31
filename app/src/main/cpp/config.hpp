// M8AX - Configuracion: config.ini En SdCard/M8AX-NerdMiner
#pragma once
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <vector>

namespace m8ax
{

    struct Config
    {
        std::string pool = "solobtc.nmminer.com";
        int port = 3333;
        // EJEMPLO: Cambia Esta Wallet Por La Tuya En config.ini Antes De Minar, Que Si No Minas Para Otro.
        std::string wallet = "bc1qEJEMPLO_CAMBIA_ESTA_WALLET_EN_CONFIG_INI";
        std::string worker = "M8AX-Android";
        std::string password = "x";
        // 0 = Automatico, Deja 1 Hilo Libre Para Poder Usar El Movil. -1 = Todos Los
        // Nucleos. Positivo = Ese Numero Exacto.
        int threads = 0;
        std::string engine = "auto"; // Motor SHA: auto/escalar/sse2/avx2/shani
        bool sound = false; // Yo en Android lo dejo sin pitidos; con sonido = 1 en config.ini suena
        bool autoScreen = false;
        // Mi Horario De Minar Al Arrancar: 1 = Todo El Tiempo, 2 = De
        // Dia De 8h A 20h, 3 = De Noche De 20h A 8h. Otro Numero = 1.
        int horario = 1;
        std::string telegramToken;
        std::string telegramChatId;
        int telegramMinutes = 120; // De 5 A 1440 ( 5 Min A 24 H ), Si Pones Otro Lo Ajusto
        int webPort = 8080;        // Servidor Web Local; 0 = Desactivado
        std::string webUser;       // Opcional; Vacio = Sin Clave, Solo Red Local
        std::string webPassword;   // Opcional; Yo No Pongo Ninguna Clave Fija
        // Mi Ciudad Sale Sola Por La IP, Como En Mi Firmware ( Ipify +
        // ip-Api + ipwho.is ). Esto Solo Esta Por Si Alguien Pone Las
        // Coordenadas A Mano En Su config.ini, Igual Que WX_LAT_FIJA=999
        // En Mi Firmware. Normalmente Ni Se Usa.
        double latFija = 999.0, lonFija = 999.0;
        std::string ciudadFija;
        bool lugarFijo() const
        {
            return latFija >= -90.0 && latFija <= 90.0 &&
                   lonFija >= -180.0 && lonFija <= 180.0;
        }
        std::string path;

        bool walletIsExample() const
        {
            return wallet.empty() || wallet.find("EJEMPLO") != std::string::npos;
        }
    };

    static inline std::string trimStr(std::string s)
    {
        auto notSpace = [](unsigned char c)
        { return !std::isspace(c); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
        s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
        return s;
    }

    static inline bool writeDefaultConfig(const std::string &path)
    {
        std::ofstream f(path);
        if (!f)
            return false;
        f << "; ============================================================\n"
          << ";  M8AX NerdMiner Android - Configuración\n"
          << ";  Pon Tu Wallet Aquí Abajo, Que Si Dejas La De Ejemplo\n"
          << ";  Minas Para Otro Y Eso No Tiene Ninguna Gracia.\n"
          << "; ============================================================\n"
          << "\n"
          << "[minero]\n"
          << "pool = solobtc.nmminer.com\n"
          << "puerto = 3333\n"
          << "wallet = bc1qEJEMPLO_CAMBIA_ESTA_WALLET_EN_CONFIG_INI\n"
          << "worker = M8AX-Android          ; Nombre Que Se Ve En La Pool ( Wallet.Worker )\n"
          << "password = x\n"
          << "threads = 0               ; 0 = Automático, Deja 1 Hilo Libre Para Poder Usar El Móvil, -1 = Todos Los Núcleos, Un Número Positivo = Ese Número Exacto De Hilos\n"
          << "motor = auto              ; Motor SHA-256: Auto/SHA2/NEON En ARM, SSE2/AVX2/SHA-NI En x86\n"
          << "sonido = 0                ; En Android Sin Pitidos\n"
          << "pantalla_automatica = 0   ; 1 = Modo Auto, Cambia Cada 60 Segundos\n"
          << "horario = 1               ; 1 = Minar Todo El Tiempo, 2 = Minar Por El Día De 8h A 20h, 3 = Minar De 20h A 8h Por La Noche\n"
          << "\n"
          << "[telegram]\n"
          << "; Opcional: Crea Un Bot Con @BotFather Y Pon Aquí Token Y Chat Id.\n"
          << "token =\n"
          << "chat_id =\n"
          << "cada_minutos = 120        ; De 5 A 1440 ( 5 Min A 24 H ); Si Pones Otro Número, Lo Ajusto\n"
          << "\n"
          << "[web]\n"
          << "; Servidor Web Local Como El Del Firmware: http://IP-DEL-MOVIL:Puerto\n"
          << "puerto_web = 8080         ; 0 = Desactivado\n"
          << "usuario_web =             ; Opcional; Vacío = Sin Clave, Solo Red Local\n"
          << "clave_web =\n";
        return true;
    }

    static inline Config loadConfig(const std::string &path)
    {
        Config c;
        c.path = path;
        std::ifstream f(path);
        if (!f)
        {
            // Solo creo el de ejemplo si no hay fichero. Si el tuyo
            // existe y no lo puedo leer, no te lo piso con el mio.
            struct stat st {};
            if (::stat(path.c_str(), &st) != 0 && errno == ENOENT)
                writeDefaultConfig(path);
            return c;
        }
        std::string line;
        while (std::getline(f, line))
        {
            // BOM UTF-8 Al Principio ( Bloc De Notas De Windows ) Y CR Al Final: Sin Quitarlos La Primera
            // Clave No Casaba Y Se Quedaba El Valor Por Defecto
            if (line.size() >= 3 && (unsigned char)line[0] == 0xEF &&
                (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
                line = line.substr(3);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            size_t hashPos = line.find_first_of(";#");
            // Ojo: Un ';' Dentro De Una URL O Un Token No Es Comentario. Solo Si Va Tras Un Espacio.
            if (hashPos != std::string::npos && hashPos > 0 &&
                (line[hashPos - 1] == ' ' || line[hashPos - 1] == '\t'))
                line = line.substr(0, hashPos);
            size_t eq = line.find('=');
            if (eq == std::string::npos)
                continue;
            std::string key = trimStr(line.substr(0, eq));
            std::string val = trimStr(line.substr(eq + 1));
            std::transform(key.begin(), key.end(), key.begin(),
                           [](unsigned char ch)
                           { return char(std::tolower(ch)); });
            if (key == "pool")
                c.pool = val;
            else if (key == "puerto" || key == "port")
                c.port = std::atoi(val.c_str());
            else if (key == "wallet")
                c.wallet = val;
            else if (key == "worker")
                c.worker = val;
            else if (key == "password")
                c.password = val;
            else if (key == "threads" || key == "hilos")
                c.threads = std::atoi(val.c_str());
            else if (key == "motor" || key == "engine")
                c.engine = val;
            else if (key == "sonido" || key == "sound")
                c.sound = std::atoi(val.c_str()) != 0;
            else if (key == "pantalla_automatica")
                c.autoScreen = std::atoi(val.c_str()) != 0;
            else if (key == "horario")
            {
                int h = std::atoi(val.c_str());
                c.horario = (h == 2 || h == 3) ? h : 1;
            }
            else if (key == "token")
                c.telegramToken = val;
            else if (key == "chat_id")
                c.telegramChatId = val;
            else if (key == "cada_minutos")
                c.telegramMinutes = std::clamp(std::atoi(val.c_str()), 5, 1440);
            else if (key == "puerto_web" || key == "web_port" ||
                     key == "puerto web" || key == "webport")
                c.webPort = std::atoi(val.c_str());
            else if (key == "usuario_web")
                c.webUser = val;
            else if (key == "clave_web")
                c.webPassword = val;
            else if ((key == "latitud" || key == "lat") && !val.empty())
            {
                std::string v = val; // Coma Decimal De Aqui: 42,36 Vale
                std::replace(v.begin(), v.end(), ',', '.');
                c.latFija = std::atof(v.c_str());
            }
            else if ((key == "longitud" || key == "lon") && !val.empty())
            {
                std::string v = val;
                std::replace(v.begin(), v.end(), ',', '.');
                c.lonFija = std::atof(v.c_str());
            }
            else if (key == "ciudad")
                c.ciudadFija = val;
        }
        if (trimStr(c.worker).empty())
            c.worker = "M8AX-Android";
        if (c.port <= 0 || c.port > 65535)
            c.port = 3333;
        if (c.webPort < 0 || c.webPort > 65535)
            c.webPort = 8080;
        c.telegramMinutes = std::clamp(c.telegramMinutes, 5, 1440);
        return c;
    }

    // Grabo Mi Horario En El config.ini Cuando Lo Elijo En El Menu,
    // Para Que Al Reiniciar Siga Igual. Solo Toco La Linea De
    // horario: Ni La Wallet, Ni Los Comentarios, Ni El Orden De
    // Nada. Si La Linea No Existe La Añado Debajo De [minero], Y
    // Si El Fichero No Existe O No Se Puede Escribir, No Pasa Nada:
    // El Horario Vale Para Esa Sesion Y Ya Esta, Sin Errores En
    // Pantalla Que No Vienen A Cuento.
    static inline bool guardaHorarioEnConfig(const std::string &path, int horario)
    {
        if (path.empty() || horario < 1 || horario > 3)
            return false;
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        std::ostringstream ss;
        ss << in.rdbuf();
        in.close();
        std::string todo = ss.str();

        // Parto El Fichero En Lineas Y Guardo El Final De Cada Una Como
        // Estaba. Si Tu config.ini Va Con CRLF Sigue Con CRLF Y Si Va Con
        // LF Sigue Con LF, Que Si Te Lo Cambio Luego Se Te Jode El Fichero.
        std::vector<std::string> lineas;
        for (size_t i = 0; i < todo.size();)
        {
            size_t fin = todo.find('\n', i);
            if (fin == std::string::npos)
            {
                lineas.push_back(todo.substr(i));
                break;
            }
            lineas.push_back(todo.substr(i, fin - i + 1));
            i = fin + 1;
        }

        auto enMinusculas = [](std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char ch)
                           { return char(std::tolower(ch)); });
            return s;
        };

        bool hecho = false;
        int lineaMinero = -1;
        for (size_t li = 0; li < lineas.size() && !hecho; li++)
        {
            std::string sinFinal = lineas[li];
            while (!sinFinal.empty() &&
                   (sinFinal.back() == '\n' || sinFinal.back() == '\r'))
                sinFinal.pop_back();
            std::string limpia = trimStr(sinFinal);
            if (enMinusculas(limpia) == "[minero]")
            {
                lineaMinero = int(li);
                continue;
            }
            size_t eq = sinFinal.find('=');
            if (eq == std::string::npos)
                continue;
            if (enMinusculas(trimStr(sinFinal.substr(0, eq))) != "horario")
                continue;
            // Cambio Solo El Numero De Despues Del Igual Y Dejo El
            // Resto De La Linea Como Estaba, Comentario Incluido.
            size_t p = eq + 1;
            while (p < sinFinal.size() &&
                   (sinFinal[p] == ' ' || sinFinal[p] == '\t'))
                p++;
            size_t q = p;
            if (q < sinFinal.size() && (sinFinal[q] == '-' || sinFinal[q] == '+'))
                q++;
            while (q < sinFinal.size() &&
                   std::isdigit((unsigned char)sinFinal[q]))
                q++;
            std::string nueva = sinFinal.substr(0, p) +
                                std::to_string(horario) + sinFinal.substr(q);
            std::string final = lineas[li].size() > sinFinal.size()
                                    ? lineas[li].substr(sinFinal.size())
                                    : "\n";
            lineas[li] = nueva + final;
            hecho = true;
        }
        if (!hecho)
        {
            std::string nueva = "horario = " + std::to_string(horario) +
                                "          ; 1 = Minar Todo El Tiempo, 2 = Minar Por El Día De 8h A 20h, 3 = Minar De 20h A 8h Por La Noche\n";
            if (lineaMinero >= 0)
                lineas.insert(lineas.begin() + lineaMinero + 1, nueva);
            else
                lineas.push_back(nueva);
        }

        // Escribo al lado y renombro encima: si se va la luz a
        // medias, tu config.ini sigue entero y no a medio escribir.
        std::string tmp = path + ".tmp";
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        for (const std::string &l : lineas)
            out << l;
        out.flush();
        if (!out)
        {
            out.close();
            std::remove(tmp.c_str());
            return false;
        }
        out.close();
        if (std::rename(tmp.c_str(), path.c_str()) == 0)
            return true;
        // En Windows no me deja renombrar encima de uno que existe.
        std::remove(path.c_str());
        return std::rename(tmp.c_str(), path.c_str()) == 0;
    }
}