// M8AX - La SdCard: SdCard/M8AX-NerdMiner ( Ver sdcard.hpp )
#include "sdcard.hpp"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
namespace m8ax
{

    static const char *MESES[12] = {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio",
                                    "Julio", "Agosto", "Septiembre", "Octubre",
                                    "Noviembre", "Diciembre"};

    static std::tm localTm(std::time_t t)
    {
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        return tm;
    }

    std::string SdCard::root() const
    {
        return (fs::path(exeDir_) / "-M8AX-NerdMinerV2-PG-M8AX-Logs").string();
    }

    static fs::path carpetaMes(const std::string &root, const std::tm &tm)
    {
        char anio[32];
        snprintf(anio, sizeof anio, "M8AX-%04d", tm.tm_year + 1900);
        return fs::path(root) / anio / (std::string("M8AX-") + MESES[tm.tm_mon]);
    }

    bool SdCard::init()
    {
        std::error_code ec;
        fs::create_directories(carpetaMes(root(), localTm(std::time(nullptr))), ec);
        return fs::is_directory(root(), ec);
    }

    bool SdCard::guardaTelegram(const std::string &texto)
    {
        std::tm tm = localTm(std::time(nullptr));
        std::error_code ec;
        fs::path dir = carpetaMes(root(), tm);
        fs::create_directories(dir, ec);
        if (!fs::is_directory(dir, ec))
            return false;
        char nombre[64];
        snprintf(nombre, sizeof nombre, "M8AX-Telegram-%04d%02d%02d.TxT",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
        std::ofstream f(dir / nombre, std::ios::app | std::ios::binary);
        if (!f)
            return false;
        f << texto << "\n\n";
        f.flush();
        return bool(f);
    }

    std::string SdCard::espacioTexto() const
    {
        std::error_code ec;
        fs::space_info sp = fs::space(exeDir_, ec);
        if (ec)
            return "Espacio Libre En La SdCard - Sin Disco";
        char b[128];
        snprintf(b, sizeof b, "Espacio Libre En La SdCard - %llu/%llu MB",
                 (unsigned long long)(sp.available / 1048576ULL),
                 (unsigned long long)(sp.capacity / 1048576ULL));
        return b;
    }

    // UTF-8 De Verdad O Nada: Un %FF En La Web No Debe Tumbar Nada.
    static bool utf8Valido(const std::string &s)
    {
        for (size_t i = 0; i < s.size();)
        {
            unsigned char c = s[i];
            if (c == 0)
                return false;
            if (c < 0x80)
            {
                i++;
                continue;
            }
            int n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3
                    : (c & 0xF8) == 0xF0                       ? 4
                                                               : 0;
            if (!n || i + n > s.size())
                return false;
            uint32_t cp = c & (0x7F >> n);
            for (int k = 1; k < n; k++)
            {
                unsigned char cc = s[i + k];
                if ((cc & 0xC0) != 0x80)
                    return false;
                cp = (cp << 6) | (cc & 0x3F);
            }
            uint32_t minimo = n == 2 ? 0x80 : n == 3 ? 0x800 : 0x10000;
            if (cp < minimo || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
                return false;
            i += n;
        }
        return true;
    }

    std::string SdCard::resolve(const std::string &rel) const
    {
        // Si La Ruta Se Sale De La Carpeta De Logs, Fuera. Y Si Viene
        // Rota ( UTF-8 Malo, Absoluta, Con Unidad ), Fuera Tambien.
        try
        {
            if (!utf8Valido(rel) || !utf8Valido(exeDir_))
                return "";
            fs::path relP = fs::u8path(rel);
            if (relP.is_absolute() || relP.has_root_name() ||
                relP.has_root_directory())
                return "";
            fs::path base = fs::u8path(root()).lexically_normal();
            fs::path p = (base / relP).lexically_normal();
            std::string bs = base.u8string(), ps = p.u8string();
            if (ps.size() < bs.size() || ps.compare(0, bs.size(), bs) != 0)
                return "";
            if (ps.size() > bs.size() && ps[bs.size()] != '/' &&
                ps[bs.size()] != '\\')
                return "";
            return ps;
        }
        catch (...)
        {
            return "";
        }
    }

    // La Carpeta De Logs En Si No Se Borra Ni Se Sobrescribe: p=. Y
    // p=LoQueSea/.. Resuelven A Ella Y Antes Solo Lo Paraba Comparar
    // Cadenas, Que Con Una Barra De Mas Ya No Coincidia.
    static bool esLaRaiz(const std::string &root, const std::string &p)
    {
        try
        {
            auto sinBarraFinal = [](std::string v)
            {
                while (v.size() > 1 && (v.back() == '/' || v.back() == '\\'))
                    v.pop_back();
                return v;
            };
            return sinBarraFinal(
                       fs::u8path(p).lexically_normal().u8string()) ==
                   sinBarraFinal(
                       fs::u8path(root).lexically_normal().u8string());
        }
        catch (...)
        {
            return true;
        }
    }

    bool SdCard::list(const std::string &rel, std::vector<Entry> &out) const
    {
        std::string dir = resolve(rel);
        if (dir.empty())
            return false;
        std::error_code ec;
        if (!fs::is_directory(fs::u8path(dir), ec))
            return false;
        for (fs::directory_iterator it(fs::u8path(dir), ec), fin;
             !ec && it != fin; it.increment(ec))
        {
            const auto &e = *it;
            Entry en;
            en.name = e.path().filename().u8string();
            en.isDir = e.is_directory(ec);
            en.size = en.isDir ? 0 : e.file_size(ec);
            auto ft = e.last_write_time(ec);
            en.mtime = ec ? 0 : std::chrono::duration_cast<std::chrono::seconds>(ft.time_since_epoch() - fs::file_time_type::clock::now().time_since_epoch() + std::chrono::system_clock::now().time_since_epoch()).count();
            out.push_back(en);
        }
        return true;
    }

    bool SdCard::readFile(const std::string &rel, std::string &out) const
    {
        std::string p = resolve(rel);
        std::error_code ec;
        if (p.empty() || !fs::is_regular_file(fs::u8path(p), ec))
            return false;
        std::ifstream f(fs::u8path(p), std::ios::binary);
        if (!f)
            return false;
        out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        return true;
    }

    bool SdCard::writeFile(const std::string &rel, const std::string &data) const
    {
        std::string p = resolve(rel);
        if (p.empty() || esLaRaiz(root(), p))
            return false;
        std::error_code ec;
        fs::create_directories(fs::u8path(p).parent_path(), ec);
        std::ofstream f(fs::u8path(p), std::ios::binary | std::ios::trunc);
        if (!f)
            return false;
        f.write(data.data(), std::streamsize(data.size()));
        return bool(f);
    }

    bool SdCard::removePath(const std::string &rel) const
    {
        std::string p = resolve(rel);
        if (p.empty() || esLaRaiz(root(), p))
            return false;
        std::error_code ec;
        return fs::remove_all(fs::u8path(p), ec) > 0;
    }

}