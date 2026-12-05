#ifndef SPOTIFY_DBMS_TABLA_HASH_H
#define SPOTIFY_DBMS_TABLA_HASH_H

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std;

// Cada clave completa se asocia con una posición, por ejemplo, el ID de una página.
class TablaHash {
public:
    explicit TablaHash(size_t capacidad = 101);
    TablaHash(const TablaHash& otra);
    TablaHash& operator=(const TablaHash& otra);
    ~TablaHash();

    size_t capacidad() const;

    void insertar(const string& clave, size_t posicion);
    optional<size_t> buscar(const string& clave) const;
    bool eliminar(const string& clave);
    vector<pair<string, size_t>> contenidoBucket(size_t indice) const;
    void intercambiar(TablaHash& otra) noexcept;

private:
    friend class BufferPool;

    struct Nodo {
        string clave;
        size_t posicion;
        Nodo* siguiente;
    };

    size_t indiceBucket(string_view clave) const noexcept;
    optional<size_t> buscarVista(string_view clave) const noexcept;
    vector<Nodo*> buckets_;
};

#endif
