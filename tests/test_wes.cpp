#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <spdlog/spdlog.h>

#include "ArbolTrie.hpp"
#include "ColaFIFO.hpp"
#include "GrafoAlmacen.hpp"
#include "Pedido.hpp"
#include "RobotAMR.hpp"
#include "UnionFind.hpp"
#include "WESController.hpp"
#include "WarehouseManager.hpp"

namespace fs = std::filesystem;

namespace {

int gTestsEjecutados = 0;
int gTestsFallidos = 0;

void verificar(bool condicion, const std::string& mensaje, int linea) {
    if (!condicion) {
        std::ostringstream oss;
        oss << "[FALLO linea " << linea << "] " << mensaje;
        throw std::runtime_error(oss.str());
    }
}

#define EXPECT_TRUE(cond) verificar((cond), #cond, __LINE__)
#define EXPECT_FALSE(cond) verificar(!(cond), "!(" #cond ")", __LINE__)
#define EXPECT_EQ(a, b) verificar((a) == (b), #a " == " #b, __LINE__)
#define EXPECT_NEAR(a, b, eps) \
    verificar(std::fabs(static_cast<double>(a) - static_cast<double>(b)) <= static_cast<double>(eps), \
              #a " ~= " #b, __LINE__)

struct TempWorkingDirGuard {
    fs::path dirOriginal;
    fs::path dirTemporal;

    TempWorkingDirGuard() {
        dirOriginal = fs::current_path();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dirTemporal = fs::temp_directory_path() / ("smart_warehouse_test_" + std::to_string(stamp));
        fs::create_directories(dirTemporal);
        fs::current_path(dirTemporal);
    }

    ~TempWorkingDirGuard() {
        spdlog::shutdown();
        std::error_code ec;
        fs::current_path(dirOriginal, ec);
        fs::remove_all(dirTemporal, ec);
    }

    TempWorkingDirGuard(const TempWorkingDirGuard&) = delete;
    TempWorkingDirGuard& operator=(const TempWorkingDirGuard&) = delete;
};

fs::path obtenerRepoRoot(const fs::path& fallbackCwd) {
#ifdef REPO_ROOT_DIR
    (void)fallbackCwd;
    return fs::path(REPO_ROOT_DIR);
#else
    return fallbackCwd;
#endif
}

template <typename Fn>
void ejecutarPrueba(const std::string& nombre, Fn&& fn) {
    ++gTestsEjecutados;
    try {
        fn();
        std::cout << "[PASS] " << nombre << "\n";
    } catch (const std::exception& ex) {
        ++gTestsFallidos;
        std::cerr << "[FAIL] " << nombre << " -> " << ex.what() << "\n";
    }
}

void testAusenciaProtocoloYAislamiento(const fs::path& repoRoot, const fs::path& tempDir) {
    EXPECT_FALSE(fs::exists(repoRoot / "include" / "RobotProtocol.hpp"));
    EXPECT_FALSE(fs::exists(repoRoot / "logs" / "amr_commands.jsonl"));
    EXPECT_EQ(fs::current_path(), tempDir);
}

void testArbolTrieYSanitizacionCSV() {
    ArbolTrie trie;
    trie.insertar("");
    EXPECT_EQ(trie.getTotalPalabras(), 0);

    trie.insertar("Faro LED Delantero");
    trie.insertar("Faro Antiniebla Derecho");
    trie.insertar("Filtro Aceite");
    trie.insertar("Faro LED Delantero"); // duplicado no incrementa conteo
    EXPECT_EQ(trie.getTotalPalabras(), 3);

    auto sug = trie.autocompletar("far", 5);
    EXPECT_EQ(sug.size(), static_cast<size_t>(2));
    EXPECT_TRUE(trie.autocompletar("zzz", 5).empty());
    EXPECT_TRUE(trie.autocompletar("f", 0).empty());

    trie.limpiar();
    EXPECT_EQ(trie.getTotalPalabras(), 0);
    EXPECT_TRUE(trie.autocompletar("f", 5).empty());

    WarehouseManager mgr(3, 300, 3);
    auto prodSug = mgr.sugerirProductos("faro", 6);
    EXPECT_FALSE(prodSug.empty());

    const bool regOk = mgr.registrarPedido(
        101, "Sensor ABS, Rueda\nTrasera\rIzq", 2, "Delicado", "Zona Norte", "Sector B");
    EXPECT_TRUE(regOk);
    EXPECT_TRUE(mgr.existeID(101));

    Pedido encontrado;
    int posCola = -1;
    EXPECT_TRUE(mgr.rastrearPedido(101, encontrado, posCola));
    EXPECT_EQ(encontrado.descripcion.find(','), std::string::npos);
    EXPECT_EQ(encontrado.descripcion.find('\n'), std::string::npos);
    EXPECT_EQ(encontrado.descripcion.find('\r'), std::string::npos);
    EXPECT_EQ(encontrado.descripcion, std::string("Sensor ABS; Rueda;Trasera;Izq"));

    const std::string csvPath = "data/test_inventario.csv";
    mgr.guardarEnCSV(csvPath);
    EXPECT_TRUE(fs::exists(csvPath));

    // Inyectar filas corruptas para comprobar resiliencia
    {
        std::ofstream out(csvPath, std::ios::app);
        EXPECT_TRUE(out.is_open());
        out << "\n";
        out << "corrupta_sin_id,Desc,1,Pesado,En Espera,N/A\n";
        out << "102,SoloDosColumnas\n";
        out << "-5,IdNegativo,1,Pesado,En Espera,N/A\n";
        out << "103,PrioNoNumerica,xyz,Pesado,En Espera,N/A\n";
        out << "101,Duplicado,1,Pesado,En Espera,N/A\n";
    }

    WarehouseManager mgrRecargado(3, 300, 3);
    EXPECT_TRUE(mgrRecargado.cargarDesdeCSV(csvPath, 0.0));
    EXPECT_EQ(mgrRecargado.getCatalogoGlobal().size(), static_cast<size_t>(1));

    Pedido cargado;
    EXPECT_TRUE(mgrRecargado.rastrearPedido(101, cargado, posCola));
    EXPECT_EQ(cargado.descripcion, std::string("Sensor ABS; Rueda;Trasera;Izq"));
    EXPECT_EQ(cargado.categoria, std::string("Delicado"));
    EXPECT_EQ(cargado.zonaDestino, std::string("Zona Norte"));
    EXPECT_EQ(cargado.sectorDestino, std::string("Sector B"));

    auto pedSug = mgrRecargado.sugerirPedidos("101", 4);
    EXPECT_FALSE(pedSug.empty());
}

void testColaFIFORacksYPilaUndo() {
    ColaFIFO<int> cola;
    EXPECT_TRUE(cola.estaVacia());
    bool lanzoExcepcion = false;
    try {
        cola.dequeue();
    } catch (const std::runtime_error&) {
        lanzoExcepcion = true;
    }
    EXPECT_TRUE(lanzoExcepcion);

    cola.enqueue(10);
    cola.enqueue(20);
    cola.enqueue(30);
    EXPECT_EQ(cola.size(), 3);
    EXPECT_EQ(cola.peek(), 10);

    ColaFIFO<int> copia(cola);
    EXPECT_EQ(copia.dequeue(), 10);
    EXPECT_EQ(copia.dequeue(), 20);
    EXPECT_EQ(copia.dequeue(), 30);
    EXPECT_TRUE(copia.estaVacia());
    EXPECT_EQ(cola.size(), 3);

    cola.limpiar();
    EXPECT_TRUE(cola.estaVacia());

    WarehouseManager mgr(3, 300, 3);
    EXPECT_EQ(mgr.getCapacidadPorCarril(1), 180);
    EXPECT_EQ(mgr.getCapacidadPorCarril(2), 75);
    EXPECT_EQ(mgr.getCapacidadPorCarril(3), 45);
    EXPECT_EQ(mgr.getEspaciosLibresTotales(), 300);

    EXPECT_TRUE(mgr.registrarPedido(201, "Faro LED Delantero", 1, "Delicado", "Zona Norte", "Sector A"));
    EXPECT_TRUE(mgr.registrarPedido(202, "Motor 2.0 Turbo", 1, "Pesado", "Zona Centro", "Sector B"));
    EXPECT_TRUE(mgr.registrarPedido(203, "Parachoques Delantero", 1, "Irregular", "Zona Sur", "Sector C"));
    EXPECT_EQ(mgr.getCantidadEnRecepcion(), 3);

    EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
    EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
    EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
    EXPECT_EQ(mgr.getCantidadEnRecepcion(), 0);
    EXPECT_EQ(mgr.getCantidadEnCarril(1), 1);
    EXPECT_EQ(mgr.getCantidadEnCarril(2), 1);
    EXPECT_EQ(mgr.getCantidadEnCarril(3), 1);
    EXPECT_EQ(mgr.getCantidadEnRack(), 3);

    auto undoVec = mgr.getHistorialUndoVector();
    EXPECT_EQ(undoVec.size(), static_cast<size_t>(3));
    EXPECT_EQ(undoVec.front().id, 203);

    EXPECT_TRUE(mgr.deshacerAccion());
    EXPECT_EQ(mgr.getCantidadEnCarril(3), 0);
    EXPECT_EQ(mgr.getCantidadEnRecepcion(), 1);

    Pedido revertido;
    int pos = -1;
    EXPECT_TRUE(mgr.rastrearPedido(203, revertido, pos));
    EXPECT_EQ(revertido.estado, std::string("En Espera"));
    EXPECT_TRUE(revertido.tiempoIngresoRack < 0.0);

    EXPECT_TRUE(mgr.deshacerAccion());
    EXPECT_TRUE(mgr.deshacerAccion());
    EXPECT_FALSE(mgr.deshacerAccion());
    EXPECT_EQ(mgr.getCantidadEnRack(), 0);
    EXPECT_EQ(mgr.getCantidadEnRecepcion(), 3);
}

void testDiccionarioZonasYAgingDesdeCero() {
    WarehouseManager mgr(3, 300, 3);
    EXPECT_TRUE(mgr.registrarPedido(301, "Faro LED Delantero", 1, "Delicado", "Zona Norte", "Sector C"));
    EXPECT_TRUE(mgr.registrarPedido(302, "Espejo Retrovisor Electrico", 1, "Delicado", "Zona Norte", "Sector A"));
    EXPECT_TRUE(mgr.registrarPedido(303, "Parabrisas Laminado", 1, "Delicado", "Zona Norte", "Sector B"));
    EXPECT_TRUE(mgr.registrarPedido(304, "Motor 1.6 Gasolina", 1, "Pesado", "Zona Sur", "Sector A"));

    for (int i = 0; i < 4; ++i) {
        EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
    }

    auto norte = mgr.obtenerDisponiblesPorZona("Zona Norte");
    EXPECT_EQ(norte.size(), static_cast<size_t>(3));
    EXPECT_EQ(norte[0].sectorDestino, std::string("Sector A"));
    EXPECT_EQ(norte[1].sectorDestino, std::string("Sector B"));
    EXPECT_EQ(norte[2].sectorDestino, std::string("Sector C"));
    EXPECT_TRUE(norte[0].tiempoIngresoRack >= 0.0);
    EXPECT_EQ(norte[0].tiempoIngresoRack, 0.0);

    const double umbral = mgr.getUmbralAging();
    std::string msgEvento;
    EXPECT_FALSE(mgr.actualizarSimulacion(umbral - 1.0, msgEvento));

    EXPECT_TRUE(mgr.actualizarSimulacion(umbral + 0.5, msgEvento));
    EXPECT_FALSE(msgEvento.empty());

    Pedido frenteRack;
    int pos = -1;
    EXPECT_TRUE(mgr.rastrearPedido(301, frenteRack, pos));
    EXPECT_EQ(frenteRack.prioridad, 2);
    EXPECT_EQ(frenteRack.promocionesAging, 1);

    RegistroIncidencia inc;
    EXPECT_TRUE(mgr.buscarIncidencia(301, inc));
    EXPECT_EQ(inc.prioridadActual, 2);
    EXPECT_EQ(inc.promocionesAging, 1);

    // Segunda promocion tras otro umbral completo -> prioridad 3
    EXPECT_TRUE(mgr.actualizarSimulacion((umbral * 2.0) + 1.0, msgEvento));
    EXPECT_TRUE(mgr.rastrearPedido(301, frenteRack, pos));
    EXPECT_EQ(frenteRack.prioridad, 3);
    EXPECT_EQ(frenteRack.promocionesAging, 2);
}

void testRetencionRackMonticuloYPasoDebug() {
    WarehouseManager mgr(3, 300, 3);
    EXPECT_TRUE(mgr.registrarPedido(401, "Faro LED Delantero", 1, "Delicado", "Zona Norte", "Sector A"));
    EXPECT_TRUE(mgr.registrarPedido(402, "Parabrisas Laminado", 1, "Delicado", "Zona Norte", "Sector A"));
    EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
    EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));

