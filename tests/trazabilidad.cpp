#include "Almacenamiento.h"
#include "GestorMusical.h"
#include "LectorCSV.h"
#include "TablaHash.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace std;

namespace {
constexpr size_t CANTIDAD_REGISTROS = 10;
constexpr size_t TAMANO_CABECERA_ARCHIVO = 8;
constexpr size_t TAMANO_CABECERA_PAGINA = 4;
constexpr size_t TAMANO_PREFIJO_REGISTRO = 4;

struct ArchivoTemporal {
    filesystem::path carpeta = filesystem::temp_directory_path() /
        ("spotify-trazabilidad-" + to_string(chrono::steady_clock::now().time_since_epoch().count()));

    ArchivoTemporal() {
        if (!filesystem::create_directory(carpeta)) {
            throw runtime_error("No se pudo reservar la carpeta temporal.");
        }
    }

    ~ArchivoTemporal() {
        error_code error;
        filesystem::remove(carpeta / "normal.bin", error);
        filesystem::remove(carpeta / "traza.bin", error);
        filesystem::remove(carpeta, error);
    }
};

uint32_t leerU32(const vector<byte>& datos, size_t inicio) {
    uint32_t valor = 0;
    for (unsigned i = 0; i < 4; ++i) {
        valor |= static_cast<uint32_t>(to_integer<uint8_t>(datos.at(inicio + i))) << (8 * i);
    }
    return valor;
}

struct InspeccionRegistro {
    const vector<byte>& datos;
    size_t posicion = TAMANO_CABECERA_PAGINA + TAMANO_PREFIJO_REGISTRO;

    void texto(string_view nombre, const string& valor) {
        const size_t longitud = leerU32(datos, posicion);
        if (longitud != valor.size()) throw runtime_error("Prefijo de texto inesperado.");
        for (size_t i = 0; i < longitud; ++i) {
            if (to_integer<unsigned char>(datos.at(posicion + 4 + i)) !=
                static_cast<unsigned char>(valor[i])) {
                throw runtime_error("Los bytes de texto no coinciden con la entrada.");
            }
        }
        cout << "  " << nombre << " = " << quoted(valor) << " | UTF-8 " << longitud
             << " B | serializado 4 + " << longitud << " = " << 4 + longitud << " B\n";
        posicion += 4 + longitud;
    }

