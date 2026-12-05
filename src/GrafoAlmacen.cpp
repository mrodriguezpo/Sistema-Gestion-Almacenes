#include "GrafoAlmacen.hpp"
#include "UnionFind.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>

namespace {

bool esCeldaTransitableTipo(TipoCeldaMapa tipo) {
    return tipo == TipoCeldaMapa::PASILLO || tipo == TipoCeldaMapa::PASILLO_PRINCIPAL;
}

struct EstadoBusqueda {
    int nodo = -1;
    float f = 0.0f;
    float g = 0.0f;

    bool operator>(const EstadoBusqueda& otro) const {
        if (f != otro.f) {
            return f > otro.f;
        }
        return g > otro.g;
    }
};

struct CandidatoMetaArista {
    int idxOrigen = 0;
    int idxDestino = 0;
    float pesoMetros = 0.0f;
    std::vector<int> rutaNodos;
};

} // namespace

GrafoAlmacen::GrafoAlmacen() {
    reiniciarMapa();
}

void GrafoAlmacen::inicializarMapaBase() {
    for (int f = 0; f < FILAS; ++f) {
        for (int c = 0; c < COLUMNAS; ++c) {
            gridBase[f][c] = TipoCeldaMapa::PASILLO;
        }
    }

    // 1. Pasillos principales conectados con Entrada, Estaciones de Carga y Salidas (Muelles)
    for (int f = 4; f <= 7; ++f) {
        gridBase[f][2] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    }
    for (int f = 1; f <= 10; ++f) {
        gridBase[f][3] = TipoCeldaMapa::PASILLO_PRINCIPAL;
        gridBase[f][15] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    }
    for (int c = 3; c <= 15; ++c) {
        gridBase[4][c] = TipoCeldaMapa::PASILLO_PRINCIPAL;
        gridBase[7][c] = TipoCeldaMapa::PASILLO_PRINCIPAL;
        gridBase[10][c] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    }
    gridBase[10][2] = TipoCeldaMapa::PASILLO_PRINCIPAL;

    // Conexiones directas de los pasillos principales con las salidas de carga (Muelles N/C/S)
    gridBase[1][16] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    gridBase[1][17] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    gridBase[5][16] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    gridBase[5][17] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    gridBase[9][16] = TipoCeldaMapa::PASILLO_PRINCIPAL;
    gridBase[9][17] = TipoCeldaMapa::PASILLO_PRINCIPAL;

    // 2. Zonas físicas no transitables
    for (int f = 4; f <= 7; ++f) {
        for (int c = 0; c <= 1; ++c) {
            gridBase[f][c] = TipoCeldaMapa::ENTRADA;
        }
    }
    for (int f = 1; f <= 3; ++f) {
        for (int c = 5; c <= 12; ++c) {
            gridBase[f][c] = TipoCeldaMapa::ESTANTERIA_DELICADO;
        }
    }
    for (int f = 5; f <= 6; ++f) {
        for (int c = 5; c <= 11; ++c) {
            gridBase[f][c] = TipoCeldaMapa::ESTANTERIA_PESADO;
        }
    }
    for (int f = 8; f <= 9; ++f) {
        for (int c = 5; c <= 10; ++c) {
            gridBase[f][c] = TipoCeldaMapa::ESTANTERIA_IRREGULAR;
        }
    }

    // Estaciones de carga (una dedicada para cada tipo de robot: Delicado, Pesado, Irregular, Experto)
    gridBase[11][2] = TipoCeldaMapa::CARGA_BATERIA;
    gridBase[11][3] = TipoCeldaMapa::CARGA_BATERIA;
    gridBase[11][6] = TipoCeldaMapa::CARGA_BATERIA;
    gridBase[11][7] = TipoCeldaMapa::CARGA_BATERIA;
    gridBase[11][10] = TipoCeldaMapa::CARGA_BATERIA;
    gridBase[11][11] = TipoCeldaMapa::CARGA_BATERIA;
    gridBase[11][14] = TipoCeldaMapa::CARGA_BATERIA;
    gridBase[11][15] = TipoCeldaMapa::CARGA_BATERIA;

    // Muelles de salida
    for (int f = 1; f <= 2; ++f) {
        for (int c = 18; c <= 19; ++c) {
            gridBase[f][c] = TipoCeldaMapa::MUELLE_NORTE;
        }
    }
    for (int f = 5; f <= 6; ++f) {
        for (int c = 18; c <= 19; ++c) {
            gridBase[f][c] = TipoCeldaMapa::MUELLE_CENTRO;
        }
    }
    for (int f = 9; f <= 10; ++f) {
        for (int c = 18; c <= 19; ++c) {
            gridBase[f][c] = TipoCeldaMapa::MUELLE_SUR;
        }
    }

    for (int f = 0; f < FILAS; ++f) {
        for (int c = 0; c < COLUMNAS; ++c) {
            grid[f][c] = gridBase[f][c];
        }
    }

    // 3. 11 anclas transitables de acceso a zonas críticas
    puntosCriticos = {
        {"Entrada",               TipoCeldaMapa::ENTRADA,              5,  2,  nodoId(5, 2)},
        {"Estanteria Delicado",   TipoCeldaMapa::ESTANTERIA_DELICADO,  4,  8,  nodoId(4, 8)},
        {"Estanteria Pesado",     TipoCeldaMapa::ESTANTERIA_PESADO,    7,  8,  nodoId(7, 8)},
        {"Estanteria Irregular",  TipoCeldaMapa::ESTANTERIA_IRREGULAR, 10, 7,  nodoId(10, 7)},
        {"Est. Carga Delicado",   TipoCeldaMapa::CARGA_BATERIA,        10, 3,  nodoId(10, 3)},
        {"Est. Carga Pesado",     TipoCeldaMapa::CARGA_BATERIA,        10, 6,  nodoId(10, 6)},
        {"Est. Carga Irregular",  TipoCeldaMapa::CARGA_BATERIA,        10, 10, nodoId(10, 10)},
        {"Est. Carga Experto",    TipoCeldaMapa::CARGA_BATERIA,        10, 15, nodoId(10, 15)},
        {"Muelle Norte",          TipoCeldaMapa::MUELLE_NORTE,         1,  17, nodoId(1, 17)},
        {"Muelle Centro",         TipoCeldaMapa::MUELLE_CENTRO,        5,  17, nodoId(5, 17)},
        {"Muelle Sur",            TipoCeldaMapa::MUELLE_SUR,           9,  17, nodoId(9, 17)}
    };
}

