#pragma once
#include <string>
#include <vector>

/**
 * @file GrafoAlmacen.hpp
 * @brief Grafo espacial ponderado 2D del almacén (20x12 celdas de 1.5m x 1.5m).
 * @details Modela pasillos principales, secundarios, zonas físicas y bloqueos
 *          temporales de mantenimiento. Provee cálculo de rutas óptimas con A*
 *          / Dijkstra, evaluación de conectividad con Union-Find y cálculo de
 *          red troncal mínima con Kruskal. Sin dependencias gráficas (sin raylib.h).
 */

enum class TipoCeldaMapa {
    PASILLO,
    PASILLO_PRINCIPAL,
    ESTANTERIA_DELICADO,
    ESTANTERIA_PESADO,
    ESTANTERIA_IRREGULAR,
    ENTRADA,
    CARGA_BATERIA,
    MUELLE_NORTE,
    MUELLE_CENTRO,
    MUELLE_SUR,
    BLOQUEO_MANTENIMIENTO
};

struct AristaGrafo {
    int destino = -1;
    float pesoMetros = 1.5f;
};

struct PuntoCriticoMapa {
    std::string nombre;
    TipoCeldaMapa tipoZona = TipoCeldaMapa::PASILLO;
    int filaAcceso = 0;
    int colAcceso = 0;
    int nodoAcceso = 0;
};

struct ResultadoConectividad {
    bool todoConectado = true;
    float porcentajeConectividad = 100.0f;
    int componentesConectados = 1;
    std::vector<std::string> zonasAisladas;
    std::vector<std::string> alertas;
};

struct AristaMST {
    int indiceOrigen = 0;
    int indiceDestino = 0;
    std::string nombreOrigen;
    std::string nombreDestino;
    float pesoMetros = 0.0f;
    std::vector<int> rutaNodos;
};

struct ResultadoKruskal {
    std::vector<AristaMST> aristas;
    float pesoTotalMetros = 0.0f;
    bool arbolCompleto = true;
};

class GrafoAlmacen {
public:
    static constexpr int COLUMNAS = 42;
    static constexpr int FILAS = 23;
    static constexpr int TOTAL_NODOS = FILAS * COLUMNAS;
    static constexpr float TAM_CELDA_METROS = 1.5f;
    static constexpr float PESO_PASILLO_PRINCIPAL = 1.5f;
    static constexpr float PESO_PASILLO_SECUNDARIO = 2.1f;
    static constexpr float PENALIZACION_ROBOT_OCUPADO = 4.5f;

private:
    TipoCeldaMapa grid[FILAS][COLUMNAS]{};
    TipoCeldaMapa gridBase[FILAS][COLUMNAS]{};
    std::vector<std::vector<AristaGrafo>> adyacencia;
    std::vector<PuntoCriticoMapa> puntosCriticos;

    void inicializarMapaBase();

public:
    GrafoAlmacen();

    static int nodoId(int fila, int col) {
        return fila * COLUMNAS + col;
    }

    static int filaDeNodo(int nodo) {
        return nodo / COLUMNAS;
    }

    static int colDeNodo(int nodo) {
        return nodo % COLUMNAS;
    }

    void reiniciarMapa();
    void reconstruirAristas();

    bool esCeldaValida(int fila, int col) const;
    bool esNodoValido(int nodo) const;
    bool esTransitable(int fila, int col) const;
    bool esTransitableNodo(int nodo) const;
    bool esHuellaTransitable(int fila, int col, int tamHuella = 1) const;
    bool esHuellaTransitableNodo(int nodo, int tamHuella = 1) const;
    static bool huellaCubreNodo(int nodoAncla, int tamHuella, int nodoObjetivo);
    bool esPasilloBloqueable(int fila, int col) const;

    bool alternarBloqueoPasillo(int fila, int col);
    void limpiarBloqueos();
    int contarBloqueos() const;

    TipoCeldaMapa getCelda(int fila, int col) const;
    const std::vector<std::vector<AristaGrafo>>& getAdyacencia() const;
    const std::vector<PuntoCriticoMapa>& getPuntosCriticos() const;

    int getNodoAccesoZona(const std::string& nombreZona) const;
    int getNodoAccesoCinta(int idCarril) const;
    int getNodoAccesoCarril(int idCarril) const;
    int getNodoAccesoMuelle(int idLinea) const;
    std::vector<int> getNodosEstacionesCarga() const;

    std::vector<int> calcularRutaOptima(
        int nodoOrigen,
        int nodoDestino,
        const std::vector<int>& nodosOcupados = {},
        bool usarHeuristicaAStar = true,
        int tamHuella = 1,
        const std::vector<int>& nodosBloqueados = {},
        bool destinoExactoAncla = false) const;

    float calcularLongitudRutaMetros(const std::vector<int>& ruta) const;
    ResultadoConectividad evaluarConectividad() const;
    ResultadoKruskal calcularRedMinimaKruskal() const;
};