    template <typename T>
    void opcional(string_view nombre, const optional<T>& valor, size_t ancho) {
        const unsigned presencia = to_integer<unsigned>(datos.at(posicion));
        const unsigned presenciaEsperada = valor ? 1U : 0U;
        if (presencia != presenciaEsperada) throw runtime_error("Indicador opcional inesperado.");
        const size_t bytesValor = valor ? ancho : 0;
        cout << "  " << nombre << " = ";
        if (valor) cout << boolalpha << *valor;
        else cout << "(ausente)";
        cout << " | presencia " << presencia << " | serializado 1 + " << bytesValor
             << " = " << 1 + bytesValor << " B\n";
        posicion += 1 + bytesValor;
    }
};

size_t trazarRegistro(const Cancion& c, size_t numero) {
    Pagina pagina;
    if (!pagina.agregarCancion(c)) {
        throw runtime_error("Registro demasiado grande para una página normal. ID " + c.track_id);
    }
    cout << "\nRegistro " << numero << " · LectorCSV::leerSiguiente → Pagina::agregarCancion\n";
    InspeccionRegistro registro{pagina.datos};
    registro.texto("name", c.name);
    registro.texto("track_artists", c.track_artists);
    registro.texto("album_name", c.album_name);
    registro.texto("album_release_date", c.album_release_date);
    registro.opcional("duration_ms", c.duration_ms, 8);
    registro.texto("genres", c.genres);
    registro.opcional("explicit", c.es_explicita, 1);
    registro.texto("track_id", c.track_id);
    registro.opcional("track_track_number", c.track_track_number, 4);
    registro.opcional("album_total_tracks", c.album_total_tracks, 4);
    registro.opcional("streams", c.streams, 8);
    registro.opcional("artist_followers", c.artist_followers, 8);
    registro.opcional("artist_popularity", c.artist_popularity, 4);
    registro.texto("track_album_album", c.track_album_album);
    registro.opcional("popularity", c.popularity, 4);
    registro.opcional("tempo", c.tempo, 8);
    const size_t payload = leerU32(pagina.datos, TAMANO_CABECERA_PAGINA);
    if (registro.posicion != TAMANO_CABECERA_PAGINA + TAMANO_PREFIJO_REGISTRO + payload) {
        throw runtime_error("La suma de atributos difiere de la longitud guardada.");
    }
    cout << "  Payload " << payload << " B | en página " << payload << " + 4 = "
         << payload + TAMANO_PREFIJO_REGISTRO << " B\n";
    return TAMANO_PREFIJO_REGISTRO + payload;
}

vector<IdPagina> trazarPaginas(const vector<Cancion>& canciones, const vector<size_t>& costos,
                              Almacenamiento& disco) {
    const size_t tamano = disco.tamanoPagina();
    vector<IdPagina> asignaciones;
    Pagina pagina(0, tamano);
    size_t ocupado = TAMANO_CABECERA_PAGINA;
    cout << "\nPaginación con " << tamano << " B por página · cabecera de página 4 B\n"
         << "  Crear página 0, offset " << TAMANO_CABECERA_ARCHIVO << "\n";
    for (size_t i = 0; i < canciones.size(); ++i) {
        const bool cabe = pagina.agregarCancion(canciones[i]);
        if (cabe != (costos[i] <= tamano - ocupado)) {
            throw runtime_error("El cálculo de capacidad difiere de Pagina::agregarCancion.");
        }
        if (!cabe) {
            cout << "  Registro " << i + 1 << " no cabe en página " << pagina.id << " ("
                 << costos[i] << " B > " << tamano - ocupado << " B libres)\n";
            disco.escribirPagina(pagina);
            pagina = Pagina(pagina.id + 1, tamano);
            if (!pagina.agregarCancion(canciones[i])) throw runtime_error("No cabe en página vacía.");
            ocupado = TAMANO_CABECERA_PAGINA;
            cout << "  Crear página " << pagina.id << ", offset " << TAMANO_CABECERA_ARCHIVO
                 << " + " << pagina.id << " × " << tamano << " = "
                 << TAMANO_CABECERA_ARCHIVO + pagina.id * tamano << " B\n";
        }
        cout << "  Registro " << i + 1 << " → página " << pagina.id << " | "
             << costos[i] - TAMANO_PREFIJO_REGISTRO << " + 4 B | ocupado " << ocupado
             << " → " << ocupado + costos[i] << " B | libre " << tamano - ocupado - costos[i] << " B\n";
        ocupado += costos[i];
        asignaciones.push_back(pagina.id);
    }
    disco.escribirPagina(pagina);
    cout << "  Almacenamiento::escribirPagina → " << disco.cantidadPaginas() << " páginas, "
         << disco.tamanoArchivo() << " B de archivo\n";
    return asignaciones;
}

size_t trazarPolinomio(const string& clave, size_t capacidad) {
    uint64_t acumulado = 0;
    cout << "  Clave " << quoted(clave) << " | h0 = 0\n";
    for (size_t i = 0; i < clave.size(); ++i) {
        const unsigned valor = static_cast<unsigned char>(clave[i]);
        const bool desborda = acumulado > (numeric_limits<uint64_t>::max() - valor) / 31;
        const uint64_t siguiente = acumulado * 31 + valor;
        cout << "    h" << i + 1 << " = (" << acumulado << " × 31 + " << valor
             << ") mod 2^64 = " << siguiente << " | desborda " << boolalpha << desborda << '\n';
        acumulado = siguiente;
    }
    const size_t bucket = acumulado % capacidad;
    cout << "    " << acumulado << " mod " << capacidad << " = bucket " << bucket << '\n';
    return bucket;
}

void imprimirCadena(const vector<pair<string, IdPagina>>& cadena) {
    for (const auto& [clave, pagina] : cadena) cout << clave << "→" << pagina << " → ";
    cout << "∅\n";
}

void imprimirBuffer(const BufferPool& buffer) {
    const auto frames = buffer.estadoFrames();
    for (size_t i = 0; i < frames.size(); ++i) {
        cout << "    Frame " << i;
        if (frames[i].ocupado) cout << " página " << frames[i].pagina.id;
        else cout << " libre";
        cout << " | pinCount " << frames[i].pinCount << " | dirtyBit " << frames[i].dirtyBit << '\n';
    }
    const auto stats = buffer.estadisticas();
    cout << "    LRU → MRU";
    for (size_t frame : buffer.ordenLRU()) cout << " F" << frame << "(P" << frames[frame].pagina.id << ")";
    if (buffer.framesOcupados() == 0) cout << " vacío";
    cout << '\n';
    cout << "    HIT " << stats.hits << " | MISS " << stats.misses
         << " | lecturas de página " << stats.lecturasDisco
         << " | reemplazos " << stats.reemplazos << '\n';
}

const Pagina& trazarAcceso(BufferPool& buffer, IdPagina id, Almacenamiento& disco) {
    const auto anteriores = buffer.estadoFrames();
    const bool residente = buffer.estaResidente(id);
    cout << "  Página " << id << " | Hash de residentes: clave " << quoted(to_string(id))
         << " | BufferPool::estaResidente = " << residente
         << " | " << (residente ? "HIT" : "MISS → Almacenamiento::leerPagina") << '\n';
    if (!residente && buffer.framesOcupados() == buffer.capacidad()) {
        cout << "    Evaluación de candidatos de LRU a MRU\n";
        for (size_t i : buffer.ordenLRU()) {
            cout << "    F" << i << " | pinCount " << anteriores[i].pinCount
                 << " | dirtyBit " << anteriores[i].dirtyBit << '\n';
            if (!anteriores[i].pinCount && !anteriores[i].dirtyBit) break;
        }
    }
    const Pagina& pagina = buffer.obtenerPagina(id, disco);
    const auto actuales = buffer.estadoFrames();
    for (size_t i = 0; i < actuales.size(); ++i) {
        if (actuales[i].ocupado && actuales[i].pagina.id == id) {
            if (!anteriores[i].ocupado) cout << "    Carga en frame libre " << i << '\n';
            else if (anteriores[i].pagina.id != id) {
                cout << "    Reemplazo en frame " << i << ": página " << anteriores[i].pagina.id
                     << " → " << id << '\n';
            }
            break;
        }
    }
    imprimirBuffer(buffer);
    return pagina;
}

void trazarConsulta(const Cancion& cancion, IdPagina pagina, Almacenamiento& disco) {
    BufferPool buffer(2, disco.tamanoPagina());
    imprimirBuffer(buffer);
    const auto candidatos = trazarAcceso(buffer, pagina, disco).leerCanciones();
    buffer.liberarPagina(pagina);
    cout << "  Pagina::leerCanciones deserializó " << candidatos.size() << " registro(s).\n"
         << "  BufferPool::liberarPagina libera el pin antes de comparar los registros copiados.\n";
    imprimirBuffer(buffer);
    for (const auto& candidato : candidatos) {
        cout << "  Comparar " << quoted(candidato.track_id) << " con " << quoted(cancion.track_id) << '\n';
        if (candidato.track_id == cancion.track_id) {
            cout << "  Coincidencia " << quoted(candidato.name) << '\n';
            break;
        }
    }

    GestorMusical gestor("", disco.ruta(), 2, disco.tamanoPagina());
    if (!gestor.abrirAlmacenamiento()) throw runtime_error("No se pudo reabrir el binario de la traza.");
    const auto resultado = gestor.buscarPorId(cancion.track_id);
    const auto stats = gestor.estadisticasBuffer();
    const auto frames = gestor.estadoFramesBuffer();
    if (!resultado || resultado->track_id != cancion.track_id || resultado->name != cancion.name ||
        stats.misses != 1 || stats.lecturasDisco != 1 || frames[0].pinCount != 0) {
        throw runtime_error("GestorMusical::buscarPorId difiere del recorrido mostrado.");
    }
    cout << "  Consulta reproducida con GestorMusical::buscarPorId → " << quoted(resultado->name)
         << " | MISS " << stats.misses << " | lecturas " << stats.lecturasDisco
         << " | pinCount final " << frames[0].pinCount << '\n';
}

void trazarIndice(const vector<Cancion>& canciones, const vector<IdPagina>& asignaciones,
                  Almacenamiento& disco) {
    TablaHash indice;
    const Cancion* objetivo = &canciones.front();
    cout << "\nÍndice track_id → pageId · aritmética y cadenas de TablaHash::contenidoBucket\n";
    for (size_t i = 0; i < canciones.size(); ++i) {
        const auto& id = canciones[i].track_id;
        const IdPagina pagina = asignaciones[i];
        const size_t bucket = trazarPolinomio(id, indice.capacidad());
        const auto cadena = indice.contenidoBucket(bucket);
        cout << "    Antes   ";
        imprimirCadena(cadena);
        if (!cadena.empty()) {
            const auto& claveAnterior = cadena.front().first;
            const auto anterior = find_if(canciones.begin(), canciones.end(), [&](const Cancion& c) {
                return c.track_id == claveAnterior;
            });
            if (anterior != canciones.end()) objetivo = &*anterior;
        }
        if (indice.buscar(id)) throw runtime_error("track_id repetido en los primeros diez registros.");
        indice.insertar(id, pagina);
        const auto actualizada = indice.contenidoBucket(bucket);
        cout << "    Después ";
        imprimirCadena(actualizada);
        if (actualizada.empty() || actualizada.front() != make_pair(id, pagina) ||
            indice.buscar(id) != pagina) {
            throw runtime_error("La asociación o el bucket real difiere del cálculo.");
        }
    }

    cout << "\nConsulta por track_id con buffer frío y dos frames\n";
    const size_t bucket = trazarPolinomio(objetivo->track_id, indice.capacidad());
    for (const auto& [id, pagina] : indice.contenidoBucket(bucket)) {
        cout << "  Visitar nodo " << quoted(id) << " → página " << pagina << '\n';
        if (id == objetivo->track_id) break;
    }
    const auto pagina = indice.buscar(objetivo->track_id);
    if (!pagina) throw runtime_error("No se encontró el ID en el índice real.");
    trazarConsulta(*objetivo, *pagina, disco);
}

void trazarReemplazo(Almacenamiento& disco) {
    if (disco.cantidadPaginas() < 3) throw runtime_error("No hay tres páginas para demostrar reemplazo.");
    BufferPool buffer(2, disco.tamanoPagina());
    cout << "\nBufferPool con dos frames · secuencia 0, 1, 0, 2\n";
    imprimirBuffer(buffer);
    for (IdPagina id : {0, 1, 0, 2}) {
        trazarAcceso(buffer, id, disco);
        buffer.liberarPagina(id);
        cout << "  BufferPool::liberarPagina(" << id << ")\n";
        imprimirBuffer(buffer);
    }
    const auto stats = buffer.estadisticas();
    if (!buffer.estaResidente(0) || buffer.estaResidente(1) || !buffer.estaResidente(2) ||
        stats.reemplazos != 1 || stats.hits != 1 || stats.misses != 3) {
        throw runtime_error("La secuencia debía sustituir solamente la página 1.");
    }
}

void ejecutar(const string& rutaCSV) {
    LectorCSV lector(rutaCSV);
    if (!lector.abrir()) throw runtime_error("No se pudo abrir el CSV " + rutaCSV);
    cout << setprecision(numeric_limits<double>::max_digits10)
         << "CSV " << rutaCSV << '\n'
         << "sizeof(Cancion) = " << sizeof(Cancion)
         << " B en esta compilación, incluidos los objetos string y optional. "
            "Los buffers dinámicos de string quedan fuera de sizeof(Cancion).\n";
    vector<Cancion> canciones;
    vector<size_t> costos;
    for (size_t i = 0; i < CANTIDAD_REGISTROS; ++i) {
        const auto cancion = lector.leerSiguiente();
        if (!cancion) throw runtime_error("El CSV tiene menos de diez registros.");
        canciones.push_back(*cancion);
        costos.push_back(trazarRegistro(*cancion, i + 1));
    }

    const ArchivoTemporal archivos;
    Almacenamiento normal((archivos.carpeta / "normal.bin").string());
    if (!normal.crear()) throw runtime_error("No se pudo crear el binario temporal.");
    const auto paginasNormales = trazarPaginas(canciones, costos, normal);
    if (normal.cantidadPaginas() >= 3) {
        trazarIndice(canciones, paginasNormales, normal);
        trazarReemplazo(normal);
        return;
    }

    const size_t mayor = *max_element(costos.begin(), costos.end());
    const size_t tamano = TAMANO_CABECERA_PAGINA + mayor;
    cout << "\nDos frames y " << normal.cantidadPaginas() << " página(s) de 4096 B "
         << "no permiten demostrar un reemplazo. Configuración académica mínima por página "
         << TAMANO_CABECERA_PAGINA << " + " << mayor << " = " << tamano
         << " B, suficiente para el registro más largo con su prefijo.\n";
    Almacenamiento academico((archivos.carpeta / "traza.bin").string(), tamano);
    if (!academico.crear()) throw runtime_error("No se pudo crear el binario académico.");
    const auto paginasAcademicas = trazarPaginas(canciones, costos, academico);
    trazarIndice(canciones, paginasAcademicas, academico);
    trazarReemplazo(academico);
}
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Uso: trazabilidad <ruta-a-spotify_sample_1000.csv>\n";
        return 2;
    }
    try {
        ejecutar(argv[1]);
        return 0;
    } catch (const exception& error) {
        cerr << "Falló la trazabilidad: " << error.what() << '\n';
        return 1;
    }
}
