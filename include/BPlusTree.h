#ifndef SPOTIFY_DBMS_BPLUS_TREE_H
#define SPOTIFY_DBMS_BPLUS_TREE_H

#include "Almacenamiento.h"   // para IdPagina

#include <cstddef>
#include <utility>
#include <optional>
#include <string>
#include <vector>

using namespace std;

class BPlusTree {
public:
    explicit BPlusTree(size_t orden = 64);   // máx. hijos por nodo interno
    ~BPlusTree();
    BPlusTree(const BPlusTree&) = delete;
    BPlusTree& operator=(const BPlusTree&) = delete;

    void insertar(const string& clave, IdPagina pagina);
    optional<IdPagina> buscar(const string& clave) const;
    bool eliminar(const string& clave);
    void limpiar();

    size_t tamano() const { return tamano_; }
    size_t altura() const;

    size_t orden() const { return orden_; }

    void intercambiar(BPlusTree& otro) noexcept {
        swap(raiz_, otro.raiz_);
        swap(orden_, otro.orden_);
        swap(maxClaves_, otro.maxClaves_);
        swap(tamano_, otro.tamano_);
    }

private:
    struct Nodo {
        bool hoja = true;
        vector<string> claves;
        vector<Nodo*> hijos;        // solo nodos internos
        vector<IdPagina> valores;   // solo hojas
        Nodo* siguiente = nullptr;  // enlace entre hojas (rangos)
    };
    struct Division { string clave; Nodo* derecho; };

    optional<Division> insertarRec(Nodo* n, const string& clave, IdPagina pagina);
    const Nodo* buscarHoja(const string& clave) const;
    void liberar(Nodo* n);

    Nodo* raiz_;
    size_t orden_;
    size_t maxClaves_;
    size_t tamano_ = 0;
};

#endif