// M8AX - Minero PC: Stratum V1 Y Los Hilos Que Muelen SHA-256
#include "miner.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <cctype>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include <sys/select.h>
#include <fcntl.h>
#include <cerrno>
#endif
#if defined(__ANDROID__)
#include <sched.h>
#include <pthread.h>
#include <sys/resource.h>
#endif

namespace m8ax
{

    int64_t nowEpoch()
    {
        return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
    }

    static int64_t steadyMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }

    std::vector<std::string> formatHashrateVariants(double hs)
    {
        struct Unit
        {
            double scale;
            const char *name;
        };
        static const Unit units[] = {{1e12, "TH/s"}, {1e9, "GH/s"}, {1e6, "MH/s"}, {1e3, "KH/s"}, {1.0, "H/s"}};
        const Unit *unit = &units[4];
        for (const auto &u : units)
        {
            if (hs >= u.scale)
            {
                unit = &u;
                break;
            }
        }
        double value = hs / unit->scale;
        // Si Al Redondear A 2 Decimales Saldria 1000.00, Mejor Subir De Unidad.
        if (value >= 999.995 && unit != &units[0])
        {
            unit--;
            value = hs / unit->scale;
        }
        std::vector<std::string> out;
        char buf[64];
        for (int decimals : {2, 1, 0})
        {
            snprintf(buf, sizeof buf, "%.*f %s", decimals, value, unit->name);
            std::string candidate = buf;
            if (out.empty() || out.back() != candidate)
                out.push_back(candidate);
        }
        return out;
    }

    std::string formatHashrate(double hs)
    {
        return formatHashrateVariants(hs).front();
    }

    static int hexVal(char c)
    {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    }
    static std::vector<uint8_t> hexToBytes(const std::string &hex)
    {
        std::vector<uint8_t> out;
        for (size_t i = 0; i + 1 < hex.size(); i += 2)
        {
            int hi = hexVal(hex[i]), lo = hexVal(hex[i + 1]);
            if (hi < 0 || lo < 0)
                break;
            out.push_back(uint8_t((hi << 4) | lo));
        }
        return out;
    }
    static std::string bytesToHex(const uint8_t *data, size_t len)
    {
        static const char *d = "0123456789abcdef";
        std::string s;
        s.reserve(len * 2);
        for (size_t i = 0; i < len; i++)
        {
            s += d[data[i] >> 4];
            s += d[data[i] & 15];
        }
        return s;
    }
    static uint32_t hexToU32(const std::string &hex)
    {
        uint32_t v = 0;
        for (char c : hex)
        {
            int h = hexVal(c);
            if (h < 0)
                break;
            v = (v << 4) | uint32_t(h);
        }
        return v;
    }
    static std::string jsonEscape(const std::string &s)
    {
        std::string o;
        for (char c : s)
        {
            if (c == '"' || c == '\\')
                o += '\\';
            o += c;
        }
        return o;
    }

    // Es Una Notificacion Con Ese Metodo, Si O No? Buscar El Nombre A Secas No Vale: La Respuesta Al
    // Subscribe Trae "mining.set_difficulty" Y "mining.notify" Dentro De Result, Y Se Tragaria Como
    // Notificacion. Entonces Extranonce1 Nunca Se Guardaba Y Los Shares Salian Invalidos.
    static bool isMethod(const std::string &line, const char *method)
    {
        size_t p = line.find("\"method\"");
        if (p == std::string::npos)
            return false;
        size_t q = line.find(method, p);
        if (q == std::string::npos)
            return false;
        // Entre "Method" Y El Nombre Solo Puede Haber Dos Puntos, Espacios Y La Comilla.
        for (size_t i = p + 8; i < q; i++)
            if (line[i] != ':' && line[i] != ' ' && line[i] != '"')
                return false;
        return true;
    }

    // Mi JSON Minimo, Solo Lo Que Necesito Para Stratum: Cadenas, Numeros,
    // true/false/null, Arrays Y Objetos Dentro De Objetos. El Objeto De
    // Arriba De Cada Linea Puede Venir En El Orden Que Quiera La Pool.
    struct JsonVal
    {
        enum Type
        {
            Str,
            Num,
            Bool,
            Null,
            Arr,
            Obj
        } type = Null;
        std::string str;
        double num = 0;
        bool boolean = false;
        std::vector<JsonVal> arr;
        std::vector<std::pair<std::string, JsonVal>> obj;
        const JsonVal *find(const char *key) const
        {
            if (type != Obj)
                return nullptr;
            for (const auto &kv : obj)
                if (kv.first == key)
                    return &kv.second;
            return nullptr;
        }
    };
    struct JsonParser
    {
        const std::string &s;
        size_t i = 0;
        explicit JsonParser(const std::string &str) : s(str) {}
        void ws()
        {
            while (i < s.size() && (s[i] == ' ' || s[i] == '\t' ||
                                    s[i] == '\r' || s[i] == '\n'))
                i++;
        }
        bool parseString(std::string &out)
        {
            if (i >= s.size() || s[i] != '"')
                return false;
            i++;
            out.clear();
            while (i < s.size() && s[i] != '"')
            {
                if (s[i] == '\\' && i + 1 < s.size())
                {
                    i++;
                    switch (s[i])
                    {
                    case 'n':
                        out += '\n';
                        break;
                    case 't':
                        out += '\t';
                        break;
                    case 'r':
                        out += '\r';
                        break;
                    case 'u': // \uXXXX: En Stratum No Aparece, Se Deja '?'
                        out += '?';
                        if (i + 4 < s.size())
                            i += 4;
                        break;
                    default:
                        out += s[i];
                        break;
                    }
                    i++;
                }
                else
                {
                    out += s[i++];
                }
            }
            if (i >= s.size())
                return false;
            i++;
            return true;
        }
        bool parseValue(JsonVal &v, int depth = 0)
        {
            if (depth > 32)
                return false; // Pool Rota U Hostil: Que No Reviente La Pila
            ws();
            if (i >= s.size())
                return false;
            if (s[i] == '"')
            {
                v.type = JsonVal::Str;
                return parseString(v.str);
            }
            if (s[i] == '[')
            {
                v.type = JsonVal::Arr;
                i++;
                ws();
                if (i < s.size() && s[i] == ']')
                {
                    i++;
                    return true;
                }
                while (true)
                {
                    JsonVal el;
                    if (!parseValue(el, depth + 1))
                        return false;
                    v.arr.push_back(std::move(el));
                    ws();
                    if (i < s.size() && s[i] == ',')
                    {
                        i++;
                        continue;
                    }
                    if (i < s.size() && s[i] == ']')
                    {
                        i++;
                        return true;
                    }
                    return false;
                }
            }
            if (s[i] == '{')
            {
                v.type = JsonVal::Obj;
                i++;
                ws();
                if (i < s.size() && s[i] == '}')
                {
                    i++;
                    return true;
                }
                while (true)
                {
                    ws();
                    std::string key;
                    if (!parseString(key))
                        return false;
                    ws();
                    if (i >= s.size() || s[i] != ':')
                        return false;
                    i++;
                    JsonVal val;
                    if (!parseValue(val, depth + 1))
                        return false;
                    v.obj.push_back({key, std::move(val)});
                    ws();
                    if (i < s.size() && s[i] == ',')
                    {
                        i++;
                        continue;
                    }
                    if (i < s.size() && s[i] == '}')
                    {
                        i++;
                        return true;
                    }
                    return false;
                }
            }
            if (s.compare(i, 4, "true") == 0)
            {
                i += 4;
                v.type = JsonVal::Bool;
                v.boolean = true;
                return true;
            }
            if (s.compare(i, 5, "false") == 0)
            {
                i += 5;
                v.type = JsonVal::Bool;
                v.boolean = false;
                return true;
            }
            if (s.compare(i, 4, "null") == 0)
            {
                i += 4;
                v.type = JsonVal::Null;
                return true;
            }
            char *end = nullptr;
            v.num = std::strtod(s.c_str() + i, &end);
            if (end == s.c_str() + i)
                return false;
            i = size_t(end - s.c_str());
            v.type = JsonVal::Num;
            return true;
        }
    };
    static bool parseTopJson(const std::string &line, JsonVal &out)
    {
        JsonParser parser(line);
        if (!parser.parseValue(out))
            return false;
        parser.ws();
        return parser.i >= line.size();
    }
    // Busco El Params En La Linea Y Lo Leo Como JSON De Verdad.
    static bool parseParams(const std::string &line, JsonVal &out)
    {
        JsonVal top;
        if (parseTopJson(line, top))
        {
            const JsonVal *params = top.find("params");
            if (!params)
                return false;
            out = *params;
            return true;
        }
        // Si La Linea No Se Deja Leer Entera, Busco "Params" A Secas Y Ya.
        size_t p = line.find("\"params\"");
        if (p == std::string::npos)
            return false;
        p = line.find(':', p + 8);
        if (p == std::string::npos)
            return false;
        JsonParser parser(line);
        parser.i = p + 1;
        return parser.parseValue(out);
    }
    static bool jsonValToInt(const JsonVal &v, long long &out)
    {
        if (v.type == JsonVal::Num)
        {
            if (v.num != double((long long)v.num))
                return false;
            out = (long long)v.num;
            return true;
        }
        if (v.type == JsonVal::Str)
        {
            const char *begin = v.str.c_str();
            char *end = nullptr;
            long long parsed = std::strtoll(begin, &end, 10);
            if (end == begin)
                return false;
            while (*end == ' ' || *end == '\t')
                end++;
            if (*end != '\0')
                return false;
            out = parsed;
            return true;
        }
        return false;
    }
    // El Error Que Manda La Pool, En Corto, Para El Log. Si No Hay Error,
    // Cadena Vacia Y Ya Esta.
    static std::string describePoolError(const JsonVal *err)
    {
        if (!err)
            return "";
        switch (err->type)
        {
        case JsonVal::Null:
            return "";
        case JsonVal::Bool:
            return err->boolean ? "error=true" : "";
        case JsonVal::Num:
            return err->num == 0 ? ""
                                 : "error=" + std::to_string((long long)err->num);
        case JsonVal::Str:
            return err->str.empty() ? "" : "error=\"" + err->str + "\"";
        case JsonVal::Arr:
        {
            // Formato Clasico: [Codigo, "Mensaje", Datos]
            std::string msg;
            for (const auto &el : err->arr)
            {
                if (el.type == JsonVal::Str && !el.str.empty())
                {
                    msg = el.str;
                    break;
                }
            }
            long long code = 0;
            bool hasCode = !err->arr.empty() && jsonValToInt(err->arr[0], code);
            if ((!hasCode || code == 0) && msg.empty())
                return "";
            return "error=[" + (hasCode ? std::to_string(code) : std::string("?")) +
                   (msg.empty() ? "" : ", \"" + msg + "\"") + "]";
        }
        case JsonVal::Obj:
        {
            const JsonVal *m = err->find("message");
            if (m && m->type == JsonVal::Str && !m->str.empty())
                return "error=\"" + m->str + "\"";
            return err->obj.empty() ? "" : "error={objeto}";
        }
        }
        return "";
    }

    bool esRechazoDificultadBaja(const std::string &line)
    {
        JsonVal top;
        std::string texto = line;
        if (parseTopJson(line, top))
        {
            const JsonVal *err = top.find("error");
            if (err && err->type == JsonVal::Arr && !err->arr.empty())
            {
                long long code = 0;
                if (jsonValToInt(err->arr[0], code) && code == 23)
                    return true;
            }
            if (err && err->type == JsonVal::Obj)
            {
                const JsonVal *c = err->find("code");
                long long code = 0;
                if (c && jsonValToInt(*c, code) && code == 23)
                    return true;
            }
            texto = describePoolError(err);
        }
        std::string low = texto;
        for (char &ch : low)
            ch = char(std::tolower((unsigned char)ch));
        return low.find("low difficulty") != std::string::npos ||
               low.find("difficulty too low") != std::string::npos ||
               low.find("dificultad baja") != std::string::npos ||
               low.find("dificultad demasiado baja") != std::string::npos;
    }

    bool parseStratumResponseId(const std::string &line, int &id,
                                std::string &error)
    {
        JsonVal top;
        if (!parseTopJson(line, top) || top.type != JsonVal::Obj)
        {
            error = "La Linea No Es Un Objeto JSON";
            return false;
        }
        const JsonVal *method = top.find("method");
        if (method && method->type == JsonVal::Str && !method->str.empty())
        {
            error = "es una Notificacion (" + method->str + "), No Una Respuesta";
            return false;
        }
        const JsonVal *idVal = top.find("id");
        if (!idVal)
        {
            error = "Respuesta Sin Campo id";
            return false;
        }
        if (idVal->type == JsonVal::Null)
        {
            error = "Respuesta Con id Null";
            return false;
        }
        long long parsed = 0;
        if (!jsonValToInt(*idVal, parsed))
        {
            error = "id No Entero (" +
                    (idVal->type == JsonVal::Str ? "\"" + idVal->str + "\""
                                                 : std::string("tipo raro")) +
                    ")";
            return false;
        }
        id = int(parsed);
        return true;
    }

    bool parseSubscribeResponse(const std::string &line, SubscribeResult &out,
                                std::string &error)
    {
        JsonVal top;
        if (!parseTopJson(line, top) || top.type != JsonVal::Obj)
        {
            error = "La Respuesta No Es Un Objeto JSON";
            return false;
        }
        int id = 0;
        if (!parseStratumResponseId(line, id, error))
            return false;
        if (id != 1)
        {
            error = "id=" + std::to_string(id) + ", Esperaba id=1 (Subscribe)";
            return false;
        }
        std::string poolError = describePoolError(top.find("error"));
        if (!poolError.empty())
        {
            error = "La Pool Rechazo El Subscribe: " + poolError;
            return false;
        }
        const JsonVal *result = top.find("result");
        if (!result || result->type == JsonVal::Null)
        {
            error = "Respuesta Sin Result (O Result Null) Y Sin Error";
            return false;
        }
        const JsonVal *en1 = nullptr;
        const JsonVal *en2Size = nullptr;
        if (result->type == JsonVal::Arr)
        {
            if (result->arr.size() >= 2 &&
                (result->arr[0].type == JsonVal::Arr ||
                 result->arr[0].type == JsonVal::Null))
            {
                // Clasico: [[Subs...], "Extranonce1", Extranonce2_size]
                en1 = &result->arr[1];
                if (result->arr.size() >= 3)
                    en2Size = &result->arr[2];
            }
            else if (!result->arr.empty())
            {
                // Sin Subs: ["Extranonce1", Extranonce2_size]
                en1 = &result->arr[0];
                if (result->arr.size() >= 2)
                    en2Size = &result->arr[1];
            }
        }
        else if (result->type == JsonVal::Obj)
        {
            en1 = result->find("extranonce1");
            en2Size = result->find("extranonce2_size");
            if (!en2Size)
                en2Size = result->find("extranonce2Size");
        }
        if (!en1)
        {
            error = "Result Con Forma No Reconocida (Sin Extranonce1)";
            return false;
        }
        if (en1->type == JsonVal::Str)
        {
            std::string hex = en1->str;
            if (hex.rfind("0x", 0) == 0 || hex.rfind("0X", 0) == 0)
                hex = hex.substr(2);
            if (hex.find_first_not_of("0123456789abcdefABCDEF") !=
                std::string::npos)
            {
                error = "Extranonce1 No Es Hexadecimal: \"" + en1->str + "\"";
                return false;
            }
            if (hex.size() % 2 == 1)
                hex = "0" + hex; // Byte Suelto: "Abc" Pasa A "0abc"
            out.extranonce1Hex = hex;
        }
        else if (en1->type == JsonVal::Num)
        {
            long long v = 0;
            if (!jsonValToInt(*en1, v) || v < 0)
            {
                error = "Extranonce1 Numerico No Valido";
                return false;
            }
            char buf[32];
            snprintf(buf, sizeof buf, "%llx", v);
            std::string hex = buf;
            if (hex.size() % 2 == 1)
                hex = "0" + hex;
            out.extranonce1Hex = hex;
        }
        else
        {
            error = "Extranonce1 No Es Una Cadena";
            return false;
        }
        out.extranonce2Size = 4; // Por Defecto, Si La Pool No Lo Manda
        if (en2Size && en2Size->type != JsonVal::Null)
        {
            long long sz = 0;
            if (!jsonValToInt(*en2Size, sz) || sz < 0 || sz > 16)
            {
                error = "Extranonce2_Size No Valido (Fuera De 0..16 O No Numerico)";
                return false;
            }
            out.extranonce2Size = int(sz);
        }
        return true;
    }
    // Si La Pool Ha Dicho Que Si ( Authorize O Share ), Venga El Orden De
    // Campos Que Venga. Si No Hay Un Result True, Es Que No.
    static bool responseResultIsTrue(const std::string &line)
    {
        JsonVal top;
        if (parseTopJson(line, top))
        {
            const JsonVal *result = top.find("result");
            if (result)
            {
                if (result->type == JsonVal::Bool)
                    return result->boolean;
                if (result->type == JsonVal::Str)
                    return result->str == "true";
                if (result->type == JsonVal::Num)
                    return result->num != 0;
                return false;
            }
        }
        return line.find("\"result\":true") != std::string::npos ||
               line.find("\"result\": true") != std::string::npos;
    }
    // Si, Y Sin Error Al Lado. Un Result True Con Error No Es Un Si.
    static bool responseIsOk(const std::string &line)
    {
        JsonVal top;
        if (parseTopJson(line, top) &&
            !describePoolError(top.find("error")).empty())
            return false;
        return responseResultIsTrue(line);
    }

    bool parseMiningNotify(const std::string &line, NotifyJob &out, std::string &error)
    {
        JsonVal params;
        if (!parseParams(line, params) || params.type != JsonVal::Arr)
        {
            error = "Params No Es Un Array JSON";
            return false;
        }
        // Params: [Job, Prevhash, Coinb1, Coinb2, [Merkle...], Version, Nbits, Ntime, Clean]
        if (params.arr.size() < 9)
        {
            error = "Params Con Solo " + std::to_string(params.arr.size()) + " Elementos";
            return false;
        }
        auto needStr = [&](size_t idx, std::string &dst, const char *what)
        {
            if (params.arr[idx].type != JsonVal::Str)
            {
                error = std::string(what) + " No Es Una Cadena";
                return false;
            }
            dst = params.arr[idx].str;
            return true;
        };
        if (!needStr(0, out.jobId, "job") || !needStr(1, out.prevHashHex, "prevhash") ||
            !needStr(2, out.coinbase1Hex, "coinbase1") ||
            !needStr(3, out.coinbase2Hex, "coinbase2") ||
            !needStr(5, out.versionHex, "version") ||
            !needStr(6, out.nbitsHex, "nbits") ||
            !needStr(7, out.ntimeHex, "ntime"))
            return false;
        if (params.arr[4].type != JsonVal::Arr)
        {
            error = "Merkle No Es Un Array";
            return false;
        }
        out.merkleHex.clear();
        for (const auto &branch : params.arr[4].arr)
        {
            if (branch.type != JsonVal::Str)
            {
                error = "rama Merkle No Es Una Cadena";
                return false;
            }
            out.merkleHex.push_back(branch.str);
        }
        out.cleanJobs = params.arr[8].type == JsonVal::Bool && params.arr[8].boolean;
        return true;
    }