    WESController wes(mgr);

    // Sin solicitud de repartidor, los repuestos permanecen retenidos en estanteria
    for (int i = 0; i < 20; ++i) {
        wes.actualizar(0.25f);
    }
    EXPECT_TRUE(wes.obtenerVistaMonticuloSalida().empty());
    EXPECT_EQ(mgr.getCantidadEnRack(), 2);
    for (const auto& bot : wes.getFlotaAMR()) {
        EXPECT_TRUE(bot.estado == EstadoAMR::IDLE);
    }

    // Pausamos antes de solicitar para inspeccionar el orden del Monticulo de Salida
    wes.setPausado(true);
    EXPECT_TRUE(wes.solicitarPaqueteRepartidor(401, 1, 1));
    EXPECT_TRUE(wes.solicitarPaqueteRepartidor(402, 1, 3));

    auto monticulo = wes.obtenerVistaMonticuloSalida();
    EXPECT_EQ(monticulo.size(), static_cast<size_t>(2));
    EXPECT_EQ(monticulo[0].pedido.id, 402); // mayor urgencia primero
    EXPECT_EQ(monticulo[1].pedido.id, 401);

    // +1 Paso (Debug): asigna y mueve al robot sobre el plano 2D
    const auto flotaAntes = wes.getFlotaAMR();
    const std::string resumen1 = wes.avanzarPasoManual();
    EXPECT_FALSE(resumen1.empty());

