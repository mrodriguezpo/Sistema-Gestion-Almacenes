#pragma once
#include <string>
#include <vector>
#include <cctype>
#include <algorithm>

/**
 * @file ArbolTrie.hpp
 * @brief Implementación desde cero de un Árbol Trie (Árbol de Prefijos) para autocompletado O(L).
 * @details Permite sugerir descripciones de productos en la zona de Entrada y localizar pedidos
 *          por prefijo de ID o descripción en Salida y Auditoría.
 */

struct NodoTrie {
    static constexpr int ALFABETO = 128;
    NodoTrie* hijos[ALFABETO];
    bool esFin = false;
    std::string textoOriginal;

    NodoTrie() {
        for (int i = 0; i < ALFABETO; i++) {
            hijos[i] = nullptr;
        }
    }
};

class ArbolTrie {
private:
    NodoTrie* raiz;
    int totalPalabras;

    static int normalizarChar(unsigned char c) {
        if (c >= 128) return -1;
        return static_cast<int>(std::tolower(c));
    }

    void recolectarDFS(const NodoTrie* nodo, std::vector<std::string>& resultados, size_t limite) const {
        if (nodo == nullptr || resultados.size() >= limite) return;
        if (nodo->esFin) {
            resultados.push_back(nodo->textoOriginal);
            if (resultados.size() >= limite) return;
        }
        for (int i = 0; i < NodoTrie::ALFABETO; i++) {
            if (nodo->hijos[i] != nullptr) {
                recolectarDFS(nodo->hijos[i], resultados, limite);
                if (resultados.size() >= limite) return;
            }
        }
    }

    void destruirRec(NodoTrie* nodo) {
        if (nodo == nullptr) return;
        for (int i = 0; i < NodoTrie::ALFABETO; i++) {
            if (nodo->hijos[i] != nullptr) {
                destruirRec(nodo->hijos[i]);
            }
        }
        delete nodo;
    }

public:
    ArbolTrie() : raiz(new NodoTrie()), totalPalabras(0) {}

    ~ArbolTrie() {
        destruirRec(raiz);
        raiz = nullptr;
    }

    ArbolTrie(const ArbolTrie&) = delete;
    ArbolTrie& operator=(const ArbolTrie&) = delete;

    // Complejidad: O(L) donde L es la longitud del texto
    void insertar(const std::string& texto) {
        if (texto.empty()) return;

        NodoTrie* actual = raiz;
        for (unsigned char ch : texto) {
            int idx = normalizarChar(ch);
            if (idx < 0) continue;
            if (actual->hijos[idx] == nullptr) {
                actual->hijos[idx] = new NodoTrie();
            }
            actual = actual->hijos[idx];
        }

        if (!actual->esFin) {
            actual->esFin = true;
            totalPalabras++;
        }
        actual->textoOriginal = texto;
    }

    // Complejidad: O(L + K) donde L es la longitud del prefijo y K los resultados recolectados
    std::vector<std::string> autocompletar(const std::string& prefijo, size_t limite = 5) const {
        std::vector<std::string> resultados;
        if (limite == 0 || raiz == nullptr) return resultados;

        const NodoTrie* actual = raiz;
        for (unsigned char ch : prefijo) {
            int idx = normalizarChar(ch);
            if (idx < 0) continue;
            if (actual->hijos[idx] == nullptr) {
                return resultados; // Sin coincidencias para ese prefijo
            }
            actual = actual->hijos[idx];
        }

        recolectarDFS(actual, resultados, limite);
        return resultados;
    }

    void limpiar() {
        destruirRec(raiz);
        raiz = new NodoTrie();
        totalPalabras = 0;
    }

    int getTotalPalabras() const {
        return totalPalabras;
    }
};