#ifdef _WIN32
    // El Orden En Que Fijo Mis Hilos A Los Nucleos: Primero Un Hilo En
    // Cada Fisico Y Luego Los Hyperthread. Windows Numera Los Logicos Por
    // Parejas Del Mismo Fisico ( 0 Y 1 Son El Mismo, 2 Y 3 Otro... ), Asi
    // Que Fijar A Los Logicos Seguidos Mete Dos Hilos En Un Fisico Y Deja
    // Otro Sin Minar. En Mi 10210U, 4 Fisicos Y 8 Logicos Con 6 Hilos, El
    // Orden Bueno Es 0, 2, 4, 6 Y Luego 1, 3. Le Pregunto La Topologia A
    // Windows, Sin Fiarme De Ninguna Numeracion, Y Si Algo No Cuadra No
    // Fijo Nada, Que Sin Fijar Se Mina Bien Igual.
    static std::vector<int> ordenNucleosParaMineros()
    {
        DWORD bytes = 0;
        GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bytes);
        if (bytes == 0 || GetLastError() != ERROR_INSUFFICIENT_BUFFER)
            return {};
        std::vector<char> bufer(bytes);
        auto *info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(bufer.data());
        if (!GetLogicalProcessorInformationEx(RelationProcessorCore, info, &bytes))
            return {};
        // Los Nucleos Que Mi Proceso Tiene Permitidos: Si Windows Me Ha Recortado La
        // Afinidad Desde Fuera, Solo Reparto Entre Esos.
        DWORD_PTR mascaraProceso = 0, mascaraSistema = 0;
        if (!GetProcessAffinityMask(GetCurrentProcess(), &mascaraProceso, &mascaraSistema) ||
            mascaraProceso == 0)
            return {};
        std::vector<NucleoFisico> fisicos;
        bool visto[sizeof(DWORD_PTR) * 8] = {};
        const char *p = bufer.data();
        const char *fin = bufer.data() + bytes;
        while (p + sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX) <= fin)
        {
            const auto *entrada =
                reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(p);
            if (entrada->Size == 0 || p + entrada->Size > fin)
                return {};
            if (entrada->Relationship == RelationProcessorCore)
            {
                const PROCESSOR_RELATIONSHIP &nucleo = entrada->Processor;
                // Maquina De Mas De 64 Logicos: Ahi Mi Mascara De Afinidad No Llega.
                // Prefiero No Fijar Nada A Fijar Mal.
                if (nucleo.GroupCount != 1 || nucleo.GroupMask[0].Group != 0)
                    return {};
                NucleoFisico fisico{int(nucleo.EfficiencyClass), {}};
                DWORD_PTR mascara = DWORD_PTR(nucleo.GroupMask[0].Mask) & mascaraProceso;
                for (int bit = 0; bit < int(sizeof(DWORD_PTR) * 8); bit++)
                {
                    if (!(mascara & (DWORD_PTR(1) << bit)))
                        continue;
                    if (visto[bit])
                        return {}; // Un Logico En Dos Fisicos No Puede Ser: No Me Fio
                    visto[bit] = true;
                    fisico.logicos.push_back(bit);
                }
                if (!fisico.logicos.empty())
                    fisicos.push_back(std::move(fisico));
            }
            p += entrada->Size;
        }
        if (fisicos.empty())
            return {};
        return ordenNucleosMineros(std::move(fisicos));
    }

    // Que Windows No Me Frene Este Hilo Por Estar La Ventana Escondida:
    // En CPUs Hibridas, Lo Que No Se Ve Lo Manda A Los Nucleos Flojos Y
    // A Menos Velocidad, Y Minimizado Se Cae El Hashrate. Se Lo Digo
    // Hilo A Hilo, No Solo Al Proceso, Que Es Lo Que Me Faltaba. En
    // Dinamico, Que En Windows Viejos La Funcion No Existe.
    static void queHiloNoMeFrenen(HANDLE hilo)
    {
        struct FrenosDeWindows
        {
            ULONG version;
            ULONG controlMask;
            ULONG stateMask;
        };
        const int ThreadPowerThrottlingMio = 3;
        typedef BOOL(WINAPI * SetThreadInformationFn)(HANDLE, int, LPVOID, DWORD);
        static SetThreadInformationFn setInfo = []() -> SetThreadInformationFn
        {
            HMODULE k32 = GetModuleHandleA("kernel32.dll");
            return k32 ? (SetThreadInformationFn)GetProcAddress(
                             k32, "SetThreadInformation")
                       : nullptr;
        }();
        if (!setInfo)
            return;
        FrenosDeWindows frenos{1, 0x1, 0}; // Controlado Por Mi, Freno Quitado
        setInfo(hilo, ThreadPowerThrottlingMio, &frenos, sizeof(frenos));
    }