    const auto& flotaPaso1 = wes.getFlotaAMR();
    bool algunoEnRecoleccion = false;
    bool algunoCambioPoseOProgreso = false;
    for (size_t i = 0; i < flotaPaso1.size(); ++i) {
        if (flotaPaso1[i].estado == EstadoAMR::RECOGIENDO_RACK) {
            algunoEnRecoleccion = true;
            EXPECT_FALSE(flotaPaso1[i].rutaNodos.empty());
            if (flotaPaso1[i].posX != flotaAntes[i].posX ||
                flotaPaso1[i].posY != flotaAntes[i].posY ||
                flotaPaso1[i].progresoSegmento > 0.0f) {
                algunoCambioPoseOProgreso = true;
            }
        }
    }
    EXPECT_TRUE(algunoEnRecoleccion);
    EXPECT_TRUE(algunoCambioPoseOProgreso);

    // Completar entrega de ambos pedidos mediante pasos manuales
    for (int paso = 0; paso < 150 && wes.getMetricas().pedidosCompletados < 2; ++paso) {
        wes.avanzarPasoManual();
    }
    EXPECT_EQ(wes.getMetricas().pedidosCompletados, 2);
    EXPECT_EQ(wes.getLineasSalida()[0].colaEntrega.size(), 2);
    EXPECT_EQ(wes.despacharLineaAMensajero(1), 2);
    EXPECT_EQ(wes.getLineasSalida()[0].entregadosAMensajero, 2);
}

