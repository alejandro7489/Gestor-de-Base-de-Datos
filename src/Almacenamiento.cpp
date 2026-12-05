#include "Almacenamiento.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>

using namespace std;
namespace {
constexpr uint64_t TAMANO_CABECERA = 8;
uint32_t leerU32(istream& entrada) {
    uint32_t valor=0;
    for(unsigned i=0;i<4;++i){ int c=entrada.get(); if(c==char_traits<char>::eof()) throw runtime_error("Cabecera binaria incompleta."); valor|=uint32_t(static_cast<unsigned char>(c))<<(i*8); }
    return valor;
}

streamoff offsetPagina(IdPagina id, size_t tamanoPagina) {
    const auto maximo = static_cast<uintmax_t>(numeric_limits<streamoff>::max());
    if (id > (maximo - TAMANO_CABECERA) / tamanoPagina) {
        throw overflow_error("Offset de página fuera de rango.");
    }
    return static_cast<streamoff>(TAMANO_CABECERA + static_cast<uintmax_t>(id) * tamanoPagina);
}
}

Almacenamiento::Almacenamiento(const string& ruta, size_t tamanoPagina)
    : ruta_(ruta), tamanoPagina_(tamanoPagina) {
    if (tamanoPagina_ < 4 || tamanoPagina_ > numeric_limits<uint32_t>::max() ||
        tamanoPagina_ > static_cast<uintmax_t>(numeric_limits<streamsize>::max())) {
        throw invalid_argument("El tamaño de página debe admitir la cabecera y caber en uint32 y streamsize.");
    }
}

bool Almacenamiento::abrir() {
    if (estaAbierto()) return true;
    if (!filesystem::exists(ruta_)) return false;
    archivo_.clear();
    archivo_.open(ruta_, ios::in|ios::out|ios::binary);
    if (!archivo_.is_open()) return false;
    try {
        archivo_.seekg(0,ios::beg);
        char magic[4]{};
        if(!archivo_.read(magic,4) || string(magic,4)!="SDB1") throw runtime_error("Firma binaria inválida; se esperaba SDB1.");
        uint32_t pagina=leerU32(archivo_);
        if(pagina!=tamanoPagina_) throw runtime_error("El tamaño de página del archivo no coincide con la configuración.");
        // Tras la cabecera, el tamaño debe ser múltiplo del tamaño fijo de página.
        const auto tamano=filesystem::file_size(ruta_);
        if(tamano<TAMANO_CABECERA || (tamano-TAMANO_CABECERA)%pagina!=0) throw runtime_error("El archivo binario está truncado o desalineado.");
        archivo_.clear();
        return true;
    } catch (...) {
        archivo_.close();
        archivo_.clear();
        throw;
    }
}

bool Almacenamiento::crear() {
    if (estaAbierto()) throw logic_error("Cierre el almacenamiento antes de crear un archivo.");
    filesystem::path ruta(ruta_);
    if (ruta.has_parent_path()) filesystem::create_directories(ruta.parent_path());
    // La creación exclusiva impide que dos importaciones comiencen sobre la misma ruta.
    FILE* salida = nullptr;
#ifdef _MSC_VER
    if (_wfopen_s(&salida, ruta.c_str(), L"wbx") != 0) return false;
#elif defined(_WIN32)
    salida = _wfopen(ruta.c_str(), L"wbx");
    if (!salida) return false;
#else
    salida = fopen(ruta.c_str(), "wbx");
    if (!salida) return false;
#endif
    array<unsigned char, TAMANO_CABECERA> cabecera{'S', 'D', 'B', '1'};
    for (unsigned i = 0; i < 4; ++i) {
        cabecera[4 + i] = static_cast<unsigned char>((tamanoPagina_ >> (i * 8)) & 0xFF);
    }
    const size_t escritos = fwrite(cabecera.data(), 1, cabecera.size(), salida);
    const int cerrado = fclose(salida);
    try {
        if (escritos != cabecera.size() || cerrado != 0) {
            throw runtime_error("No se pudo escribir la cabecera del almacenamiento.");
        }
        if (!abrir()) throw runtime_error("No se pudo abrir el archivo recién creado.");
    } catch (...) {
        error_code error;
        filesystem::remove(ruta, error);
        if (error) {
            throw runtime_error("No se pudo retirar el archivo nuevo incompleto: " + error.message());
        }
        throw;
    }
    return true;
}

void Almacenamiento::cerrar() { if(estaAbierto()) archivo_.close(); }
bool Almacenamiento::estaAbierto() const { return archivo_.is_open(); }
const string& Almacenamiento::ruta() const { return ruta_; }
size_t Almacenamiento::tamanoPagina() const { return tamanoPagina_; }
uintmax_t Almacenamiento::tamanoArchivo() const {
    if(!estaAbierto()) throw runtime_error("Debe abrir el almacenamiento antes de consultar su tamano.");
    return filesystem::file_size(ruta_);
}
size_t Almacenamiento::cantidadPaginas() const {
    const uintmax_t bytes=tamanoArchivo();
    if(bytes<TAMANO_CABECERA || (bytes-TAMANO_CABECERA)%tamanoPagina_!=0) throw runtime_error("El archivo binario está truncado o desalineado.");
    const uintmax_t cantidad=(bytes-TAMANO_CABECERA)/tamanoPagina_;
    if(cantidad>numeric_limits<size_t>::max()) throw overflow_error("Hay demasiadas páginas para esta plataforma.");
    return static_cast<size_t>(cantidad);
}

Pagina Almacenamiento::leerPagina(IdPagina id) {
    if(!estaAbierto()) throw logic_error("Debe abrir el almacenamiento antes de leer páginas.");
    if(id>=cantidadPaginas()) throw out_of_range("El ID de página no existe en el archivo.");
    // Cada página sigue a la anterior: cabecera + ID * tamaño de página.
    const streamoff offset = offsetPagina(id, tamanoPagina_);
    Pagina pagina(id,tamanoPagina_);
    archivo_.clear(); archivo_.seekg(offset,ios::beg);
    if(!archivo_.read(reinterpret_cast<char*>(pagina.datos.data()),static_cast<streamsize>(pagina.datos.size()))) throw runtime_error("No se pudo leer la página completa del archivo.");
    return pagina;
}

void Almacenamiento::escribirPagina(const Pagina& pagina) {
    if(!estaAbierto()) throw logic_error("Debe abrir el almacenamiento antes de escribir páginas.");
    if(pagina.datos.size()!=tamanoPagina_) throw invalid_argument("El tamaño de la página no coincide con el archivo.");
    const size_t cantidad=cantidadPaginas();
    if(pagina.id>cantidad) throw out_of_range("No se permite dejar huecos entre páginas.");
    const streamoff offset = offsetPagina(pagina.id, tamanoPagina_);
    if (static_cast<uintmax_t>(tamanoPagina_) >
        static_cast<uintmax_t>(numeric_limits<streamoff>::max() - offset)) {
        throw overflow_error("El final de la página está fuera de rango.");
    }
    archivo_.clear(); archivo_.seekp(offset,ios::beg);
    if(!archivo_.write(reinterpret_cast<const char*>(pagina.datos.data()),static_cast<streamsize>(pagina.datos.size()))) throw runtime_error("No se pudo escribir la página completa.");
    archivo_.flush();
    if(!archivo_) throw runtime_error("Error al finalizar la escritura de la página.");
}