#endif

    StratumMiner::StratumMiner(const Config &cfg) : cfg_(cfg)
    {
        unsigned hw = std::thread::hardware_concurrency();
        // Con threads = 0 Dejo Dos Hilos Logicos Libres Para Que El PC Se Pueda Usar Mientras
        // Mina: En Mi 10210U Son 8 Logicos Y Mino Con 6. Con -1 Uso Todos Los Logicos, 8 De 8.
        // Si Pongo Un Numero Positivo En El config.ini, Ese Numero Manda Tal Cual. Otro
        // Negativo Que No Sea -1 Lo Trato Como 0, Que Es Lo Seguro. En Maquinas De 2 Logicos
        // O Menos, Al Menos 1 Hilo.
#if defined(__ANDROID__)
        // En El Movil Dejo Solo 1 Nucleo Libre Para La Pantalla Y El Sistema:
        // En El POCO Son 8, Mino Con 7 ( Los 2 Grandes Y 5 Pequeños ).
        int automaticos = hw > 1 ? int(hw) - 1 : 1;
#else
        int automaticos = hw > 2 ? int(hw) - 2 : 1;
#endif
        int todos = hw > 0 ? int(hw) : 1;
        threadCount_ = cfg_.threads > 0     ? cfg_.threads
                       : cfg_.threads == -1 ? todos
                                            : automaticos;
        threadCount_ = std::max(1, std::min(threadCount_, 256));
        engine_ = selectShaEngine(cfg_.engine);
        stats_.engineName = shaEngineName(engine_);
    }
    StratumMiner::~StratumMiner() { stop(); }

    void StratumMiner::start()
    {
        if (running_.exchange(true))
            return;
        stats_.startEpoch = nowEpoch();
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        netThread_ = std::thread(&StratumMiner::netLoop, this);
        statsThread_ = std::thread(&StratumMiner::statsLoop, this);
#ifdef _WIN32
        ordenNucleos_ = ordenNucleosParaMineros();
#endif
        for (int i = 0; i < threadCount_; i++)
            workers_.emplace_back(&StratumMiner::workerLoop, this, i);
        reaplicaPrioridadMineros();
    }

    void StratumMiner::reaplicaPrioridadMineros()
    {
#ifdef _WIN32
        if (!running_)
            return;
        for (size_t i = 0; i < workers_.size(); i++)
        {
            HANDLE hilo = (HANDLE)workers_[i].native_handle();
            // Mis Hilos Mineros A Prioridad Base 5, Como Prime95: Si Uso El PC
            // Para Otra Cosa, El Minero Cede Y No Me Lo Deja Inutilizable, Y Si No
            // Hay Nada Mas, Minan A Tope Igual.
            SetThreadPriority(hilo, THREAD_PRIORITY_BELOW_NORMAL);
            // Cada Hilo Fijo A Su Nucleo: Si Windows Los Va Moviendo De Nucleo
            // En Nucleo Se Pierde Cache Y Se Nota. Primero Un Hilo En Cada
            // Fisico, Los Fuertes Antes Que Los Flojos, Y Los Hyperthread Al
            // Final. Si Hay Mas Hilos Que Logicos, O No He Podido Leer La
            // Topologia, No Fijo Nada.
            if (threadCount_ <= int(ordenNucleos_.size()) &&
                i < ordenNucleos_.size())
                SetThreadAffinityMask(hilo, DWORD_PTR(1) << ordenNucleos_[i]);
            queHiloNoMeFrenen(hilo);
        }
#endif
    }

    void StratumMiner::stop()
    {
        if (!running_.exchange(false))
            return;
        closeSocket();
        // Primero Paran Los Hilos Mineros, Que Son Los Que Saturan La CPU: Si Espero Antes A La
        // Red Y A Las Estadisticas, Siguen Minando A Tope Mientras Cierro Y El PC No Responde.
        for (auto &t : workers_)
            if (t.joinable())
                t.join();
        if (netThread_.joinable())
            netThread_.join();
        if (statsThread_.joinable())
            statsThread_.join();
        workers_.clear();
        // Winsock Se Deja Iniciado, Que Lo Comparte El Servidor Web
    }

    bool StratumMiner::connectSocket()
    {
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo *res = nullptr;
        std::string portStr = std::to_string(cfg_.port);
        if (getaddrinfo(cfg_.pool.c_str(), portStr.c_str(), &hints, &res) != 0 || !res)
            return false;
        intptr_t s = -1;
        for (addrinfo *ai = res; ai; ai = ai->ai_next)
        {
            s = intptr_t(socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol));
            if (s < 0)
                continue;
#ifdef _WIN32
            DWORD timeoutMs = 30000;
            setsockopt((SOCKET)s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeoutMs, sizeof timeoutMs);
            // Enviar Tambien Con Tope: Un send() Colgado En Una Pool
            // Muerta Me Dejaba Los Shares Y El Cierre Esperando.
            DWORD sendTimeoutMs = 5000;
            setsockopt((SOCKET)s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&sendTimeoutMs, sizeof sendTimeoutMs);
#else
            timeval tv{30, 0};
            setsockopt(int(s), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            timeval sendTv{5, 0};
            setsockopt(int(s), SOL_SOCKET, SO_SNDTIMEO, &sendTv, sizeof sendTv);
#endif
#ifdef _WIN32
            if (connect((SOCKET)s, ai->ai_addr, int(ai->ai_addrlen)) == 0)
                break;
#else
            // Conectar Sin Bloquear: Un connect() A Pelo A Una Pool
            // Que No Responde Tarda Minutos Y Parar Se Queda
            // Esperando A Ese Hilo, Sin Rearrancar Al Guardar.
            {
                int flags = fcntl(int(s), F_GETFL, 0);
                fcntl(int(s), F_SETFL, flags | O_NONBLOCK);
                int rc = connect(int(s), ai->ai_addr, int(ai->ai_addrlen));
                bool ok = rc == 0;
                if (!ok && errno == EINPROGRESS)
                {
                    for (int i = 0; i < 50 && running_; i++)
                    {
                        fd_set wf;
                        FD_ZERO(&wf);
                        FD_SET(int(s), &wf);
                        timeval tv{0, 100000};
                        if (select(int(s) + 1, nullptr, &wf, nullptr, &tv) > 0)
                        {
                            int err = 0;
                            socklen_t len = sizeof err;
                            ok = getsockopt(int(s), SOL_SOCKET, SO_ERROR,
                                            &err, &len) == 0 && err == 0;
                            break;
                        }
                    }
                }
                fcntl(int(s), F_SETFL, flags);
                if (ok)
                    break;
            }
#endif
#ifdef _WIN32
            closesocket((SOCKET)s);
#else
            close(int(s));
#endif
            s = -1;
        }
        freeaddrinfo(res);
        if (s < 0)
            return false;
        sock_ = s;
        return true;
    }

    void StratumMiner::closeSocket()
    {
        // Con El Mismo Cerrojo Que sendLine: Si Cierro Y El Sistema
        // Recicla El Numero De Socket Para Otra Conexion, Ningun
        // Envio Viejo Puede Salir Por La Conexion Nueva.
        intptr_t s;
        {
            std::lock_guard<std::mutex> lk(sendMutex_);
            s = sock_.exchange(-1);
        }
        if (s >= 0)
        {
#ifdef _WIN32
            shutdown((SOCKET)s, SD_BOTH);
            closesocket((SOCKET)s);
#else
            shutdown(int(s), SHUT_RDWR);
            close(int(s));
#endif
        }
    }

    bool StratumMiner::sendLine(const std::string &line)
    {
        std::lock_guard<std::mutex> lk(sendMutex_);
        intptr_t s = sock_;
        if (s < 0)
            return false;
        std::string data = line + "\n";
        size_t sent = 0;
        while (sent < data.size())
        {
            int n = int(send(
#ifdef _WIN32
                (SOCKET)s,
#else
                int(s),
#endif
                data.c_str() + sent, int(data.size() - sent),
#ifdef _WIN32
                0));
#else
                MSG_NOSIGNAL)); // Sin Esto Un SIGPIPE Me Mata La App