void testGrafoAStarDijkstraPenalizacionYBloqueo() {
    GrafoAlmacen grafo;
    EXPECT_EQ(GrafoAlmacen::FILAS, 12);
    EXPECT_EQ(GrafoAlmacen::COLUMNAS, 20);
    EXPECT_EQ(GrafoAlmacen::TOTAL_NODOS, 240);

    const int nodoEntrada = grafo.getNodoAccesoZona("Entrada");
    const int nodoDelicado = grafo.getNodoAccesoCarril(1);
    const int nodoMuelleNorte = grafo.getNodoAccesoMuelle(1);
    EXPECT_EQ(nodoEntrada, GrafoAlmacen::nodoId(5, 2));
    EXPECT_EQ(nodoDelicado, GrafoAlmacen::nodoId(4, 8));
    EXPECT_EQ(nodoMuelleNorte, GrafoAlmacen::nodoId(1, 17));

    // A* vs Dijkstra producen la misma longitud minima en metros
    const auto rutaAStar = grafo.calcularRutaOptima(nodoEntrada, nodoDelicado, {}, true);
    const auto rutaDijkstra = grafo.calcularRutaOptima(nodoEntrada, nodoDelicado, {}, false);
    EXPECT_FALSE(rutaAStar.empty());
    EXPECT_EQ(rutaAStar.front(), nodoEntrada);
    EXPECT_EQ(rutaAStar.back(), nodoDelicado);
    EXPECT_NEAR(grafo.calcularLongitudRutaMetros(rutaAStar),
                grafo.calcularLongitudRutaMetros(rutaDijkstra), 1e-4f);

    // Bloqueo en zona fisica no pasillo es rechazado
    EXPECT_FALSE(grafo.alternarBloqueoPasillo(5, 0)); // ENTRADA
    EXPECT_FALSE(grafo.alternarBloqueoPasillo(1, 5)); // ESTANTERIA_DELICADO
    EXPECT_FALSE(grafo.alternarBloqueoPasillo(-1, 0));

    // Bloqueo dinamico sobre celda intermedia de la ruta obliga a recalcular desvio
    const float distBase = grafo.calcularLongitudRutaMetros(rutaAStar);
    const int nodoBloqueo = GrafoAlmacen::nodoId(4, 5);
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(4, 5));
    const auto rutaDesvio = grafo.calcularRutaOptima(nodoEntrada, nodoDelicado, {}, true);
    EXPECT_FALSE(rutaDesvio.empty());
    EXPECT_TRUE(std::find(rutaDesvio.begin(), rutaDesvio.end(), nodoBloqueo) == rutaDesvio.end());
    EXPECT_TRUE(grafo.calcularLongitudRutaMetros(rutaDesvio) >= distBase);

    grafo.limpiarBloqueos();
    EXPECT_EQ(grafo.contarBloqueos(), 0);

    // Penalizacion dinamica +4.5f por nodo ocupado por otro robot:
    // De (5,3) a (4,4): ruta directa por (4,3) cuesta 3.0m; con (4,3) ocupado (3.0 + 4.5 = 7.5m)
    // prefiere desviarse por (5,4) con costo 4.2m.
    const int origen = GrafoAlmacen::nodoId(5, 3);
    const int destino = GrafoAlmacen::nodoId(4, 4);
    const int nodoOcupado = GrafoAlmacen::nodoId(4, 3);
    const auto rutaSinOcupado = grafo.calcularRutaOptima(origen, destino, {}, true);
    EXPECT_TRUE(std::find(rutaSinOcupado.begin(), rutaSinOcupado.end(), nodoOcupado) != rutaSinOcupado.end());

    const auto rutaConOcupado = grafo.calcularRutaOptima(origen, destino, {nodoOcupado}, true);
    EXPECT_FALSE(rutaConOcupado.empty());
    EXPECT_TRUE(std::find(rutaConOcupado.begin(), rutaConOcupado.end(), nodoOcupado) == rutaConOcupado.end());
    EXPECT_NEAR(grafo.calcularLongitudRutaMetros(rutaConOcupado), 4.2f, 1e-4f);

    // Sellar destino (Muelle Norte) -> ruta vacia
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(0, 17));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(1, 16));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(2, 17));
    EXPECT_TRUE(grafo.calcularRutaOptima(nodoEntrada, nodoMuelleNorte, {}, true).empty());
}

