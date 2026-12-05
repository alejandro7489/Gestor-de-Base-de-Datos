#include "LectorCSV.h"

#include <charconv>
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace std;

namespace {
bool leerRegistroCSV(istream& entrada, vector<string>& campos) {
    enum class Estado { Inicio, Texto, EntreComillas, ComillasCerradas };
    campos.clear();
    string campo;
    Estado estado = Estado::Inicio;
    bool leyoAlgo = false;
    char caracter;

    while (entrada.get(caracter)) {
        leyoAlgo = true;
        if (estado == Estado::EntreComillas) {
            // Dentro de comillas, una coma o salto de línea pertenece al texto.
            if (caracter == '"') {
                if (entrada.peek() == '"') {
                    entrada.get();
                    campo += '"';
                } else {
                    estado = Estado::ComillasCerradas;
                }
            } else {
                campo += caracter;
            }
        } else if (caracter == ',') {
            campos.push_back(campo);
            campo.clear();
            estado = Estado::Inicio;
        } else if (caracter == '\n' || caracter == '\r') {
            if (caracter == '\r' && entrada.peek() == '\n') {
                entrada.get();
            }
            campos.push_back(campo);
            return true;
        } else if (estado == Estado::Inicio && caracter == '"') {
            estado = Estado::EntreComillas;
        } else if (estado == Estado::ComillasCerradas || caracter == '"') {
            throw runtime_error("Comillas mal ubicadas en el campo.");
        } else {
            campo += caracter;
            estado = Estado::Texto;
        }
    }

    if (entrada.bad() || !entrada.eof()) throw runtime_error("Falló la lectura del CSV.");
    if (estado == Estado::EntreComillas) {
        throw runtime_error("Campo entrecomillado sin cierre.");
    }
    if (!leyoAlgo) {
        return false;
    }
    campos.push_back(campo);
    return true;
}

string limpiarBOM(string texto) {
    if (texto.size() >= 3
        && static_cast<unsigned char>(texto[0]) == 0xEF
        && static_cast<unsigned char>(texto[1]) == 0xBB
        && static_cast<unsigned char>(texto[2]) == 0xBF) {
        texto.erase(0, 3);
    }
    return texto;
}

bool esUTF8(string_view texto) {
    for (size_t i = 0; i < texto.size();) {
        const auto inicial = static_cast<unsigned char>(texto[i++]);
        if (inicial < 0x80) continue;
        if (inicial < 0xC2 || inicial > 0xF4) return false;

        const size_t restantes = inicial < 0xE0 ? 1 : (inicial < 0xF0 ? 2 : 3);
        if (restantes > texto.size() - i) return false;
        const auto segundo = static_cast<unsigned char>(texto[i]);
        // Excluir codificaciones redundantes, sustitutos UTF-16 y valores sobre U+10FFFF.
        if ((inicial == 0xE0 && segundo < 0xA0) || (inicial == 0xED && segundo >= 0xA0) ||
            (inicial == 0xF0 && segundo < 0x90) || (inicial == 0xF4 && segundo >= 0x90)) {
            return false;
        }
        for (size_t j = 0; j < restantes; ++j) {
            if ((static_cast<unsigned char>(texto[i++]) & 0xC0) != 0x80) return false;
        }
    }
    return true;
}

template <typename T>
optional<T> convertirEntero(const string& texto, const string& columna) {
    if (texto.empty()) {
        return nullopt;
    }
    string_view entero(texto);
    const size_t inicio = entero.find_first_not_of(" \t\r\n\v\f");
    entero.remove_prefix(inicio == string_view::npos ? entero.size() : inicio);
    const bool tieneMas = !entero.empty() && entero.front() == '+';
    if (tieneMas) entero.remove_prefix(1);

    // Un CSV puede escribir un entero como 123.0. Validar el sufijo sin redondear.
    const size_t punto = entero.find('.');
    const string_view parteEntera = entero.substr(0, punto);
    const string_view fraccion = punto == string_view::npos ? string_view{} : entero.substr(punto + 1);
    T valor{};
    const auto resultado = from_chars(parteEntera.data(), parteEntera.data() + parteEntera.size(), valor);
    if ((tieneMas && !parteEntera.empty() && parteEntera.front() == '-') ||
        resultado.ec != errc{} || resultado.ptr != parteEntera.data() + parteEntera.size() ||
        (punto != string_view::npos && (fraccion.empty() || fraccion.find_first_not_of('0') != string_view::npos))) {
        throw runtime_error("valor entero fuera de formato o rango en columna "
                            + columna + ": " + texto);
    }
    return valor;
}

optional<bool> convertirBool(const string& texto) {
    if (texto.empty()) return nullopt;
    if (texto == "0" || texto == "false" || texto == "False") return false;
    if (texto == "1" || texto == "true" || texto == "True") return true;
    throw runtime_error("valor booleano inválido en columna explicit: " + texto);
}

optional<double> convertirDouble(const string& texto) {
    if (texto.empty()) return nullopt;
    size_t fin = 0;
    double valor;
    try {
        valor = stod(texto, &fin);
    } catch (const exception&) {
        throw runtime_error("valor decimal inválido en columna tempo: " + texto);
    }
    if (fin != texto.size() || !isfinite(valor)) {
        throw runtime_error("valor decimal inválido en columna tempo: " + texto);
    }
    return valor;
}
}

