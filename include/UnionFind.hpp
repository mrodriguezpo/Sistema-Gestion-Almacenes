#pragma once
#include <vector>

/**
 * @file UnionFind.hpp
 * @brief Estructura de Conjuntos Disjuntos (Union-Find) en C++17 puro.
 * @details Implementa compresión de caminos iterativa y unión por rango para
 *          evaluar conectividad espacial del almacén en O(alpha(N)) y servir
 *          como motor de detección de ciclos en Kruskal.
 */

class UnionFind {
private:
    std::vector<int> padre;
    std::vector<int> rango;
    int componentes;

public:
    explicit UnionFind(int n) {
        const int nValido = (n < 0) ? 0 : n;
        padre.resize(static_cast<size_t>(nValido));
        rango.assign(static_cast<size_t>(nValido), 0);
        for (int i = 0; i < nValido; ++i) {
            padre[static_cast<size_t>(i)] = i;
        }
        componentes = nValido;
    }

    int find(int x) {
        const int n = static_cast<int>(padre.size());
        if (x < 0 || x >= n) {
            return -1;
        }

        int raiz = x;
        while (padre[static_cast<size_t>(raiz)] != raiz) {
            raiz = padre[static_cast<size_t>(raiz)];
        }

        int actual = x;
        while (actual != raiz) {
            int siguiente = padre[static_cast<size_t>(actual)];
            padre[static_cast<size_t>(actual)] = raiz;
            actual = siguiente;
        }
        return raiz;
    }

    bool unite(int a, int b) {
        int ra = find(a);
        int rb = find(b);
        if (ra == -1 || rb == -1 || ra == rb) {
            return false;
        }

        if (rango[static_cast<size_t>(ra)] < rango[static_cast<size_t>(rb)]) {
            padre[static_cast<size_t>(ra)] = rb;
        } else if (rango[static_cast<size_t>(ra)] > rango[static_cast<size_t>(rb)]) {
            padre[static_cast<size_t>(rb)] = ra;
        } else {
            padre[static_cast<size_t>(rb)] = ra;
            ++rango[static_cast<size_t>(ra)];
        }
        --componentes;
        return true;
    }

    bool conectados(int a, int b) {
        int ra = find(a);
        int rb = find(b);
        return ra != -1 && ra == rb;
    }

    int contarComponentes() const {
        return componentes;
    }

    int size() const {
        return static_cast<int>(padre.size());
    }
};