void testUnionFindConectividadYKruskalMST() {
    // Limites fuera de rango en UnionFind
    UnionFind ufNeg(-5);
    EXPECT_EQ(ufNeg.size(), 0);
    EXPECT_EQ(ufNeg.contarComponentes(), 0);
    EXPECT_EQ(ufNeg.find(0), -1);

    UnionFind uf(5);
    EXPECT_EQ(uf.contarComponentes(), 5);
    EXPECT_EQ(uf.find(-1), -1);
    EXPECT_EQ(uf.find(5), -1);
    EXPECT_FALSE(uf.unite(-1, 2));
    EXPECT_FALSE(uf.conectados(0, 5));

    EXPECT_TRUE(uf.unite(0, 1));
    EXPECT_FALSE(uf.unite(0, 1));
    EXPECT_TRUE(uf.unite(1, 2));
    EXPECT_TRUE(uf.unite(3, 4));
    EXPECT_EQ(uf.contarComponentes(), 2);
    EXPECT_TRUE(uf.unite(2, 4));
    EXPECT_EQ(uf.contarComponentes(), 1);
    EXPECT_TRUE(uf.conectados(0, 3));

    // Conectividad y Kruskal en mapa abierto
    GrafoAlmacen grafo;
    const auto connAbierto = grafo.evaluarConectividad();
    EXPECT_TRUE(connAbierto.todoConectado);
    EXPECT_NEAR(connAbierto.porcentajeConectividad, 100.0f, 1e-4f);
    EXPECT_EQ(connAbierto.componentesConectados, 1);
    EXPECT_TRUE(connAbierto.zonasAisladas.empty());
    EXPECT_TRUE(connAbierto.alertas.empty());

    const auto mstAbierto = grafo.calcularRedMinimaKruskal();
    EXPECT_TRUE(mstAbierto.arbolCompleto);
    EXPECT_EQ(grafo.getNodosEstacionesCarga().size(), static_cast<size_t>(4));
    EXPECT_EQ(mstAbierto.aristas.size(), static_cast<size_t>(10)); // 11 puntos criticos -> 10 aristas
    EXPECT_TRUE(mstAbierto.pesoTotalMetros > 0.0f);

    UnionFind ufMst(static_cast<int>(grafo.getPuntosCriticos().size()));
    float sumaAristas = 0.0f;
    for (const auto& arista : mstAbierto.aristas) {
        EXPECT_TRUE(arista.pesoMetros > 0.0f);
        EXPECT_FALSE(arista.rutaNodos.empty());
        EXPECT_TRUE(ufMst.unite(arista.indiceOrigen, arista.indiceDestino)); // aciclico
        sumaAristas += arista.pesoMetros;
    }
    EXPECT_EQ(ufMst.contarComponentes(), 1);
    EXPECT_NEAR(mstAbierto.pesoTotalMetros, sumaAristas, 1e-3f);

    // Aislar Muelle Norte cerrando sus 3 pasillos adyacentes
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(0, 17));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(1, 16));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(2, 17));

    const auto connAislado = grafo.evaluarConectividad();
    EXPECT_FALSE(connAislado.todoConectado);
    EXPECT_TRUE(connAislado.porcentajeConectividad < 100.0f);
    EXPECT_EQ(connAislado.zonasAisladas.size(), static_cast<size_t>(1));
    EXPECT_EQ(connAislado.zonasAisladas[0], std::string("Muelle Norte"));
    EXPECT_EQ(connAislado.alertas.size(), static_cast<size_t>(1));
    EXPECT_EQ(connAislado.alertas[0], std::string("Zona aislada: Muelle Norte"));

    const auto mstAislado = grafo.calcularRedMinimaKruskal();
    EXPECT_FALSE(mstAislado.arbolCompleto);
    EXPECT_EQ(mstAislado.aristas.size(), static_cast<size_t>(9));

    // Limpiar bloqueos restaura el 100%
    grafo.limpiarBloqueos();
    const auto connRecuperado = grafo.evaluarConectividad();
    EXPECT_TRUE(connRecuperado.todoConectado);
    EXPECT_EQ(connRecuperado.componentesConectados, 1);
    EXPECT_NEAR(connRecuperado.porcentajeConectividad, 100.0f, 1e-4f);
}

