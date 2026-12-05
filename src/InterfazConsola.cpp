#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#endif

#include "InterfazConsola.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

// ---------------------------------------------------------------------------
// Utilidades internas (solo visibles en este archivo)
// ---------------------------------------------------------------------------
namespace {

// Colores ANSI
const string RESET    = "\033[0m";
const string NEGRITA  = "\033[1m";
const string VERDE    = "\033[38;5;41m";
const string GRIS     = "\033[90m";
const string AMARILLO = "\033[33m";
const string ROJO     = "\033[31m";

const string RUTA_CSV = "../datasets/spotify_sample_1000.csv";
const string RUTA_BINARIO = "data/canciones-demo.bin";
constexpr size_t CANTIDAD_FRAMES = 2;

string rutaBinarioParaTamano(size_t tamanoPagina) {
    if (tamanoPagina == TAMANO_PAGINA_PREDETERMINADO) return RUTA_BINARIO;

    const filesystem::path rutaPredeterminada(RUTA_BINARIO);
    const string nombre = rutaPredeterminada.stem().string() + "-"
                        + to_string(tamanoPagina) + rutaPredeterminada.extension().string();
    return (rutaPredeterminada.parent_path() / nombre).string();
}

const int ANCHO_PANTALLA = 62;

string repetir(const string& texto, int veces) {
    string resultado;
    for (int i = 0; i < veces; i++) resultado += texto;
    return resultado;
}

// Longitud visible: ignora códigos ANSI y cuenta cada carácter UTF-8 una vez.
size_t longitudVisible(const string& s) {
    size_t n = 0;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == 0x1B) {
            while (i < s.size() && s[i] != 'm') i++;
        } else if ((c & 0xC0) != 0x80) {
            n++;
        }
    }
    return n;
}

string rellenar(const string& s, size_t ancho) {
    size_t largo = longitudVisible(s);
    return largo >= ancho ? s : s + string(ancho - largo, ' ');
}

string recortar(const string& s) {
    size_t inicio = s.find_first_not_of(" \t\r\n");
    if (inicio == string::npos) return "";
    size_t fin = s.find_last_not_of(" \t\r\n");
    return s.substr(inicio, fin - inicio + 1);
}

string indicador(const string& contexto) {
    string ruta = contexto.empty() ? string("") : "/" + contexto;
    return "  " + VERDE + "spotify-db" + ruta + " > " + RESET;
}

// Barra de progreso: ████████░░░░
string barra(double porcentaje, int ancho) {
    int llenos = static_cast<int>(round(porcentaje / 100.0 * ancho));
    if (llenos < 0) llenos = 0;
    if (llenos > ancho) llenos = ancho;
    return VERDE + repetir("█", llenos) + GRIS + repetir("░", ancho - llenos) + RESET;
}

void imprimirCaja(const vector<string>& lineas, size_t ancho) {
    cout << GRIS << "┌" << repetir("─", static_cast<int>(ancho) + 2) << "┐" << RESET << "\n";
    for (size_t i = 0; i < lineas.size(); i++) {
        cout << GRIS << "│ " << RESET << rellenar(lineas[i], ancho) << GRIS << " │" << RESET << "\n";
    }
    cout << GRIS << "└" << repetir("─", static_cast<int>(ancho) + 2) << "┘" << RESET << "\n";
}

string textoEnUnaLinea(string texto) {
    for (char& caracter : texto) {
        if (static_cast<unsigned char>(caracter) < 0x20) caracter = ' ';
    }
    return texto;
}

string acortarTitulo(string titulo, size_t ancho) {
    titulo = textoEnUnaLinea(titulo);
    if (longitudVisible(titulo) <= ancho) return titulo;
    size_t bytes = 0;
    size_t caracteres = 0;
    // Cortar antes de un carácter UTF-8 completo.
    for (; bytes < titulo.size(); ++bytes) {
        if ((static_cast<unsigned char>(titulo[bytes]) & 0xC0) != 0x80) {
            if (caracteres == ancho - 1) break;
            ++caracteres;
        }
    }
    return titulo.substr(0, bytes) + "…";
}