LectorCSV::LectorCSV(const string& ruta) : ruta_(ruta) {}

bool LectorCSV::abrir() {
    if (estaAbierto()) return true;
    archivo_.clear();
    archivo_.open(ruta_, ios::in | ios::binary);
    if (!archivo_.is_open()) return false;
    numeroRegistro_ = 0;
    encabezadoLeido_ = false;
    return true;
}

void LectorCSV::cerrar() {
    if (estaAbierto()) archivo_.close();
}

bool LectorCSV::estaAbierto() const { return archivo_.is_open(); }
const string& LectorCSV::ruta() const { return ruta_; }

optional<Cancion> LectorCSV::leerSiguiente() {
    if (!estaAbierto()) throw logic_error("Debe abrir el CSV antes de leerlo.");
    try {
        vector<string> campos;
        if (!encabezadoLeido_) {
            numeroRegistro_ = 1;
            if (!leerRegistroCSV(archivo_, campos)) {
                throw runtime_error("El archivo CSV está vacío; falta el encabezado.");
            }
            if (!campos.empty()) campos[0] = limpiarBOM(campos[0]);
            if (campos.size() != COLUMNAS_ESPERADAS.size()) {
                throw runtime_error("El encabezado no contiene exactamente 16 columnas.");
            }
            for (size_t i = 0; i < campos.size(); ++i) {
                if (campos[i] != COLUMNAS_ESPERADAS[i]) {
                    throw runtime_error("Encabezado incompatible en la columna "
                                        + to_string(i + 1) + ": " + campos[i]);
                }
            }
            encabezadoLeido_ = true;
        }

        ++numeroRegistro_;
        if (!leerRegistroCSV(archivo_, campos)) return nullopt;
        if (campos.size() != COLUMNAS_ESPERADAS.size()) {
            throw runtime_error("se esperaban 16 columnas y se encontraron "
                                + to_string(campos.size()));
        }
        for (size_t i = 0; i < campos.size(); ++i) {
            if (!esUTF8(campos[i])) {
                throw runtime_error("UTF-8 inválido en columna " + string(COLUMNAS_ESPERADAS[i]));
            }
        }
        Cancion cancion;
        // Los índices corresponden al orden de columnas declarado en el contrato.
        cancion.name = campos[0];
        cancion.track_artists = campos[1];
        cancion.album_name = campos[2];
        cancion.album_release_date = campos[3];
        cancion.duration_ms = convertirEntero<uint64_t>(campos[4], "duration_ms");
        cancion.genres = campos[5];
        cancion.es_explicita = convertirBool(campos[6]);
        cancion.track_id = campos[7];
        cancion.track_track_number = convertirEntero<uint32_t>(campos[8], "track_track_number");
        cancion.album_total_tracks = convertirEntero<uint32_t>(campos[9], "album_total_tracks");
        cancion.streams = convertirEntero<uint64_t>(campos[10], "streams");
        cancion.artist_followers = convertirEntero<uint64_t>(campos[11], "artist_followers");
        cancion.artist_popularity = convertirEntero<int>(campos[12], "artist_popularity");
        cancion.track_album_album = campos[13];
        cancion.popularity = convertirEntero<int>(campos[14], "popularity");
        cancion.tempo = convertirDouble(campos[15]);
        return cancion;
    } catch (const exception& error) {
        throw runtime_error("Error en registro CSV " + to_string(numeroRegistro_)
                            + ": " + error.what());
    }
}