void GrafoAlmacen::reiniciarMapa() {
    inicializarMapaBase();
    reconstruirAristas();
}

void GrafoAlmacen::reconstruirAristas() {
    adyacencia.assign(TOTAL_NODOS, {});
    static constexpr int dFila[4] = {-1, 1, 0, 0};
    static constexpr int dCol[4] = {0, 0, -1, 1};

    for (int f = 0; f < FILAS; ++f) {
        for (int c = 0; c < COLUMNAS; ++c) {
            if (!esCeldaTransitableTipo(grid[f][c])) {
                continue;
            }
            const int u = nodoId(f, c);
            const bool uPrincipal = (grid[f][c] == TipoCeldaMapa::PASILLO_PRINCIPAL);

            for (int dir = 0; dir < 4; ++dir) {
                const int nf = f + dFila[dir];
                const int nc = c + dCol[dir];
                if (!esCeldaValida(nf, nc) || !esCeldaTransitableTipo(grid[nf][nc])) {
                    continue;
                }
                const int v = nodoId(nf, nc);
                const bool vPrincipal = (grid[nf][nc] == TipoCeldaMapa::PASILLO_PRINCIPAL);
                const float peso = (uPrincipal && vPrincipal)
                    ? PESO_PASILLO_PRINCIPAL
                    : PESO_PASILLO_SECUNDARIO;
                adyacencia[static_cast<size_t>(u)].push_back({v, peso});
            }
        }
    }
}

bool GrafoAlmacen::esCeldaValida(int fila, int col) const {
    return fila >= 0 && fila < FILAS && col >= 0 && col < COLUMNAS;
}

bool GrafoAlmacen::esNodoValido(int nodo) const {
    return nodo >= 0 && nodo < TOTAL_NODOS;
}

bool GrafoAlmacen::esTransitable(int fila, int col) const {
    if (!esCeldaValida(fila, col)) {
        return false;
    }
    return esCeldaTransitableTipo(grid[fila][col]);
}

bool GrafoAlmacen::esTransitableNodo(int nodo) const {
    if (!esNodoValido(nodo)) {
        return false;
    }
    return esTransitable(filaDeNodo(nodo), colDeNodo(nodo));
}

