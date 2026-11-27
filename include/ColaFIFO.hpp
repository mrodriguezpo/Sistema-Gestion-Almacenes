#pragma once
#include <vector>
#include <stdexcept>

/**
 * @file ColaFIFO.hpp
 * @brief Implementación desde cero de una Cola FIFO (First-In, First-Out) mediante nodos enlazados.
 * @details Utilizada para cada uno de los 3 carriles del Rack Multinivel (Flow Racks) y para
 *          la cola de carga interna de cada Robot especializado.
 */

template <typename T>
struct NodoCola {
    T dato;
    NodoCola<T>* siguiente;

    NodoCola(const T& valor) : dato(valor), siguiente(nullptr) {}
};

template <typename T>
class ColaFIFO {
private:
    NodoCola<T>* frente;
    NodoCola<T>* finalCola;
    int cantidad;

    void copiarDesde(const ColaFIFO<T>& otra) {
        NodoCola<T>* actual = otra.frente;
        while (actual != nullptr) {
            enqueue(actual->dato);
            actual = actual->siguiente;
        }
    }

public:
    ColaFIFO() : frente(nullptr), finalCola(nullptr), cantidad(0) {}

    ColaFIFO(const ColaFIFO<T>& otra) : frente(nullptr), finalCola(nullptr), cantidad(0) {
        copiarDesde(otra);
    }

    ColaFIFO<T>& operator=(const ColaFIFO<T>& otra) {
        if (this != &otra) {
            limpiar();
            copiarDesde(otra);
        }
        return *this;
    }

    ~ColaFIFO() {
        limpiar();
    }

    // Complejidad: O(1) - Inserta al final moviendo únicamente el puntero 'finalCola->siguiente' y 'finalCola'
    void enqueue(const T& valor) {
        NodoCola<T>* nuevo = new NodoCola<T>(valor);
        if (estaVacia()) {
            frente = nuevo;
            finalCola = nuevo;
        } else {
            finalCola->siguiente = nuevo;
            finalCola = nuevo;
        }
        cantidad++;
    }

    // Complejidad: O(1) - Extrae del inicio avanzando el puntero 'frente = frente->siguiente'
    T dequeue() {
        if (estaVacia()) {
            throw std::runtime_error("Cola FIFO vacia");
        }
        NodoCola<T>* nodoBorrar = frente;
        T valor = nodoBorrar->dato;
        frente = frente->siguiente;
        if (frente == nullptr) {
            finalCola = nullptr;
        }
        delete nodoBorrar;
        cantidad--;
        return valor;
    }

    // Complejidad: O(1) - Consulta directa al puntero 'frente'
    T& peek() {
        return frente->dato;
    }

    const T& peek() const {
        return frente->dato;
    }

    bool estaVacia() const {
        return frente == nullptr;
    }

    int size() const {
        return cantidad;
    }

    void limpiar() {
        while (!estaVacia()) {
            dequeue();
        }
    }

    // Exporta los elementos de frente a final para visualización en GUI
    std::vector<T> exportarVector() const {
        std::vector<T> resultado;
        NodoCola<T>* actual = frente;
        while (actual != nullptr) {
            resultado.push_back(actual->dato);
            actual = actual->siguiente;
        }
        return resultado;
    }
};

