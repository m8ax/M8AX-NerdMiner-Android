#pragma once
#include <string>
namespace m8ax
{
    // HTTPS Lo Hace Java, Que En Nativo No Hay TLS. Ver MinerService.http().
    std::string androidHttpRequest(const std::string &host, const std::string &path,
                                   bool https, const std::string &postBody);
    // Ultimos 4 Hex De La MAC Real Del Movil, Como En El PC Y En Mi
    // Firmware. Java La Busca Sin Root; Vacio Si Android La Oculta.
    std::string androidMac4();
    // La MAC Entera Del Movil, Para La Pagina De Mensaje.
    std::string androidMac();
}