bool GrafoAlmacen::esPasilloBloqueable(int fila, int col) const {
    if (!esCeldaValida(fila, col)) {
        return false;
    }
    const TipoCeldaMapa tipo = grid[fila][col];
    return tipo == TipoCeldaMapa::PASILLO ||
           tipo == TipoCeldaMapa::PASILLO_PRINCIPAL ||
           tipo == TipoCeldaMapa::BLOQUEO_MANTENIMIENTO;
}

bool GrafoAlmacen::alternarBloqueoPasillo(int fila, int col) {
    if (!esPasilloBloqueable(fila, col)) {
        return false;
    }

    if (grid[fila][col] == TipoCeldaMapa::BLOQUEO_MANTENIMIENTO) {
        grid[fila][col] = gridBase[fila][col];
    } else {
        grid[fila][col] = TipoCeldaMapa::BLOQUEO_MANTENIMIENTO;
    }

    reconstruirAristas();
    return true;
}

void GrafoAlmacen::limpiarBloqueos() {
    for (int f = 0; f < FILAS; ++f) {
        for (int c = 0; c < COLUMNAS; ++c) {
            if (grid[f][c] == TipoCeldaMapa::BLOQUEO_MANTENIMIENTO) {
                grid[f][c] = gridBase[f][c];
            }
        }
    }
    reconstruirAristas();
}

int GrafoAlmacen::contarBloqueos() const {
    int conteo = 0;
    for (int f = 0; f < FILAS; ++f) {
        for (int c = 0; c < COLUMNAS; ++c) {
            if (grid[f][c] == TipoCeldaMapa::BLOQUEO_MANTENIMIENTO) {
                ++conteo;
            }
        }
    }
    return conteo;
}

TipoCeldaMapa GrafoAlmacen::getCelda(int fila, int col) const {
    if (!esCeldaValida(fila, col)) {
        return TipoCeldaMapa::BLOQUEO_MANTENIMIENTO;
    }
    return grid[fila][col];
}

const std::vector<std::vector<AristaGrafo>>& GrafoAlmacen::getAdyacencia() const {
    return adyacencia;
}

const std::vector<PuntoCriticoMapa>& GrafoAlmacen::getPuntosCriticos() const {
    return puntosCriticos;
}

int GrafoAlmacen::getNodoAccesoZona(const std::string& nombreZona) const {
    for (const auto& punto : puntosCriticos) {
        if (punto.nombre == nombreZona) {
            return punto.nodoAcceso;
        }
    }
    return -1;
}

int GrafoAlmacen::getNodoAccesoCarril(int idCarril) const {
    switch (idCarril) {
        case 1: return nodoId(4, 8);   // Estanteria Delicado (88)
        case 2: return nodoId(7, 8);   // Estanteria Pesado (148)
        case 3: return nodoId(10, 7);  // Estanteria Irregular (207)
        default: return -1;
    }
}

int GrafoAlmacen::getNodoAccesoMuelle(int idLinea) const {
    switch (idLinea) {
        case 1: return nodoId(1, 17);  // Muelle Norte (37)
        case 2: return nodoId(5, 17);  // Muelle Centro (117)
        case 3: return nodoId(9, 17);  // Muelle Sur (197)
        default: return -1;
    }
}

std::vector<int> GrafoAlmacen::getNodosEstacionesCarga() const {
    return {nodoId(10, 3), nodoId(10, 6), nodoId(10, 10), nodoId(10, 15)};
}

