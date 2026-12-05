#include "BufferPool.h"

#include <charconv>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

using namespace std;

BufferPool::BufferPool(size_t capacidad, size_t tamanoPagina)
    : tamanoPagina_(tamanoPagina), tablaPaginas_(capacidad) {
    if (tamanoPagina_ == 0) {
        throw invalid_argument("El tamano de pagina debe ser mayor que cero.");
    }
    frames_.reserve(capacidad);
    for (size_t i = 0; i < capacidad; ++i) {
        frames_.emplace_back(tamanoPagina_);
    }
}

BufferPool& BufferPool::operator=(BufferPool otro) noexcept {
    intercambiar(otro);
    return *this;
}

void BufferPool::intercambiar(BufferPool& otro) noexcept {
    frames_.swap(otro.frames_);
    swap(tamanoPagina_, otro.tamanoPagina_);
    tablaPaginas_.intercambiar(otro.tablaPaginas_);
    listaLRU_.intercambiar(otro.listaLRU_);
    swap(estadisticas_, otro.estadisticas_);
}

size_t BufferPool::capacidad() const {
    return frames_.size();
}

size_t BufferPool::tamanoPagina() const {
    return tamanoPagina_;
}

EstadisticasBuffer BufferPool::estadisticas() const {
    return estadisticas_;
}

size_t BufferPool::framesOcupados() const {
    size_t cantidad = 0;
    for (const Frame& frame : frames_) {
        if (frame.ocupado) {
            ++cantidad;
        }
    }
    return cantidad;
}

vector<Frame> BufferPool::estadoFrames() const {
    return frames_;
}

vector<size_t> BufferPool::ordenLRU() const {
    return listaLRU_.orden();
}

bool BufferPool::estaResidente(IdPagina id) const {
    return buscarFrame(id).has_value();
}

optional<size_t> BufferPool::buscarFrame(IdPagina id) const {
    // La representación decimal cabe en el arreglo incluso para el ID máximo.
    // Liberar un pin puede ser necesario después de un fallo de memoria.
    char clave[numeric_limits<IdPagina>::digits10 + 1];
    const auto conversion = to_chars(clave, clave + sizeof(clave), id);
    return tablaPaginas_.buscarVista(string_view(clave, static_cast<size_t>(conversion.ptr - clave)));
}

optional<size_t> BufferPool::elegirFrameParaCargar() const {
    // 1) Preferir un frame vacio.
    for (size_t i = 0; i < frames_.size(); ++i) {
        if (!frames_[i].ocupado) {
            return i;
        }
    }
    // 2) Recorrer desde el frame menos reciente hacia el más reciente.
    for (const auto* nodo = listaLRU_.menosReciente_; nodo; nodo = nodo->siguiente) {
        const Frame& frame = frames_[nodo->indiceFrame];
        if (frame.pinCount == 0 && !frame.dirtyBit) {
            return nodo->indiceFrame;
        }
    }
    // 3) Todos fijados (o sucios): no hay victima elegible.
    return nullopt;
}

const Pagina& BufferPool::obtenerPagina(IdPagina id, Almacenamiento& almacenamiento) {
    // HIT: la pagina ya esta en RAM. No se toca el disco.
    if (const optional<size_t> residente = buscarFrame(id)) {
        Frame& frame = frames_[*residente];
        if (frame.pinCount == numeric_limits<size_t>::max()) {
            throw overflow_error("Demasiados pines para la pagina solicitada.");
        }
        listaLRU_.actualizarUso(*residente);
        ++frame.pinCount;
        ++estadisticas_.hits;
        return frame.pagina;
    }

    // MISS: primero comprobar que existe donde guardar la pagina.
    const optional<size_t> destino = elegirFrameParaCargar();
    if (!destino) {
        throw runtime_error("No hay frames libres ni paginas limpias sin pines.");
    }

    Pagina leida = almacenamiento.leerPagina(id);
    if (leida.id != id) {
        throw runtime_error("El almacenamiento devolvio la pagina " + to_string(leida.id) +
                            " al pedir la pagina " + to_string(id) + ".");
    }
    if (leida.datos.size() != tamanoPagina_) {
        throw runtime_error("La pagina " + to_string(id) +
                            " no tiene el tamano de pagina del buffer.");
    }

    Frame& frame = frames_[*destino];
    const bool reemplazo = frame.ocupado;
    const string claveAnterior = reemplazo ? to_string(frame.pagina.id) : string{};
    const string claveNueva = to_string(id);

    // Completar las reservas antes de retirar la asociación anterior.
    tablaPaginas_.insertar(claveNueva, *destino);
    try {
        listaLRU_.registrarFrame(*destino);
    } catch (...) {
        tablaPaginas_.eliminar(claveNueva);
        throw;
    }
    if (reemplazo) {
        tablaPaginas_.eliminar(claveAnterior);
        ++estadisticas_.reemplazos;
    }
    frame.pagina = move(leida);
    frame.ocupado = true;
    frame.pinCount = 1;
    frame.dirtyBit = false;
    ++estadisticas_.misses;
    ++estadisticas_.lecturasDisco;
    return frame.pagina;
}

void BufferPool::liberarPagina(IdPagina id) {
    const optional<size_t> residente = buscarFrame(id);
    if (!residente) {
        throw logic_error("No se puede liberar la pagina " + to_string(id) +
                          ": no esta en el buffer.");
    }
    Frame& frame = frames_[*residente];
    if (frame.pinCount == 0) {
        throw logic_error("No se puede liberar la pagina " + to_string(id) +
                          ": no tiene solicitudes pendientes.");
    }
    --frame.pinCount;
}

