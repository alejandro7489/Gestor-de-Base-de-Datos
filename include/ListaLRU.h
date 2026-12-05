#ifndef SPOTIFY_DBMS_LISTA_LRU_H
#define SPOTIFY_DBMS_LISTA_LRU_H

#include <cstddef>
#include <optional>
#include <vector>

using namespace std;

class ListaLRU {
public:
    ListaLRU() = default;
    ListaLRU(const ListaLRU& otra);
    ListaLRU(ListaLRU&& otra) noexcept;
    ListaLRU& operator=(ListaLRU otra) noexcept;
    ~ListaLRU();

    void registrarFrame(size_t indiceFrame);
    void actualizarUso(size_t indiceFrame);
    bool eliminarFrame(size_t indiceFrame);
    optional<size_t> menosReciente() const;
    optional<size_t> masReciente() const;
    vector<size_t> orden() const;
    void intercambiar(ListaLRU& otra) noexcept;

private:
    friend class BufferPool;

    struct Nodo {
        size_t indiceFrame;
        Nodo* anterior;
        Nodo* siguiente;
    };

    Nodo* buscar(size_t indiceFrame) const;
    void anexar(Nodo* nodo) noexcept;
    void desvincular(Nodo* nodo) noexcept;

    Nodo* menosReciente_ = nullptr;
    Nodo* masReciente_ = nullptr;
};

#endif