std::vector<int> GrafoAlmacen::calcularRutaOptima(
    int nodoOrigen,
    int nodoDestino,
    const std::vector<int>& nodosOcupados,
    bool usarHeuristicaAStar) const {
    if (!esTransitableNodo(nodoOrigen) || !esTransitableNodo(nodoDestino)) {
        return {};
    }
    if (nodoOrigen == nodoDestino) {
        return {nodoOrigen};
    }

    bool ocupado[TOTAL_NODOS]{};
    for (int nodoOcc : nodosOcupados) {
        if (esNodoValido(nodoOcc)) {
            ocupado[nodoOcc] = true;
        }
    }

    const int destFila = filaDeNodo(nodoDestino);
    const int destCol = colDeNodo(nodoDestino);

    auto heuristica = [&](int nodo) -> float {
        if (!usarHeuristicaAStar) {
            return 0.0f;
        }
        const int df = std::abs(filaDeNodo(nodo) - destFila);
        const int dc = std::abs(colDeNodo(nodo) - destCol);
        return static_cast<float>(df + dc) * PESO_PASILLO_PRINCIPAL;
    };

    constexpr float INF = std::numeric_limits<float>::infinity();
    std::vector<float> gScore(TOTAL_NODOS, INF);
    std::vector<int> padre(TOTAL_NODOS, -1);

    std::priority_queue<EstadoBusqueda, std::vector<EstadoBusqueda>, std::greater<EstadoBusqueda>> frontera;

    gScore[static_cast<size_t>(nodoOrigen)] = 0.0f;
    frontera.push({nodoOrigen, heuristica(nodoOrigen), 0.0f});

    while (!frontera.empty()) {
        const EstadoBusqueda actual = frontera.top();
        frontera.pop();

        if (actual.g > gScore[static_cast<size_t>(actual.nodo)]) {
            continue;
        }
        if (actual.nodo == nodoDestino) {
            break;
        }

        for (const AristaGrafo& arista : adyacencia[static_cast<size_t>(actual.nodo)]) {
            const int v = arista.destino;
            float costoPaso = arista.pesoMetros;
            if (v != nodoOrigen && ocupado[v]) {
                costoPaso += PENALIZACION_ROBOT_OCUPADO;
            }
            const float nuevoG = actual.g + costoPaso;
            if (nuevoG < gScore[static_cast<size_t>(v)]) {
                gScore[static_cast<size_t>(v)] = nuevoG;
                padre[static_cast<size_t>(v)] = actual.nodo;
                frontera.push({v, nuevoG + heuristica(v), nuevoG});
            }
        }
    }

    if (padre[static_cast<size_t>(nodoDestino)] == -1) {
        return {};
    }

    std::vector<int> ruta;
    for (int curr = nodoDestino; curr != -1; curr = padre[static_cast<size_t>(curr)]) {
        ruta.push_back(curr);
    }
    std::reverse(ruta.begin(), ruta.end());
    return ruta;
}

float GrafoAlmacen::calcularLongitudRutaMetros(const std::vector<int>& ruta) const {
    if (ruta.size() <= 1) {
        return 0.0f;
    }

    float total = 0.0f;
    for (size_t i = 0; i + 1 < ruta.size(); ++i) {
        const int u = ruta[i];
        const int v = ruta[i + 1];
        if (!esNodoValido(u) || !esNodoValido(v)) {
            continue;
        }

        bool encontrada = false;
        for (const AristaGrafo& arista : adyacencia[static_cast<size_t>(u)]) {
            if (arista.destino == v) {
                total += arista.pesoMetros;
                encontrada = true;
                break;
            }
        }
        if (!encontrada) {
            const bool uPrinc = grid[filaDeNodo(u)][colDeNodo(u)] == TipoCeldaMapa::PASILLO_PRINCIPAL;
            const bool vPrinc = grid[filaDeNodo(v)][colDeNodo(v)] == TipoCeldaMapa::PASILLO_PRINCIPAL;
            total += (uPrinc && vPrinc) ? PESO_PASILLO_PRINCIPAL : PESO_PASILLO_SECUNDARIO;
        }
    }
    return total;
}

