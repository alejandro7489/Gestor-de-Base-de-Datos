#include "ListaLRU.h"

#include <utility>

using namespace std;

ListaLRU::ListaLRU(const ListaLRU& otra) : ListaLRU() {
    for (const Nodo* nodo = otra.menosReciente_; nodo; nodo = nodo->siguiente) {
        anexar(new Nodo{nodo->indiceFrame, nullptr, nullptr});
    }
}

ListaLRU::ListaLRU(ListaLRU&& otra) noexcept {
    intercambiar(otra);
}

ListaLRU& ListaLRU::operator=(ListaLRU otra) noexcept {
    intercambiar(otra);
    return *this;
}

ListaLRU::~ListaLRU() {
    while (menosReciente_) {
        Nodo* siguiente = menosReciente_->siguiente;
        delete menosReciente_;
        menosReciente_ = siguiente;
    }
}

void ListaLRU::intercambiar(ListaLRU& otra) noexcept {
    swap(menosReciente_, otra.menosReciente_);
    swap(masReciente_, otra.masReciente_);
}

ListaLRU::Nodo* ListaLRU::buscar(size_t indiceFrame) const {
    for (Nodo* nodo = menosReciente_; nodo; nodo = nodo->siguiente) {
        if (nodo->indiceFrame == indiceFrame) return nodo;
    }
    return nullptr;
}

void ListaLRU::anexar(Nodo* nodo) noexcept {
    nodo->anterior = masReciente_;
    nodo->siguiente = nullptr;
    if (masReciente_) masReciente_->siguiente = nodo;
    else menosReciente_ = nodo;
    masReciente_ = nodo;
}

void ListaLRU::desvincular(Nodo* nodo) noexcept {
    if (nodo->anterior) nodo->anterior->siguiente = nodo->siguiente;
    else menosReciente_ = nodo->siguiente;
    if (nodo->siguiente) nodo->siguiente->anterior = nodo->anterior;
    else masReciente_ = nodo->anterior;
}

void ListaLRU::registrarFrame(size_t indiceFrame) {
    actualizarUso(indiceFrame);
}

void ListaLRU::actualizarUso(size_t indiceFrame) {
    Nodo* nodo = buscar(indiceFrame);
    if (!nodo) {
        anexar(new Nodo{indiceFrame, nullptr, nullptr});
    } else if (nodo != masReciente_) {
        desvincular(nodo);
        anexar(nodo);
    }
}

bool ListaLRU::eliminarFrame(size_t indiceFrame) {
    Nodo* nodo = buscar(indiceFrame);
    if (!nodo) return false;
    desvincular(nodo);
    delete nodo;
    return true;
}

optional<size_t> ListaLRU::menosReciente() const {
    if (!menosReciente_) return nullopt;
    return menosReciente_->indiceFrame;
}

optional<size_t> ListaLRU::masReciente() const {
    if (!masReciente_) return nullopt;
    return masReciente_->indiceFrame;
}

vector<size_t> ListaLRU::orden() const {
    vector<size_t> resultado;
    for (const Nodo* nodo = menosReciente_; nodo; nodo = nodo->siguiente) {
        resultado.push_back(nodo->indiceFrame);
    }
    return resultado;
}
