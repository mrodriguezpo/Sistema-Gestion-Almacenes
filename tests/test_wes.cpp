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
    EXPECT_EQ(GrafoAlmacen::FILAS, 22);
    EXPECT_EQ(GrafoAlmacen::COLUMNAS, 40);
    EXPECT_EQ(GrafoAlmacen::TOTAL_NODOS, 880);

    const int nodoEntrada = grafo.getNodoAccesoZona("Entrada");
    const int nodoDelicado = grafo.getNodoAccesoCarril(1);
    const int nodoMuelleNorte = grafo.getNodoAccesoMuelle(1);
    EXPECT_EQ(nodoEntrada, GrafoAlmacen::nodoId(10, 2));
    EXPECT_EQ(nodoDelicado, GrafoAlmacen::nodoId(3, 18));
    EXPECT_EQ(nodoMuelleNorte, GrafoAlmacen::nodoId(2, 37));

    // A* vs Dijkstra producen la misma longitud minima en metros
    const auto rutaAStar = grafo.calcularRutaOptima(nodoEntrada, nodoDelicado, {}, true);
    const auto rutaDijkstra = grafo.calcularRutaOptima(nodoEntrada, nodoDelicado, {}, false);
    EXPECT_FALSE(rutaAStar.empty());
    EXPECT_EQ(rutaAStar.front(), nodoEntrada);
    EXPECT_EQ(rutaAStar.back(), nodoDelicado);
    EXPECT_NEAR(grafo.calcularLongitudRutaMetros(rutaAStar),
                grafo.calcularLongitudRutaMetros(rutaDijkstra), 1e-4f);

    // Bloqueo en zona fisica no pasillo es rechazado
    EXPECT_FALSE(grafo.alternarBloqueoPasillo(10, 0)); // ENTRADA
    EXPECT_FALSE(grafo.alternarBloqueoPasillo(2, 9));  // ESTANTERIA_DELICADO
    EXPECT_FALSE(grafo.alternarBloqueoPasillo(-1, 0));

    // Bloqueo dinamico sobre celda intermedia de la ruta obliga a recalcular desvio
    const float distBase = grafo.calcularLongitudRutaMetros(rutaAStar);
    const int nodoBloqueo = GrafoAlmacen::nodoId(3, 12);
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(3, 12));
    const auto rutaDesvio = grafo.calcularRutaOptima(nodoEntrada, nodoDelicado, {}, true);
    EXPECT_FALSE(rutaDesvio.empty());
    EXPECT_TRUE(std::find(rutaDesvio.begin(), rutaDesvio.end(), nodoBloqueo) == rutaDesvio.end());
    EXPECT_TRUE(grafo.calcularLongitudRutaMetros(rutaDesvio) >= distBase);

    grafo.limpiarBloqueos();
    EXPECT_EQ(grafo.contarBloqueos(), 0);

    // Penalizacion dinamica +4.5f por nodo ocupado por otro robot:
    const int origen = GrafoAlmacen::nodoId(11, 6);
    const int destino = GrafoAlmacen::nodoId(10, 7);
    const int nodoOcupado = GrafoAlmacen::nodoId(10, 6);
    const auto rutaSinOcupado = grafo.calcularRutaOptima(origen, destino, {}, true);
    EXPECT_TRUE(std::find(rutaSinOcupado.begin(), rutaSinOcupado.end(), nodoOcupado) != rutaSinOcupado.end());

    const auto rutaConOcupado = grafo.calcularRutaOptima(origen, destino, {nodoOcupado}, true);
    EXPECT_FALSE(rutaConOcupado.empty());
    EXPECT_TRUE(std::find(rutaConOcupado.begin(), rutaConOcupado.end(), nodoOcupado) == rutaConOcupado.end());
    EXPECT_NEAR(grafo.calcularLongitudRutaMetros(rutaConOcupado), 3.0f, 1e-4f);

    // Sellar destino (Muelle Norte) -> ruta vacia
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(1, 37));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(2, 36));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(3, 37));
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
    EXPECT_EQ(grafo.getNodosEstacionesCarga().size(), static_cast<size_t>(8));
    EXPECT_EQ(mstAbierto.aristas.size(), static_cast<size_t>(14)); // 15 puntos criticos -> 14 aristas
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
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(1, 37));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(2, 36));
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(3, 37));

    const auto connAislado = grafo.evaluarConectividad();
    EXPECT_FALSE(connAislado.todoConectado);
    EXPECT_TRUE(connAislado.porcentajeConectividad < 100.0f);
    EXPECT_EQ(connAislado.zonasAisladas.size(), static_cast<size_t>(1));
    EXPECT_EQ(connAislado.zonasAisladas[0], std::string("Muelle Norte"));
    EXPECT_EQ(connAislado.alertas.size(), static_cast<size_t>(1));
    EXPECT_EQ(connAislado.alertas[0], std::string("Zona aislada: Muelle Norte"));

    const auto mstAislado = grafo.calcularRedMinimaKruskal();
    EXPECT_FALSE(mstAislado.arbolCompleto);
    EXPECT_EQ(mstAislado.aristas.size(), static_cast<size_t>(13));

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

    // Celda ocupada por AMR-1 en su estacion de carga (19,2) no puede bloquearse
    EXPECT_FALSE(wes.alternarBloqueoCelda(19, 2));
    EXPECT_FALSE(wes.getLogNotificaciones().empty());
    EXPECT_EQ(wes.getLogNotificaciones().front().nivel, std::string("WARN"));

    // Celda libre (5,4) si puede bloquearse y desbloquearse
    EXPECT_TRUE(wes.alternarBloqueoCelda(5, 4));
    EXPECT_EQ(wes.getGrafoAlmacen().contarBloqueos(), 1);
    EXPECT_TRUE(wes.alternarBloqueoCelda(5, 4));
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
    for (int i = 0; i < 250 && wes.getMetricas().pedidosCompletados < 1; ++i) {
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
        while (wes.obtenerVistaMonticuloSalida().size() < 4 && siguienteId < 700) {
            const int idPed = siguienteId++;
            if (mgr.registrarPedido(idPed, "Faro LED Delantero", 2, "Delicado", "Zona Norte", "Sector A")) {
                mgr.procesarAlmacenamiento(wes.getTiempoSimulado());
                wes.solicitarPaqueteRepartidor(idPed, 1, 2);
            }
        }
        wes.actualizar(0.25f);

        for (const auto& bot : wes.getFlotaAMR()) {
            if (bot.estado == EstadoAMR::YENDO_A_RECARGA && bot.alertaBateriaBaja) {
                vioYendoARecarga = true;
                EXPECT_TRUE(bot.alertaBateriaBaja);
                EXPECT_TRUE(bot.bateria <= bot.umbralBateriaCarga);
                if (!bot.rutaNodos.empty()) {
                    const int destinoCarga = bot.rutaNodos.back();
                    EXPECT_TRUE(std::any_of(estacionesCarga.begin(), estacionesCarga.end(), [&](int est) {
                        return GrafoAlmacen::huellaCubreNodo(destinoCarga, bot.getTamanoHuella(), est);
                    }));
                }
            }
            if (bot.estado == EstadoAMR::RECARGANDO) {
                vioRecargando = true;
                EXPECT_TRUE(std::any_of(estacionesCarga.begin(), estacionesCarga.end(), [&](int est) {
                    return GrafoAlmacen::huellaCubreNodo(bot.nodoActual, bot.getTamanoHuella(), est);
                }));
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

    EXPECT_TRUE(wes.alternarBloqueoCelda(6, 5));
    wes.setParadaEmergencia(true);
    wes.reiniciarEstadoWES();
    EXPECT_FALSE(wes.estaEnParadaEmergencia());
    EXPECT_EQ(wes.getGrafoAlmacen().contarBloqueos(), 0);
    EXPECT_EQ(wes.getTickActual(), 0);
    EXPECT_EQ(wes.getMetricas().pedidosCompletados, 0);
    EXPECT_TRUE(wes.getConectividadMapa().todoConectado);
}

void testEntradaElongadaYDespejeMapa2x2() {
    GrafoAlmacen grafo;

    // 1. ENTRADA elongada en f = 3..15, c = 0..1 (no transitable y no bloqueable)
    for (int f = 3; f <= 15; ++f) {
        for (int c = 0; c <= 1; ++c) {
            EXPECT_EQ(grafo.getCelda(f, c), TipoCeldaMapa::ENTRADA);
            EXPECT_FALSE(grafo.esTransitable(f, c));
            EXPECT_FALSE(grafo.esPasilloBloqueable(f, c));
        }
    }

    // Pasillos 2x2 libres arriba (f = 0..2) y abajo (f = 16..19) de ENTRADA
    EXPECT_TRUE(grafo.esHuellaTransitable(0, 0, 2));
    EXPECT_TRUE(grafo.esHuellaTransitable(16, 0, 2));

    // Celdas de las 3 cintas horizontales (f = 4, 9, 13..14, c = 2..5) son fisicas no transitables
    const int filasCinta[4] = {4, 9, 13, 14};
    for (int f : filasCinta) {
        for (int c = 2; c <= 5; ++c) {
            EXPECT_FALSE(grafo.esTransitable(f, c));
        }
    }

    // 2. Conectividad 100% y MST de Kruskal completo sobre los 11 puntos criticos
    const auto conn = grafo.evaluarConectividad();
    EXPECT_TRUE(conn.todoConectado);
    EXPECT_NEAR(conn.porcentajeConectividad, 100.0f, 1e-4f);
    EXPECT_EQ(conn.componentesConectados, 1);

    const auto mst = grafo.calcularRedMinimaKruskal();
    EXPECT_TRUE(mst.arbolCompleto);
    EXPECT_EQ(mst.aristas.size(), static_cast<size_t>(14));
    UnionFind ufMst(static_cast<int>(grafo.getPuntosCriticos().size()));
    for (const auto& arista : mst.aristas) {
        EXPECT_TRUE(arista.pesoMetros > 0.0f);
        EXPECT_FALSE(arista.rutaNodos.empty());
        EXPECT_TRUE(ufMst.unite(arista.indiceOrigen, arista.indiceDestino));
    }
    EXPECT_EQ(ufMst.contarComponentes(), 1);

    // 3. Rutas 2x2 validas desde anclas de spawn hacia estanterias, cintas, muelles y cargadores
    const std::vector<int> anclasSpawn2x2 = {
        GrafoAlmacen::nodoId(18, 14),
        GrafoAlmacen::nodoId(18, 22),
        GrafoAlmacen::nodoId(18, 30),
        GrafoAlmacen::nodoId(0, 3),
        GrafoAlmacen::nodoId(6, 3),
        GrafoAlmacen::nodoId(11, 3),
        GrafoAlmacen::nodoId(17, 3),
        GrafoAlmacen::nodoId(0, 29),
        GrafoAlmacen::nodoId(7, 29),
        GrafoAlmacen::nodoId(11, 25),
        GrafoAlmacen::nodoId(17, 25)
    };

    std::vector<int> objetivos = {
        grafo.getNodoAccesoCarril(1), // (3, 18)
        grafo.getNodoAccesoCarril(2), // (11, 20)
        grafo.getNodoAccesoCarril(3), // (17, 16)
        grafo.getNodoAccesoCinta(1),  // (4, 6)
        grafo.getNodoAccesoCinta(2),  // (9, 6)
        grafo.getNodoAccesoCinta(3),  // (14, 6)
        grafo.getNodoAccesoMuelle(1), // (2, 37)
        grafo.getNodoAccesoMuelle(2), // (9, 37)
        grafo.getNodoAccesoMuelle(3)  // (16, 37)
    };
    const auto estaciones = grafo.getNodosEstacionesCarga();
    EXPECT_EQ(estaciones.size(), static_cast<size_t>(8));
    objetivos.insert(objetivos.end(), estaciones.begin(), estaciones.end());

    for (int origen : anclasSpawn2x2) {
        EXPECT_TRUE(grafo.esHuellaTransitableNodo(origen, 2));
        for (int destino : objetivos) {
            const auto ruta2x2 = grafo.calcularRutaOptima(origen, destino, {}, true, 2);
            EXPECT_FALSE(ruta2x2.empty());
            EXPECT_EQ(ruta2x2.front(), origen);
            EXPECT_TRUE(GrafoAlmacen::huellaCubreNodo(ruta2x2.back(), 2, destino));
            for (int paso : ruta2x2) {
                EXPECT_TRUE(grafo.esHuellaTransitableNodo(paso, 2));
            }
        }
    }

    // 4. Bloqueo de mantenimiento en pasillo fuerza desvio 2x2 sin invadir celda bloqueada
    EXPECT_TRUE(grafo.alternarBloqueoPasillo(4, 12));
    const int nodoBloqueado = GrafoAlmacen::nodoId(4, 12);
    const auto rutaConBloqueo = grafo.calcularRutaOptima(
        GrafoAlmacen::nodoId(3, 6), grafo.getNodoAccesoCarril(1), {}, true, 2);
    EXPECT_FALSE(rutaConBloqueo.empty());
    EXPECT_TRUE(GrafoAlmacen::huellaCubreNodo(rutaConBloqueo.back(), 2, grafo.getNodoAccesoCarril(1)));
    for (int paso : rutaConBloqueo) {
        EXPECT_TRUE(grafo.esHuellaTransitableNodo(paso, 2));
        EXPECT_FALSE(GrafoAlmacen::huellaCubreNodo(paso, 2, nodoBloqueado));
    }
}

std::vector<int> obtenerHuellaBarridaTest(const RobotAMR& r) {
    std::vector<int> celdas;
    const int s = r.getTamanoHuella();
    auto agregar = [&](int anchor) {
        const int f0 = GrafoAlmacen::filaDeNodo(anchor);
        const int c0 = GrafoAlmacen::colDeNodo(anchor);
        for (int df = 0; df < s; ++df) {
            for (int dc = 0; dc < s; ++dc) {
                const int n = GrafoAlmacen::nodoId(f0 + df, c0 + dc);
                if (std::find(celdas.begin(), celdas.end(), n) == celdas.end()) {
                    celdas.push_back(n);
                }
            }
        }
    };
    agregar(r.nodoActual);
    if (r.progresoSegmento > 0.0f && r.indicePasoRuta + 1 < r.rutaNodos.size()) {
        agregar(r.rutaNodos[r.indicePasoRuta + 1]);
    }
    return celdas;
}

void verificarInvariantesFlotaPorTick(const WESController& wes) {
    const auto& grafo = wes.getGrafoAlmacen();
    const auto& flota = wes.getFlotaAMR();
    std::vector<std::vector<int>> huellas(flota.size());

    for (size_t i = 0; i < flota.size(); ++i) {
        const auto& bot = flota[i];
        const int s = bot.getTamanoHuella();
        if (bot.categoriaAsignada == "Delicado" && bot.perfil == PerfilAMR::ESTANDAR) {
            EXPECT_EQ(s, 1);
        } else {
            EXPECT_EQ(s, 2);
        }

        EXPECT_FALSE(bot.bloqueadoSinRuta);
        EXPECT_TRUE(bot.posX >= -1e-4f);
        EXPECT_TRUE(bot.posY >= -1e-4f);
        EXPECT_TRUE(bot.posX + static_cast<float>(s) <= static_cast<float>(GrafoAlmacen::COLUMNAS) + 1e-4f);
        EXPECT_TRUE(bot.posY + static_cast<float>(s) <= static_cast<float>(GrafoAlmacen::FILAS) + 1e-4f);

        huellas[i] = obtenerHuellaBarridaTest(bot);
        EXPECT_FALSE(huellas[i].empty());
        for (int cell : huellas[i]) {
            EXPECT_TRUE(grafo.esTransitableNodo(cell));
        }
    }

    constexpr float kEps = 1e-4f;
    for (size_t i = 0; i < flota.size(); ++i) {
        const auto& a = flota[i];
        const float sa = static_cast<float>(a.getTamanoHuella());
        for (size_t j = i + 1; j < flota.size(); ++j) {
            const auto& b = flota[j];
            const float sb = static_cast<float>(b.getTamanoHuella());

            for (int cA : huellas[i]) {
                EXPECT_TRUE(std::find(huellas[j].begin(), huellas[j].end(), cA) == huellas[j].end());
            }

            const bool solapeX = (a.posX + kEps < b.posX + sb) && (b.posX + kEps < a.posX + sa);
            const bool solapeY = (a.posY + kEps < b.posY + sb) && (b.posY + kEps < a.posY + sa);
            EXPECT_FALSE(solapeX && solapeY);
        }
    }
}

void testSimulacionMultiRobotSinSolapamientoNiDeadlock() {
    WarehouseManager mgr(3, 300, 3);
    WESController wes(mgr);

    // Flota de 8 robots cubriendo los 4 tipos (2x 1x1 Delicado, 6x 2x2 Pesado/Irregular/Experto)
    wes.agregarRobotDinamico("Delicado");
    wes.agregarRobotDinamico("Pesado");
    wes.agregarRobotDinamico("Irregular");
    wes.agregarRobotDinamico("Experto");
    EXPECT_EQ(wes.getFlotaAMR().size(), static_cast<size_t>(8));
    verificarInvariantesFlotaPorTick(wes);

    struct OrdenSeed {
        int id;
        const char* desc;
        const char* cat;
        const char* zona;
        int linea;
        int prio;
        bool prealmacenar;
    };

    const std::vector<OrdenSeed> ordenes = {
        // 6 pedidos pre-almacenados en rack para salida inmediata
        {801, "Faro LED Delantero",     "Delicado",  "Zona Norte",  1, 3, true},
        {802, "Espejo Retrovisor",      "Delicado",  "Zona Centro", 2, 2, true},
        {803, "Motor 2.0 Turbo",        "Pesado",    "Zona Sur",    3, 3, true},
        {804, "Transmision Manual",     "Pesado",    "Zona Norte",  1, 2, true},
        {805, "Parachoques Delantero",  "Irregular", "Zona Centro", 2, 3, true},
        {806, "Capo Aluminio",          "Irregular", "Zona Sur",    3, 1, true},
        // 6 pedidos en cinta de entrada (flujo de ingreso simultaneo -> luego salida)
        {807, "Sensor ABS Rueda",       "Delicado",  "Zona Sur",    3, 2, false},
        {808, "Parabrisas Laminado",    "Delicado",  "Zona Norte",  1, 3, false},
        {809, "Bloque Motor V6",        "Pesado",    "Zona Centro", 2, 3, false},
        {810, "Eje Trasero Reforzado",  "Pesado",    "Zona Sur",    3, 2, false},
        {811, "Tubo Escape Completo",   "Irregular", "Zona Norte",  1, 3, false},
        {812, "Puerta Lateral Derecha", "Irregular", "Zona Centro", 2, 2, false},
        // 6 pedidos adicionales para sostener trafico cruzado y forzar recargas de bateria
        {813, "Bujia Iridium",          "Delicado",  "Zona Centro", 2, 1, false},
        {814, "Alternador 120A",        "Pesado",    "Zona Norte",  1, 2, false},
        {815, "Defensa Trasera",        "Irregular", "Zona Sur",    3, 2, false},
        {816, "Inyector Multipunto",    "Delicado",  "Zona Norte",  1, 3, true},
        {817, "Diferencial Autobloc",   "Pesado",    "Zona Centro", 2, 3, true},
        {818, "Radiador Aluminio",      "Irregular", "Zona Sur",    3, 3, true}
    };

    std::vector<int> pendientesSolicitud;
    for (const auto& o : ordenes) {
        EXPECT_TRUE(mgr.registrarPedido(o.id, o.desc, o.prio, o.cat, o.zona, "Sector A"));
        if (o.prealmacenar) {
            EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
            EXPECT_TRUE(wes.solicitarPaqueteRepartidor(o.id, o.linea, o.prio));
        } else {
            pendientesSolicitud.push_back(o.id);
        }
    }

    auto solicitarPendientesEnRack = [&]() {
        for (auto it = pendientesSolicitud.begin(); it != pendientesSolicitud.end();) {
            const int id = *it;
            auto ordIt = std::find_if(ordenes.begin(), ordenes.end(),
                                      [id](const OrdenSeed& o) { return o.id == id; });
            if (ordIt != ordenes.end() &&
                wes.solicitarPaqueteRepartidor(id, ordIt->linea, ordIt->prio)) {
                it = pendientesSolicitud.erase(it);
            } else {
                ++it;
            }
        }
    };

    bool vioRecarga1x1 = false;
    bool vioRecarga2x2 = false;
    auto registrarObservacionesRecarga = [&]() {
        for (const auto& bot : wes.getFlotaAMR()) {
            if (bot.estado == EstadoAMR::YENDO_A_RECARGA || bot.estado == EstadoAMR::RECARGANDO) {
                if (bot.getTamanoHuella() == 1) {
                    vioRecarga1x1 = true;
                } else {
                    vioRecarga2x2 = true;
                }
            }
        }
    };

    // Fase 1: Modo Manual / Debug paso a paso (80 ticks)
    wes.setModoAutomatico(false);
    wes.setPausado(true);
    for (int paso = 0; paso < 80; ++paso) {
        solicitarPendientesEnRack();
        wes.avanzarPasoManual();
        verificarInvariantesFlotaPorTick(wes);
        registrarObservacionesRecarga();
    }

    // Fase 2: Modo Automatico tick a tick hasta completar los 18 pedidos
    wes.setModoAutomatico(true);
    wes.setPausado(false);
    wes.setVelocidad(1.0f);

    int totalSolicitados = static_cast<int>(ordenes.size());
    constexpr int kMaxTicksAuto = 3000;
    for (int iter = 0; iter < kMaxTicksAuto &&
                       (wes.getMetricas().pedidosCompletados < totalSolicitados ||
                        !pendientesSolicitud.empty() ||
                        !(vioRecarga1x1 && vioRecarga2x2));
         ++iter) {
        solicitarPendientesEnRack();
        const int tickAntes = wes.getTickActual();
        wes.actualizar(0.25f);
        EXPECT_TRUE(wes.getTickActual() - tickAntes <= 1);
        verificarInvariantesFlotaPorTick(wes);
        registrarObservacionesRecarga();

        // Si ya completamos las entregas actuales pero aun no se disparo recarga en algun perfil,
        // inyectamos un lote adicional (antes de iter 2000) y esperamos tambien su finalizacion.
        if (iter < 2000 &&
            wes.getMetricas().pedidosCompletados >= totalSolicitados &&
            pendientesSolicitud.empty() &&
            !(vioRecarga1x1 && vioRecarga2x2) &&
            iter % 40 == 0) {
            const int baseId = 900 + iter;
            const char* cats[3] = {"Delicado", "Pesado", "Irregular"};
            const char* zonas[3] = {"Zona Norte", "Zona Centro", "Zona Sur"};
            for (int k = 0; k < 3; ++k) {
                if (mgr.registrarPedido(baseId + k, "Repuesto Estres", 3, cats[k], zonas[k], "Sector B")) {
                    mgr.procesarAlmacenamiento(wes.getTiempoSimulado());
                    if (wes.solicitarPaqueteRepartidor(baseId + k, k + 1, 3)) {
                        ++totalSolicitados;
                    }
                }
            }
        }
    }

    EXPECT_TRUE(pendientesSolicitud.empty());
    EXPECT_EQ(wes.getMetricas().pedidosCompletados, totalSolicitados);
    EXPECT_EQ(mgr.getCantidadEnRecepcion(), 0);
    EXPECT_TRUE(vioRecarga1x1);
    EXPECT_TRUE(vioRecarga2x2);
}

void testRafaga12RobotsMuelleNorteSinDeadlock() {
    WarehouseManager mgr(3, 300, 3);
    WESController wes(mgr);

    // Agregar 8 robots extra (2 por tipo) para llegar a 12 robots totales (3 de cada tipo)
    const char* tiposExtra[4] = {"Delicado", "Pesado", "Irregular", "Experto"};
    for (int rep = 0; rep < 2; ++rep) {
        for (const char* cat : tiposExtra) {
            wes.agregarRobotDinamico(cat);
        }
    }
    EXPECT_EQ(wes.getFlotaAMR().size(), static_cast<size_t>(12));
    verificarInvariantesFlotaPorTick(wes);

    struct OrdenMuelleNorte {
        int id;
        std::string cat;
        std::string zona;
        int linea;
        int prio;
        bool prealmacenar;
    };

    // 36 pedidos divididos en las 3 categorias (18 pre-almacenados + 18 en cinta de entrada),
    // concentrando trafico pesado en Muelle Norte (2, 37) y cubriendo tambien Centro y Sur.
    const char* categorias[3] = {"Delicado", "Pesado", "Irregular"};
    std::vector<OrdenMuelleNorte> ordenes;
    ordenes.reserve(36);
    std::vector<int> pendientesSolicitud;

    int nextId = 2001;
    for (int i = 0; i < 36; ++i) {
        const std::string cat = categorias[i % 3];
        const bool prealmacenar = (i < 18);
        // 24 pedidos hacia Muelle Norte (linea 1), 6 hacia Centro (linea 2), 6 hacia Sur (linea 3)
        int linea = 1;
        std::string zona = "Zona Norte";
        if (i % 6 == 4) {
            linea = 2;
            zona = "Zona Centro";
        } else if (i % 6 == 5) {
            linea = 3;
            zona = "Zona Sur";
        }
        const int prio = (i % 3) + 1;
        const int id = nextId++;
        ordenes.push_back({id, cat, zona, linea, prio, prealmacenar});

        const std::string desc = "Repuesto Muelle " + std::to_string(id);
        EXPECT_TRUE(mgr.registrarPedido(id, desc, prio, cat, zona, "Sector A"));
        if (prealmacenar) {
            EXPECT_TRUE(mgr.procesarAlmacenamiento(0.0));
            EXPECT_TRUE(wes.solicitarPaqueteRepartidor(id, linea, prio));
        } else {
            pendientesSolicitud.push_back(id);
        }
    }

    auto solicitarPendientesEnRack = [&]() {
        for (auto it = pendientesSolicitud.begin(); it != pendientesSolicitud.end();) {
            const int id = *it;
            auto ordIt = std::find_if(ordenes.begin(), ordenes.end(),
                                      [id](const OrdenMuelleNorte& o) { return o.id == id; });
            if (ordIt != ordenes.end() &&
                wes.solicitarPaqueteRepartidor(id, ordIt->linea, ordIt->prio)) {
                it = pendientesSolicitud.erase(it);
            } else {
                ++it;
            }
        }
    };

    const auto estacionesCarga = wes.getGrafoAlmacen().getNodosEstacionesCarga();
    std::vector<int> recargandoNodoPrev(12, -1);
    std::vector<double> recargandoBatPrev(12, 0.0);

    wes.setModoAutomatico(true);
    wes.setPausado(false);
    wes.setVelocidad(1.0f);

    while (wes.getTickActual() < 2000 &&
           (wes.getMetricas().pedidosCompletados < 36 || !pendientesSolicitud.empty())) {
        solicitarPendientesEnRack();
        const int tickAntes = wes.getTickActual();
        wes.actualizar(0.25f);
        EXPECT_TRUE(wes.getTickActual() - tickAntes <= 1);

        verificarInvariantesFlotaPorTick(wes);

        const auto& flota = wes.getFlotaAMR();
        for (size_t i = 0; i < flota.size(); ++i) {
            const auto& bot = flota[i];
            if (recargandoNodoPrev[i] != -1 && wes.getTickActual() > tickAntes) {
                if (recargandoBatPrev[i] + 16.0 < 100.0 - 1e-6) {
                    // Un robot en RECARGANDO que aun no completa 100% no puede ser desalojado ni movido
                    EXPECT_TRUE(bot.estado == EstadoAMR::RECARGANDO);
                    EXPECT_EQ(bot.nodoActual, recargandoNodoPrev[i]);
                    EXPECT_FALSE(bot.cediendoPaso);
                } else {
                    // En el tick en que alcanza 100%, pasa a IDLE en la misma estacion
                    EXPECT_TRUE(bot.estado == EstadoAMR::IDLE);
                    EXPECT_NEAR(bot.bateria, 100.0, 1e-6);
                    EXPECT_EQ(bot.nodoActual, recargandoNodoPrev[i]);
                }
            }
            if (bot.estado == EstadoAMR::RECARGANDO) {
                EXPECT_FALSE(bot.cediendoPaso);
                EXPECT_TRUE(std::any_of(estacionesCarga.begin(), estacionesCarga.end(), [&](int est) {
                    return GrafoAlmacen::huellaCubreNodo(bot.nodoActual, bot.getTamanoHuella(), est);
                }));
                if (bot.bateria < 100.0 - 1e-6) {
                    recargandoNodoPrev[i] = bot.nodoActual;
                    recargandoBatPrev[i] = bot.bateria;
                } else {
                    recargandoNodoPrev[i] = -1;
                }
            } else {
                recargandoNodoPrev[i] = -1;
            }
        }
    }

    EXPECT_TRUE(pendientesSolicitud.empty());
    EXPECT_EQ(mgr.getCantidadEnRecepcion(), 0);
    EXPECT_EQ(wes.getMetricas().pedidosCompletados, 36);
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
    ejecutarPrueba("EntradaElongadaYDespejeMapa2x2", testEntradaElongadaYDespejeMapa2x2);
    ejecutarPrueba("SimulacionMultiRobotSinSolapamientoNiDeadlock", testSimulacionMultiRobotSinSolapamientoNiDeadlock);
    ejecutarPrueba("Rafaga12RobotsMuelleNorteSinDeadlock", testRafaga12RobotsMuelleNorteSinDeadlock);

    std::cout << "\nResumen: " << (gTestsEjecutados - gTestsFallidos) << "/" << gTestsEjecutados
              << " pruebas pasaron.\n";
    return (gTestsFallidos == 0) ? 0 : 1;
}