ResultadoConectividad GrafoAlmacen::evaluarConectividad() const {
    ResultadoConectividad resultado;
    UnionFind uf(TOTAL_NODOS);

    for (int u = 0; u < TOTAL_NODOS; ++u) {
        if (!esTransitableNodo(u)) {
            continue;
        }
        for (const AristaGrafo& arista : adyacencia[static_cast<size_t>(u)]) {
            if (u < arista.destino) {
                uf.unite(u, arista.destino);
            }
        }
    }

    std::vector<bool> raizTransitableVista(TOTAL_NODOS, false);
    int componentesTransitables = 0;
    for (int u = 0; u < TOTAL_NODOS; ++u) {
        if (!esTransitableNodo(u)) {
            continue;
        }
        const int raiz = uf.find(u);
        if (raiz >= 0 && !raizTransitableVista[static_cast<size_t>(raiz)]) {
            raizTransitableVista[static_cast<size_t>(raiz)] = true;
            ++componentesTransitables;
        }
    }
    resultado.componentesConectados = componentesTransitables;

    std::vector<int> conteoCriticosPorRaiz(TOTAL_NODOS, 0);
    int raizEntrada = -1;
    int maxCriticos = 0;

    for (const auto& punto : puntosCriticos) {
        if (!esTransitableNodo(punto.nodoAcceso)) {
            continue;
        }
        const int raiz = uf.find(punto.nodoAcceso);
        if (raiz >= 0) {
            ++conteoCriticosPorRaiz[static_cast<size_t>(raiz)];
            if (conteoCriticosPorRaiz[static_cast<size_t>(raiz)] > maxCriticos) {
                maxCriticos = conteoCriticosPorRaiz[static_cast<size_t>(raiz)];
            }
            if (punto.nombre == "Entrada") {
                raizEntrada = raiz;
            }
        }
    }

    int compPrincipal = -1;
    if (maxCriticos > 0) {
        if (raizEntrada != -1 && conteoCriticosPorRaiz[static_cast<size_t>(raizEntrada)] == maxCriticos) {
            compPrincipal = raizEntrada;
        } else {
            for (const auto& punto : puntosCriticos) {
                if (!esTransitableNodo(punto.nodoAcceso)) {
                    continue;
                }
                const int raiz = uf.find(punto.nodoAcceso);
                if (raiz >= 0 && conteoCriticosPorRaiz[static_cast<size_t>(raiz)] == maxCriticos) {
                    compPrincipal = raiz;
                    break;
                }
            }
        }
    }

    for (const auto& punto : puntosCriticos) {
        const bool transitable = esTransitableNodo(punto.nodoAcceso);
        const int raiz = transitable ? uf.find(punto.nodoAcceso) : -1;
        if (!transitable || compPrincipal == -1 || raiz != compPrincipal) {
            resultado.zonasAisladas.push_back(punto.nombre);
            resultado.alertas.push_back("Zona aislada: " + punto.nombre);
        }
    }

    const size_t totalCriticos = puntosCriticos.size();
    if (totalCriticos > 0) {
        const size_t conectadas = totalCriticos - resultado.zonasAisladas.size();
        resultado.porcentajeConectividad =
            100.0f * static_cast<float>(conectadas) / static_cast<float>(totalCriticos);
    } else {
        resultado.porcentajeConectividad = 100.0f;
    }
    resultado.todoConectado = resultado.zonasAisladas.empty();

    return resultado;
}

ResultadoKruskal GrafoAlmacen::calcularRedMinimaKruskal() const {
    ResultadoKruskal resultado;
    const int k = static_cast<int>(puntosCriticos.size());
    if (k <= 1) {
        resultado.arbolCompleto = true;
        return resultado;
    }

    std::vector<CandidatoMetaArista> candidatos;
    candidatos.reserve(static_cast<size_t>(k * (k - 1) / 2));

    for (int i = 0; i < k; ++i) {
        const int nodoI = puntosCriticos[static_cast<size_t>(i)].nodoAcceso;
        if (!esTransitableNodo(nodoI)) {
            continue;
        }
        for (int j = i + 1; j < k; ++j) {
            const int nodoJ = puntosCriticos[static_cast<size_t>(j)].nodoAcceso;
            if (!esTransitableNodo(nodoJ)) {
                continue;
            }
            std::vector<int> ruta = calcularRutaOptima(nodoI, nodoJ, {}, false);
            if (!ruta.empty()) {
                const float peso = calcularLongitudRutaMetros(ruta);
                candidatos.push_back({i, j, peso, std::move(ruta)});
            }
        }
    }

    std::sort(candidatos.begin(), candidatos.end(),
              [](const CandidatoMetaArista& a, const CandidatoMetaArista& b) {
                  if (a.pesoMetros != b.pesoMetros) {
                      return a.pesoMetros < b.pesoMetros;
                  }
                  if (a.idxOrigen != b.idxOrigen) {
                      return a.idxOrigen < b.idxOrigen;
                  }
                  return a.idxDestino < b.idxDestino;
              });

    UnionFind uf(k);
    for (auto& cand : candidatos) {
        if (uf.unite(cand.idxOrigen, cand.idxDestino)) {
            AristaMST edge;
            edge.indiceOrigen = cand.idxOrigen;
            edge.indiceDestino = cand.idxDestino;
            edge.nombreOrigen = puntosCriticos[static_cast<size_t>(cand.idxOrigen)].nombre;
            edge.nombreDestino = puntosCriticos[static_cast<size_t>(cand.idxDestino)].nombre;
            edge.pesoMetros = cand.pesoMetros;
            edge.rutaNodos = std::move(cand.rutaNodos);

            resultado.pesoTotalMetros += edge.pesoMetros;
            resultado.aristas.push_back(std::move(edge));
            if (static_cast<int>(resultado.aristas.size()) == k - 1) {
                break;
            }
        }
    }

    resultado.arbolCompleto = (static_cast<int>(resultado.aristas.size()) == k - 1);
    return resultado;
}
