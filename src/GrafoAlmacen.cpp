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
    // Rellenar todo el plano transitable como PASILLO_PRINCIPAL sin espacios oscuros
    for (int f = 0; f < FILAS; ++f) {
        for (int c = 0; c < COLUMNAS; ++c) {
            gridBase[f][c] = TipoCeldaMapa::PASILLO_PRINCIPAL;
        }
    }

    // 2. Zonas fisicas no transitables
    // Entrada (izquierda) + 3 cintas fisicas no transitables (c = 2..5)
    for (int f = 3; f <= 15; ++f) {
        for (int c = 0; c <= 1; ++c) {
            gridBase[f][c] = TipoCeldaMapa::ENTRADA;
        }
    }
    for (int c = 2; c <= 5; ++c) {
        gridBase[4][c]  = TipoCeldaMapa::ENTRADA; // Cinta Delicado (1x1)
        gridBase[9][c]  = TipoCeldaMapa::ENTRADA; // Cinta Pesado (2x1)
        gridBase[13][c] = TipoCeldaMapa::ENTRADA; // Cinta Irregular (2x2)
        gridBase[14][c] = TipoCeldaMapa::ENTRADA;
    }

    // Estanteria Delicado: 60 columnas de 1x1 divididas con pasillo de picking de 2 filas (filas 3..4)
    // Pasillo de 4 de ancho entre cintas (2..5) y estanterias (10..) -> cols 6..9
    for (int c = 10; c <= 29; ++c) {
        gridBase[2][c] = TipoCeldaMapa::ESTANTERIA_DELICADO;
        gridBase[5][c] = TipoCeldaMapa::ESTANTERIA_DELICADO;
        gridBase[6][c] = TipoCeldaMapa::ESTANTERIA_DELICADO;
    }

    // Estanteria Pesado: 25 bloques de 2x1 (13 en fila 9 + 12 en fila 10) -> 75 espacios en 3 pisos
    for (int c = 10; c <= 35; ++c) {
        gridBase[9][c] = TipoCeldaMapa::ESTANTERIA_PESADO;
    }
    for (int c = 10; c <= 33; ++c) {
        gridBase[10][c] = TipoCeldaMapa::ESTANTERIA_PESADO;
    }

    // Estanteria Irregular: 15 bloques de 2x2 (8 arriba + 7 abajo) -> 45 espacios en 3 pisos
    for (int f = 13; f <= 14; ++f) {
        for (int c = 10; c <= 25; ++c) {
            gridBase[f][c] = TipoCeldaMapa::ESTANTERIA_IRREGULAR;
        }
    }
    for (int f = 15; f <= 16; ++f) {
        for (int c = 10; c <= 23; ++c) {
            gridBase[f][c] = TipoCeldaMapa::ESTANTERIA_IRREGULAR;
        }
    }

    // 8 Estaciones de carga en fila 21..22 (pasillo inferior de 4 de ancho: filas 17..20)
    for (int f = 21; f <= 22; ++f) {
        for (int c = 2;  c <= 3;  ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
        for (int c = 6;  c <= 7;  ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
        for (int c = 10; c <= 11; ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
        for (int c = 14; c <= 15; ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
        for (int c = 18; c <= 19; ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
        for (int c = 22; c <= 23; ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
        for (int c = 26; c <= 27; ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
        for (int c = 30; c <= 31; ++c) gridBase[f][c] = TipoCeldaMapa::CARGA_BATERIA;
    }

    // Muelles de salida (derecha, cols 40..41, pasillo derecho de 4 de ancho: cols 36..39)
    for (int f = 2; f <= 4; ++f) {
        for (int c = 40; c <= 41; ++c) {
            gridBase[f][c] = TipoCeldaMapa::MUELLE_NORTE;
        }
    }
    for (int f = 9; f <= 11; ++f) {
        for (int c = 40; c <= 41; ++c) {
            gridBase[f][c] = TipoCeldaMapa::MUELLE_CENTRO;
        }
    }
    for (int f = 16; f <= 18; ++f) {
        for (int c = 40; c <= 41; ++c) {
            gridBase[f][c] = TipoCeldaMapa::MUELLE_SUR;
        }
    }

    for (int f = 0; f < FILAS; ++f) {
        for (int c = 0; c < COLUMNAS; ++c) {
            grid[f][c] = gridBase[f][c];
        }
    }

    // 3. 15 anclas transitables de acceso a zonas criticas
    puntosCriticos = {
        {"Entrada",                TipoCeldaMapa::ENTRADA,              10, 2,  nodoId(10, 2)},
        {"Estanteria Delicado",    TipoCeldaMapa::ESTANTERIA_DELICADO,  3,  19, nodoId(3, 19)},
        {"Estanteria Pesado",      TipoCeldaMapa::ESTANTERIA_PESADO,    11, 21, nodoId(11, 21)},
        {"Estanteria Irregular",   TipoCeldaMapa::ESTANTERIA_IRREGULAR, 17, 17, nodoId(17, 17)},
        {"Est. Carga Delicado 1",  TipoCeldaMapa::CARGA_BATERIA,        20, 2,  nodoId(20, 2)},
        {"Est. Carga Delicado 2",  TipoCeldaMapa::CARGA_BATERIA,        20, 6,  nodoId(20, 6)},
        {"Est. Carga Pesado 1",    TipoCeldaMapa::CARGA_BATERIA,        20, 10, nodoId(20, 10)},
        {"Est. Carga Pesado 2",    TipoCeldaMapa::CARGA_BATERIA,        20, 14, nodoId(20, 14)},
        {"Est. Carga Irregular 1", TipoCeldaMapa::CARGA_BATERIA,        20, 18, nodoId(20, 18)},
        {"Est. Carga Irregular 2", TipoCeldaMapa::CARGA_BATERIA,        20, 22, nodoId(20, 22)},
        {"Est. Carga Experto 1",   TipoCeldaMapa::CARGA_BATERIA,        20, 26, nodoId(20, 26)},
        {"Est. Carga Experto 2",   TipoCeldaMapa::CARGA_BATERIA,        20, 30, nodoId(20, 30)},
        {"Muelle Norte",           TipoCeldaMapa::MUELLE_NORTE,         2,  39, nodoId(2, 39)},
        {"Muelle Centro",          TipoCeldaMapa::MUELLE_CENTRO,        9,  39, nodoId(9, 39)},
        {"Muelle Sur",             TipoCeldaMapa::MUELLE_SUR,           16, 39, nodoId(16, 39)}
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

bool GrafoAlmacen::esHuellaTransitable(int fila, int col, int tamHuella) const {
    if (tamHuella < 1) {
        return false;
    }
    for (int df = 0; df < tamHuella; ++df) {
        for (int dc = 0; dc < tamHuella; ++dc) {
            if (!esTransitable(fila + df, col + dc)) {
                return false;
            }
        }
    }
    return true;
}

bool GrafoAlmacen::esHuellaTransitableNodo(int nodo, int tamHuella) const {
    if (!esNodoValido(nodo)) {
        return false;
    }
    return esHuellaTransitable(filaDeNodo(nodo), colDeNodo(nodo), tamHuella);
}

bool GrafoAlmacen::huellaCubreNodo(int nodoAncla, int tamHuella, int nodoObjetivo) {
    if (tamHuella < 1 ||
        nodoAncla < 0 || nodoAncla >= TOTAL_NODOS ||
        nodoObjetivo < 0 || nodoObjetivo >= TOTAL_NODOS) {
        return false;
    }
    const int df = filaDeNodo(nodoObjetivo) - filaDeNodo(nodoAncla);
    const int dc = colDeNodo(nodoObjetivo) - colDeNodo(nodoAncla);
    return df >= 0 && df < tamHuella && dc >= 0 && dc < tamHuella;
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

int GrafoAlmacen::getNodoAccesoCinta(int idCarril) const {
    switch (idCarril) {
        case 1: return nodoId(4, 6);   // Extremo cinta Delicado
        case 2: return nodoId(9, 6);   // Extremo cinta Pesado
        case 3: return nodoId(14, 6);  // Extremo cinta Irregular
        default: return nodoId(10, 2);
    }
}

int GrafoAlmacen::getNodoAccesoCarril(int idCarril) const {
    switch (idCarril) {
        case 1: return nodoId(3, 19);  // Estanteria Delicado (pasillo central)
        case 2: return nodoId(11, 21); // Estanteria Pesado
        case 3: return nodoId(17, 17); // Estanteria Irregular
        default: return -1;
    }
}

int GrafoAlmacen::getNodoAccesoMuelle(int idLinea) const {
    switch (idLinea) {
        case 1: return nodoId(2, 39);  // Muelle Norte
        case 2: return nodoId(9, 39);  // Muelle Centro
        case 3: return nodoId(16, 39); // Muelle Sur
        default: return -1;
    }
}

std::vector<int> GrafoAlmacen::getNodosEstacionesCarga() const {
    return {
        nodoId(20, 2), nodoId(20, 6),
        nodoId(20, 10), nodoId(20, 14),
        nodoId(20, 18), nodoId(20, 22),
        nodoId(20, 26), nodoId(20, 30)
    };
}

std::vector<int> GrafoAlmacen::calcularRutaOptima(
    int nodoOrigen,
    int nodoDestino,
    const std::vector<int>& nodosOcupados,
    bool usarHeuristicaAStar,
    int tamHuella,
    const std::vector<int>& nodosBloqueados,
    bool destinoExactoAncla) const {
    if (!esHuellaTransitableNodo(nodoOrigen, tamHuella) ||
        (destinoExactoAncla ? !esHuellaTransitableNodo(nodoDestino, tamHuella)
                            : !esTransitableNodo(nodoDestino))) {
        return {};
    }
    if (destinoExactoAncla ? (nodoOrigen == nodoDestino)
                           : huellaCubreNodo(nodoOrigen, tamHuella, nodoDestino)) {
        return {nodoOrigen};
    }

    bool ocupado[TOTAL_NODOS]{};
    for (int nodoOcc : nodosOcupados) {
        if (esNodoValido(nodoOcc)) {
            ocupado[nodoOcc] = true;
        }
    }

    bool bloqueado[TOTAL_NODOS]{};
    for (int nodoBloq : nodosBloqueados) {
        if (esNodoValido(nodoBloq)) {
            bloqueado[nodoBloq] = true;
        }
    }

    auto huellaIntersecta = [&](int nodoAncla, const bool mapa[TOTAL_NODOS]) -> bool {
        if (tamHuella == 1) {
            return mapa[nodoAncla];
        }
        const int f0 = filaDeNodo(nodoAncla);
        const int c0 = colDeNodo(nodoAncla);
        for (int df = 0; df < tamHuella; ++df) {
            for (int dc = 0; dc < tamHuella; ++dc) {
                if (mapa[nodoId(f0 + df, c0 + dc)]) {
                    return true;
                }
            }
        }
        return false;
    };

    const int destFila = filaDeNodo(nodoDestino);
    const int destCol = colDeNodo(nodoDestino);

    auto heuristica = [&](int nodo) -> float {
        if (!usarHeuristicaAStar) {
            return 0.0f;
        }
        const int f = filaDeNodo(nodo);
        const int c = colDeNodo(nodo);
        if (tamHuella == 1 || destinoExactoAncla) {
            const int df = std::abs(f - destFila);
            const int dc = std::abs(c - destCol);
            return static_cast<float>(df + dc) * PESO_PASILLO_PRINCIPAL;
        }
        int minDf = std::numeric_limits<int>::max();
        int minDc = std::numeric_limits<int>::max();
        for (int offset = 0; offset < tamHuella; ++offset) {
            minDf = std::min(minDf, std::abs(f - (destFila - offset)));
            minDc = std::min(minDc, std::abs(c - (destCol - offset)));
        }
        return static_cast<float>(minDf + minDc) * PESO_PASILLO_PRINCIPAL;
    };

    constexpr float INF = std::numeric_limits<float>::infinity();
    std::vector<float> gScore(TOTAL_NODOS, INF);
    std::vector<int> padre(TOTAL_NODOS, -1);

    std::priority_queue<EstadoBusqueda, std::vector<EstadoBusqueda>, std::greater<EstadoBusqueda>> frontera;

    gScore[static_cast<size_t>(nodoOrigen)] = 0.0f;
    frontera.push({nodoOrigen, heuristica(nodoOrigen), 0.0f});

    int nodoMetaAlcanzado = -1;
    while (!frontera.empty()) {
        const EstadoBusqueda actual = frontera.top();
        frontera.pop();

        if (actual.g > gScore[static_cast<size_t>(actual.nodo)]) {
            continue;
        }
        if (destinoExactoAncla ? (actual.nodo == nodoDestino)
                               : huellaCubreNodo(actual.nodo, tamHuella, nodoDestino)) {
            nodoMetaAlcanzado = actual.nodo;
            break;
        }

        for (const AristaGrafo& arista : adyacencia[static_cast<size_t>(actual.nodo)]) {
            const int v = arista.destino;
            if (tamHuella > 1 && !esHuellaTransitableNodo(v, tamHuella)) {
                continue;
            }
            if (huellaIntersecta(v, bloqueado)) {
                continue;
            }
            float costoPaso = arista.pesoMetros;
            if (v != nodoOrigen && huellaIntersecta(v, ocupado)) {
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

    if (nodoMetaAlcanzado == -1) {
        return {};
    }

    std::vector<int> ruta;
    for (int curr = nodoMetaAlcanzado; curr != -1; curr = padre[static_cast<size_t>(curr)]) {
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