constexpr int ANCHO_TARJETA = 25;
using TarjetaFrame = array<string, 4>;

void imprimirTarjetasFrames(const vector<TarjetaFrame>& tarjetas) {
    const string borde = repetir("─", ANCHO_TARJETA + 2);
    for (size_t inicio = 0; inicio < tarjetas.size(); inicio += 2) {
        const size_t fin = min(inicio + 2, tarjetas.size());
        for (size_t i = inicio; i < fin; ++i) cout << GRIS << "  ┌" << borde << "┐" << RESET;
        cout << '\n';
        for (size_t fila = 0; fila < tarjetas[inicio].size(); ++fila) {
            for (size_t i = inicio; i < fin; ++i) {
                cout << GRIS << "  │ " << RESET << rellenar(tarjetas[i][fila], ANCHO_TARJETA)
                     << GRIS << " │" << RESET;
            }
            cout << '\n';
        }
        for (size_t i = inicio; i < fin; ++i) cout << GRIS << "  └" << borde << "┘" << RESET;
        cout << '\n';
    }
}

void imprimirTabla(const vector<string>& cabecera,
                   const vector<size_t>& anchos,
                   const vector<vector<string>>& filas) {
    cout << "  " << NEGRITA;
    for (size_t c = 0; c < cabecera.size(); c++) cout << rellenar(cabecera[c], anchos[c]) << "  ";
    cout << RESET << "\n  " << GRIS;
    for (size_t c = 0; c < cabecera.size(); c++) cout << repetir("─", static_cast<int>(anchos[c])) << "  ";
    cout << RESET << "\n";
    for (size_t f = 0; f < filas.size(); f++) {
        cout << "  ";
        for (size_t c = 0; c < filas[f].size(); c++) cout << rellenar(filas[f][c], anchos[c]) << "  ";
        cout << "\n";
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Bucle principal
// ---------------------------------------------------------------------------
void InterfazConsola::ejecutar() {
    prepararConsola();
    try {
        reabrirBase();
    } catch (const exception& error) {
        cout << "  Error al abrir el binario: " << error.what() << '\n';
        pausar();
    }

    bool salir = false;
    while (!salir) {
        limpiarPantalla();
        mostrarBanner();
        mostrarEstado();
        mostrarMenuPrincipal();

        string opcion = leerOpcion("");

        if      (opcion == "1") pantallaBuscarMusica();
        else if (opcion == "2") pantallaTop();
        else if (opcion == "3") pantallaExplorar();
        else if (opcion == "4") pantallaOperaciones();
        else if (opcion == "5") pantallaBufferPool();
        else if (opcion == "6") pantallaEstadisticas();
        else if (opcion == "0") salir = true;
        else                    mostrarOpcionInvalida();
    }

    cout << "\n  " << VERDE << "Hasta pronto." << RESET << "\n\n";
}

// ---------------------------------------------------------------------------
// Utilidades de presentación
// ---------------------------------------------------------------------------
void InterfazConsola::prepararConsola() const {
#ifdef _WIN32
    // UTF-8 y secuencias ANSI (colores) en la consola de Windows.
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
    HANDLE salida = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD modo = 0;
    if (salida != INVALID_HANDLE_VALUE && GetConsoleMode(salida, &modo)) {
        SetConsoleMode(salida, modo | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#endif
}

void InterfazConsola::limpiarPantalla() const {
    cout << "\033[2J\033[H";
}

void InterfazConsola::mostrarBanner() const {
    const string banner = R"BANNER(
 ____   ____    ___   _____  ___  _____ __   __
/ ___| |  _ \  / _ \ |_   _||_ _||  ___|\ \ / /
\___ \ | |_) || | | |  | |   | | | |_    \ V / 
 ___) ||  __/ | |_| |  | |   | | |  _|    | |  
|____/ |_|     \___/   |_|  |___||_|      |_|  
)BANNER";

    cout << VERDE << banner << RESET << "\n";
    cout << GRIS << repetir("─", ANCHO_PANTALLA) << RESET << "\n\n";
    cout << NEGRITA << "SPOTIFY DATABASE MANAGER" << RESET << "\n";
    cout << GRIS << "Proyecto de Estructura de Datos · C++17" << RESET << "\n\n";
}

void InterfazConsola::mostrarEstado() const {
    vector<string> lineas;
    if (gestor_) {
        lineas.push_back(VERDE + NEGRITA + "● BASE DE DATOS EN LÍNEA" + RESET);
        lineas.push_back("Canciones: " + to_string(canciones_) + " · Páginas: " + to_string(paginas_));
    } else {
        lineas.push_back(AMARILLO + "● BASE DE DATOS SIN ABRIR" + RESET);
        lineas.push_back("Importa el CSV desde Operaciones [4].");
    }
    lineas.push_back("Buffer: " + to_string(CANTIDAD_FRAMES) + " frames · Página: "
                     + to_string(tamanoPaginaActiva_.value_or(tamanoPagina_)) + " bytes");
    if (tamanoPaginaActiva_ && *tamanoPaginaActiva_ != tamanoPagina_) {
        lineas.push_back("Próximo tamaño: " + to_string(tamanoPagina_) + " bytes");
    }
    imprimirCaja(lineas, 46);
}

void InterfazConsola::mostrarMenuPrincipal() const {
    const char* opciones[] = {
        "Buscar música",
        "Top de popularidad",
        "Explorar biblioteca",
        "Operaciones de base de datos",
        "Monitor del Buffer Pool",
        "Estadísticas de rendimiento"
    };

    cout << "\n";
    for (int i = 0; i < 6; i++) {
        cout << "  " << VERDE << "[" << (i + 1) << "]" << RESET << "  " << opciones[i] << "\n";
    }
    cout << "\n  " << VERDE << "[0]" << RESET << "  Salir\n\n";
    cout << GRIS << repetir("─", ANCHO_PANTALLA) << RESET << "\n";
}

void InterfazConsola::mostrarEncabezado(const string& titulo) const {
    limpiarPantalla();
    cout << "\n  " << VERDE << NEGRITA << "SPOTIFY DATABASE MANAGER" << RESET
         << GRIS << "  ›  " << RESET << NEGRITA << titulo << RESET << "\n";
    cout << GRIS << repetir("─", ANCHO_PANTALLA) << RESET << "\n\n";
}

void InterfazConsola::mostrarPendiente(const string& detalle) const {
    cout << "\n  " << AMARILLO << "Pendiente: " << RESET << detalle << "\n";
}

void InterfazConsola::mostrarOpcionInvalida() const {
    cout << "\n  " << ROJO << "Opción no válida." << RESET << "\n";
    pausar();
}

void InterfazConsola::pausar() const {
    leerLinea("\n  " + GRIS + "Presiona Enter para continuar..." + RESET);
}

string InterfazConsola::leerLinea(const string& indicadorTexto) const {
    cout << indicadorTexto << flush;
    string linea;
    if (!getline(cin, linea)) {
        // Fin de entrada (Ctrl+Z / Ctrl+D): se trata como "0" para salir o volver.
        return "0";
    }
    return linea;
}

string InterfazConsola::leerOpcion(const string& contexto) const {
    return recortar(leerLinea(indicador(contexto)));
}

// ---------------------------------------------------------------------------
// [1] Buscar música
// ---------------------------------------------------------------------------
void InterfazConsola::pantallaBuscarMusica() {
    while (true) {
        mostrarEncabezado("Buscar música");
        cout << "  " << VERDE << "[1]" << RESET << "  Por ID de canción (track_id)\n"
             << "  " << VERDE << "[2]" << RESET << "  Por nombre de canción\n"
             << "  " << VERDE << "[3]" << RESET << "  Por artista\n"
             << "  " << VERDE << "[4]" << RESET << "  Por álbum\n"
             << "  " << VERDE << "[5]" << RESET << "  Filtrar por año o género\n\n"
             << "  " << VERDE << "[0]" << RESET << "  Volver\n\n";

        const string opcion = leerOpcion("buscar");
        if (opcion == "0") return;
        if (opcion.size() != 1 || opcion[0] < '1' || opcion[0] > '5') {
            mostrarOpcionInvalida();
            continue;
        }
        if (opcion == "5") {
            mostrarPendiente("filtros por año y género.");
        } else if (!gestor_) {
            cout << "\n  Importa el CSV desde Operaciones [4].\n";
        } else {
            try {
                if (opcion == "1") {
                    buscarIdEnConsola();
                } else {
                    buscarTextoEnConsola(opcion);
                }
            } catch (const exception& error) {
                cout << "\n  Error en la consulta: " << error.what() << '\n';
            }
        }
        pausar();
    }
}

void InterfazConsola::buscarIdEnConsola() {
    if (primerId_) {
        cout << "\n  ID para probar: " << *primerId_ << " (presiona Enter para usarlo)\n";
    }
    string id = recortar(leerLinea("  track_id: "));
    if (!cin) return;
    if (id.empty() && primerId_) id = *primerId_;
    if (id.empty()) {
        cout << "\n  Escribe un track_id para buscar.\n";
        return;
    }

    const auto antes = gestor_->estadisticasBuffer();
    const auto cancion = gestor_->buscarPorId(id);
    const auto despues = gestor_->estadisticasBuffer();
    ++consultasPorId_;
    if (!cancion) {
        ++consultasSinResultado_;
        cout << "\n  ID inexistente. El Buffer Pool conserva sus contadores.\n";
        return;
    }

    cout << "\n  " << NEGRITA << cancion->name << RESET << '\n'
         << "  Artista: " << cancion->track_artists << '\n'
         << "  Álbum:   " << cancion->album_name << '\n'
         << "  ID:      " << cancion->track_id << '\n'
         << "  Buffer:  " << (despues.hits > antes.hits ? "HIT" : "MISS")
         << " · Lecturas de página: "
         << despues.lecturasDisco - antes.lecturasDisco << '\n';
}

void InterfazConsola::buscarTextoEnConsola(const string& opcion) {
    const string campo = opcion == "2" ? "Nombre de la canción"
                       : opcion == "3" ? "Artista" : "Álbum";
    const string texto = recortar(leerLinea("\n  " + campo + " (puedes escribir solo una parte): "));
    if (!cin) return;
    if (texto.empty()) {
        cout << "\n  Escribe un texto para buscar.\n";
        return;
    }

    const auto antes = gestor_->estadisticasBuffer();
    vector<Cancion> canciones;
    if (opcion == "2") {
        canciones = gestor_->buscarPorNombre(texto);
    } else if (opcion == "3") {
        canciones = gestor_->buscarPorArtista(texto);
    } else {
        canciones = gestor_->buscarPorAlbum(texto);
    }

    const auto despues = gestor_->estadisticasBuffer();
    ++consultasPorTexto_;
    if (canciones.empty()) {
        ++consultasSinResultado_;
        cout << "\n  No se encontraron canciones.\n";
    } else {
        cout << "\n  Coincidencias: " << canciones.size() << "\n\n";
        for (const Cancion& cancion : canciones) {
            cout << "  " << NEGRITA << cancion.name << RESET << " · " << cancion.track_artists
                 << " · " << cancion.album_name << "\n  ID: " << cancion.track_id << "\n\n";
        }
    }
    cout << "  Buffer de la consulta: " << despues.hits - antes.hits << " HIT · "
         << despues.misses - antes.misses << " MISS · "
         << despues.lecturasDisco - antes.lecturasDisco << " lecturas de página\n";
}

void InterfazConsola::pantallaTop() const {
    mostrarEncabezado("Top de popularidad");
    mostrarPendiente("ranking de popularidad.");
    pausar();
}

void InterfazConsola::pantallaExplorar() const {
    mostrarEncabezado("Explorar biblioteca");
    mostrarPendiente("exploración por artista, álbum, género y año.");
    pausar();
}

// ---------------------------------------------------------------------------
// [4] Operaciones de base de datos
// ---------------------------------------------------------------------------
void InterfazConsola::pantallaOperaciones() {
    while (true) {
        mostrarEncabezado("Operaciones de base de datos");
        cout << "  " << VERDE << "[1]" << RESET << "  Insertar canción\n"
             << "  " << VERDE << "[2]" << RESET << "  Actualizar canción\n"
             << "  " << VERDE << "[3]" << RESET << "  Eliminar canción\n"
             << "  " << VERDE << "[4]" << RESET << "  Importar CSV\n"
             << "  " << VERDE << "[5]" << RESET << "  Reabrir binario y enfriar el buffer\n"
             << "  " << VERDE << "[6]" << RESET << "  Configurar tamaño de página ("
             << tamanoPagina_ << " bytes)\n\n"
             << "  " << VERDE << "[0]" << RESET << "  Volver\n\n";

        const string opcion = leerOpcion("ops");
        if (opcion == "0") return;

        try {
            if (opcion == "1" || opcion == "2" || opcion == "3") {
                mostrarPendiente("inserción, actualización y eliminación de canciones.");
            } else if (opcion == "4") {
                importarBase();
            } else if (opcion == "5") {
                if (reabrirBase()) {
                    cout << "\n  Binario reabierto. Índice Hash reconstruido y buffer frío.\n";
                } else {
                    cout << "\n  No existe un binario para páginas de " << tamanoPagina_
                         << " bytes en " << rutaBinarioParaTamano(tamanoPagina_)
                         << ". Importa el CSV primero.\n";
                }
            } else if (opcion == "6") {
                configurarTamanoPagina();
            } else {
                mostrarOpcionInvalida();
                continue;
            }
        } catch (const exception& error) {
            cout << "\n  Error: " << error.what() << '\n';
        }
        pausar();
    }
}

void InterfazConsola::configurarTamanoPagina() {
    cout << "\n  Tamaño seleccionado: " << tamanoPagina_ << " bytes.\n"
         << "  Se aplicará al importar o reabrir la base. Cada tamaño usa su propio archivo.\n"
         << "  El tamaño de una base ya creada no cambia. Presiona Enter para cancelar.\n";
    const string entrada = recortar(leerLinea("  Nuevo tamaño de página en bytes: "));
    if (!cin || entrada.empty()) return;

    try {
        size_t caracteresLeidos = 0;
        const unsigned long long valor = stoull(entrada, &caracteresLeidos, 10);
        if (caracteresLeidos != entrada.size()
            || valor == 0
            || valor > numeric_limits<uint32_t>::max()) {
            throw invalid_argument("tamaño fuera de rango");
        }
        tamanoPagina_ = static_cast<size_t>(valor);
        cout << "\n  Tamaño configurado: " << tamanoPagina_ << " bytes.\n"
             << "  Archivo asociado: " << rutaBinarioParaTamano(tamanoPagina_) << '\n';
        if (tamanoPaginaActiva_ && *tamanoPaginaActiva_ != tamanoPagina_) {
            cout << "  La base abierta sigue usando páginas de " << *tamanoPaginaActiva_
                 << " bytes hasta que la reabras o cambies de base.\n";
        }
    } catch (const exception&) {
        cout << "\n  Tamaño inválido. Ingresa un entero entre 1 y "
             << numeric_limits<uint32_t>::max() << ".\n";
    }
}

bool InterfazConsola::reabrirBase() {
    gestor_.reset();
    tamanoPaginaActiva_.reset();
    gestor_.emplace("", rutaBinarioParaTamano(tamanoPagina_),
                    CANTIDAD_FRAMES, tamanoPagina_);
    try {
        if (!gestor_->abrirAlmacenamiento()) {
            gestor_.reset();
            return false;
        }
        leerResumenBase();
        tamanoPaginaActiva_ = tamanoPagina_;
    } catch (...) {
        gestor_.reset();
        tamanoPaginaActiva_.reset();
        throw;
    }
    consultasPorId_ = 0;
    consultasPorTexto_ = 0;
    consultasSinResultado_ = 0;
    return true;
}

void InterfazConsola::importarBase() {
    const string rutaBinario = rutaBinarioParaTamano(tamanoPagina_);
    if (gestor_ && tamanoPaginaActiva_ && *tamanoPaginaActiva_ == tamanoPagina_) {
        cout << "\n  El binario ya está abierto. Usa [5] para reabrirlo con el buffer frío.\n";
        return;
    }
    if (filesystem::exists(rutaBinario)) {
        cout << "\n  Ya existe un binario para páginas de " << tamanoPagina_
             << " bytes en " << rutaBinario << ". Usa [5] para reabrirlo.\n";
        return;
    }
    gestor_.reset();
    tamanoPaginaActiva_.reset();

    cout << "\n  CSV predeterminado: " << RUTA_CSV << '\n'
         << "  Destino binario:    " << rutaBinario << '\n';
    string ruta = recortar(leerLinea("  Ruta CSV (Enter para usar la predeterminada): "));
    if (!cin) return;
    if (ruta.size() >= 2 && ruta.front() == '"' && ruta.back() == '"') {
        ruta = ruta.substr(1, ruta.size() - 2);
    }
    if (ruta.empty()) ruta = RUTA_CSV;

    gestor_.emplace(ruta, rutaBinario, CANTIDAD_FRAMES, tamanoPagina_);
    try {
        gestor_->importarCSV();
        leerResumenBase();
        tamanoPaginaActiva_ = tamanoPagina_;
    } catch (...) {
        gestor_.reset();
        tamanoPaginaActiva_.reset();
        throw;
    }
    cout << "\n  Importación lista. Canciones: " << canciones_ << " · Páginas: " << paginas_ << '\n';
}

void InterfazConsola::leerResumenBase() {
    // Este recorrido cuenta registros y obtiene un ID de prueba sin tocar el Buffer Pool.
    Almacenamiento disco(rutaBinarioParaTamano(tamanoPagina_), tamanoPagina_);
    if (!disco.abrir()) {
        throw runtime_error("No se pudo leer el resumen del binario.");
    }
    paginas_ = disco.cantidadPaginas();
    canciones_ = 0;
    primerId_.reset();
    for (IdPagina id = 0; id < paginas_; ++id) {
        const auto canciones = disco.leerPagina(id).leerCanciones();
        canciones_ += canciones.size();
        if (!primerId_ && !canciones.empty()) primerId_ = canciones.front().track_id;
    }
}

// ---------------------------------------------------------------------------
// [5] Monitor del Buffer Pool
// ---------------------------------------------------------------------------
void InterfazConsola::pantallaBufferPool() const {
    if (!gestor_) {
        mostrarEncabezado("Monitor del Buffer Pool");
        cout << "  Importa el CSV desde Operaciones [4].\n";
        pausar();
        return;
    }

    const auto frames = gestor_->estadoFramesBuffer();
    const auto ordenLRU = gestor_->ordenLRUBuffer();
    const auto stats = gestor_->estadisticasBuffer();
    const size_t accesos = stats.hits + stats.misses;
    vector<TarjetaFrame> tarjetas;
    vector<optional<vector<Cancion>>> tracks(frames.size());
    size_t ocupados = 0;
    for (size_t i = 0; i < frames.size(); ++i) {
        const Frame& frame = frames[i];
        TarjetaFrame tarjeta{NEGRITA + "[" + to_string(i + 1) + "] Frame " + to_string(i) + RESET,
                             GRIS + "Libre" + RESET, "", ""};
        if (frame.ocupado) {
            ++ocupados;
            tarjeta[1] = VERDE + "Página " + to_string(frame.pagina.id) + RESET;
            tarjeta[2] = "Pines: " + to_string(frame.pinCount);
            tarjeta[2] += frame.dirtyBit ? " · Dirty: sí" : " · Dirty: no";
            try {
                tracks[i] = frame.pagina.leerCanciones();
                tarjeta[1] += " · " + to_string(tracks[i]->size()) + " tracks";
                if (!tracks[i]->empty()) {
                    tarjeta[3] = acortarTitulo(tracks[i]->front().name, ANCHO_TARJETA);
                }
            } catch (const runtime_error&) {
                tarjeta[3] = AMARILLO + "Error al leer los tracks" + RESET;
            }
        }
        tarjetas.push_back(tarjeta);
    }

    while (true) {
        mostrarEncabezado("Monitor del Buffer Pool");
        cout << "  Frames ocupados: " << ocupados << " · Libres: " << frames.size() - ocupados
             << " · Página: " << tamanoPaginaActiva_.value_or(tamanoPagina_) << " bytes\n";
        cout << "  HIT: " << stats.hits << " · MISS: " << stats.misses
             << " · Lecturas de página: " << stats.lecturasDisco << '\n';
        cout << "  Reemplazos: " << stats.reemplazos << '\n'
             << "  LRU → MRU:";
        if (ordenLRU.empty()) cout << " vacío";
        for (size_t i : ordenLRU) {
            cout << " F" << i << "(P" << frames[i].pagina.id << ")";
        }
        cout << '\n';
        if (accesos > 0) {
            const double tasa = 100.0 * stats.hits / accesos;
            char tasaTexto[16];
            snprintf(tasaTexto, sizeof(tasaTexto), "%.1f", tasa);
            cout << "  Tasa de aciertos: " << barra(tasa, 20) << " " << tasaTexto << " %\n";
        } else {
            cout << "  Tasa de aciertos: sin accesos\n";
        }
        cout << '\n';
        imprimirTarjetasFrames(tarjetas);
        cout << "\n  Elige un frame para ver sus tracks. [0] Volver\n";
        const string opcion = leerOpcion("buffer");
        if (opcion.empty() || opcion == "0") return;

        size_t indice = 0;
        while (indice < frames.size() && opcion != to_string(indice + 1)) ++indice;
        if (indice == frames.size()) {
            mostrarOpcionInvalida();
            continue;
        }

        const Frame& frame = frames[indice];
        mostrarEncabezado("Frame " + to_string(indice));
        if (!frame.ocupado) {
            cout << "  Frame libre.\n";
        } else if (!tracks[indice]) {
            cout << "  No se pudieron leer los tracks de la página " << frame.pagina.id << ".\n";
        } else {
            cout << "  Página " << frame.pagina.id << " · " << tracks[indice]->size() << " tracks\n\n";
            for (const Cancion& cancion : *tracks[indice]) {
                cout << "  " << NEGRITA << textoEnUnaLinea(cancion.name) << RESET << " · "
                     << textoEnUnaLinea(cancion.track_artists) << "\n  ID: "
                     << textoEnUnaLinea(cancion.track_id) << "\n\n";
            }
        }
        pausar();
    }
}

// ---------------------------------------------------------------------------
// [6] Estadísticas de rendimiento
// ---------------------------------------------------------------------------
void InterfazConsola::pantallaEstadisticas() const {
    mostrarEncabezado("Estadísticas de rendimiento");
    if (gestor_) {
        imprimirTabla({"Consultas por ID", "Consultas por texto", "Sin resultado"},
                      {18, 21, 15},
                      {{to_string(consultasPorId_), to_string(consultasPorTexto_),
                        to_string(consultasSinResultado_)}});
        cout << "\n  El monitor del Buffer Pool [5] acumula las lecturas de todas las búsquedas.\n"
             << "  La reconstrucción del índice y el resumen usan lecturas directas.\n";
    } else {
        cout << "  Importa el CSV desde Operaciones [4].\n";
    }
    pausar();
}