void testWESNavegacionBateriaYEStop() {
    WarehouseManager mgr(3, 300, 3);
    WESController wes(mgr);

    // Verificar umbrales iniciales de flota (20% estandar, 15% experto)
    EXPECT_TRUE(wes.getFlotaAMR().size() >= 4);
    EXPECT_NEAR(wes.getFlotaAMR()[0].umbralBateriaCarga, 20.0, 1e-6);
    EXPECT_NEAR(wes.getFlotaAMR()[3].umbralBateriaCarga, 15.0, 1e-6);
    EXPECT_TRUE(wes.getConectividadMapa().todoConectado);
    EXPECT_TRUE(wes.getRedMinimaMapa().arbolCompleto);

    // Celda ocupada por AMR-1 en spawn (4,3) no puede bloquearse
    EXPECT_FALSE(wes.alternarBloqueoCelda(4, 3));
    EXPECT_FALSE(wes.getLogNotificaciones().empty());
    EXPECT_EQ(wes.getLogNotificaciones().front().nivel, std::string("WARN"));

    // Celda libre (4,4) si puede bloquearse y desbloquearse
    EXPECT_TRUE(wes.alternarBloqueoCelda(4, 4));
    EXPECT_EQ(wes.getGrafoAlmacen().contarBloqueos(), 1);
    EXPECT_TRUE(wes.alternarBloqueoCelda(4, 4));
    EXPECT_EQ(wes.getGrafoAlmacen().contarBloqueos(), 0);

    // Registrar y solicitar un pedido Delicado para poner en marcha a AMR-1
    EXPECT_TRUE(mgr.registrarPedido(501, "Faro LED Delantero", 2, "Delicado", "Zona Norte", "Sector A"));
    EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
    EXPECT_TRUE(wes.solicitarPaqueteRepartidor(501, 1, 3));

    wes.setPausado(true);
    wes.avanzarPasoManual();
    wes.avanzarPasoManual();

    // Activar E-STOP y comprobar congelamiento total + log ALERT
    wes.setParadaEmergencia(true);
    EXPECT_TRUE(wes.estaEnParadaEmergencia());
    EXPECT_EQ(wes.getLogNotificaciones().front().nivel, std::string("ALERT"));

    const int tickCongelado = wes.getTickActual();
    const double tiempoCongelado = wes.getTiempoSimulado();
    const auto flotaCongelada = wes.getFlotaAMR();

    for (int i = 0; i < 10; ++i) {
        wes.actualizar(0.5f);
    }
    const std::string msgEStop = wes.avanzarPasoManual();
    EXPECT_EQ(msgEStop, std::string("[E-STOP ACTIVO] Flota detenida por parada de emergencia."));
    EXPECT_EQ(wes.getTickActual(), tickCongelado);
    EXPECT_NEAR(wes.getTiempoSimulado(), tiempoCongelado, 1e-9);

    for (size_t i = 0; i < flotaCongelada.size(); ++i) {
        EXPECT_NEAR(wes.getFlotaAMR()[i].posX, flotaCongelada[i].posX, 1e-6f);
        EXPECT_NEAR(wes.getFlotaAMR()[i].posY, flotaCongelada[i].posY, 1e-6f);
        EXPECT_EQ(wes.getFlotaAMR()[i].nodoActual, flotaCongelada[i].nodoActual);
        EXPECT_NEAR(wes.getFlotaAMR()[i].bateria, flotaCongelada[i].bateria, 1e-9);
    }

    // Desactivar E-STOP y reanudar operacion
    wes.setParadaEmergencia(false);
    EXPECT_FALSE(wes.estaEnParadaEmergencia());
    EXPECT_EQ(wes.getLogNotificaciones().front().nivel, std::string("OK"));

    wes.setPausado(false);
    for (int i = 0; i < 100 && wes.getMetricas().pedidosCompletados < 1; ++i) {
        wes.actualizar(0.25f);
    }
    EXPECT_TRUE(wes.getTickActual() > tickCongelado);
    EXPECT_EQ(wes.getMetricas().pedidosCompletados, 1);

    // Probar rutina fisica de recarga por umbral de bateria (20% / 15%)
    const auto estacionesCarga = wes.getGrafoAlmacen().getNodosEstacionesCarga();
    bool vioYendoARecarga = false;
    bool vioRecargando = false;
    int siguienteId = 600;

    for (int iter = 0; iter < 1500 && !(vioYendoARecarga && vioRecargando); ++iter) {
        if (iter % 15 == 0) {
            const int idPed = siguienteId++;
            if (mgr.registrarPedido(idPed, "Faro LED Delantero", 2, "Delicado", "Zona Norte", "Sector A")) {
                mgr.procesarAlmacenamiento(wes.getTiempoSimulado());
                wes.solicitarPaqueteRepartidor(idPed, 1, 2);
            }
        }
        wes.actualizar(0.25f);

        for (const auto& bot : wes.getFlotaAMR()) {
            if (bot.estado == EstadoAMR::YENDO_A_RECARGA) {
                vioYendoARecarga = true;
                EXPECT_TRUE(bot.alertaBateriaBaja);
                EXPECT_TRUE(bot.bateria <= bot.umbralBateriaCarga);
                if (!bot.rutaNodos.empty()) {
                    const int destinoCarga = bot.rutaNodos.back();
                    EXPECT_TRUE(std::find(estacionesCarga.begin(), estacionesCarga.end(), destinoCarga) !=
                                estacionesCarga.end());
                }
            }
            if (bot.estado == EstadoAMR::RECARGANDO) {
                vioRecargando = true;
                EXPECT_TRUE(std::find(estacionesCarga.begin(), estacionesCarga.end(), bot.nodoActual) !=
                            estacionesCarga.end());
            }
        }
    }
    EXPECT_TRUE(vioYendoARecarga);
    EXPECT_TRUE(vioRecargando);

    // Recarga manual y reinicio completo de estado WES
    wes.recargarTodosRobots();
    for (const auto& bot : wes.getFlotaAMR()) {
        EXPECT_NEAR(bot.bateria, 100.0, 1e-6);
        EXPECT_FALSE(bot.alertaBateriaBaja);
        EXPECT_TRUE(bot.estado != EstadoAMR::YENDO_A_RECARGA);
        EXPECT_TRUE(bot.estado != EstadoAMR::RECARGANDO);
    }

    EXPECT_TRUE(wes.alternarBloqueoCelda(4, 5));
    wes.setParadaEmergencia(true);
    wes.reiniciarEstadoWES();
    EXPECT_FALSE(wes.estaEnParadaEmergencia());
    EXPECT_EQ(wes.getGrafoAlmacen().contarBloqueos(), 0);
    EXPECT_EQ(wes.getTickActual(), 0);
    EXPECT_EQ(wes.getMetricas().pedidosCompletados, 0);
    EXPECT_TRUE(wes.getConectividadMapa().todoConectado);
}

} // namespace

