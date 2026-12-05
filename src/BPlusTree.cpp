#include "BPlusTree.h"
#include <algorithm>

BPlusTree::BPlusTree(size_t orden)
    : raiz_(new Nodo()), orden_(max<size_t>(orden, 3)), maxClaves_(orden_ - 1) {}

BPlusTree::~BPlusTree() { liberar(raiz_); }

void BPlusTree::liberar(Nodo* n) {
    if (!n) return;
    if (!n->hoja) for (Nodo* h : n->hijos) liberar(h);
    delete n;
}

void BPlusTree::limpiar() {
    liberar(raiz_);
    raiz_ = new Nodo();
    tamano_ = 0;
}

size_t BPlusTree::altura() const {
    size_t h = 1;
    for (const Nodo* n = raiz_; !n->hoja; n = n->hijos.front()) ++h;
    return h;
}

const BPlusTree::Nodo* BPlusTree::buscarHoja(const string& clave) const {
    const Nodo* n = raiz_;
    while (!n->hoja) {
        size_t i = upper_bound(n->claves.begin(), n->claves.end(), clave) - n->claves.begin();
        n = n->hijos[i];
    }
    return n;
}

optional<IdPagina> BPlusTree::buscar(const string& clave) const {
    const Nodo* hoja = buscarHoja(clave);
    auto it = lower_bound(hoja->claves.begin(), hoja->claves.end(), clave);
    if (it == hoja->claves.end() || *it != clave) return nullopt;
    return hoja->valores[it - hoja->claves.begin()];
}

optional<BPlusTree::Division> BPlusTree::insertarRec(Nodo* n, const string& clave, IdPagina pagina) {
    if (n->hoja) {
        size_t i = lower_bound(n->claves.begin(), n->claves.end(), clave) - n->claves.begin();
        if (i < n->claves.size() && n->claves[i] == clave) {   // clave existente: actualiza
            n->valores[i] = pagina;
            return nullopt;
        }
        n->claves.insert(n->claves.begin() + i, clave);
        n->valores.insert(n->valores.begin() + i, pagina);
        ++tamano_;

        if (n->claves.size() <= maxClaves_) return nullopt;

        // Split de hoja: la clave sube COPIADA
        size_t mid = n->claves.size() / 2;
        Nodo* der = new Nodo();
        der->claves.assign(n->claves.begin() + mid, n->claves.end());
        der->valores.assign(n->valores.begin() + mid, n->valores.end());
        n->claves.resize(mid);
        n->valores.resize(mid);
        der->siguiente = n->siguiente;
        n->siguiente = der;
        return Division{der->claves.front(), der};
    }

    size_t i = upper_bound(n->claves.begin(), n->claves.end(), clave) - n->claves.begin();
    auto div = insertarRec(n->hijos[i], clave, pagina);
    if (!div) return nullopt;

    n->claves.insert(n->claves.begin() + i, div->clave);
    n->hijos.insert(n->hijos.begin() + i + 1, div->derecho);
    if (n->claves.size() <= maxClaves_) return nullopt;

    // Split de nodo interno: la clave del medio SUBE (no se copia)
    size_t mid = n->claves.size() / 2;
    string subida = n->claves[mid];
    Nodo* der = new Nodo();
    der->hoja = false;
    der->claves.assign(n->claves.begin() + mid + 1, n->claves.end());
    der->hijos.assign(n->hijos.begin() + mid + 1, n->hijos.end());
    n->claves.resize(mid);
    n->hijos.resize(mid + 1);
    return Division{subida, der};
}

void BPlusTree::insertar(const string& clave, IdPagina pagina) {
    auto div = insertarRec(raiz_, clave, pagina);
    if (div) {
        Nodo* nueva = new Nodo();
        nueva->hoja = false;
        nueva->claves.push_back(div->clave);
        nueva->hijos = {raiz_, div->derecho};
        raiz_ = nueva;
    }
}

// Eliminación "perezosa": quita de la hoja sin rebalancear.
// Es correcta para búsquedas; simplifica mucho el código.
bool BPlusTree::eliminar(const string& clave) {
    Nodo* hoja = const_cast<Nodo*>(buscarHoja(clave));
    auto it = lower_bound(hoja->claves.begin(), hoja->claves.end(), clave);
    if (it == hoja->claves.end() || *it != clave) return false;
    size_t i = it - hoja->claves.begin();
    hoja->claves.erase(hoja->claves.begin() + i);
    hoja->valores.erase(hoja->valores.begin() + i);
    --tamano_;
    return true;
}