#endif
            if (n < 0)
            {
#ifndef _WIN32
                if (errno == EINTR)
                    continue;
#endif
                // Envio Partido: La Linea Queda A Medias En El Socket
                // Y La Siguiente Se Pegaria A Ella. Conexion Muerta,
                // A Reconectar, Y Despierto Al Hilo Que Lee.
                socketDead_ = true;
#ifdef _WIN32
                shutdown((SOCKET)s, SD_BOTH);
#else
                shutdown(int(s), SHUT_RDWR);
#endif
                return false;
            }
            if (n == 0)
            {
                socketDead_ = true;
                return false;
            }
            sent += size_t(n);
        }
        return true;
    }

    // Mi Log En SdCard/M8AX-NerdMiner ( M8AX-Minero.Log ), Sin Wallet Completa, Sin
    // Password Y Sin Tokens, Que Es Para Poder Mandarlo Si No Mina.
    std::string StratumMiner::maskedWallet() const
    {
        const std::string &w = cfg_.wallet;
        if (w.size() <= 12)
            return w.substr(0, 4) + "...";
        return w.substr(0, 6) + "..." + w.substr(w.size() - 4);
    }
    void StratumMiner::logConsole(const std::string &msg)
    {
        std::function<void(const std::string &)> sink;
        {
            std::lock_guard<std::mutex> lk(sinkMutex_);
            sink = consoleSink_;
        }
        if (sink)
            sink(msg);
    }
    std::string StratumMiner::effectiveWorker() const
    {
        std::string w = cfg_.worker;
        // Solo Caracteres Seguros Para Un Nombre De Worker De Pool.
        for (char &c : w)
            if (!std::isalnum((unsigned char)c) && c != '-' && c != '_')
                c = '-';
        while (!w.empty() && w.front() == '-')
            w.erase(w.begin());
        while (!w.empty() && w.back() == '-')
            w.pop_back();
        return w.empty() ? "M8AX-Android" : w;
    }
    std::string StratumMiner::userName() const
    {
        if (workerFallback_.load())
            return cfg_.wallet;
        return cfg_.wallet + "." + effectiveWorker();
    }
    // La Dificultad Que Le Pido A La Pool Segun Mi Hashrate, Para Mas O
    // Menos 1 Share Cada 8 s: Diff = Hashrate * 8 / 2^32. 24 MH/s Da
    // 0.0447, 1 MH/s ( Atom ) 0.00186 Y 500 MH/s 0.93. Con La Dificultad
    // Baja De Mi Firmware ( 0.00015 ) Un PC Manda Unos 16 Shares/s Y Hay
    // Pools ( Bitronics ) Que Asi Te Marcan 0 H/s. Nunca Pido Menos De
    // Lo Que La Pool Ya Me Ha Puesto, Ni Menos De 0.00015, Ni Mas De 16.
    double StratumMiner::computeSuggestedDifficulty() const
    {
        double hr = stats_.hashrate.load();
        if (hr <= 0)
            return suggestedDiff_;
        double pool = stats_.poolDifficulty.load();
        if (!std::isfinite(pool) || pool <= 0)
            pool = 0.00015;
        double diff = hr * 8.0 / 4294967296.0;
        diff = std::max(diff, 0.00015);
        diff = std::min(diff, 16.0);
        diff = std::max(diff, pool);
        return diff;
    }
    double StratumMiner::cappedSubmitFloor(double base) const
    {
        double floor = submitDiffFloor_.load();
        double hr = stats_.hashrate.load();
        if (floor <= base || hr <= 0)
            return floor;
        // Con Mi Hashrate, La Dificultad De Un Share Cada 10 Minutos.
        // Un Suelo Aprendido Por Encima De Eso Me Deja Sin Mandar
        // Nada Durante Horas Si La Pool Ya Bajo Su Dificultad: Lo
        // Recorto Hasta Ahi Y Pruebo Como Mucho Un Share Cada 10
        // Minutos. Si Sigue Sin Querer, Lo Rechaza Y Reaprendo.
        double cap = std::max(base, hr * 600.0 / 4294967296.0);
        return std::min(floor, cap);
    }
    double StratumMiner::effectiveSubmitDifficulty() const
    {
        // Un Share Solo Lo Mando Si Cumple Lo Mayor Entre Lo Que Me Ha Puesto
        // La Pool, Lo Que Le He Pedido Yo ( Bitronics Lo Aplica Sin Avisar:
        // Mandando A 0.0005 Con Pedida 0.032, Casi Todo Salia Rechazado ) Y
        // Lo Que He Aprendido De Rechazos Por Dificultad Baja.
        double d = stats_.poolDifficulty.load();
        if (!poolMandaDificultad_.load())
            d = std::max(d, stats_.suggestedDifficulty.load());
        d = std::max(d, cappedSubmitFloor(d));
        return d > 0 ? d : 0.00015;
    }
    double StratumMiner::effectiveSubmitDifficultyFor(const Job &job) const
    {
        double d = job.poolDifficulty;
        if (!poolMandaDificultad_.load())
            d = std::max(d, stats_.suggestedDifficulty.load());
        d = std::max(d, cappedSubmitFloor(d));
        return d > 0 ? d : 0.00015;
    }
    void StratumMiner::logDiag(const std::string &msg, bool toConsole)
    {
        if (toConsole)
            logConsole("M8AX - Minero: " + msg);
        std::string dir = ".";
        size_t slash = cfg_.path.find_last_of("\\/");
        if (slash != std::string::npos)
            dir = cfg_.path.substr(0, slash);
        // El Log Se Llama M8AX-Minero.Log, Asi Exacto, Junto Al config.ini.
        // Tope 2 MB: Que No Crezca A 600 MB Minando Meses. Cada 200
        // Lineas Se Mira El Tamano Y Si Pasa De 2 MB Se Queda La Ultima
        // Mitad ( ~1 MB ), Cortando Por Un Salto De Linea Para No Dejar
        // Una Linea Partida. Los Rechazos Con Su Motivo Se Escriben
        // Siempre; Lo Que Se Poda Es Lo Viejo, No Lo Importante.
        static std::mutex logMutex;
        static int desdeUltimaMira = 0;
        std::lock_guard<std::mutex> lk(logMutex);
        std::string ruta = dir + "/M8AX-Minero.Log";
        if (++desdeUltimaMira >= 200)
        {
            desdeUltimaMira = 0;
            std::ifstream in(ruta, std::ios::binary | std::ios::ate);
            if (in && in.tellg() > 2 * 1024 * 1024)
            {
                std::streamoff tam = in.tellg();
                in.seekg(tam - 1024 * 1024);
                std::string cola((std::istreambuf_iterator<char>(in)),
                                 std::istreambuf_iterator<char>());
                in.close();
                size_t nl = cola.find('\n');
                if (nl != std::string::npos)
                    cola.erase(0, nl + 1);
                std::ofstream out(ruta, std::ios::binary | std::ios::trunc);
                if (out)
                {
                    out << "M8AX - Log Podado A 2 MB, Se Guarda La Ultima "
                           "mitad. Lo de antes ya no importa.\n";
                    out << cola;
                }
            }
        }
        std::ofstream f(ruta, std::ios::app);
        if (!f)
            return;
        char ts[32];
        std::time_t t = std::time(nullptr);
        std::strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
        f << ts << "  " << msg << "\n";
    }
    bool StratumMiner::readLineTimeout(std::string &buffer, std::string &line, int timeoutMs)
    {
        auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::milliseconds(timeoutMs);
        // Una Linea De Pool No Pasa De 1 MB Ni De Lejos. Sin Tope, Una
        // Pool Rota Que Nunca Manda El Salto De Linea Me Llena La
        // Memoria Hasta Matar La App.
        const size_t kMaxLine = 1024 * 1024;
        while (running_)
        {
            size_t pos = buffer.find('\n');
            if (pos != std::string::npos)
            {
                if (pos > kMaxLine)
                {
                    socketDead_ = true;
                    return false;
                }
                line = buffer.substr(0, pos);
                buffer.erase(0, pos + 1);
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                return true;
            }
            if (buffer.size() > kMaxLine)
            {
                socketDead_ = true;
                return false;
            }
            auto now = std::chrono::steady_clock::now();
            if (now >= deadline)
                return false;
            int remain = int(std::chrono::duration_cast<std::chrono::milliseconds>(
                                 deadline - now)
                                 .count());
            intptr_t sock = sock_;
            if (sock < 0)
                return false;
            fd_set rf;
            FD_ZERO(&rf);
#ifdef _WIN32
            FD_SET((SOCKET)sock, &rf);
            timeval tv{remain / 1000, (remain % 1000) * 1000};
            int r = select(0, &rf, nullptr, nullptr, &tv);
#else
            FD_SET(int(sock), &rf);
            timeval tv{remain / 1000, (remain % 1000) * 1000};
            int r = select(int(sock) + 1, &rf, nullptr, nullptr, &tv);
#endif
            if (r < 0)
            {
#ifndef _WIN32
                if (errno == EINTR)
                    continue; // Una Senal No Es Una Pool Muerta
#endif
                socketDead_ = true;
                return false;
            }
            if (r == 0)
                continue;
            char chunk[8192];
            int n = int(recv(
#ifdef _WIN32
                (SOCKET)sock,
#else
                int(sock),
#endif
                chunk, sizeof chunk, 0));
            if (n < 0)
            {
#ifndef _WIN32
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                    continue;
#endif
                socketDead_ = true;
                return false;
            }
            if (n == 0)
            {
                socketDead_ = true;
                return false;
            }
            lastRxMs_ = steadyMs();
            buffer.append(chunk, size_t(n));
        }
        return false;
    }

    std::vector<std::string> subscribeUserAgents()
    {
        // Primero Mi Nombre Largo De Siempre. Si La Pool No Lo Coge,
        // El De Reserva Sin Barra Ni Caracteres Raros, Que Hay Pools
        // Que Con Eso No Dejan Minar.
        return {"NerdMinerV2-MvIiIaX.M8AX-----YouTube.Com-BARRA-M8AX/V10.03.77",
                "NerdMinerV2M8AXAndroid"};
    }

    bool StratumMiner::trySubscribe(const std::string &ua, std::string &buffer,
                                    std::string &failReason)
    {
        subscribeDone_ = false;
        poolMandaDificultad_ = false;
        suggestPendiente_ = false;
        subscribeRejected_ = false;
        subscribeError_.clear();
        awaitingSubscribe_ = true;
        currentUa_ = ua;
        // Nada De Extranonce De La Conexion Anterior: Si Esta Respuesta No Trae Extranonce1, No Vale Dar El
        // Subscribe Por Bueno Con El Viejo.
        {
            std::lock_guard<std::mutex> lk(extranonceMutex_);
            extranonce1Hex_.clear();
            extranonceGen_++;
        }
        extranonce2Size_ = 4;
        if (!sendLine("{\"id\": 1, \"method\": \"mining.subscribe\", \"params\": [\"" +
                      ua + "\"]}"))
        {
            awaitingSubscribe_ = false;
            failReason = "No Se Pudo Enviar El Subscribe (Socket Caido)";
            logDiag("Subscribe Fallido Con UA=" + ua + ": " + failReason);
            return false;
        }
        logDiag("-> mining.subscribe id=1 UA=" + ua);
        // 15 s En Total Para Que Conteste. Antes Eran 10 s Por Linea Y 20
        // Lineas Como Mucho, Y Con 21 Notificaciones Antes Que La Respuesta Ya
        // Lo Daba Por Perdido. Lo Que Llegue Mientras Tanto Lo Proceso Igual
        // ( set_difficulty, Notify... ), Y Si El Notify Llego Antes Que El
        // Extranonce1, Rehago El Job.
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::seconds(15);
        std::string line;
        for (int lines = 0; running_ && lines < 1000; lines++)
        {
            auto now = std::chrono::steady_clock::now();
            if (now >= deadline)
                break;
            int remainMs = int(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   deadline - now)
                                   .count());
            if (!readLineTimeout(buffer, line, remainMs))
                break;
            if (!line.empty())
                handleLine(line);
            if (subscribeDone_ || subscribeRejected_)
                break;
        }
        awaitingSubscribe_ = false;
        if (subscribeDone_)
        {
            logDiag("Subscribe OK Con UA=" + ua);
            return true;
        }
        if (!running_)
            failReason = "Detenido Durante La Espera Del Subscribe";
        else if (subscribeRejected_)
            failReason = subscribeError_;
        else if (socketDead_ || sock_ < 0)
            failReason = "La Pool Cerro La Conexion Tras El Subscribe Sin "
                         "responder (o el socket murio)";
        else
            failReason = "Sin Respuesta Valida Al Subscribe En 15 S";
        logDiag("Subscribe Fallido Con UA=" + ua + ": " + failReason);
        return false;
    }

    void StratumMiner::resetSessionState()
    {
        // Con submitMutex_ Nadie Manda Un Share A Mitad Del Cambio:
        // O Salio En Su Sesion O Ya No Sale.
        std::lock_guard<std::mutex> lkSubmit(submitMutex_);
        sessionGen_++;
        authorizedSession_ = 0;
        authorizeRejectedFinal_ = false;
        authorizeDeadlineMs_ = 0;
        subscribeDone_ = false;
        poolMandaDificultad_ = false;
        suggestPendiente_ = false;
        stats_.authorized = false;
        {
            std::lock_guard<std::mutex> lk(pendingMutex_);
            pendingShareIds_.clear();
        }
        {
            std::lock_guard<std::mutex> lk(sentSharesMutex_);
            sentShares_.clear();
        }
        {
            std::lock_guard<std::mutex> lk(jobMutex_);
            job_.valid = false;
            prevJobs_.clear();
            job_.seq = ++jobSeq_;
            // Conexion Nueva, Suelo Nuevo: El Aprendido En Otra
            // Sesion O Pool No Tiene Por Que Valer Aqui.
            submitDiffFloor_ = 0;
        }
    }

    void StratumMiner::netLoop()
    {
        // Una Excepcion En Red No Me Mata El Minero: Lo Apunto,
        // Cierro Y Vuelvo A Conectar Como Con Una Caida Normal.
        while (running_)
        {
            try
            {
                netLoopInner();
                break;
            }
            catch (...)
            {
                try
                {
                    logDiag("Error Interno En El Hilo De Red, Reconectando En 5 S");
                }
                catch (...)
                {
                }
                stats_.connected = false;
                try
                {
                    resetSessionState();
                }
                catch (...)
                {
                }
                closeSocket();
                for (int i = 0; i < 50 && running_; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
    }

    void StratumMiner::netLoopInner()
    {
#if defined(__ANDROID__)
        setpriority(PRIO_PROCESS, 0, 5); // Red Y Cuentas, Sin Prisa
#endif
        // Me Autorizo Como wallet.worker ( El Worker Del config.ini, M8AX-Android
        // Por Defecto ) Para Que En La Pool Se Vea Mi Nombre Y No Solo La
        // Direccion. Si La Pool No Quiere Worker, Reintento Solo Con La Wallet.
        {
            std::lock_guard<std::mutex> lk(stats_.textMutex);
            stats_.workerName = effectiveWorker();
        }
        logDiag("=== Arranque M8AX NerdMiner Android - Pool " + cfg_.pool + ":" +
                std::to_string(cfg_.port) + " Wallet " + maskedWallet() +
                (cfg_.walletIsExample() ? " (EJEMPLO!)" : "") +
                " Worker " + effectiveWorker() + " Motor " + engineName() +
                " Hilos " + std::to_string(threadCount_) +
                " Config " + cfg_.path);
        int authorizeBackoffSec = 5;
        while (running_)
        {
            // Como En Mi Firmware: Primero Subscribe Id=1 Y Espero Su Respuesta,
            // Luego Autorizo. Si Mi Nombre Largo No Entra, Reintento Con TCP
            // Nuevo Y NerdMinerV2M8AXAndroid, Sin Barra, Como En El PC.
            std::string buffer, line;
            bool subOk = false;
            bool tcpFailed = false;
            const std::vector<std::string> uas = subscribeUserAgents();
            for (size_t intento = 0; intento < uas.size() && running_; intento++)
            {
                const std::string &ua = uas[intento];
                tcpFailed = false;
                stats_.setStatus("Conectando A " + cfg_.pool + ":" +
                                 std::to_string(cfg_.port) + " ...");
                if (!connectSocket())
                {
                    tcpFailed = true;
                    break; // Sin TCP No Es Fallo De Nombre, No Reintentar Aqui
                }
                stats_.connected = true;
                socketDead_ = false;
                nextId_ = 4;
                buffer.clear();
                {
                    std::lock_guard<std::mutex> lk(stats_.textMutex);
                    stats_.poolInfo = cfg_.pool + ":" + std::to_string(cfg_.port);
                }
                // Job, Pendientes Y Duplicados De La Conexion Anterior,
                // Fuera: No Se Mina Ni Se Envian Shares Con Una
                // Plantilla De Otra Sesion Y Otro Extranonce.
                resetSessionState();
                lastRxMs_ = steadyMs();
                lastNotifyMs_ = steadyMs();
                logDiag("TCP Conectado A " + cfg_.pool + ":" +
                        std::to_string(cfg_.port) +
                        " Nombre Del Minero " + ua +
                        (intento == 0 ? " (Intento 1: Mi Nombre Original)"
                                      : " (Intento 2: Reintento Con El Otro Nombre)"));
                std::string failReason;
                subOk = trySubscribe(ua, buffer, failReason);
                if (subOk)
                {
                    logDiag("Subscribe Aceptado Con Nombre " + ua);
                    break;
                }
                resetSessionState();
                closeSocket();
                stats_.connected = false;
                if (intento + 1 < uas.size() && running_)
                    logDiag("Subscribe No Entro Con " + ua + " (" + failReason +
                            "); Reintentando Una Vez Con " + uas[intento + 1]);
            }
            if (!subOk)
            {
                if (!running_)
                    break;
                if (tcpFailed)
                {
                    stats_.connected = false;
                    stats_.setStatus("Sin Conexion Con La Pool. Reintentando En 10 S...");
                    logDiag("Sin Conexion TCP Con " + cfg_.pool + ":" +
                            std::to_string(cfg_.port));
                    for (int i = 0; i < 100 && running_; i++)
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                else
                {
                    logDiag("Subscribe Fallido, Reconectando En 5 S");
                    stats_.setStatus("Pool No Acepta El Subscribe. Reintentando...");
                    for (int i = 0; i < 50 && running_; i++)
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                continue;
            }
            // tx_mining_auth Del Firmware: Mismo Orden De Campos, Id=2.
            // Con Plazo: Si La Pool No Contesta Al Authorize O Lo
            // Rechaza Del Todo, No Me Quedo Minando Shares Que Van A
            // Ser Rechazados, Reconecto Con Espera Creciente.
            authorizeId_ = 2;
            authorizeRejectedFinal_ = false;
            authorizeDeadlineMs_ = steadyMs() + 15000;
            bool authorizeSent =
                sendLine("{\"params\": [\"" + jsonEscape(userName()) + "\", \"" +
                         jsonEscape(cfg_.password) +
                         "\"], \"id\": 2, \"method\": \"mining.authorize\"}");
            logDiag("-> mining.authorize id=2 user=" + maskedWallet() +
                    (workerFallback_.load() ? " (Solo Wallet, Fallback)"
                                            : "." + effectiveWorker()));
            if (!authorizeSent)
            {
                logDiag("Authorize No Se Pudo Enviar, Reconectando En " +
                        std::to_string(authorizeBackoffSec) + " S");
                stats_.setStatus("Sin Conexion Con La Pool. Reintentando...");
                resetSessionState();
                closeSocket();
                stats_.connected = false;
                for (int i = 0; i < authorizeBackoffSec * 10 && running_; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                authorizeBackoffSec = std::min(60, authorizeBackoffSec * 2);
                continue;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            // La Primera Dificultad La Pido Segun Mis Hilos, No La Baja De Mi
            // Firmware ( 0.00015 ). En La CYD Eso Va Bien, Pero En Un PC De 8 Hilos
            // Son Decenas De Shares Por Segundo Al Arrancar Y La Pool Rechazaba La
            // Mitad. Con Hilos x 0.004 ( 8 Hilos, 0.032; 1 Hilo Tipo Atom, 0.004 )
            // Arranco Ya Bien Y Luego Afino Con Mi Hashrate Real.
            suggestedDiff_ = std::max(0.00015, threadCount_ * 0.004);
            stats_.suggestedDifficulty = suggestedDiff_;
            {
                // Si La Pool Ya Me Puso Mas Durante El Subscribe, No Le
                // Pido Menos: Envio Su Dificultad, Que Bajarla No Toca.
                double envio = std::max(suggestedDiff_,
                                        stats_.poolDifficulty.load());
                if (!std::isfinite(envio) || envio <= 0)
                    envio = suggestedDiff_;
                char buf[160];
                snprintf(buf, sizeof buf,
                         "{\"id\":3,\"method\":\"mining.suggest_difficulty\",\"params\":[%.10g]}",
                         envio);
                if (!sendLine(buf))
                    logDiag("Suggest_Difficulty Inicial No Se Pudo Enviar");
                else
                    suggestPendiente_ = true;
                if (suggestPendiente_.load())
                    logDiag("-> mining.suggest_difficulty id=3 params=[" +
                            std::to_string(envio) + "] (Inicial, " +
                            std::to_string(threadCount_) + " Hilos)");
            }
            if (cfg_.walletIsExample())
                stats_.setStatus("Aviso: Wallet De Ejemplo. Cambiala En config.ini");
            else
                stats_.setStatus("Conectado. Esperando Trabajo De La Pool...");

            auto lastTx = std::chrono::steady_clock::now();
            auto connectedAt = lastTx;
            auto lastSuggestCheck = lastTx;
            bool authorizeFailed = false;
            while (running_)
            {
                if (socketDead_)
                    break;
                int64_t nowMs = steadyMs();
                if (authorizedSession_.load() == sessionGen_.load())
                    authorizeBackoffSec = 5;
                else if (authorizeRejectedFinal_.load() ||
                         (authorizeDeadlineMs_.load() > 0 &&
                          nowMs > authorizeDeadlineMs_.load()))
                {
                    logDiag(authorizeRejectedFinal_.load()
                                ? "Authorize Rechazado Sin Worker Tambien, "
                                  "Reconectando Con Espera"
                                : "Authorize Sin Respuesta En 15 S, "
                                  "Reconectando Con Espera");
                    stats_.setStatus("Pool No Autoriza. Reintentando...");
                    authorizeFailed = true;
                    break;
                }
                // Conexion Zombi: El Socket Parece Vivo Pero La Pool
                // No Manda Nada. Sin Datos En 5 Minutos O Sin Trabajo
                // Nuevo En 30, Reconecto Y Pido Plantilla Fresca.
                if (nowMs - lastRxMs_.load() > 300000)
                {
                    logDiag("Sin Datos De La Pool En 5 Minutos, Reconectando");
                    break;
                }
                if (nowMs - lastNotifyMs_.load() > 1800000)
                {
                    logDiag("Sin Trabajo Nuevo De La Pool En 30 Minutos, "
                            "Reconectando");
                    break;
                }
                if (authorizedSession_.load() == sessionGen_.load() &&
                    std::chrono::steady_clock::now() - connectedAt >
                        std::chrono::seconds(120))
                {
                    bool haveJob;
                    {
                        std::lock_guard<std::mutex> lk(jobMutex_);
                        haveJob = job_.valid;
                    }
                    if (!haveJob)
                    {
                        logDiag("Autorizado Pero Sin Trabajo De La Pool En "
                                "2 Minutos, Reconectando");
                        break;
                    }
                }
                // Mi Suelo Aprendido Baja Solo: Tras 5 Minutos Sin
                // Rechazos Por Dificultad Baja Lo Parto Por La Mitad,
                // Hasta Llegar A Lo Que Manda La Pool O Lo Que Pido Yo.
                if (submitDiffFloor_.load() > 0 &&
                    nowMs - lastLowDiffRejectMs_ > 300000 &&
                    nowMs - lastFloorDecayMs_ > 300000)
                {
                    lastFloorDecayMs_ = nowMs;
                    double base = stats_.poolDifficulty.load();
                    if (!poolMandaDificultad_.load())
                        base = std::max(base,
                                        stats_.suggestedDifficulty.load());
                    double floorNow = submitDiffFloor_.load() / 2.0;
                    if (floorNow <= base)
                        floorNow = 0;
                    submitDiffFloor_ = floorNow;
                    {
                        std::lock_guard<std::mutex> lk(jobMutex_);
                        if (job_.valid)
                        {
                            job_.difficulty = effectiveSubmitDifficulty();
                            job_.seq = ++jobSeq_;
                        }
                    }
                    logDiag("Suelo De Envio Bajado A " +
                            std::to_string(floorNow) +
                            " Tras 5 Minutos Sin Rechazos Por Dificultad Baja");
                }
                // A Los 20 s, Con El Hashrate Ya Estable, Si La Dificultad Que Me Toca
                // Difiere x1.5 O Mas De La Que Tengo, Mando La Nueva. Asi Un Atom Pide
                // 0.0019 Y Mi i5 0.045, Sin Inundar La Pool De Shares.
                if (std::chrono::steady_clock::now() - lastSuggestCheck >
                        std::chrono::seconds(10) &&
                    std::chrono::steady_clock::now() - connectedAt >
                        std::chrono::seconds(20) &&
                    stats_.authorized.load() && stats_.hashrate.load() > 0)
                {
                    lastSuggestCheck = std::chrono::steady_clock::now();
                    double want = computeSuggestedDifficulty();
                    if (want >= suggestedDiff_ * 1.5 || want <= suggestedDiff_ / 1.5)
                    {
                        int id = nextId_++;
                        char buf[160];
                        snprintf(buf, sizeof buf,
                                 "{\"id\":%d,\"method\":\"mining.suggest_difficulty\",\"params\":[%.10g]}",
                                 id, want);
                        if (sendLine(buf))
                        {
                            logDiag("-> mining.suggest_difficulty id=" +
                                    std::to_string(id) + " Params=[" +
                                    std::to_string(want) + "] para " +
                                    formatHashrate(stats_.hashrate.load()) +
                                    " (~1 Share Cada 8 S)");
                            suggestedDiff_ = want;
                            stats_.suggestedDifficulty = want;
                            suggestPendiente_ = true;
                            {
                                std::lock_guard<std::mutex> lk(jobMutex_);
                                if (job_.valid)
                                {
                                    job_.difficulty = effectiveSubmitDifficulty();
                                    job_.seq = ++jobSeq_;
                                }
                            }
                            lastTx = std::chrono::steady_clock::now();
                        }
                    }
                }
                if (!readLineTimeout(buffer, line, 5000))
                {
                    if (sock_ < 0 || socketDead_)
                        break;
                    // Keepalive Como El Firmware ( KEEPALIVE_TIME_ms=30000 ): suggest_difficulty Periodico
                    // Con La Sugerencia Vigente.
                    if (std::chrono::steady_clock::now() - lastTx >
                        std::chrono::seconds(30))
                    {
                        int id = nextId_++;
                        double envio = std::max(
                            suggestedDiff_, stats_.poolDifficulty.load());
                        if (!std::isfinite(envio) || envio <= 0)
                            envio = suggestedDiff_;
                        char buf[160];
                        snprintf(buf, sizeof buf,
                                 "{\"id\":%d,\"method\":\"mining.suggest_difficulty\",\"params\":[%.10g]}",
                                 id, envio);
                        if (!sendLine(buf))
                            break;
                        logDiag("-> Keepalive suggest_difficulty " +
                                    std::to_string(envio),
                                false);
                        lastTx = std::chrono::steady_clock::now();
                    }
                    // Socket Muerto? El Timeout Tambien Devuelve False, Asi Que Lo Miro En
                    // La Siguiente Vuelta Con Un Recv Sin Bloquear: Si La Pool Cerro, Ahi
                    // Se Ve Y Salgo.
                    continue;
                }
                if (!line.empty())
                    handleLine(line);
            }
            stats_.connected = false;
            resetSessionState();
            closeSocket();
            if (running_)
            {
                int delaySec = authorizeFailed ? authorizeBackoffSec : 5;
                stats_.setStatus("Conexion Perdida. Reintentando En " +
                                 std::to_string(delaySec) + " S...");
                logDiag("Conexion Perdida, Reintentando En " +
                        std::to_string(delaySec) + " S");
                for (int i = 0; i < delaySec * 10 && running_; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (authorizeFailed)
                    authorizeBackoffSec = std::min(60, authorizeBackoffSec * 2);
            }
        }
    }

    void StratumMiner::handleLine(const std::string &line)
    {
        // Primero Las Notificaciones De La Pool, Que Llevan "Method". Buscar
        // "\"Id\":1" A Secas Confundia Los Shares Con Id 10-19 Con El Subscribe
        // Y Los De 20-29 Con El Authorize. Un Lio.
        if (isMethod(line, "mining.set_difficulty"))
        {
            double d = 0;
            JsonVal params;
            if (parseParams(line, params) && params.type == JsonVal::Arr &&
                !params.arr.empty())
            {
                if (params.arr[0].type == JsonVal::Num)
                    d = params.arr[0].num;
                else if (params.arr[0].type == JsonVal::Str)
                    d = std::strtod(params.arr[0].str.c_str(), nullptr);
            }
            if (d > 0 && std::isfinite(d))
            {
                // Si Viene Despues De Mi Suggest, Es Su Respuesta:
                // Desde Aqui Manda Su Dificultad Y La Sugerida Ya
                // No Filtra Mis Shares.
                if (suggestPendiente_.exchange(false))
                    poolMandaDificultad_ = true;
                stats_.poolDifficulty = d;
                logDiag("<- mining.set_difficulty " + std::to_string(d));
                std::lock_guard<std::mutex> lk(jobMutex_);
                // La Del Job Tambien: Al Mandar Miro La Suya, Y Si Se
                // Queda La Vieja Alta El Share No Sale Aunque Ya Mine
                // A La Nueva.
                job_.poolDifficulty = d;
                job_.difficulty = effectiveSubmitDifficulty();
                // Si El Notify Llego Antes Que La Dificultad, Los Hilos Rehacen El Umbral Ya, Sin Esperar
                // Al Siguiente Job.
                if (job_.valid)
                    job_.seq = ++jobSeq_;
            }
            return;
        }
        if (isMethod(line, "mining.set_extranonce"))
        {
            JsonVal params;
            if (!parseParams(line, params) || params.type != JsonVal::Arr ||
                params.arr.empty() || params.arr[0].type != JsonVal::Str)
            {
                logDiag("<- mining.set_extranonce Descartado: Params No Es "
                        "[\"extranonce1\", Tamano], Linea: " +
                        line.substr(0, 200));
                return;
            }
            {
                std::lock_guard<std::mutex> lk(extranonceMutex_);
                extranonce1Hex_ = params.arr[0].str;
                if (params.arr.size() > 1)
                {
                    long long sz = 0;
                    if (jsonValToInt(params.arr[1], sz) && sz >= 0 && sz <= 16)
                        extranonce2Size_ = int(sz);
                }
                extranonceGen_++;
            }
            logDiag("<- mining.set_extranonce extranonce1=" + params.arr[0].str +
                    " Extranonce2_Size=" + std::to_string(extranonce2Size_.load()));
            std::lock_guard<std::mutex> lk(jobMutex_);
            if (job_.valid)
                job_.seq = ++jobSeq_;
            return;
        }
        if (isMethod(line, "mining.notify"))
        {
            // El Params Lo Leo Como JSON De Verdad. Contar Cadenas Sueltas Hasta El Final De La Linea
            // Fallaba Con Bitronics, Que Manda Params Primero Y "Id"/"Method" Despues: Esas Claves Se
            // Colaban Como Cadenas Extra Y version/nbits/ntime ( 4 Bytes ) Acababan Contados Como Ramas
            // Merkle. Resultado: Cada Notify DESCARTADO Y Hashrate 0.
            NotifyJob nj;
            std::string error;
            if (!parseMiningNotify(line, nj, error))
            {
                logDiag("<- mining.notify Descartado: " + error);
                return;
            }
            Job job;
            job.jobId = nj.jobId;
            auto prev = hexToBytes(nj.prevHashHex);
            if (prev.size() != 32)
            {
                logDiag("<- mining.notify Descartado: Prevhash De " +
                        std::to_string(prev.size()) + " bytes, job " + nj.jobId);
                return;
            }
            // Stratum Manda El Prevhash Con Las Palabras De 4 Bytes Invertidas, Hay Que Darle La Vuelta.
            for (int w = 0; w < 8; w++)
                for (int b = 0; b < 4; b++)
                    job.prevHash[w * 4 + b] = prev[w * 4 + (3 - b)];
            job.coinbase1 = hexToBytes(nj.coinbase1Hex);
            job.coinbase2 = hexToBytes(nj.coinbase2Hex);
            for (const auto &branchHex : nj.merkleHex)
            {
                auto branch = hexToBytes(branchHex);
                if (branch.size() != 32)
                {
                    logDiag("<- mining.notify Descartado: Rama Merkle De " +
                            std::to_string(branch.size()) + " bytes");
                    return;
                }
                std::array<uint8_t, 32> a{};
                memcpy(a.data(), branch.data(), 32);
                job.merkle.push_back(a);
            }
            job.version = hexToU32(nj.versionHex);
            job.nbits = hexToU32(nj.nbitsHex);
            job.ntime = hexToU32(nj.ntimeHex);
            job.session = sessionGen_.load();
            job.receivedMs = steadyMs();
            lastNotifyMs_ = job.receivedMs;
            {
                std::lock_guard<std::mutex> lk(jobMutex_);
                job.poolDifficulty = stats_.poolDifficulty.load();
                job.difficulty = effectiveSubmitDifficulty();
                job.valid = true;
                job.seq = ++jobSeq_;
                stats_.templates++;
                // Con clean_jobs=false La Pool Sigue Aceptando Shares
                // De Los Jobs Anteriores: Me Guardo Los Ultimos 8.
                // Con true, Fuera Todos.
                if (nj.cleanJobs)
                {
                    prevJobs_.clear();
                }
                else
                {
                    if (job_.valid && job_.jobId != job.jobId)
                        prevJobs_.push_back(job_);
                    prevJobs_.erase(
                        std::remove_if(prevJobs_.begin(), prevJobs_.end(),
                                       [&](const Job &old)
                                       { return old.jobId == job.jobId; }),
                        prevJobs_.end());
                    while (prevJobs_.size() > 8)
                        prevJobs_.erase(prevJobs_.begin());
                }
                job_ = job;
            }
            {
                std::lock_guard<std::mutex> lk(stats_.textMutex);
                stats_.jobId = job.jobId;
            }
            {
                static auto lastNotifyConsole = std::chrono::steady_clock::now() -
                                                std::chrono::seconds(60);
                bool toConsole = std::chrono::steady_clock::now() - lastNotifyConsole >
                                 std::chrono::seconds(10);
                if (toConsole)
                    lastNotifyConsole = std::chrono::steady_clock::now();
                logDiag("<- mining.notify Job " + job.jobId + " Plantilla " +
                            std::to_string(stats_.templates.load()) + " Merkle " +
                            std::to_string(job.merkle.size()) + " Dificultad " +
                            std::to_string(job.difficulty) + " Hashrate " +
                            formatHashrate(stats_.hashrate.load()),
                        toConsole);
            }
            return;
        }
        // Cualquier Otra Notificacion ( mining.ping, client.get_version... )
        // No Es Respuesta A Nada Mio. Antes Podia Colarse Como Respuesta Falsa
        // Al Subscribe. Si Llega Esperando El Subscribe, Lo Dejo En El Log.
        {
            JsonVal top;
            if (parseTopJson(line, top))
            {
                const JsonVal *method = top.find("method");
                if (method && method->type == JsonVal::Str &&
                    !method->str.empty())
                {
                    if (awaitingSubscribe_)
                        logDiag("<- Notificacion " + method->str +
                                " Durante La Espera Del Subscribe (Se Sigue "
                                "Esperando La Respuesta id=1), Linea: " +
                                line.substr(0, 200));
                    return;
                }
            }
        }
        int id = 0;
        std::string idError;
        if (!parseStratumResponseId(line, id, idError))
        {
            if (awaitingSubscribe_)
                logDiag("<- Linea Descartada Esperando El Subscribe: " +
                        idError + ", linea: " + line.substr(0, 300));
            return;
        }
        if (id == 1)
        {
            if (!awaitingSubscribe_)
            {
                logDiag("<- Respuesta id=1 Fuera Del Subscribe, Ignorada");
                return;
            }
            // La Respuesta Al Subscribe La Guardo Tal Cual ( Cortada A 500, Sin
            // Wallet Ni Secretos ) Para Que En El Log Se Vea Que Mando La Pool.
            logDiag("<- Subscribe Respuesta Cruda: " + line.substr(0, 500) +
                    (line.size() > 500 ? "...[Truncada]" : ""));
            SubscribeResult sub;
            std::string error;
            if (!parseSubscribeResponse(line, sub, error))
            {
                subscribeRejected_ = true;
                subscribeError_ = error;
                logDiag("<- Subscribe Descartado/Rechazado: " + error +
                        " (UA=" + currentUa_ + ")");
                return;
            }
            {
                std::lock_guard<std::mutex> lk(extranonceMutex_);
                extranonce1Hex_ = sub.extranonce1Hex;
                extranonceGen_++;
            }
            extranonce2Size_ = sub.extranonce2Size;
            subscribeDone_ = true;
            {
                // Si El Notify Llego ANTES Que Esta Respuesta, El Job Se Construyo Sin Extranonce1: Se
                // Rehace Ya, Sin Esperar Al Siguiente Template, Que Los Shares Saldrian Invalidos.
                std::lock_guard<std::mutex> lk(jobMutex_);
                if (job_.valid)
                    job_.seq = ++jobSeq_;
            }
            logDiag("<- Subscribe OK Extranonce1=" +
                    (sub.extranonce1Hex.empty() ? std::string("(Vacio)")
                                                : sub.extranonce1Hex) +
                    " Extranonce2_Size=" + std::to_string(sub.extranonce2Size) +
                    " UA=" + currentUa_);
            return;
        }
        if (awaitingSubscribe_)
        {
            logDiag("<- Respuesta id=" + std::to_string(id) +
                    " Durante La Espera Del Subscribe (No Es El id=1), Linea: " +
                    line.substr(0, 200));
            return;
        }
        if (id == authorizeId_)
        {
            bool ok = responseIsOk(line);
            if (ok)
            {
                stats_.authorized = true;
                authorizedSession_ = sessionGen_.load();
                authorizeDeadlineMs_ = 0;
                logDiag("<- Authorize Aceptado Como " +
                        (workerFallback_.load()
                             ? maskedWallet() + " (Solo Wallet)"
                             : maskedWallet() + "." + effectiveWorker()));
                if (!cfg_.walletIsExample())
                    stats_.setStatus("Autorizado. Minando A Lo Que De El Movil.");
            }
            else if (!workerFallback_.load())
            {
                // La Pool No Acepta wallet.worker: Reintento Solo Con La Wallet, Como
                // En Mi Firmware, Y Me Acuerdo Para Esta Sesion.
                workerFallback_ = true;
                {
                    std::lock_guard<std::mutex> lk(stats_.textMutex);
                    stats_.workerName = "(solo wallet)";
                }
                logDiag("<- Authorize Con Worker " + effectiveWorker() +
                        " Rechazado, Reintento Solo Con La Wallet. Respuesta: " +
                        line.substr(0, 200));
                authorizeId_ = nextId_++;
                authorizeDeadlineMs_ = steadyMs() + 15000;
                if (!sendLine("{\"params\": [\"" + jsonEscape(cfg_.wallet) +
                              "\", \"" + jsonEscape(cfg_.password) +
                              "\"], \"id\": " +
                              std::to_string(authorizeId_) +
                              ", \"method\": \"mining.authorize\"}"))
                    authorizeRejectedFinal_ = true;
                logDiag("-> mining.authorize id=" + std::to_string(authorizeId_) +
                        " User=" + maskedWallet() + " (Fallback Sin Worker)");
            }
            else
            {
                stats_.authorized = false;
                // Sin Worker Tampoco: El Bucle De Red Corta Y Reconecta
                // Con Espera, No Sigo Minando A Ciegas.
                authorizeRejectedFinal_ = true;
                logDiag("<- Authorize Rechazado Tambien Solo Con Wallet, Respuesta Pool: " +
                        line.substr(0, 200));
                stats_.setStatus("Pool Rechazo La Autorizacion ( Wallet? ). Revisa config.ini");
            }
            return;
        }
        if (id == 3)
            return;
        // Saco El Pendiente Y Suelto El Cerrojo Antes De Procesar:
        // Con El Cerrojo Puesto Y Pidiendo jobMutex_ Dentro, Un Hilo
        // Minero Mandando Un Share Me Podia Dejar Bloqueado.
        PendingShare pending{};
        bool havePending = false;
        {
            std::lock_guard<std::mutex> lk(pendingMutex_);
            auto it = std::find_if(pendingShareIds_.begin(), pendingShareIds_.end(),
                                   [&](const PendingShare &pr)
                                   {
                                       return pr.id == id &&
                                              pr.session == sessionGen_.load();
                                   });
            if (it != pendingShareIds_.end())
            {
                pending = *it;
                havePending = true;
                pendingShareIds_.erase(it);
            }
        }
        if (!havePending)
            return;
        bool is32bit = pending.is32bit;
        // A La Consola Como Mucho 1 Share Cada 2 s, Que Al Arrancar Pueden Ser
        // Unos 16/s. En Mi Log Van Todos, Y Los De 32 Bits Se Cuentan Siempre.
        static auto lastShareConsole = std::chrono::steady_clock::now() -
                                       std::chrono::seconds(60);
        bool shareToConsole =
            std::chrono::steady_clock::now() - lastShareConsole >
            std::chrono::seconds(2);
        if (shareToConsole)
            lastShareConsole = std::chrono::steady_clock::now();
        if (responseIsOk(line))
        {
            stats_.sharesAccepted++;
            if (is32bit)
                stats_.shares32bit++;
            stats_.lastShareEpoch = nowEpoch();
            // Si La Pool Acepta Un Share Por Debajo De Mi Suelo
            // Aprendido, El Suelo Estaba Mal: Lo Bajo A Esa
            // Dificultad, Que Es Lo Que La Pool Acaba De Demostrar.
            if (pending.shareDiff > 0 &&
                submitDiffFloor_.load() > pending.shareDiff)
            {
                submitDiffFloor_ = pending.shareDiff;
                std::lock_guard<std::mutex> lk(jobMutex_);
                if (job_.valid)
                {
                    job_.difficulty = effectiveSubmitDifficulty();
                    job_.seq = ++jobSeq_;
                }
            }
            logDiag("<- Share Aceptado id=" + std::to_string(id) +
                        " Aceptados=" + std::to_string(stats_.sharesAccepted.load()) +
                        " Enviados=" + std::to_string(stats_.sharesSent.load()) +
                        (is32bit ? " Es 32-Bit, 32-Bit Shares=" +
                                       std::to_string(stats_.shares32bit.load())
                                 : " 32-Bit Shares=" +
                                       std::to_string(stats_.shares32bit.load())),
                    shareToConsole || is32bit);
        }
        else
        {
            stats_.sharesRejected++;
            // El Motivo Que Devuelve La Pool, Entero En El Log: Sin El
            // No Hay Forma De Saber Si Es Dificultad Baja, Job Viejo,
            // Duplicado O Que. Y Si Es Dificultad Baja, Lo Aprendo: Doblo Mi
            // Suelo De Envio Para No Seguir Mandando Shares Que La
            // Pool Va A Tirar. Luego El Suelo Baja Solo Con El Tiempo
            // Y Tiene Tope Segun Mi Hashrate, Que Antes Se Quedaba
            // Arriba Para Siempre Y No Mandaba Nada.
            bool lowDiff = esRechazoDificultadBaja(line);
            logDiag("<- Share Rechazado id=" + std::to_string(id) +
                        " Rechazados=" + std::to_string(stats_.sharesRejected.load()) +
                        " Motivo Pool: " + line.substr(0, 300),
                    shareToConsole);
            if (lowDiff)
            {
                lastLowDiffRejectMs_ = steadyMs();
                double floorNow = std::min(
                    std::max({effectiveSubmitDifficulty() * 2.0,
                              submitDiffFloor_.load() * 2.0,
                              pending.shareDiff * 2.0}),
                    1024.0);
                submitDiffFloor_ = floorNow;
                {
                    std::lock_guard<std::mutex> lk(jobMutex_);
                    if (job_.valid)
                    {
                        job_.difficulty = effectiveSubmitDifficulty();
                        job_.seq = ++jobSeq_;
                    }
                }
                logDiag("Pool Rechaza Por Dificultad Baja: Suelo De Envio "
                        "Subido A " +
                        std::to_string(floorNow) +
                        " (Pool " + std::to_string(stats_.poolDifficulty.load()) +
                        ", Sugerida " +
                        std::to_string(stats_.suggestedDifficulty.load()) + ")");
            }
        }
    }

    void StratumMiner::submitShare(const Job &job, uint32_t extranonce2, uint32_t ntime,
                                   uint32_t nonce, double shareDiff, bool is32bit,
                                   bool isBlock, uint64_t extranonceGen)
    {
        // Sin Subscribe No Tengo Extranonce1 Y Sin Authorize La Pool
        // Me Rechaza Todo: Esos Shares No Salen. Y Los De Una Sesion
        // Anterior Tampoco, Que Su Extranonce Ya No Es El De Ahora.
        if (!subscribeDone_.load() ||
            authorizedSession_.load() != job.session ||
            sessionGen_.load() != job.session)
            return;
        {
            std::lock_guard<std::mutex> lk(extranonceMutex_);
            if (extranonceGen != extranonceGen_)
                return; // Minado Con Un Extranonce Que Ya No Vale
        }
        // Ultima Red: Si La Dificultad Efectiva Subio Despues De Minar Este
        // Share ( Sugerencia Nueva O Suelo Aprendido ), No Se Manda A Morir.
        // Un Bloque Si Sale Siempre: Cumple La Red, Que Es Lo Que Cuenta.
        if (!isBlock && shareDiff < effectiveSubmitDifficultyFor(job))
            return;
        const int en2Size = std::clamp(extranonce2Size_.load(), 0, 16);
        const std::string user = userName();
        uint8_t en2[16] = {0};
        for (int i = 0; i < en2Size; i++)
            en2[i] = extranonce2Byte(extranonce2, en2Size, i);
        uint8_t nt[4] = {uint8_t(ntime >> 24), uint8_t(ntime >> 16),
                         uint8_t(ntime >> 8), uint8_t(ntime)};
        uint8_t nn[4] = {uint8_t(nonce >> 24), uint8_t(nonce >> 16),
                         uint8_t(nonce >> 8), uint8_t(nonce)};
        // Ni Duplicados: Mismo Job, Extranonce2, ntime Y Nonce Solo
        // Sale Una Vez. Asi Un Bloque Cuenta Una Sola Vez Aunque Lo
        // Encuentren Dos Hilos A La Vez.
        std::string clave = job.jobId + "/" + std::to_string(extranonce2) +
                            "/" + std::to_string(ntime) + "/" +
                            std::to_string(nonce) + "/" +
                            std::to_string(extranonceGen);
        int id = 0;
        bool sentOk = false;
        uint64_t sentNow = 0;
        uint64_t validsNow = 0;
        {
            // Todo El Envio Con submitMutex_: Si La Sesion Cambia A
            // Mitad, O Este Share Salio En La Suya O No Sale.
            std::lock_guard<std::mutex> lkSubmit(submitMutex_);
            if (sessionGen_.load() != job.session ||
                authorizedSession_.load() != job.session)
                return;
            // Job Viejo De Verdad: Ni El Actual Ni Los Que La Pool
            // Dejo Vivos Con clean_jobs=false. Ese No Se Envia Ni Cuenta.
            {
                std::lock_guard<std::mutex> lk(jobMutex_);
                bool aceptable = job_.valid && job_.jobId == job.jobId;
                if (!aceptable)
                    for (const Job &old : prevJobs_)
                        if (old.jobId == job.jobId)
                        {
                            aceptable = true;
                            break;
                        }
                // Un Bloque Se Manda Aunque El Job Ya No Este En La
                // Lista: Si El clean_jobs Era Solo Plantilla Nueva
                // Sobre El Mismo Bloque Anterior, La Pool Todavia Lo
                // Puede Cobrar. Que Decida Ella, No Yo Tirandolo.
                if (!aceptable && !isBlock)
                    return;
            }
            {
                std::lock_guard<std::mutex> lk(sentSharesMutex_);
                if (!sentShares_.insert(clave).second)
                    return;
                if (sentShares_.size() > 200000)
                    sentShares_.clear();
            }
            id = nextId_++;
            {
                std::lock_guard<std::mutex> lk(pendingMutex_);
                pendingShareIds_.push_back(
                    {id, is32bit, shareDiff, job.session});
                if (pendingShareIds_.size() > 1000)
                    pendingShareIds_.erase(pendingShareIds_.begin());
            }
            bool sent = sendLine(
                "{\"id\":" + std::to_string(id) +
                ",\"method\":\"mining.submit\",\"params\":[\"" +
                jsonEscape(user) + "\",\"" + jsonEscape(job.jobId) +
                "\",\"" + bytesToHex(en2, size_t(en2Size)) + "\",\"" +
                bytesToHex(nt, 4) + "\",\"" + bytesToHex(nn, 4) + "\"]}");
            if (!sent)
            {
                // No Salio: No Cuenta Como Enviado Ni Como Bloque, Y
                // Fuera El Pendiente Y La Marca De Duplicado.
                {
                    std::lock_guard<std::mutex> lk(pendingMutex_);
                    pendingShareIds_.erase(
                        std::remove_if(pendingShareIds_.begin(),
                                       pendingShareIds_.end(),
                                       [&](const PendingShare &pr)
                                       { return pr.id == id; }),
                        pendingShareIds_.end());
                }
                {
                    std::lock_guard<std::mutex> lk(sentSharesMutex_);
                    sentShares_.erase(clave);
                }
            }
            else
            {
                sentOk = true;
                sentNow = ++stats_.sharesSent;
                // Bloque De Red Enviado: Suma Una Vez, En RAM Como
                // Siempre. Al Reiniciar Vuelve A Cero Y No Hay Fiesta
                // Repetida.
                if (isBlock)
                    validsNow = ++stats_.valids;
            }
        }
        if (!sentOk)
        {
            if (isBlock)
                logDiag("Bloque Valido Encontrado Pero No Se Pudo "
                        "Enviar A La Pool, Job " +
                        job.jobId);
            return;
        }
        if (isBlock)
            logDiag("Bloque Valido Encontrado Y Enviado A La Pool, Job " +
                    job.jobId + " Validos=" + std::to_string(validsNow));
        {
            static std::atomic<int64_t> lastSubmitConsole{0};
            int64_t now = nowEpoch();
            int64_t prev = lastSubmitConsole.load();
            bool toConsole = now - prev >= 2 &&
                             lastSubmitConsole.compare_exchange_strong(prev, now);
            logDiag("-> mining.submit id=" + std::to_string(id) + " Job " + job.jobId +
                        " Dificultad Share " + std::to_string(shareDiff) +
                        " Enviados=" + std::to_string(sentNow) +
                        (is32bit ? " (candidato 32-bit)" : ""),
                    toConsole || isBlock);
        }
        double prevBest = stats_.bestDifficulty.load();
        while (shareDiff > prevBest &&
               !stats_.bestDifficulty.compare_exchange_weak(prevBest, shareDiff))
        {
        }
    }

#if defined(__ANDROID__)
    // Fijo Cada Hilo Minero A Su Nucleo, Los Grandes Primero Segun La
    // Frecuencia Maxima Que Dice El Kernel. Sin Esto El Planificador De
    // Android Mueve Los Hilos Y A Veces Deja Un Nucleo Grande Mirando.
    static void fijaHiloANucleo(int index)
    {
        static std::vector<int> orden = [] {
            std::vector<std::pair<long, int>> v;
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
                v.push_back({khz, i});
            }
            std::sort(v.begin(), v.end(),
                      [](auto &a, auto &b) { return a.first > b.first; });
            std::vector<int> o;
            for (auto &e : v) o.push_back(e.second);
            return o;
        }();
        if (index < 0 || index >= int(orden.size())) return;
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(orden[index], &set);
        sched_setaffinity(0, sizeof set, &set);
    }
#endif
    void StratumMiner::workerLoop(int index)
    {
        // Una Excepcion En Un Hilo Minero No Me Mata La App: Lo
        // Apunto, Espero Un Segundo Y Vuelvo A Minar.
        while (running_)
        {
            try
            {
                workerLoopInner(index);
                break;
            }
            catch (...)
            {
                try
                {
                    logDiag("Error Interno En Un Hilo Minero, Reintentando");
                }
                catch (...)
                {
                }
                for (int i = 0; i < 10 && running_; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
    }

    void StratumMiner::workerLoopInner(int index)
    {
#if defined(__ANDROID__)
        fijaHiloANucleo(index);
        // Prioridad Baja De Fondo, Como Prime95 En El PC: Si La App O
        // El Sistema Quieren CPU, El Minero Cede Al Instante Y No Sale
        // El Cartel De No Responde. Si Nadie Quiere Nada, Mina A Tope
        // Igual, Que El Planificador Le Da Los Nucleos Enteros.
        setpriority(PRIO_PROCESS, 0, 10);
#endif
        uint64_t seenSeq = 0;
        Job job;
        uint32_t extranonce2 = 0;
        uint32_t currentNtime = 0;
        uint64_t extranonceGenLocal = 0;
        MinerJobCore core{};
        uint64_t threshold = ~0ULL;     // Para Escanear
        uint64_t poolThreshold = ~0ULL; // Para Mandar A La Pool
        bool haveWork = false;

        auto rebuild = [&]()
        {
            // Coinbase = Coinbase1 + Extranonce1 + Extranonce2 + Coinbase2
            std::string en1Hex;
            {
                std::lock_guard<std::mutex> lk(extranonceMutex_);
                en1Hex = extranonce1Hex_;
                extranonceGenLocal = extranonceGen_;
            }
            const int en2Size = std::clamp(extranonce2Size_.load(), 0, 16);
            auto en1 = hexToBytes(en1Hex);
            std::vector<uint8_t> coinbase;
            coinbase.insert(coinbase.end(), job.coinbase1.begin(), job.coinbase1.end());
            coinbase.insert(coinbase.end(), en1.begin(), en1.end());
            for (int i = 0; i < en2Size; i++)
                coinbase.push_back(extranonce2Byte(extranonce2, en2Size, i));
            coinbase.insert(coinbase.end(), job.coinbase2.begin(), job.coinbase2.end());
            uint8_t root[32];
            sha256d(coinbase.data(), coinbase.size(), root);
            for (auto &branch : job.merkle)
            {
                uint8_t buf[64];
                memcpy(buf, root, 32);
                memcpy(buf + 32, branch.data(), 32);
                sha256d(buf, 64, root);
            }
            uint8_t header[80] = {0};
            auto putLE = [&](int off, uint32_t v)
            {
                header[off] = uint8_t(v);
                header[off + 1] = uint8_t(v >> 8);
                header[off + 2] = uint8_t(v >> 16);
                header[off + 3] = uint8_t(v >> 24);
            };
            putLE(0, job.version);
            memcpy(header + 4, job.prevHash, 32);
            memcpy(header + 36, root, 32);
            putLE(68, currentNtime);
            putLE(72, job.nbits);
            core = prepareHeader(header);
            poolThreshold = difficultyThreshold(job.difficulty);
            // Escaneo Hasta La Dificultad Menor Entre La De La Pool Y
            // La De Red: Si La Pool Pidiera Mas Que La Red, Un Bloque
            // No Se Me Puede Quedar Fuera Del Escaneo.
            double scanDiff = job.difficulty;
            long double netDiff = nbitsDifficulty(job.nbits);
            if (netDiff > 0 && netDiff < (long double)scanDiff)
                scanDiff = double(netDiff);
            threshold = difficultyThreshold(scanDiff);
            haveWork = true;
        };

        uint32_t nonce = 0;
        while (running_)
        {
            // Fuera De Mi Horario No Mino Nada: Duermo A Trozos Cortos Mirando Si Vuelve
            // El Horario O Si Toca Parar, Y La CPU Queda Libre Para Lo Que Sea.
            if (paused_)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            uint64_t seq = jobSeq_.load();
            if (seq != seenSeq || !haveWork)
            {
                {
                    std::lock_guard<std::mutex> lk(jobMutex_);
                    job = job_;
                }
                seenSeq = seq;
                if (!job.valid)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    continue;
                }
                extranonce2 = extranonce2Counter_.fetch_add(1);
                nonce = 0;
                currentNtime = job.ntime;
                rebuild();
            }
            if (!job.valid)
            {
                // Sin Job No Mino El Anterior A Escondidas: Espero.
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            // Job Largo Sin Notify Nuevo: Ruedo El ntime Con El Tiempo
            // Que Ha Pasado Desde Que Llego, Como Permite Stratum, Con
            // Tope De Una Hora. Con El ntime Viejo La Pool Acaba
            // Rechazando Por Tiempo Y Un Bloque Saldria Con Hora Mala.
            // Solo En Jobs De Mas De Un Minuto, Que En Los Normales
            // No Toco Nada.
            {
                int64_t elapsedSec = (steadyMs() - job.receivedMs) / 1000;
                if (elapsedSec > 60)
                {
                    uint32_t rolled = job.ntime +
                                      uint32_t(std::min<int64_t>(elapsedSec, 3600));
                    if (rolled != currentNtime)
                    {
                        currentNtime = rolled;
                        rebuild();
                    }
                }
            }
            // 65536 Nonces Antes De Mirar Si Hay Job Nuevo. Cada Hilo Prueba Los
            // Suyos ( Index, Index+Hilos, Index+2*Hilos... ) Y Mi Motor Los
            // Procesa Por Lotes, Sin Que Dos Hilos Prueben El Mismo.
            const int kBatch = 65536;
            const int kChunk = 64;
            // Los Hashes Se Apuntan Cada 1024, No Al Final De Los 65536: Apuntando Solo Al
            // Final, Con Prioridad Baja Y Usando El PC El Contador Entraba A Trompicones Y El
            // Hashrate De Pantalla Tardaba En Recuperarse Tras Un Bajon. Un Atomic Cada 1024
            // Hashes No Cuesta Nada Al Lado De Minarlos.
            int hashesSinApuntar = 0;
            uint32_t nonces[kChunk];
            uint8_t hashes[kChunk][32];
            for (int done = 0; done < kBatch && running_ && !paused_; done += kChunk)
            {
                if (uint64_t(nonce) + uint64_t(kChunk) > 0xFFFFFFFFull)
                {
                    extranonce2 = extranonce2Counter_.fetch_add(1);
                    nonce = 0;
                    rebuild();
                }
                // Nonces Seguidos: Cada Hilo Tiene Su Extranonce2, No Se Pisan
                // Aunque Prueben Los Mismos Nonces, Y Seguidos El Motor NEON
                // Los Carga De Una Vez.
                for (int i = 0; i < kChunk; i++)
                    nonces[i] = nonce + uint32_t(i);
                // Escaneo Con Corte Temprano: Solo Vuelven Los Que Pasan
                // El Umbral, Los Demas Ni Terminan El Segundo Hash.
                int candIdx[kChunk];
                int nCand = scanHeaderNonces(engine_, core, nonces, kChunk,
                                             threshold, candIdx, hashes);
                for (int c = 0; c < nCand; c++)
                {
                    int i = candIdx[c];
                    uint64_t top = hashTop64(hashes[c]);
                    // Bloque De Verdad: Hash Entero Contra El Target
                    // Del nbits De Este Job, Sin Flotantes.
                    bool isBlock = hashMeetsNbits(hashes[c], job.nbits);
                    if (isBlock || top < poolThreshold ||
                        (top == poolThreshold &&
                         hashMeetsDifficulty(hashes[c], job.difficulty)))
                    {
                        double diff = double(hashDifficulty(hashes[c]));
                        // Mi Share De 32 Bits, Como En Mi Firmware: Hash[29]==0 Y
                        // Hash[28]==0. Solo Suma Si La Pool Lo Acepta, Como Mi Shares++ De La
                        // Placa.
                        submitShare(job, extranonce2, currentNtime, nonces[i],
                                    diff,
                                    hashes[c][29] == 0 && hashes[c][28] == 0,
                                    isBlock, extranonceGenLocal);
                    }
                }
                nonce += uint32_t(kChunk);
                hashesSinApuntar += kChunk;
                if (hashesSinApuntar >= 1024)
                {
                    stats_.totalHashes.fetch_add(uint64_t(hashesSinApuntar),
                                                 std::memory_order_relaxed);
                    hashesSinApuntar = 0;
                }
            }
            if (hashesSinApuntar > 0)
                stats_.totalHashes.fetch_add(uint64_t(hashesSinApuntar),
                                             std::memory_order_relaxed);
        }
    }

    void StratumMiner::statsLoop()
    {
        while (running_)
        {
            try
            {
                statsLoopInner();
                break;
            }
            catch (...)
            {
                try
                {
                    logDiag("Error Interno En Las Estadisticas, Reintentando");
                }
                catch (...)
                {
                }
                for (int i = 0; i < 10 && running_; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
    }

    void StratumMiner::statsLoopInner()
    {
#if defined(__ANDROID__)
        setpriority(PRIO_PROCESS, 0, 5); // Red Y Cuentas, Sin Prisa
#endif
        // La Base Arranca En El Contador De AHORA, No En Cero. Si Este Hilo
        // Renace Con El Minero Ya Caliente ( Reinicio Desde La Web, Que Ya No
        // Existe, O Lo Que Sea ), Dividir Todo Lo Acumulado Entre 1 Segundo
        // Daba Un MAX Falso De Cientos De MH/s Que Se Quedaba Guardado.
        uint64_t lastHashes = stats_.totalHashes.load();
        auto lastTime = std::chrono::steady_clock::now();
        // El MAX/MIN Con Ventana De 10 s: Un Pico De 1 s No Es Mi Hashrate, Es
        // La Medida Que Salta. Y Solo Apunto Tras 10 s Minando, Que El
        // Arranque No Es Ni MAX Ni MIN.
        std::deque<std::pair<std::chrono::steady_clock::time_point, uint64_t>>
            ventana;
        int segundosMinando = 0;
        while (running_)
        {
            // Duermo A Trozos De 100 ms Mirando Si Toca Parar: De Un Tirón De 1 Segundo, Al
            // Cerrar El Programa Tocaba Esperar A Que Este Hilo Despertara Para Poder Salir.
            for (int i = 0; i < 10 && running_; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (!running_)
                break;
            // Fuera De Horario Mi Hashrate Es Cero Y Limpio La Ventana Del
            // MAX/MIN, Que Si No Al Volver Salen Picos Falsos.
            if (paused_)
            {
                stats_.hashrate = 0;
                lastHashes = stats_.totalHashes.load();
                lastTime = std::chrono::steady_clock::now();
                ventana.clear();
                segundosMinando = 0;
                continue;
            }
            auto now = std::chrono::steady_clock::now();
            double secs = std::chrono::duration<double>(now - lastTime).count();
            uint64_t hashes = stats_.totalHashes.load();
            // Dt Raro ( Suspension Del PC, Hilo Parado ) O Contador Que Va
            // Para Atras: Esa Muestra No Vale, Se Pone La Base Aqui Y A Otra.
            if (secs < 0.5 || secs > 2.5 || hashes < lastHashes)
            {
                lastHashes = hashes;
                lastTime = now;
                ventana.clear();
                segundosMinando = 0;
                continue;
            }
            double rate = double(hashes - lastHashes) / secs;
            double prev = stats_.hashrate.load();
            // Mi Media: Lo Nuevo Pesa 0,75 Y Lo De Antes 0,25. Tras Un Bajon Por
            // Usar El PC, En 1 Segundo Ya Marca El 75% De Lo Real Y En 3 Casi Todo,
            // Sin Saltar Como Loco. El MAX/MIN Sigue Con Su Ventana De 10 s.
            stats_.hashrate = prev == 0 ? rate : prev * 0.25 + rate * 0.75;
            if (rate > 0)
            {
                segundosMinando++;
                ventana.emplace_back(now, hashes);
                while (ventana.size() > 1 &&
                       std::chrono::duration<double>(now - ventana.front().first)
                               .count() > 10.0)
                    ventana.pop_front();
                double span = std::chrono::duration<double>(
                                  now - ventana.front().first)
                                  .count();
                if (segundosMinando >= 10 && span >= 5.0)
                {
                    double ventanaRate =
                        double(hashes - ventana.front().second) / span;
                    // Salto Imposible Contra Lo Que Venia Haciendo: No Se
                    // Apunta. El PC No Triplica Ni Cae A Un Tercio De Golpe;
                    // Si El Cambio Es De Verdad, La Media Lo Sigue En Segundos
                    // Y Entonces Ya Se Apunta.
                    if (ventanaRate > 0 && prev > 0 &&
                        ventanaRate <= prev * 3.0 &&
                        ventanaRate >= prev / 3.0)
                    {
                        // El Actual Que Enseno Es La Media De 1 s Y El
                        // MIN/MAX Salia De La Ventana De 10 s: En Un
                        // Bajon El Actual Quedaba Por Debajo Del MIN
                        // Y Eso No Puede Ser. Apunto Los Dos, El De
                        // Ventana Y El Actual, Y Asi Siempre
                        // MIN <= Actual <= MAX.
                        double actual = stats_.hashrate.load();
                        double alto = std::max(ventanaRate, actual);
                        double bajo = std::min(ventanaRate, actual);
                        if (alto > stats_.hashrateMax.load())
                            stats_.hashrateMax = alto;
                        if (stats_.hashrateMin.load() == 0 ||
                            bajo < stats_.hashrateMin.load())
                            stats_.hashrateMin = bajo;
                    }
                }
            }
            else
            {
                segundosMinando = 0;
                ventana.clear();
            }
            // El Historial Igual Que El MAX/MIN: Nada Hasta Llevar 10 s
            // Minando. Si Guardo Desde El Primer Segundo, El Arranque En
            // KH/s Se Queda En El Historial Y El ULT De La Estacion
            // Marca Un Minimo Que No Es El De Cuando Ya Minaba.
            if (segundosMinando >= 10)
            {
                std::lock_guard<std::mutex> lk(stats_.historyMutex);
                stats_.hashrateHistory.push_back(stats_.hashrate.load());
                if (stats_.hashrateHistory.size() > 1800)
                    stats_.hashrateHistory.erase(stats_.hashrateHistory.begin());
            }
            lastHashes = hashes;
            lastTime = now;
        }
    }
}