int main() {
    std::srand(42);
    const fs::path origCwd = fs::current_path();
    const fs::path repoRoot = obtenerRepoRoot(origCwd);

    TempWorkingDirGuard guard;

    ejecutarPrueba("AusenciaProtocoloYAislamiento", [&]() {
        testAusenciaProtocoloYAislamiento(repoRoot, guard.dirTemporal);
    });
    ejecutarPrueba("ArbolTrieYSanitizacionCSV", testArbolTrieYSanitizacionCSV);
    ejecutarPrueba("ColaFIFORacksYPilaUndo", testColaFIFORacksYPilaUndo);
    ejecutarPrueba("DiccionarioZonasYAgingDesdeCero", testDiccionarioZonasYAgingDesdeCero);
    ejecutarPrueba("RetencionRackMonticuloYPasoDebug", testRetencionRackMonticuloYPasoDebug);
    ejecutarPrueba("GrafoAStarDijkstraPenalizacionYBloqueo", testGrafoAStarDijkstraPenalizacionYBloqueo);
    ejecutarPrueba("UnionFindConectividadYKruskalMST", testUnionFindConectividadYKruskalMST);
    ejecutarPrueba("WESNavegacionBateriaYEStop", testWESNavegacionBateriaYEStop);

    std::cout << "\nResumen: " << (gTestsEjecutados - gTestsFallidos) << "/" << gTestsEjecutados
              << " pruebas pasaron.\n";
    return (gTestsFallidos == 0) ? 0 : 1;
}
