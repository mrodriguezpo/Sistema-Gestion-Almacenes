/**
 * @file WESController.cpp
 * @brief Orquestador de Salida con 3 Lineas iguales de Repartidores por Zona (Norte, Centro, Sur).
 */

#include "WESController.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <unordered_map>

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/basic_file_sink.h>

namespace fs = std::filesystem;

WESController::WESController(WarehouseManager& warehouseMgr)
    : manager(warehouseMgr) {
    inicializarLogger();
    inicializarLineasSalida();
    cacheConectividad = mapaGrafo.evaluarConectividad();
    cacheRedMinima = mapaGrafo.calcularRedMinimaKruskal();
    inicializarFlotaBase();
    reconstruirMonticuloSalida();
    registrarEvento("INFO", "Sistema de repuestos iniciado correctamente.");
    exportarMetricasJSON();
}

WESController::~WESController() {
    exportarMetricasJSON();
    if (logger) logger->flush();
}

void WESController::inicializarLogger() {
    try {
        fs::create_directories("logs");
        auto existente = spdlog::get("wes_logger");
        if (existente) {
            logger = existente;
        } else {
            logger = spdlog::basic_logger_mt("wes_logger", "logs/wes_trace.log", true);
            logger->set_pattern("[%Y-%m-%d %H:%M:%S] [%l] %v");
            logger->set_level(spdlog::level::info);
        }
    } catch (...) {
        logger = nullptr;
    }
}

void WESController::inicializarLineasSalida() {
    lineasSalida.clear();
    const char* nombres[3] = {
        "Linea 1 - Repartidor Norte",
        "Linea 2 - Repartidor Centro",
        "Linea 3 - Repartidor Sur"
    };
    const char* zonas[3] = { "Zona Norte", "Zona Centro", "Zona Sur" };
    for (int i = 0; i < 3; i++) {
        LineaMensajero lm;
        lm.idLinea = i + 1;
        lm.nombre = nombres[i];
        lm.zonaAsignada = zonas[i];
        lm.entregadosAMensajero = 0;
        lineasSalida.push_back(lm);
    }
}

void WESController::inicializarFlotaBase() {
    flotaAMR.clear();
    contadorRobots = 0;
    agregarRobotDinamico("Delicado");
    agregarRobotDinamico("Pesado");
    agregarRobotDinamico("Irregular");
    agregarRobotDinamico("Experto");
}

void WESController::registrarEvento(const std::string& nivel, const std::string& msg) {
    EventoLogWES ev;
    ev.tiempoSim = metricas.tiempoSimuladoSeg;
    ev.nivel = nivel;
    ev.mensaje = msg;
    logNotificaciones.insert(logNotificaciones.begin(), ev);
    if (logNotificaciones.size() > 30) {
        logNotificaciones.pop_back();
    }

    if (logger) {
        if (nivel == "ALERT") logger->error(msg);
        else if (nivel == "WARN") logger->warn(msg);
        else logger->info(msg);
        logger->flush();
    }
}

void WESController::agregarRobotDinamico(const std::string& categoriaOpcional) {
    contadorRobots++;
    const char* ordenCat[4] = { "Delicado", "Pesado", "Irregular", "Experto" };
    std::string cat = categoriaOpcional.empty()
        ? ordenCat[(contadorRobots - 1) % 4]
        : categoriaOpcional;

    RobotAMR bot;
    bot.id = contadorRobots;
    bot.nombre = "AMR-" + std::to_string(contadorRobots);
    bot.categoriaAsignada = cat;
    bot.perfil = (cat == "Experto") ? PerfilAMR::EXPERTO : PerfilAMR::ESTANDAR;
    bot.umbralBateriaCarga = (bot.perfil == PerfilAMR::EXPERTO) ? 15.0 : 20.0;
    bot.bateria = 100.0;
    bot.estado = EstadoAMR::IDLE;

    static constexpr int spawnBase[4][2] = {
        {20, 2}, {19, 10}, {19, 18}, {19, 26}
    };
    static constexpr int spawnExtra[8][2] = {
        {0, 3}, {6, 3}, {11, 3}, {17, 3},
        {0, 29}, {7, 29}, {11, 25}, {17, 25}
    };

    const int tamHuella = bot.getTamanoHuella();
    int spawnFila = -1;
    int spawnCol = -1;
    bool hallado = false;

    if (contadorRobots <= 4) {
        const int f = spawnBase[contadorRobots - 1][0];
        const int c = spawnBase[contadorRobots - 1][1];
        if (huellaLibreParaRobot(bot.id, GrafoAlmacen::nodoId(f, c), tamHuella)) {
            spawnFila = f;
            spawnCol = c;
            hallado = true;
        }
    }

    if (!hallado) {
        for (int k = 0; k < 8; ++k) {
            const int f = spawnExtra[k][0];
            const int c = spawnExtra[k][1];
            if (huellaLibreParaRobot(bot.id, GrafoAlmacen::nodoId(f, c), tamHuella)) {
                spawnFila = f;
                spawnCol = c;
                hallado = true;
                break;
            }
        }
    }

    if (!hallado) {
        for (int f = 0; f < GrafoAlmacen::FILAS && !hallado; ++f) {
            for (int c = 0; c < GrafoAlmacen::COLUMNAS && !hallado; ++c) {
                if (huellaLibreParaRobot(bot.id, GrafoAlmacen::nodoId(f, c), tamHuella)) {
                    spawnFila = f;
                    spawnCol = c;
                    hallado = true;
                }
            }
        }
    }

    if (!hallado) {
        for (int f = 0; f < GrafoAlmacen::FILAS && !hallado; ++f) {
            for (int c = 0; c < GrafoAlmacen::COLUMNAS && !hallado; ++c) {
                if (mapaGrafo.esHuellaTransitable(f, c, tamHuella)) {
                    spawnFila = f;
                    spawnCol = c;
                    hallado = true;
                }
            }
        }
    }

    if (!hallado) {
        spawnFila = 0;
        spawnCol = 0;
    }

    bot.posX = static_cast<float>(spawnCol);
    bot.posY = static_cast<float>(spawnFila);
    bot.nodoActual = GrafoAlmacen::nodoId(spawnFila, spawnCol);
    bot.rutaNodos.clear();
    bot.indicePasoRuta = 0;
    bot.progresoSegmento = 0.0f;
    bot.bloqueadoSinRuta = false;
    bot.estacionCargaObjetivo = -1;
    bot.nodoDestinoRack = -1;
    bot.ticksEsperando = 0;
    bot.ticksCediendo = 0;
    bot.cediendoPaso = false;

    flotaAMR.push_back(bot);
    registrarEvento("OK", bot.nombre + " (" + cat + ", alerta bateria " +
        std::to_string(static_cast<int>(bot.umbralBateriaCarga)) + "%) agregado.");
}

bool WESController::eliminarRobot(int idRobot) {
    if (flotaAMR.size() <= 1) {
        registrarEvento("WARN", "Debe permanecer al menos 1 robot activo en la flota.");
        return false;
    }

    auto it = std::find_if(flotaAMR.begin(), flotaAMR.end(),
                           [idRobot](const RobotAMR& r) { return r.id == idRobot; });
    if (it == flotaAMR.end()) {
        return false;
    }

    if (it->cargaPedido.has_value()) {
        Pedido pk = it->cargaPedido.value();
        pk.robotAsignado = "N/A";
        manager.depositarPedidoEnRackDesdeRobot(pk, metricas.tiempoSimuladoSeg);
    }
    if (it->idPedidoObjetivo != -1) {
        pedidosEnCursoAMR.erase(it->idPedidoObjetivo);
    }

    const std::string nombreBot = it->nombre;
    flotaAMR.erase(it);
    reconstruirMonticuloSalida();
    registrarEvento("WARN", nombreBot + " retirado de la flota.");
    return true;
}

void WESController::setPausado(bool p) {
    pausado = p;
    registrarEvento("WARN", pausado ? "Operacion PAUSADA." : "Operacion REANUDADA.");
}

void WESController::setParadaEmergencia(bool activar) {
    if (paradaEmergencia == activar) {
        return;
    }
    paradaEmergencia = activar;
    if (paradaEmergencia) {
        registrarEvento("ALERT", "PARADA DE EMERGENCIA (E-STOP) activada: flota AMR detenida.");
    } else {
        registrarEvento("OK", "Operacion reanudada tras Parada de Emergencia.");
    }
}

bool WESController::alternarBloqueoCelda(int fila, int col) {
    if (!mapaGrafo.esPasilloBloqueable(fila, col)) {
        return false;
    }

    const int nodoObjetivo = GrafoAlmacen::nodoId(fila, col);
    const bool estaTransitableAhora = mapaGrafo.esTransitable(fila, col);
    if (estaTransitableAhora) {
        for (const auto& bot : flotaAMR) {
            const std::vector<int> celdasBot = obtenerCeldasHuellaRobot(bot);
            if (std::find(celdasBot.begin(), celdasBot.end(), nodoObjetivo) != celdasBot.end()) {
                registrarEvento("WARN", "No se puede bloquear (" + std::to_string(fila) + "," +
                    std::to_string(col) + "): celda ocupada por " + bot.nombre + ".");
                return false;
            }
        }
    }

    if (!mapaGrafo.alternarBloqueoPasillo(fila, col)) {
        return false;
    }

    cacheConectividad = mapaGrafo.evaluarConectividad();
    cacheRedMinima = mapaGrafo.calcularRedMinimaKruskal();

    const bool bloqueadoAhora = (mapaGrafo.getCelda(fila, col) == TipoCeldaMapa::BLOQUEO_MANTENIMIENTO);
    registrarEvento(bloqueadoAhora ? "WARN" : "OK",
        std::string(bloqueadoAhora ? "Pasillo bloqueado en (" : "Pasillo habilitado en (") +
        std::to_string(fila) + "," + std::to_string(col) + ").");

    if (!cacheConectividad.todoConectado) {
        for (const auto& alerta : cacheConectividad.alertas) {
            registrarEvento("ALERT", alerta);
        }
    }

    recalcularRutasActivasPorBloqueo();
    return true;
}

void WESController::limpiarBloqueosMapa() {
    mapaGrafo.limpiarBloqueos();
    cacheConectividad = mapaGrafo.evaluarConectividad();
    cacheRedMinima = mapaGrafo.calcularRedMinimaKruskal();
    recalcularRutasActivasPorBloqueo();
    registrarEvento("OK", "Bloqueos de pasillo limpiados y conectividad restablecida.");
}

void WESController::setModoAutomatico(bool autoOn) {
    modoAutomatico = autoOn;
    registrarEvento("WARN", modoAutomatico
        ? "Modo AUTO activado."
        : "Modo MANUAL activado (control paso a paso).");
}

void WESController::setVelocidad(float nuevaVel) {
    float acotada = std::clamp(nuevaVel, 0.25f, 4.0f);
    velocidadSim = std::round(acotada * 100.0f) / 100.0f;
    char bufVel[64];
    std::snprintf(bufVel, sizeof(bufVel), "Velocidad (Debug): %.2fx", velocidadSim);
    registrarEvento("INFO", bufVel);
}

void WESController::ajustarVelocidad(float delta) {
    setVelocidad(velocidadSim + delta);
}

void WESController::rotarVelocidad() {
    if (velocidadSim < 0.90f) setVelocidad(1.00f);
    else if (velocidadSim < 1.40f) setVelocidad(1.50f);
    else if (velocidadSim < 1.90f) setVelocidad(2.00f);
    else if (velocidadSim < 3.50f) setVelocidad(4.00f);
    else setVelocidad(0.50f);
}

void WESController::inyectarRafagaPedidos(int cantidad) {
    int antes = manager.getCantidadEnRecepcion();
    manager.generarCargaSimulada(cantidad);
    int despues = manager.getCantidadEnRecepcion();
    registrarEvento("OK", "Ingresaron +" + std::to_string(despues - antes) + " repuestos a recepcion.");
}

void WESController::forzarAlmacenamientoManual() {
    if (manager.procesarAlmacenamiento(metricas.tiempoSimuladoSeg)) {
        reconstruirMonticuloSalida();
        registrarEvento("INFO", "[MANUAL] Repuesto ingresado a su estanteria.");
    } else {
        registrarEvento("WARN", "[MANUAL] Cinta vacia o estanterias llenas.");
    }
}

void WESController::forzarDespachoCimaMonticulo() {
    reconstruirMonticuloSalida();
    if (!asignarSiguienteDeMonticulo()) {
        registrarEvento("WARN", "[MANUAL] Sin pedidos solicitados por repartidores o sin robots libres.");
    }
}

bool WESController::solicitarPaqueteParaMensajero(int idPedido) {
    return solicitarPaqueteRepartidor(idPedido, 0, 3);
}

bool WESController::solicitarPaqueteRepartidor(int idPedido, int idLinea, int urgenciaSalida) {
    if (!manager.marcarSolicitadoPorMensajero(idPedido, idLinea, urgenciaSalida, metricas.tiempoSimuladoSeg)) {
        registrarEvento("WARN", "No se pudo solicitar #" + std::to_string(idPedido) + " (ya entregado o inexistente).");
        return false;
    }
    reconstruirMonticuloSalida();
    registrarEvento("OK", "Repartidor solicito #" + std::to_string(idPedido) + " con urgencia " +
        std::to_string(std::clamp(urgenciaSalida, 1, 3)) + ".");
    return true;
}

int WESController::solicitarGrupoCercanoZona(int idLinea, int urgenciaSalida, int maxPaquetes) {
    int idxLinea = std::clamp(idLinea - 1, 0, 2);
    const std::string& zona = lineasSalida[idxLinea].zonaAsignada;
    auto disponibles = manager.obtenerDisponiblesPorZona(zona);
    if (disponibles.empty()) return 0;

    // Elegir el sector con mas paquetes disponibles (excluyendo los ya en curso o solicitados)
    std::unordered_map<std::string, int> conteoPorSector;
    for (const auto& p : disponibles) {
        if (!p.solicitadoPorMensajero && pedidosEnCursoAMR.count(p.id) == 0) {
            conteoPorSector[p.sectorDestino]++;
        }
    }

    std::string mejorSector = disponibles[0].sectorDestino;
    int maxCnt = -1;
    for (const auto& par : conteoPorSector) {
        if (par.second > maxCnt) {
            maxCnt = par.second;
            mejorSector = par.first;
        }
    }

    int solicitados = 0;
    for (const auto& p : disponibles) {
        if (solicitados >= maxPaquetes) break;
        if (!p.solicitadoPorMensajero && p.sectorDestino == mejorSector && pedidosEnCursoAMR.count(p.id) == 0) {
            if (manager.marcarSolicitadoPorMensajero(p.id, idLinea, urgenciaSalida, metricas.tiempoSimuladoSeg)) {
                solicitados++;
            }
        }
    }

    if (solicitados > 0) {
        reconstruirMonticuloSalida();
        registrarEvento("OK", lineasSalida[idxLinea].nombre + " pidio " + std::to_string(solicitados) +
            " repuesto(s) cercanos (" + mejorSector + ").");
    }
    return solicitados;
}

int WESController::despacharLineaAMensajero(int idLinea) {
    int idx = std::clamp(idLinea - 1, 0, 2);
    auto& lm = lineasSalida[idx];
    int cant = lm.colaEntrega.size();
    if (cant == 0) return 0;

    while (!lm.colaEntrega.estaVacia()) {
        lm.colaEntrega.dequeue();
    }
    lm.entregadosAMensajero += cant;
    registrarEvento("OK", lm.nombre + ": retiro " + std::to_string(cant) + " paquete(s) hacia " + lm.zonaAsignada + ".");
    return cant;
}

void WESController::recargarTodosRobots() {
    int rec = 0;
    for (auto& r : flotaAMR) {
        bool tocado = false;
        if (r.bateria < 100.0) {
            r.bateria = 100.0;
            r.alertaBateriaBaja = false;
            r.recargasRealizadas++;
            tocado = true;
        }
        if (r.estado == EstadoAMR::RECARGANDO || r.estado == EstadoAMR::YENDO_A_RECARGA) {
            r.estado = EstadoAMR::IDLE;
            r.progresoTarea = 0.0;
            r.rutaNodos.clear();
            r.indicePasoRuta = 0;
            r.progresoSegmento = 0.0f;
            r.estacionCargaObjetivo = -1;
            r.nodoDestinoRack = -1;
            r.bloqueadoSinRuta = false;
            r.alertaBateriaBaja = false;
            r.ticksEsperando = 0;
            r.ticksCediendo = 0;
            r.cediendoPaso = false;
            tocado = true;
        }
        if (tocado) {
            rec++;
        }
    }
    manager.recargarRobotsFueraDeServicio();
    registrarEvento("OK", "Recarga completa en " + std::to_string(rec) + " robot(s).");
}

void WESController::reiniciarEstadoWES() {
    paradaEmergencia = false;
    mapaGrafo.limpiarBloqueos();
    cacheConectividad = mapaGrafo.evaluarConectividad();
    cacheRedMinima = mapaGrafo.calcularRedMinimaKruskal();
    pedidosEnCursoAMR.clear();
    while (!monticuloSalida.empty()) monticuloSalida.pop();
    inicializarLineasSalida();
    metricas = MetricasWES{};
    sumaTiemposEspera = 0.0;
    tickActual = 0;
    acumuladorTick = 0.0;
    ultimoExportJson = 0.0;
    inicializarFlotaBase();
    reconstruirMonticuloSalida();
    registrarEvento("WARN", "Almacen reiniciado.");
}

void WESController::reconstruirMonticuloSalida() {
    while (!monticuloSalida.empty()) monticuloSalida.pop();

    for (int idCarril = 1; idCarril <= 3; idCarril++) {
        auto vec = manager.getCarrilRackVector(idCarril);
        for (size_t i = 0; i < vec.size(); i++) {
            const Pedido& p = vec[i];
            if (pedidosEnCursoAMR.count(p.id) > 0) continue;
            // Los repuestos permanecen guardados en estanteria hasta que un repartidor los solicite
            if (!p.solicitadoPorMensajero) continue;

            TareaSalida t;
            t.idTarea = contadorIdTareas++;
            t.pedido = p;
            t.idCarrilRack = idCarril;
            t.idLineaDestino = (p.lineaSalidaAsignada >= 1 && p.lineaSalidaAsignada <= 3)
                ? p.lineaSalidaAsignada
                : WarehouseManager::getLineaPorZona(p.zonaDestino);
            const double tBaseEspera = (p.tiempoSolicitudMensajero >= 0.0)
                ? p.tiempoSolicitudMensajero
                : metricas.tiempoSimuladoSeg;
            t.tiempoEspera = std::max(0.0, metricas.tiempoSimuladoSeg - tBaseEspera);
            t.puntajePrioridad = (p.solicitadoPorMensajero ? bonoMensajero : 0.0)
                               + (w1Urgencia * p.prioridad)
                               + (w2AgingEspera * t.tiempoEspera);
            monticuloSalida.push(t);
        }
    }
}

std::vector<TareaSalida> WESController::obtenerVistaMonticuloSalida() const {
    std::priority_queue<TareaSalida> copia = monticuloSalida;
    std::vector<TareaSalida> lista;
    while (!copia.empty()) {
        lista.push_back(copia.top());
        copia.pop();
    }
    return lista;
}

std::vector<int> WESController::obtenerCeldasHuellaRobot(const RobotAMR& r) const {
    std::vector<int> celdas;
    const int s = r.getTamanoHuella();
    celdas.reserve(static_cast<size_t>(s * s * 2));

    auto agregarHuella = [&](int nodoAnchor) {
        if (!mapaGrafo.esNodoValido(nodoAnchor)) {
            return;
        }
        const int f0 = GrafoAlmacen::filaDeNodo(nodoAnchor);
        const int c0 = GrafoAlmacen::colDeNodo(nodoAnchor);
        for (int df = 0; df < s; ++df) {
            for (int dc = 0; dc < s; ++dc) {
                if (mapaGrafo.esCeldaValida(f0 + df, c0 + dc)) {
                    const int n = GrafoAlmacen::nodoId(f0 + df, c0 + dc);
                    if (std::find(celdas.begin(), celdas.end(), n) == celdas.end()) {
                        celdas.push_back(n);
                    }
                }
            }
        }
    };

    agregarHuella(r.nodoActual);
    if (r.progresoSegmento > 0.0f && r.indicePasoRuta + 1 < r.rutaNodos.size()) {
        agregarHuella(r.rutaNodos[r.indicePasoRuta + 1]);
    }
    return celdas;
}

std::vector<int> WESController::obtenerNodosOcupadosPorOtros(int idRobotExcluir, bool incluirRutasFuturas) const {
    std::vector<int> ocupados;
    ocupados.reserve(flotaAMR.size() * (incluirRutasFuturas ? 18 : 6));
    for (const auto& otro : flotaAMR) {
        if (otro.id == idRobotExcluir) {
            continue;
        }
        const std::vector<int> celdas = obtenerCeldasHuellaRobot(otro);
        ocupados.insert(ocupados.end(), celdas.begin(), celdas.end());
        if (incluirRutasFuturas && otro.indicePasoRuta + 1 < otro.rutaNodos.size()) {
            const int s = otro.getTamanoHuella();
            for (size_t k = otro.indicePasoRuta + 1; k < otro.rutaNodos.size(); ++k) {
                const int nAnchor = otro.rutaNodos[k];
                const int f0 = GrafoAlmacen::filaDeNodo(nAnchor);
                const int c0 = GrafoAlmacen::colDeNodo(nAnchor);
                for (int df = 0; df < s; ++df) {
                    for (int dc = 0; dc < s; ++dc) {
                        if (mapaGrafo.esCeldaValida(f0 + df, c0 + dc)) {
                            ocupados.push_back(GrafoAlmacen::nodoId(f0 + df, c0 + dc));
                        }
                    }
                }
            }
        }
    }
    return ocupados;
}

bool WESController::huellaLibreParaRobot(int idRobot, int nodoAnchor, int tamHuella) const {
    if (!mapaGrafo.esHuellaTransitableNodo(nodoAnchor, tamHuella)) {
        return false;
    }
    const int f0 = GrafoAlmacen::filaDeNodo(nodoAnchor);
    const int c0 = GrafoAlmacen::colDeNodo(nodoAnchor);
    for (const auto& otro : flotaAMR) {
        if (otro.id == idRobot) {
            continue;
        }
        const std::vector<int> celdasOtro = obtenerCeldasHuellaRobot(otro);
        for (int df = 0; df < tamHuella; ++df) {
            for (int dc = 0; dc < tamHuella; ++dc) {
                const int cell = GrafoAlmacen::nodoId(f0 + df, c0 + dc);
                if (std::find(celdasOtro.begin(), celdasOtro.end(), cell) != celdasOtro.end()) {
                    return false;
                }
            }
        }
    }
    return true;
}

int WESController::prioridadDerechoPaso(const RobotAMR& r) {
    switch (r.estado) {
        case EstadoAMR::YENDO_A_RECARGA:       return 4;
        case EstadoAMR::LLEVANDO_A_SALIDA:
        case EstadoAMR::GUARDANDO_EN_RACK:     return 3;
        case EstadoAMR::RECOGIENDO_RACK:
        case EstadoAMR::YENDO_A_CINTA:         return 2;
        case EstadoAMR::VOLVIENDO_A_ESTACION:
        case EstadoAMR::IDLE:                  return 1;
        case EstadoAMR::RECARGANDO:            return 0;
    }
    return 1;
}

bool WESController::tieneMayorPrioridad(const RobotAMR& a, const RobotAMR& b) {
    const int pa = prioridadDerechoPaso(a);
    const int pb = prioridadDerechoPaso(b);
    if (pa != pb) {
        return pa > pb;
    }
    return a.id < b.id;
}

int WESController::calcularNodoFrenteSlot(int idCarril, int slotIdx, int tamHuella) const {
    int candidato = -1;
    if (idCarril == 1) {
        const int idx = std::max(0, slotIdx) % 60;
        const int rowIdx = idx / 20;
        const int col = 10 + (idx % 20);
        if (tamHuella == 1) {
            const int filaAcceso = (rowIdx == 0) ? 3 : ((rowIdx == 1) ? 4 : 7);
            candidato = GrafoAlmacen::nodoId(filaAcceso, col);
        } else {
            const int filaAcceso = (rowIdx <= 1) ? 3 : 7;
            candidato = GrafoAlmacen::nodoId(filaAcceso, std::min(col, 28));
        }
    } else if (idCarril == 2) {
        const int idx = std::max(0, slotIdx) % 25;
        const int filaAcceso = (idx < 13) ? 7 : 11;
        const int colAcceso = 10 + ((idx < 13) ? idx : (idx - 13)) * 2;
        candidato = GrafoAlmacen::nodoId(filaAcceso, colAcceso);
    } else if (idCarril == 3) {
        const int idx = std::max(0, slotIdx) % 15;
        const int filaAcceso = (idx < 8) ? 11 : 17;
        const int colAcceso = 10 + ((idx < 8) ? idx : (idx - 8)) * 2;
        candidato = GrafoAlmacen::nodoId(filaAcceso, colAcceso);
    }

    if (mapaGrafo.esNodoValido(candidato) && mapaGrafo.esHuellaTransitableNodo(candidato, tamHuella)) {
        return candidato;
    }
    return mapaGrafo.getNodoAccesoCarril(idCarril);
}

int WESController::obtenerNodoDestinoObjetivo(const RobotAMR& r) const {
    switch (r.estado) {
        case EstadoAMR::YENDO_A_CINTA:
            return mapaGrafo.getNodoAccesoCinta(r.carrilObjetivo);
        case EstadoAMR::GUARDANDO_EN_RACK:
            if (mapaGrafo.esNodoValido(r.nodoDestinoRack) &&
                mapaGrafo.esHuellaTransitableNodo(r.nodoDestinoRack, r.getTamanoHuella())) {
                return r.nodoDestinoRack;
            }
            return mapaGrafo.getNodoAccesoCarril(r.carrilObjetivo);
        case EstadoAMR::RECOGIENDO_RACK:
            return mapaGrafo.getNodoAccesoCarril(r.carrilObjetivo);
        case EstadoAMR::LLEVANDO_A_SALIDA:
            return mapaGrafo.getNodoAccesoMuelle(r.idLineaDestino);
        case EstadoAMR::VOLVIENDO_A_ESTACION: {
            const std::vector<int> estaciones = mapaGrafo.getNodosEstacionesCarga();
            if (r.estacionCargaObjetivo >= 0 &&
                r.estacionCargaObjetivo < static_cast<int>(estaciones.size())) {
                return estaciones[static_cast<size_t>(r.estacionCargaObjetivo)];
            }
            if (mapaGrafo.esNodoValido(r.nodoDestinoRack)) {
                return r.nodoDestinoRack;
            }
            return -1;
        }
        case EstadoAMR::YENDO_A_RECARGA: {
            const std::vector<int> estaciones = mapaGrafo.getNodosEstacionesCarga();
            if (r.estacionCargaObjetivo >= 0 &&
                r.estacionCargaObjetivo < static_cast<int>(estaciones.size())) {
                return estaciones[static_cast<size_t>(r.estacionCargaObjetivo)];
            }
            return -1;
        }
        case EstadoAMR::IDLE:
        case EstadoAMR::RECARGANDO:
            return -1;
    }
    return -1;
}

bool WESController::recomputarRutaPrimaria(
    RobotAMR& r,
    const std::vector<int>& nodosBloqueados,
    bool permitirFallbackSinBloqueos,
    bool exigirSiguientePasoLibre) {
    if (r.estado == EstadoAMR::IDLE || r.estado == EstadoAMR::RECARGANDO) {
        return false;
    }

    const int tamHuella = r.getTamanoHuella();
    const std::vector<int> nodosOcupados = obtenerNodosOcupadosPorOtros(r.id, true);

    if (r.estado == EstadoAMR::YENDO_A_RECARGA) {
        const int nodoEstacion = obtenerNodoDestinoObjetivo(r);
        if (nodoEstacion == -1) {
            return iniciarRutaRecarga(r, false);
        }
    }

    const int nodoDestino = obtenerNodoDestinoObjetivo(r);
    if (nodoDestino == -1) {
        return false;
    }

    const bool enSegmento = (r.progresoSegmento > 0.0f) && (r.indicePasoRuta + 1 < r.rutaNodos.size());
    const int nodoA = r.nodoActual;
    const int nodoInicioBusqueda = enSegmento ? r.rutaNodos[r.indicePasoRuta + 1] : r.nodoActual;

    std::vector<int> nuevaRuta = mapaGrafo.calcularRutaOptima(
        nodoInicioBusqueda, nodoDestino, nodosOcupados, true, tamHuella, nodosBloqueados);

    if (nuevaRuta.empty() && !nodosBloqueados.empty() && permitirFallbackSinBloqueos) {
        nuevaRuta = mapaGrafo.calcularRutaOptima(
            nodoInicioBusqueda, nodoDestino, nodosOcupados, true, tamHuella, {});
    }

    if (nuevaRuta.empty()) {
        if (!nodosBloqueados.empty()) {
            // Bloqueos temporales por otros robots nunca deben marcar bloqueadoSinRuta
            return false;
        }
        if (enSegmento) {
            r.rutaNodos = {nodoA, nodoInicioBusqueda};
            r.indicePasoRuta = 0;
        } else {
            r.rutaNodos.clear();
            r.indicePasoRuta = 0;
            r.progresoSegmento = 0.0f;
            r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
            r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
        }
        r.bloqueadoSinRuta = true;
        return false;
    }

    if (enSegmento) {
        std::vector<int> rutaCompleta;
        rutaCompleta.reserve(nuevaRuta.size() + 1);
        rutaCompleta.push_back(nodoA);
        rutaCompleta.insert(rutaCompleta.end(), nuevaRuta.begin(), nuevaRuta.end());
        r.rutaNodos = std::move(rutaCompleta);
        r.indicePasoRuta = 0;
        r.bloqueadoSinRuta = false;
        return true;
    }

    if (exigirSiguientePasoLibre && nuevaRuta.size() > 1 &&
        !huellaLibreParaRobot(r.id, nuevaRuta[1], tamHuella)) {
        r.bloqueadoSinRuta = false;
        return false;
    }

    r.rutaNodos = std::move(nuevaRuta);
    r.indicePasoRuta = 0;
    r.progresoSegmento = 0.0f;
    r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
    r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
    r.ticksEsperando = 0;
    r.bloqueadoSinRuta = false;
    return true;
}

bool WESController::iniciarManiobraCederPaso(
    RobotAMR& cedente,
    const RobotAMR& solicitante,
    bool ignorarCorredorMeta,
    const RobotAMR* solicitanteRaiz) {
    if (cedente.id == solicitante.id ||
        cedente.estado == EstadoAMR::RECARGANDO ||
        cedente.progresoSegmento > 0.0f) {
        return false;
    }
    if (solicitanteRaiz && cedente.id == solicitanteRaiz->id) {
        return false;
    }
    if (!ignorarCorredorMeta && cedente.cediendoPaso) {
        return false;
    }

    const int sCed = cedente.getTamanoHuella();
    const int sSol = solicitante.getTamanoHuella();
    if (!mapaGrafo.esHuellaTransitableNodo(cedente.nodoActual, sCed)) {
        return false;
    }

    bool enCorredorSol[GrafoAlmacen::TOTAL_NODOS]{};
    auto marcarHuella = [&](int anchor, int s, bool mask[GrafoAlmacen::TOTAL_NODOS]) {
        if (!mapaGrafo.esNodoValido(anchor)) return;
        const int f0 = GrafoAlmacen::filaDeNodo(anchor);
        const int c0 = GrafoAlmacen::colDeNodo(anchor);
        for (int df = 0; df < s; ++df) {
            for (int dc = 0; dc < s; ++dc) {
                if (mapaGrafo.esCeldaValida(f0 + df, c0 + dc)) {
                    mask[GrafoAlmacen::nodoId(f0 + df, c0 + dc)] = true;
                }
            }
        }
    };

    for (size_t i = solicitante.indicePasoRuta; i < solicitante.rutaNodos.size(); ++i) {
        marcarHuella(solicitante.rutaNodos[i], sSol, enCorredorSol);
    }
    if (solicitante.rutaNodos.empty()) {
        marcarHuella(solicitante.nodoActual, sSol, enCorredorSol);
    }

    const int nodoNextSol = (solicitante.indicePasoRuta + 1 < solicitante.rutaNodos.size())
        ? solicitante.rutaNodos[solicitante.indicePasoRuta + 1]
        : solicitante.nodoActual;
    bool enNextSol[GrafoAlmacen::TOTAL_NODOS]{};
    marcarHuella(nodoNextSol, sSol, enNextSol);

    if (solicitanteRaiz) {
        const int sRaiz = solicitanteRaiz->getTamanoHuella();
        for (size_t i = solicitanteRaiz->indicePasoRuta; i < solicitanteRaiz->rutaNodos.size(); ++i) {
            marcarHuella(solicitanteRaiz->rutaNodos[i], sRaiz, enCorredorSol);
        }
        if (solicitanteRaiz->rutaNodos.empty()) {
            marcarHuella(solicitanteRaiz->nodoActual, sRaiz, enCorredorSol);
        }
        const int nodoNextRaiz = (solicitanteRaiz->indicePasoRuta + 1 < solicitanteRaiz->rutaNodos.size())
            ? solicitanteRaiz->rutaNodos[solicitanteRaiz->indicePasoRuta + 1]
            : solicitanteRaiz->nodoActual;
        marcarHuella(nodoNextRaiz, sRaiz, enNextSol);
    }

    bool ocupadoOtros[GrafoAlmacen::TOTAL_NODOS]{};
    for (int cell : obtenerNodosOcupadosPorOtros(cedente.id)) {
        if (mapaGrafo.esNodoValido(cell)) {
            ocupadoOtros[cell] = true;
        }
    }

    auto footprintIntersects = [&](int anchor, const bool mask[GrafoAlmacen::TOTAL_NODOS]) -> bool {
        const int f0 = GrafoAlmacen::filaDeNodo(anchor);
        const int c0 = GrafoAlmacen::colDeNodo(anchor);
        for (int df = 0; df < sCed; ++df) {
            for (int dc = 0; dc < sCed; ++dc) {
                if (!mapaGrafo.esCeldaValida(f0 + df, c0 + dc)) return true;
                if (mask[GrafoAlmacen::nodoId(f0 + df, c0 + dc)]) return true;
            }
        }
        return false;
    };

    const int fNext = GrafoAlmacen::filaDeNodo(nodoNextSol);
    const int cNext = GrafoAlmacen::colDeNodo(nodoNextSol);
    auto minDistNextSol = [&](int anchor) -> int {
        const int f0 = GrafoAlmacen::filaDeNodo(anchor);
        const int c0 = GrafoAlmacen::colDeNodo(anchor);
        int best = 9999;
        for (int df1 = 0; df1 < sCed; ++df1) {
            for (int dc1 = 0; dc1 < sCed; ++dc1) {
                for (int df2 = 0; df2 < sSol; ++df2) {
                    for (int dc2 = 0; dc2 < sSol; ++dc2) {
                        const int d = std::abs((f0 + df1) - (fNext + df2)) +
                                      std::abs((c0 + dc1) - (cNext + dc2));
                        if (d < best) best = d;
                    }
                }
            }
        }
        return best;
    };

    const auto& ady = mapaGrafo.getAdyacencia();
    auto gradoLibertad = [&](int anchor) -> int {
        int cnt = 0;
        for (const auto& ar : ady[static_cast<size_t>(anchor)]) {
            if (mapaGrafo.esHuellaTransitableNodo(ar.destino, sCed)) {
                cnt++;
            }
        }
        return cnt;
    };

    std::vector<int> dist(GrafoAlmacen::TOTAL_NODOS, -1);
    std::vector<int> padre(GrafoAlmacen::TOTAL_NODOS, -1);
    std::queue<int> q;
    dist[static_cast<size_t>(cedente.nodoActual)] = 0;
    q.push(cedente.nodoActual);

    while (!q.empty()) {
        const int u = q.front();
        q.pop();
        for (const auto& ar : ady[static_cast<size_t>(u)]) {
            const int v = ar.destino;
            if (dist[static_cast<size_t>(v)] != -1) continue;
            if (!mapaGrafo.esHuellaTransitableNodo(v, sCed)) continue;
            if (footprintIntersects(v, ocupadoOtros)) continue;
            dist[static_cast<size_t>(v)] = dist[static_cast<size_t>(u)] + 1;
            padre[static_cast<size_t>(v)] = u;
            q.push(v);
        }
    }

    int mejorAnchor = -1;
    if (!ignorarCorredorMeta) {
        int bestTier1Dist = 1e9;
        int bestTier1Deg = -1;
        int bestTier2Dist = 1e9;
        int bestTier2Sep = -1;
        int tier1Anchor = -1;
        int tier2Anchor = -1;

        for (int v = 0; v < GrafoAlmacen::TOTAL_NODOS; ++v) {
            const int d = dist[static_cast<size_t>(v)];
            if (d <= 0) continue;
            if (footprintIntersects(v, enCorredorSol)) continue;
            if (footprintIntersects(v, enNextSol)) continue;

            const int sep = minDistNextSol(v);
            const int deg = gradoLibertad(v);
            if (sep >= 2) {
                if (d < bestTier1Dist || (d == bestTier1Dist && deg > bestTier1Deg)) {
                    bestTier1Dist = d;
                    bestTier1Deg = deg;
                    tier1Anchor = v;
                }
            } else {
                if (d < bestTier2Dist || (d == bestTier2Dist && sep > bestTier2Sep)) {
                    bestTier2Dist = d;
                    bestTier2Sep = sep;
                    tier2Anchor = v;
                }
            }
        }
        mejorAnchor = (tier1Anchor != -1) ? tier1Anchor : tier2Anchor;
    } else {
        int juncAnchor = -1;
        int bestJuncDist = 1e9;
        bool bestJuncFuera = false;
        int sep2Anchor = -1;
        int bestSep2Dist = 1e9;
        int bestSep2Deg = -1;
        int anyAnchor = -1;
        int bestAnySep = -1;
        int bestAnyDist = 1e9;

        for (int v = 0; v < GrafoAlmacen::TOTAL_NODOS; ++v) {
            const int d = dist[static_cast<size_t>(v)];
            if (d <= 0) continue;
            if (footprintIntersects(v, enNextSol)) continue;

            const int sep = minDistNextSol(v);
            const int deg = gradoLibertad(v);
            const bool fuera = !footprintIntersects(v, enCorredorSol);

            if (sep >= 2 && deg >= 3) {
                if ((fuera && !bestJuncFuera && d <= bestJuncDist + 4) ||
                    (fuera == bestJuncFuera && d < bestJuncDist)) {
                    bestJuncDist = d;
                    bestJuncFuera = fuera;
                    juncAnchor = v;
                }
            }
            if (sep >= 2) {
                if (d < bestSep2Dist || (d == bestSep2Dist && deg > bestSep2Deg)) {
                    bestSep2Dist = d;
                    bestSep2Deg = deg;
                    sep2Anchor = v;
                }
            }
            if (sep > bestAnySep || (sep == bestAnySep && d < bestAnyDist)) {
                bestAnySep = sep;
                bestAnyDist = d;
                anyAnchor = v;
            }
        }
        if (juncAnchor != -1) mejorAnchor = juncAnchor;
        else if (sep2Anchor != -1) mejorAnchor = sep2Anchor;
        else mejorAnchor = anyAnchor;
    }

    if (mejorAnchor == -1) {
        return false;
    }

    std::vector<int> rutaSidestep;
    for (int curr = mejorAnchor; curr != -1; curr = padre[static_cast<size_t>(curr)]) {
        rutaSidestep.push_back(curr);
    }
    std::reverse(rutaSidestep.begin(), rutaSidestep.end());
    if (rutaSidestep.size() <= 1) {
        return false;
    }

    cedente.cediendoPaso = true;
    cedente.ticksCediendo = std::max(10, static_cast<int>(rutaSidestep.size()) * 2 + 4);
    cedente.rutaNodos = std::move(rutaSidestep);
    cedente.indicePasoRuta = 0;
    cedente.progresoSegmento = 0.0f;
    cedente.posX = static_cast<float>(GrafoAlmacen::colDeNodo(cedente.nodoActual));
    cedente.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(cedente.nodoActual));
    cedente.ticksEsperando = 0;
    cedente.bloqueadoSinRuta = false;
    return true;
}

bool WESController::cederEnCascada(RobotAMR& bloqueado, const RobotAMR& solicitante, int maxProfundidad) {
    if (flotaAMR.empty() || maxProfundidad < 1) {
        return false;
    }

    size_t idxBloqueado = flotaAMR.size();
    for (size_t i = 0; i < flotaAMR.size(); ++i) {
        if (flotaAMR[i].id == bloqueado.id) {
            idxBloqueado = i;
            break;
        }
    }
    if (idxBloqueado >= flotaAMR.size()) {
        return false;
    }

    struct NodoCascada {
        size_t idxRobot;
        int profundidad;
    };

    std::vector<bool> visitado(flotaAMR.size(), false);
    std::queue<NodoCascada> q;
    visitado[idxBloqueado] = true;
    q.push({idxBloqueado, 0});

    struct CandidatoCascada {
        size_t idxCedente;
        size_t idxRequester;
    };
    std::vector<CandidatoCascada> candidatos;

    const auto& ady = mapaGrafo.getAdyacencia();

    while (!q.empty()) {
        const NodoCascada curItem = q.front();
        q.pop();
        if (curItem.profundidad >= maxProfundidad) {
            continue;
        }

        const RobotAMR& cur = flotaAMR[curItem.idxRobot];
        const int sCur = cur.getTamanoHuella();
        if (!mapaGrafo.esNodoValido(cur.nodoActual)) {
            continue;
        }

        std::vector<int> celdasVecindad;
        for (const auto& ar : ady[static_cast<size_t>(cur.nodoActual)]) {
            if (!mapaGrafo.esHuellaTransitableNodo(ar.destino, sCur)) {
                continue;
            }
            const int f0 = GrafoAlmacen::filaDeNodo(ar.destino);
            const int c0 = GrafoAlmacen::colDeNodo(ar.destino);
            for (int df = 0; df < sCur; ++df) {
                for (int dc = 0; dc < sCur; ++dc) {
                    celdasVecindad.push_back(GrafoAlmacen::nodoId(f0 + df, c0 + dc));
                }
            }
        }

        for (size_t i = 0; i < flotaAMR.size(); ++i) {
            if (visitado[i]) continue;
            const RobotAMR& otro = flotaAMR[i];
            if (otro.id == solicitante.id || otro.id == cur.id) continue;

            const std::vector<int> celdasOtro = obtenerCeldasHuellaRobot(otro);
            bool adyacente = false;
            for (int cell : celdasOtro) {
                if (std::find(celdasVecindad.begin(), celdasVecindad.end(), cell) != celdasVecindad.end()) {
                    adyacente = true;
                    break;
                }
            }
            if (!adyacente) continue;

            visitado[i] = true;
            if (otro.estado != EstadoAMR::RECARGANDO &&
                otro.progresoSegmento == 0.0f &&
                !otro.cediendoPaso &&
                (otro.estado == EstadoAMR::IDLE || tieneMayorPrioridad(solicitante, otro))) {
                candidatos.push_back({i, curItem.idxRobot});
            }
            q.push({i, curItem.profundidad + 1});
        }
    }

    for (const auto& cand : candidatos) {
        if (iniciarManiobraCederPaso(flotaAMR[cand.idxCedente], flotaAMR[cand.idxRequester], false, &solicitante)) {
            return true;
        }
    }
    for (const auto& cand : candidatos) {
        if (iniciarManiobraCederPaso(flotaAMR[cand.idxCedente], flotaAMR[cand.idxRequester], true, &solicitante)) {
            return true;
        }
    }
    return false;
}

bool WESController::despejarPuntoCriticoSiIDLE(RobotAMR& r) {
    if (r.estado != EstadoAMR::IDLE || r.cediendoPaso || r.progresoSegmento > 0.0f || r.alertaBateriaBaja) {
        return false;
    }
    const int s = r.getTamanoHuella();
    if (!mapaGrafo.esHuellaTransitableNodo(r.nodoActual, s)) {
        return false;
    }

    const int criticos[9] = {
        mapaGrafo.getNodoAccesoMuelle(1),
        mapaGrafo.getNodoAccesoMuelle(2),
        mapaGrafo.getNodoAccesoMuelle(3),
        mapaGrafo.getNodoAccesoCinta(1),
        mapaGrafo.getNodoAccesoCinta(2),
        mapaGrafo.getNodoAccesoCinta(3),
        mapaGrafo.getNodoAccesoCarril(1),
        mapaGrafo.getNodoAccesoCarril(2),
        mapaGrafo.getNodoAccesoCarril(3)
    };

    auto minDistCrit = [&](int anchor, int count) -> int {
        const int f0 = GrafoAlmacen::filaDeNodo(anchor);
        const int c0 = GrafoAlmacen::colDeNodo(anchor);
        int best = 9999;
        for (int k = 0; k < count; ++k) {
            if (!mapaGrafo.esNodoValido(criticos[k])) continue;
            const int fk = GrafoAlmacen::filaDeNodo(criticos[k]);
            const int ck = GrafoAlmacen::colDeNodo(criticos[k]);
            for (int df = 0; df < s; ++df) {
                for (int dc = 0; dc < s; ++dc) {
                    const int d = std::abs((f0 + df) - fk) + std::abs((c0 + dc) - ck);
                    if (d < best) best = d;
                }
            }
        }
        return best;
    };

    const int distCritActual = minDistCrit(r.nodoActual, 9);
    const int distMuelleActual = minDistCrit(r.nodoActual, 3);
    if (distCritActual > 0 && distMuelleActual > 1) {
        return false;
    }

    bool ocupadoOtros[GrafoAlmacen::TOTAL_NODOS]{};
    for (int cell : obtenerNodosOcupadosPorOtros(r.id)) {
        if (mapaGrafo.esNodoValido(cell)) {
            ocupadoOtros[cell] = true;
        }
    }

    auto footprintOcupada = [&](int anchor) -> bool {
        const int f0 = GrafoAlmacen::filaDeNodo(anchor);
        const int c0 = GrafoAlmacen::colDeNodo(anchor);
        for (int df = 0; df < s; ++df) {
            for (int dc = 0; dc < s; ++dc) {
                if (!mapaGrafo.esCeldaValida(f0 + df, c0 + dc)) return true;
                if (ocupadoOtros[GrafoAlmacen::nodoId(f0 + df, c0 + dc)]) return true;
            }
        }
        return false;
    };

    const auto& ady = mapaGrafo.getAdyacencia();
    auto gradoLibertad = [&](int anchor) -> int {
        int cnt = 0;
        for (const auto& ar : ady[static_cast<size_t>(anchor)]) {
            if (mapaGrafo.esHuellaTransitableNodo(ar.destino, s)) {
                cnt++;
            }
        }
        return cnt;
    };

    std::vector<int> dist(GrafoAlmacen::TOTAL_NODOS, -1);
    std::vector<int> padre(GrafoAlmacen::TOTAL_NODOS, -1);
    std::queue<int> q;
    dist[static_cast<size_t>(r.nodoActual)] = 0;
    q.push(r.nodoActual);

    while (!q.empty()) {
        const int u = q.front();
        q.pop();
        for (const auto& ar : ady[static_cast<size_t>(u)]) {
            const int v = ar.destino;
            if (dist[static_cast<size_t>(v)] != -1) continue;
            if (!mapaGrafo.esHuellaTransitableNodo(v, s)) continue;
            if (footprintOcupada(v)) continue;
            dist[static_cast<size_t>(v)] = dist[static_cast<size_t>(u)] + 1;
            padre[static_cast<size_t>(v)] = u;
            q.push(v);
        }
    }

    int juncAnchor = -1;
    int bestJuncDist = 1e9;
    int clearAnchor = -1;
    int bestClearDist = 1e9;
    int fallbackAnchor = -1;
    int bestFallbackCrit = distCritActual;
    int bestFallbackDist = 1e9;

    for (int v = 0; v < GrafoAlmacen::TOTAL_NODOS; ++v) {
        const int d = dist[static_cast<size_t>(v)];
        if (d <= 0) continue;
        const int dc = minDistCrit(v, 9);
        const int dm = minDistCrit(v, 3);
        const int deg = gradoLibertad(v);

        if (dc >= 3 && dm >= 3) {
            if (deg >= 3 && d < bestJuncDist) {
                bestJuncDist = d;
                juncAnchor = v;
            }
            if (d < bestClearDist) {
                bestClearDist = d;
                clearAnchor = v;
            }
        }
        if (dc > bestFallbackCrit || (dc == bestFallbackCrit && dc > distCritActual && d < bestFallbackDist)) {
            bestFallbackCrit = dc;
            bestFallbackDist = d;
            fallbackAnchor = v;
        }
    }

    int elegido = -1;
    if (juncAnchor != -1 && (clearAnchor == -1 || bestJuncDist <= bestClearDist + 4)) {
        elegido = juncAnchor;
    } else if (clearAnchor != -1) {
        elegido = clearAnchor;
    } else {
        elegido = fallbackAnchor;
    }

    if (elegido == -1) {
        return false;
    }

    std::vector<int> ruta;
    for (int curr = elegido; curr != -1; curr = padre[static_cast<size_t>(curr)]) {
        ruta.push_back(curr);
    }
    std::reverse(ruta.begin(), ruta.end());
    if (ruta.size() <= 1) {
        return false;
    }

    r.cediendoPaso = true;
    r.ticksCediendo = std::max(10, static_cast<int>(ruta.size()) * 2 + 4);
    r.rutaNodos = std::move(ruta);
    r.indicePasoRuta = 0;
    r.progresoSegmento = 0.0f;
    r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
    r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
    r.ticksEsperando = 0;
    r.bloqueadoSinRuta = false;
    return true;
}

void WESController::resolverBloqueoRobot(RobotAMR& r) {
    if (r.ticksEsperando < 2 || r.indicePasoRuta + 1 >= r.rutaNodos.size()) {
        return;
    }

    const int tamHuella = r.getTamanoHuella();
    const int nodoB = r.rutaNodos[r.indicePasoRuta + 1];
    const int fB = GrafoAlmacen::filaDeNodo(nodoB);
    const int cB = GrafoAlmacen::colDeNodo(nodoB);

    std::vector<size_t> bloqueadores;
    for (size_t i = 0; i < flotaAMR.size(); ++i) {
        const RobotAMR& otro = flotaAMR[i];
        if (otro.id == r.id) continue;
        const std::vector<int> celdasOtro = obtenerCeldasHuellaRobot(otro);
        bool intersecta = false;
        for (int df = 0; df < tamHuella && !intersecta; ++df) {
            for (int dc = 0; dc < tamHuella && !intersecta; ++dc) {
                if (!mapaGrafo.esCeldaValida(fB + df, cB + dc)) continue;
                const int cell = GrafoAlmacen::nodoId(fB + df, cB + dc);
                if (std::find(celdasOtro.begin(), celdasOtro.end(), cell) != celdasOtro.end()) {
                    intersecta = true;
                }
            }
        }
        if (intersecta) {
            bloqueadores.push_back(i);
        }
    }

    if (bloqueadores.empty()) {
        return;
    }

    // Stage 1 (ticksEsperando >= 2): Re-evaluacion / replan suave con bloqueo temporal de robots
    // Romper simetria: si r tiene mayor prioridad que un bloqueador movil, esperar a que el de menor
    // prioridad ceda/desvie primero (ticksEsperando < 6) antes de desviar a r.
    bool hayBloqueadorMenorMovil = false;
    for (size_t idx : bloqueadores) {
        const RobotAMR& b = flotaAMR[idx];
        if (b.estado != EstadoAMR::RECARGANDO &&
            (b.estado == EstadoAMR::IDLE || tieneMayorPrioridad(r, b))) {
            hayBloqueadorMenorMovil = true;
            break;
        }
    }

    if (!r.cediendoPaso &&
        (r.ticksEsperando == 2 || (r.ticksEsperando >= 6 && r.ticksEsperando % 4 == 2))) {
        bool bloqueadoPorRecargando = false;
        for (size_t idx : bloqueadores) {
            if (flotaAMR[idx].estado == EstadoAMR::RECARGANDO) {
                bloqueadoPorRecargando = true;
                break;
            }
        }

        if (r.estado == EstadoAMR::YENDO_A_RECARGA && bloqueadoPorRecargando) {
            const int estAnterior = r.estacionCargaObjetivo;
            if (iniciarRutaRecarga(r, false) && r.estacionCargaObjetivo != estAnterior &&
                r.rutaNodos.size() > 1 && huellaLibreParaRobot(r.id, r.rutaNodos[1], tamHuella)) {
                r.ticksEsperando = 0;
                return;
            }
        }

        if (bloqueadoPorRecargando || !hayBloqueadorMenorMovil || r.ticksEsperando >= 6) {
            std::vector<int> nodosBloqueadosTemp;
            for (size_t idx : bloqueadores) {
                const std::vector<int> celdasBl = obtenerCeldasHuellaRobot(flotaAMR[idx]);
                nodosBloqueadosTemp.insert(nodosBloqueadosTemp.end(), celdasBl.begin(), celdasBl.end());
            }

            const int nodoDestino = obtenerNodoDestinoObjetivo(r);
            if (nodoDestino != -1) {
                const std::vector<int> nodosOcupados = obtenerNodosOcupadosPorOtros(r.id, true);
                std::vector<int> rutaDesvio = mapaGrafo.calcularRutaOptima(
                    r.nodoActual, nodoDestino, nodosOcupados, true, tamHuella, nodosBloqueadosTemp);

                if (!rutaDesvio.empty() &&
                    (rutaDesvio.size() <= 1 || huellaLibreParaRobot(r.id, rutaDesvio[1], tamHuella))) {
                    std::vector<int> restoActual(
                        r.rutaNodos.begin() + static_cast<ptrdiff_t>(r.indicePasoRuta),
                        r.rutaNodos.end());
                    const float distRestante = mapaGrafo.calcularLongitudRutaMetros(restoActual);
                    const float distDesvio = mapaGrafo.calcularLongitudRutaMetros(rutaDesvio);
                    const bool esDesvioLocal = (distDesvio <= distRestante * 1.40f + 6.0f);

                    if (bloqueadoPorRecargando || esDesvioLocal || r.ticksEsperando >= 10) {
                        r.rutaNodos = std::move(rutaDesvio);
                        r.indicePasoRuta = 0;
                        r.progresoSegmento = 0.0f;
                        r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
                        r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
                        r.ticksEsperando = 0;
                        r.bloqueadoSinRuta = false;
                        return;
                    }
                }
            }
        }
    }

    // Stage 2 (ticksEsperando >= 4): Ceder paso por prioridad determinista
    if (r.ticksEsperando >= 4) {
        size_t mejorMenorIdx = flotaAMR.size();
        for (size_t idx : bloqueadores) {
            const RobotAMR& b = flotaAMR[idx];
            if (b.estado == EstadoAMR::RECARGANDO || b.progresoSegmento > 0.0f || b.cediendoPaso) {
                continue;
            }
            if (b.estado == EstadoAMR::IDLE || tieneMayorPrioridad(r, b)) {
                if (mejorMenorIdx == flotaAMR.size() ||
                    tieneMayorPrioridad(flotaAMR[mejorMenorIdx], b)) {
                    mejorMenorIdx = idx;
                }
            }
        }
        if (mejorMenorIdx < flotaAMR.size()) {
            if (iniciarManiobraCederPaso(flotaAMR[mejorMenorIdx], r, false)) {
                return;
            }
            if (cederEnCascada(flotaAMR[mejorMenorIdx], r, 3)) {
                return;
            }
        }

        if (r.progresoSegmento == 0.0f && !r.cediendoPaso) {
            for (size_t idx : bloqueadores) {
                const RobotAMR& b = flotaAMR[idx];
                if (tieneMayorPrioridad(b, r) && b.ticksEsperando >= 2) {
                    if (iniciarManiobraCederPaso(r, b, false)) {
                        return;
                    }
                }
            }
        }
    }

    // Stage 4 (ticksEsperando >= 10): Fallback para nudos multi-robot y pasillos cerrados
    if (r.ticksEsperando >= 10) {
        for (size_t idx : bloqueadores) {
            RobotAMR& b = flotaAMR[idx];
            if (b.estado == EstadoAMR::RECARGANDO || b.progresoSegmento > 0.0f) {
                continue;
            }
            if ((b.estado == EstadoAMR::IDLE || tieneMayorPrioridad(r, b)) && !b.cediendoPaso) {
                if (iniciarManiobraCederPaso(b, r, true) || cederEnCascada(b, r, 3)) {
                    return;
                }
            }
        }

        // Si algun bloqueador esta atascado por otros robots externos (incluso si ya intenta ceder),
        // despejar en cascada desde afuera hacia adentro antes de hacer retroceder a r.
        for (size_t idx : bloqueadores) {
            if (cederEnCascada(flotaAMR[idx], r, 3)) {
                return;
            }
        }

        // Si el bloqueador no tiene salida fuera del corredor de r (o ambos estan atrapados),
        // permitir que r mismo ceda hacia una interseccion abierta para destrabar el pasillo.
        if (r.progresoSegmento == 0.0f) {
            for (size_t idx : bloqueadores) {
                const RobotAMR& b = flotaAMR[idx];
                if (iniciarManiobraCederPaso(r, b, true) || iniciarManiobraCederPaso(r, b, false)) {
                    return;
                }
            }
        }
    }
}

bool WESController::iniciarRetornoAEstacion(RobotAMR& r) {
    const std::vector<int> estaciones = mapaGrafo.getNodosEstacionesCarga();
    if (estaciones.empty()) {
        return false;
    }

    int catIdx = 0;
    if (r.categoriaAsignada == "Pesado") catIdx = 1;
    else if (r.categoriaAsignada == "Irregular") catIdx = 2;
    else if (r.categoriaAsignada == "Experto" || r.perfil == PerfilAMR::EXPERTO) catIdx = 3;

    const int s0 = std::min(catIdx * 2, static_cast<int>(estaciones.size()) - 1);
    const int s1 = std::min(s0 + 1, static_cast<int>(estaciones.size()) - 1);
    const int tamHuella = r.getTamanoHuella();

    // Si tiene bateria < 100% y alguna de sus 2 estaciones esta libre, ir directo a cargar
    if (r.bateria < 100.0 - 1e-5) {
        for (int s : {s0, s1}) {
            bool ocup = false;
            for (const auto& otro : flotaAMR) {
                if (otro.id == r.id) continue;
                if (GrafoAlmacen::huellaCubreNodo(otro.nodoActual, otro.getTamanoHuella(), estaciones[static_cast<size_t>(s)]) ||
                    ((otro.estado == EstadoAMR::YENDO_A_RECARGA || otro.estado == EstadoAMR::RECARGANDO) &&
                     otro.estacionCargaObjetivo == s)) {
                    ocup = true;
                    break;
                }
            }
            if (!ocup) {
                std::vector<int> rutaC = mapaGrafo.calcularRutaOptima(
                    r.nodoActual, estaciones[static_cast<size_t>(s)],
                    obtenerNodosOcupadosPorOtros(r.id, true), true, tamHuella);
                if (!rutaC.empty()) {
                    r.estado = EstadoAMR::VOLVIENDO_A_ESTACION;
                    r.estacionCargaObjetivo = s;
                    r.nodoDestinoRack = -1;
                    r.rutaNodos = std::move(rutaC);
                    r.indicePasoRuta = 0;
                    r.progresoSegmento = 0.0f;
                    r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
                    r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
                    r.progresoTarea = 0.0;
                    r.ticksEsperando = 0;
                    r.ticksCediendo = 0;
                    r.cediendoPaso = false;
                    r.bloqueadoSinRuta = false;
                    return true;
                }
            }
        }
    }

    // Estacionamiento tipo rompecabezas/tetris fuera de las estaciones de carga:
    // Prioridad 1: a nivel de pared (f=21 para 2x2; f=22 luego f=21 para 1x1) entre estaciones
    // Prioridad 2: a la altura del que esta cargando (f=19 para 2x2; f=20 para 1x1)
    const int colCentro = (GrafoAlmacen::colDeNodo(estaciones[static_cast<size_t>(s0)]) +
                           GrafoAlmacen::colDeNodo(estaciones[static_cast<size_t>(s1)])) / 2;

    auto esSobreEstacion = [&](int cand) -> bool {
        for (int est : estaciones) {
            if (GrafoAlmacen::huellaCubreNodo(cand, tamHuella, est)) return true;
        }
        return false;
    };

    auto reservadoPorOtro = [&](int cand) -> bool {
        for (const auto& otro : flotaAMR) {
            if (otro.id != r.id && otro.estado == EstadoAMR::VOLVIENDO_A_ESTACION &&
                otro.nodoDestinoRack == cand) {
                return true;
            }
        }
        return false;
    };

    std::vector<int> candidatos;
    if (tamHuella == 2) {
        std::vector<int> colsPared = {0, 4, 8, 12, 16, 20, 24, 28, 32, 34, 36, 38};
        std::sort(colsPared.begin(), colsPared.end(), [&](int a, int b) {
            return std::abs(a - colCentro) < std::abs(b - colCentro);
        });
        for (int c : colsPared) candidatos.push_back(GrafoAlmacen::nodoId(21, c));

        std::vector<int> colsAlto;
        for (int c = 0; c <= GrafoAlmacen::COLUMNAS - 2; c += 2) colsAlto.push_back(c);
        std::sort(colsAlto.begin(), colsAlto.end(), [&](int a, int b) {
            return std::abs(a - colCentro) < std::abs(b - colCentro);
        });
        for (int c : colsAlto) candidatos.push_back(GrafoAlmacen::nodoId(19, c));
    } else {
        std::vector<int> colsPared;
        for (int c = 0; c < GrafoAlmacen::COLUMNAS; ++c) colsPared.push_back(c);
        std::sort(colsPared.begin(), colsPared.end(), [&](int a, int b) {
            return std::abs(a - colCentro) < std::abs(b - colCentro);
        });
        for (int fP : {22, 21, 20}) {
            for (int c : colsPared) candidatos.push_back(GrafoAlmacen::nodoId(fP, c));
        }
    }

    const std::vector<int> nodosOcupados = obtenerNodosOcupadosPorOtros(r.id, true);
    for (int cand : candidatos) {
        if (!mapaGrafo.esNodoValido(cand) || esSobreEstacion(cand)) continue;
        if (cand == r.nodoActual) {
            r.estado = EstadoAMR::IDLE;
            r.estacionCargaObjetivo = -1;
            r.nodoDestinoRack = -1;
            r.rutaNodos.clear();
            r.bloqueadoSinRuta = false;
            return true;
        }
        if (!huellaLibreParaRobot(r.id, cand, tamHuella) || reservadoPorOtro(cand)) continue;

        std::vector<int> rutaEspera = mapaGrafo.calcularRutaOptima(
            r.nodoActual, cand, nodosOcupados, true, tamHuella, {}, true);
        if (!rutaEspera.empty()) {
            r.estado = EstadoAMR::VOLVIENDO_A_ESTACION;
            r.estacionCargaObjetivo = -1;
            r.nodoDestinoRack = cand;
            r.rutaNodos = std::move(rutaEspera);
            r.indicePasoRuta = 0;
            r.progresoSegmento = 0.0f;
            r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
            r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
            r.progresoTarea = 0.0;
            r.ticksEsperando = 0;
            r.ticksCediendo = 0;
            r.cediendoPaso = false;
            r.bloqueadoSinRuta = false;
            return true;
        }
    }

    return false;
}

bool WESController::iniciarRutaRecarga(RobotAMR& r, bool emitirAlertaSiBloqueado) {
    const std::vector<int> estaciones = mapaGrafo.getNodosEstacionesCarga();
    if (estaciones.empty()) {
        return false;
    }

    std::vector<bool> estacionOcupada(estaciones.size(), false);
    for (const auto& otro : flotaAMR) {
        if (otro.id == r.id) {
            continue;
        }
        for (size_t s = 0; s < estaciones.size(); ++s) {
            const bool enEstacion = GrafoAlmacen::huellaCubreNodo(
                otro.nodoActual, otro.getTamanoHuella(), estaciones[s]);
            const bool asignadaOtro =
                (otro.estado == EstadoAMR::YENDO_A_RECARGA || otro.estado == EstadoAMR::RECARGANDO) &&
                (otro.estacionCargaObjetivo == static_cast<int>(s));
            if (enEstacion || asignadaOtro) {
                estacionOcupada[s] = true;
            }
        }
    }

    const int tamHuella = r.getTamanoHuella();
    const bool enSegmento = (r.progresoSegmento > 0.0f) && (r.indicePasoRuta + 1 < r.rutaNodos.size());
    const int nodoA = r.nodoActual;
    const int nodoInicio = enSegmento ? r.rutaNodos[r.indicePasoRuta + 1] : r.nodoActual;
    const std::vector<int> nodosOcupados = obtenerNodosOcupadosPorOtros(r.id, true);

    int catIdx = 0;
    if (r.categoriaAsignada == "Pesado") catIdx = 1;
    else if (r.categoriaAsignada == "Irregular") catIdx = 2;
    else if (r.categoriaAsignada == "Experto" || r.perfil == PerfilAMR::EXPERTO) catIdx = 3;
    const int sPref0 = catIdx * 2;
    const int sPref1 = sPref0 + 1;

    int mejorLibreIdx = -1;
    float mejorLibreMetros = 1e9f;
    std::vector<int> mejorLibreRuta;

    int mejorFallbackIdx = -1;
    float mejorFallbackMetros = 1e9f;
    std::vector<int> mejorFallbackRuta;

    for (size_t s = 0; s < estaciones.size(); ++s) {
        std::vector<int> ruta = mapaGrafo.calcularRutaOptima(
            nodoInicio, estaciones[s], nodosOcupados, true, tamHuella);
        if (ruta.empty()) {
            continue;
        }
        const float dist = mapaGrafo.calcularLongitudRutaMetros(ruta);
        const int si = static_cast<int>(s);
        if (!estacionOcupada[s]) {
            const bool esPropia = (si == sPref0 || si == sPref1);
            const bool mejorEsPropia = (mejorLibreIdx == sPref0 || mejorLibreIdx == sPref1);
            if (mejorLibreIdx == -1 ||
                (esPropia && !mejorEsPropia) ||
                (esPropia == mejorEsPropia && dist < mejorLibreMetros)) {
                mejorLibreIdx = si;
                mejorLibreMetros = dist;
                mejorLibreRuta = std::move(ruta);
            }
        } else {
            if (mejorFallbackIdx == -1 || dist < mejorFallbackMetros) {
                mejorFallbackIdx = si;
                mejorFallbackMetros = dist;
                mejorFallbackRuta = std::move(ruta);
            }
        }
    }

    int elegidoIdx = mejorLibreIdx;
    std::vector<int> rutaElegida = std::move(mejorLibreRuta);
    if (elegidoIdx == -1) {
        elegidoIdx = mejorFallbackIdx;
        rutaElegida = std::move(mejorFallbackRuta);
    }

    r.estado = EstadoAMR::YENDO_A_RECARGA;
    r.cediendoPaso = false;
    r.ticksCediendo = 0;
    r.ticksEsperando = 0;
    r.progresoTarea = 0.0;

    if (elegidoIdx == -1 || rutaElegida.empty()) {
        if (enSegmento) {
            r.rutaNodos = {nodoA, nodoInicio};
            r.indicePasoRuta = 0;
        } else {
            r.rutaNodos.clear();
            r.indicePasoRuta = 0;
            r.progresoSegmento = 0.0f;
            r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
            r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
        }
        r.estacionCargaObjetivo = 0;
        r.bloqueadoSinRuta = true;
        if (emitirAlertaSiBloqueado) {
            registrarEvento("ALERT", r.nombre + " sin ruta disponible hacia estacion de recarga.");
        }
        return false;
    }

    r.estacionCargaObjetivo = elegidoIdx;
    if (enSegmento) {
        std::vector<int> rutaCompleta;
        rutaCompleta.reserve(rutaElegida.size() + 1);
        rutaCompleta.push_back(nodoA);
        rutaCompleta.insert(rutaCompleta.end(), rutaElegida.begin(), rutaElegida.end());
        r.rutaNodos = std::move(rutaCompleta);
        r.indicePasoRuta = 0;
    } else {
        r.rutaNodos = std::move(rutaElegida);
        r.indicePasoRuta = 0;
        r.progresoSegmento = 0.0f;
        r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
        r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
    }
    r.bloqueadoSinRuta = false;
    return true;
}

bool WESController::avanzarRobotEnRuta(RobotAMR& r, float pasoSegmento) {
    if (r.rutaNodos.size() <= 1 || r.indicePasoRuta + 1 >= r.rutaNodos.size()) {
        if (!r.rutaNodos.empty()) {
            r.nodoActual = r.rutaNodos.back();
        }
        r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
        r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
        r.progresoSegmento = 0.0f;
        r.ticksEsperando = 0;
        if (!r.cediendoPaso) {
            r.progresoTarea = 1.0;
        }
        return true;
    }

    const int tamHuella = r.getTamanoHuella();
    const int nodoAInit = r.rutaNodos[r.indicePasoRuta];
    const int nodoBInit = r.rutaNodos[r.indicePasoRuta + 1];

    if (r.progresoSegmento == 0.0f) {
        if (!huellaLibreParaRobot(r.id, nodoBInit, tamHuella)) {
            r.nodoActual = nodoAInit;
            r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(nodoAInit));
            r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(nodoAInit));
            r.progresoSegmento = 0.0f;
            r.ticksEsperando++;
            return false;
        }
    }

    r.ticksEsperando = 0;
    r.progresoSegmento += pasoSegmento;

    if (r.progresoSegmento >= 1.0f) {
        const float sobrante = r.progresoSegmento - 1.0f;
        r.indicePasoRuta++;
        r.nodoActual = nodoBInit;

        if (r.indicePasoRuta + 1 >= r.rutaNodos.size()) {
            r.nodoActual = r.rutaNodos.back();
            r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
            r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
            r.progresoSegmento = 0.0f;
            if (!r.cediendoPaso) {
                r.progresoTarea = 1.0;
            }
            return true;
        }

        const int nodoC = r.rutaNodos[r.indicePasoRuta + 1];
        if (sobrante > 0.0f && pasoSegmento <= 1.0f &&
            huellaLibreParaRobot(r.id, nodoC, tamHuella)) {
            r.progresoSegmento = std::min(sobrante, 0.999f);
        } else {
            r.progresoSegmento = 0.0f;
        }
    }

    const int nodoA = r.rutaNodos[r.indicePasoRuta];
    const int nodoB = r.rutaNodos[r.indicePasoRuta + 1];
    const float ax = static_cast<float>(GrafoAlmacen::colDeNodo(nodoA));
    const float ay = static_cast<float>(GrafoAlmacen::filaDeNodo(nodoA));
    const float bx = static_cast<float>(GrafoAlmacen::colDeNodo(nodoB));
    const float by = static_cast<float>(GrafoAlmacen::filaDeNodo(nodoB));

    r.posX = ax + (bx - ax) * r.progresoSegmento;
    r.posY = ay + (by - ay) * r.progresoSegmento;

    if (!r.cediendoPaso) {
        const size_t totalSegmentos = r.rutaNodos.size() - 1;
        const double avance = (static_cast<double>(r.indicePasoRuta) + static_cast<double>(r.progresoSegmento)) /
                              static_cast<double>(totalSegmentos);
        r.progresoTarea = std::clamp(avance, 0.0, 0.999);
    }
    return false;
}

void WESController::recalcularRutasActivasPorBloqueo() {
    const std::vector<int> estaciones = mapaGrafo.getNodosEstacionesCarga();

    for (auto& r : flotaAMR) {
        if (r.estado == EstadoAMR::IDLE) {
            if (r.cediendoPaso) {
                r.cediendoPaso = false;
                r.ticksCediendo = 0;
                r.ticksEsperando = 0;
                if (r.progresoSegmento > 0.0f && r.indicePasoRuta + 1 < r.rutaNodos.size()) {
                    // Terminar el segmento ya reservado para no teletransportar hacia atras
                    r.rutaNodos = {r.rutaNodos[r.indicePasoRuta], r.rutaNodos[r.indicePasoRuta + 1]};
                    r.indicePasoRuta = 0;
                    r.cediendoPaso = true;
                    r.ticksCediendo = 1;
                } else {
                    r.rutaNodos.clear();
                    r.indicePasoRuta = 0;
                    r.progresoSegmento = 0.0f;
                    r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
                    r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
                }
            }
            continue;
        }
        if (r.estado == EstadoAMR::RECARGANDO) {
            r.cediendoPaso = false;
            r.ticksCediendo = 0;
            r.ticksEsperando = 0;
            continue;
        }

        r.cediendoPaso = false;
        r.ticksCediendo = 0;
        r.ticksEsperando = 0;

        const bool estabaBloqueado = r.bloqueadoSinRuta;

        if (r.estado == EstadoAMR::YENDO_A_RECARGA) {
            int nodoObjetivo = -1;
            if (r.estacionCargaObjetivo >= 0 &&
                r.estacionCargaObjetivo < static_cast<int>(estaciones.size())) {
                nodoObjetivo = estaciones[static_cast<size_t>(r.estacionCargaObjetivo)];
            }
            if (nodoObjetivo != -1 && recomputarRutaPrimaria(r, {}, true, false)) {
                continue;
            }
            iniciarRutaRecarga(r, !estabaBloqueado);
            continue;
        }

        if (r.estado == EstadoAMR::VOLVIENDO_A_ESTACION) {
            if (!recomputarRutaPrimaria(r, {}, true, false)) {
                r.estado = EstadoAMR::IDLE;
                r.estacionCargaObjetivo = -1;
                r.rutaNodos.clear();
                r.bloqueadoSinRuta = false;
            }
            continue;
        }
        if (!recomputarRutaPrimaria(r, {}, true, false)) {
            if (!estabaBloqueado) {
                registrarEvento("ALERT", r.nombre + " sin ruta disponible por bloqueo de pasillo.");
            }
        }
    }
}

bool WESController::asignarSiguienteDeMonticulo() {
    std::vector<TareaSalida> pospuestas;
    bool asignado = false;

    while (!monticuloSalida.empty() && !asignado) {
        TareaSalida tarea = monticuloSalida.top();
        monticuloSalida.pop();

        if (pedidosEnCursoAMR.count(tarea.pedido.id) > 0) continue;

        const int nodoDestinoRack = mapaGrafo.getNodoAccesoCarril(tarea.idCarrilRack);
        int mejorIdx = -1;
        std::vector<int> mejorRuta;

        for (size_t i = 0; i < flotaAMR.size(); i++) {
            const RobotAMR& r = flotaAMR[i];
            if ((r.estado == EstadoAMR::IDLE || r.estado == EstadoAMR::VOLVIENDO_A_ESTACION) &&
                !r.cediendoPaso && r.progresoSegmento == 0.0f && !r.alertaBateriaBaja &&
                r.puedeAtender(tarea.pedido.categoria)) {
                std::vector<int> rutaCand = mapaGrafo.calcularRutaOptima(
                    r.nodoActual, nodoDestinoRack, obtenerNodosOcupadosPorOtros(r.id, true), true, r.getTamanoHuella());
                if (rutaCand.empty()) {
                    continue;
                }
                if (mejorIdx == -1 || r.categoriaAsignada == tarea.pedido.categoria) {
                    mejorIdx = static_cast<int>(i);
                    mejorRuta = std::move(rutaCand);
                    if (r.categoriaAsignada == tarea.pedido.categoria) break;
                }
            }
        }

        if (mejorIdx != -1) {
            RobotAMR& bot = flotaAMR[static_cast<size_t>(mejorIdx)];
            pedidosEnCursoAMR.insert(tarea.pedido.id);
            bot.idTareaActiva = tarea.idTarea;
            bot.carrilObjetivo = tarea.idCarrilRack;
            bot.idPedidoObjetivo = tarea.pedido.id;
            bot.idLineaDestino = tarea.idLineaDestino;
            bot.estado = EstadoAMR::RECOGIENDO_RACK;
            bot.progresoTarea = 0.0;
            bot.rutaNodos = std::move(mejorRuta);
            bot.indicePasoRuta = 0;
            bot.progresoSegmento = 0.0f;
            bot.posX = static_cast<float>(GrafoAlmacen::colDeNodo(bot.nodoActual));
            bot.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(bot.nodoActual));
            bot.bloqueadoSinRuta = false;
            bot.estacionCargaObjetivo = -1;
            bot.ticksEsperando = 0;
            bot.ticksCediendo = 0;
            bot.cediendoPaso = false;
            asignado = true;

            registrarEvento("INFO", bot.nombre + " recoge #" + std::to_string(tarea.pedido.id) +
                " (" + tarea.pedido.descripcion + ") -> " + tarea.pedido.zonaDestino);
        } else {
            pospuestas.push_back(tarea);
        }
    }

    for (const auto& t : pospuestas) {
        monticuloSalida.push(t);
    }
    return asignado;
}

void WESController::verificarAlertasBateria() {
    for (auto& r : flotaAMR) {
        if (r.bateria <= r.umbralBateriaCarga && !r.alertaBateriaBaja) {
            r.alertaBateriaBaja = true;
            metricas.alertasBateriaEmitidas++;
            registrarEvento("ALERT", r.nombre + " al " + std::to_string(static_cast<int>(r.bateria)) +
                "% de bateria (umbral " + std::to_string(static_cast<int>(r.umbralBateriaCarga)) + "%).");
        }

        if (r.estado == EstadoAMR::IDLE && r.alertaBateriaBaja && !r.cediendoPaso) {
            if (iniciarRutaRecarga(r)) {
                registrarEvento("WARN", r.nombre + " se dirige a estacion de recarga.");
            }
        }
    }
}

std::string WESController::avanzarUnTickLogico(bool pasoForzado) {
    tickActual++;
    bool ejecutarFlujo = modoAutomatico || pasoForzado;
    int almacenados = 0;
    int asignados = 0;
    int movidosAMR = 0;
    int entregados = 0;

    // Priorizar salidas urgentes antes que el despacho de cintas de entrada
    reconstruirMonticuloSalida();
    verificarAlertasBateria();

    if (pasoForzado) {
        if (asignarSiguienteDeMonticulo()) {
            asignados++;
        }
    } else if (modoAutomatico) {
        while (asignarSiguienteDeMonticulo()) {
            asignados++;
        }
    }

    if (ejecutarFlujo) {
        // Despachar robots disponibles hacia las cintas con mas paquetes en cola para recoger y guardar en estanterias
        if (manager.getCantidadEnRecepcion() > 0 && manager.getEspaciosLibresTotales() > 0) {
            int enCintaPorCarril[4] = {
                0,
                static_cast<int>(manager.getCintaCategoriaVector(1).size()),
                static_cast<int>(manager.getCintaCategoriaVector(2).size()),
                static_cast<int>(manager.getCintaCategoriaVector(3).size())
            };
            for (const auto& bot : flotaAMR) {
                if (bot.estado == EstadoAMR::YENDO_A_CINTA && bot.carrilObjetivo >= 1 && bot.carrilObjetivo <= 3) {
                    enCintaPorCarril[bot.carrilObjetivo]--;
                }
            }

            for (auto& bot : flotaAMR) {
                if ((bot.estado != EstadoAMR::IDLE && bot.estado != EstadoAMR::VOLVIENDO_A_ESTACION) ||
                    bot.cediendoPaso || bot.progresoSegmento > 0.0f || bot.alertaBateriaBaja) {
                    continue;
                }
                int carrilElegido = -1;
                int maxEnCola = 0;
                for (int c = 1; c <= 3; c++) {
                    std::string nomCat = WarehouseManager::getNombreCategoriaCarril(c);
                    if (enCintaPorCarril[c] > maxEnCola &&
                        manager.getEspaciosLibresCarril(c) > 0 &&
                        bot.puedeAtender(nomCat)) {
                        maxEnCola = enCintaPorCarril[c];
                        carrilElegido = c;
                    }
                }
                if (carrilElegido == -1) continue;

                const int nodoCinta = mapaGrafo.getNodoAccesoCinta(carrilElegido);
                std::vector<int> rutaCinta = mapaGrafo.calcularRutaOptima(
                    bot.nodoActual, nodoCinta, obtenerNodosOcupadosPorOtros(bot.id, true), true, bot.getTamanoHuella());
                if (!rutaCinta.empty()) {
                    enCintaPorCarril[carrilElegido]--;
                    bot.estado = EstadoAMR::YENDO_A_CINTA;
                    bot.carrilObjetivo = carrilElegido;
                    bot.nodoDestinoRack = -1;
                    bot.rutaNodos = std::move(rutaCinta);
                    bot.indicePasoRuta = 0;
                    bot.progresoSegmento = 0.0f;
                    bot.posX = static_cast<float>(GrafoAlmacen::colDeNodo(bot.nodoActual));
                    bot.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(bot.nodoActual));
                    bot.bloqueadoSinRuta = false;
                    bot.estacionCargaObjetivo = -1;
                    bot.ticksEsperando = 0;
                    bot.ticksCediendo = 0;
                    bot.cediendoPaso = false;
                    registrarEvento("INFO", bot.nombre + " va a cinta " +
                        WarehouseManager::getNombreCategoriaCarril(carrilElegido) + " por repuesto.");
                }
            }
        }

        std::string msgAging;
        if (manager.actualizarSimulacion(metricas.tiempoSimuladoSeg, msgAging) && !msgAging.empty()) {
            registrarEvento("WARN", msgAging);
        }
    }

    for (auto& r : flotaAMR) {
        if (r.estado != EstadoAMR::IDLE && r.estado != EstadoAMR::RECARGANDO) {
            r.tiempoActivoTotal += intervaloTickSeg;
            if (!r.bloqueadoSinRuta) {
                movidosAMR++;
            }
        }

        if (r.cediendoPaso) {
            if (r.estado == EstadoAMR::RECARGANDO) {
                r.cediendoPaso = false;
                r.ticksCediendo = 0;
            } else {
                if (r.ticksCediendo > 0) {
                    r.ticksCediendo--;
                }
                if (r.estado != EstadoAMR::IDLE && r.estado != EstadoAMR::YENDO_A_RECARGA) {
                    r.bateria = std::max(0.0, r.bateria - ((r.perfil == PerfilAMR::EXPERTO) ? 0.20 : 0.35));
                }
                const float pasoSeg = (r.perfil == PerfilAMR::EXPERTO) ? 0.85f : 0.65f;
                const bool llegoDesvio = avanzarRobotEnRuta(r, pasoSeg);

                if (!llegoDesvio && r.ticksCediendo <= 0 && r.progresoSegmento > 0.0f &&
                    r.indicePasoRuta + 1 < r.rutaNodos.size()) {
                    r.rutaNodos = {r.rutaNodos[r.indicePasoRuta], r.rutaNodos[r.indicePasoRuta + 1]};
                    r.indicePasoRuta = 0;
                } else if (llegoDesvio || (r.ticksCediendo <= 0 && r.progresoSegmento == 0.0f)) {
                    r.cediendoPaso = false;
                    r.ticksCediendo = 0;
                    r.ticksEsperando = 0;
                    if (r.estado == EstadoAMR::IDLE) {
                        r.rutaNodos.clear();
                        r.indicePasoRuta = 0;
                        r.progresoSegmento = 0.0f;
                        r.progresoTarea = 0.0;
                    } else {
                        recomputarRutaPrimaria(r, {}, true, false);
                    }
                } else if (!llegoDesvio && r.ticksEsperando > 0) {
                    resolverBloqueoRobot(r);
                }
                continue;
            }
        }

        if (r.estado == EstadoAMR::YENDO_A_CINTA) {
            if (r.bloqueadoSinRuta) {
                continue;
            }
            r.bateria = std::max(0.0, r.bateria - ((r.perfil == PerfilAMR::EXPERTO) ? 0.20 : 0.35));
            const float pasoSeg = (r.perfil == PerfilAMR::EXPERTO) ? 0.90f : 0.70f;

            if (avanzarRobotEnRuta(r, pasoSeg)) {
                Pedido recogido;
                const std::string catCinta = WarehouseManager::getNombreCategoriaCarril(r.carrilObjetivo);
                if (manager.extraerSiguienteDeCintaParaRobot(catCinta, false, recogido)) {
                    recogido.robotAsignado = r.nombre;
                    r.cargaPedido = recogido;
                    r.idPedidoObjetivo = recogido.id;
                    r.estado = EstadoAMR::GUARDANDO_EN_RACK;
                    r.progresoTarea = 0.0;
                    r.indicePasoRuta = 0;
                    r.progresoSegmento = 0.0f;
                    r.ticksEsperando = 0;

                    int enCaminoMismoCarril = 0;
                    for (const auto& otro : flotaAMR) {
                        if (otro.id != r.id && otro.estado == EstadoAMR::GUARDANDO_EN_RACK &&
                            otro.carrilObjetivo == r.carrilObjetivo) {
                            enCaminoMismoCarril++;
                        }
                    }
                    const int slotIdx = manager.getCantidadEnCarril(r.carrilObjetivo) + enCaminoMismoCarril;
                    const int nodoRack = calcularNodoFrenteSlot(r.carrilObjetivo, slotIdx, r.getTamanoHuella());
                    r.nodoDestinoRack = nodoRack;
                    std::vector<int> rutaRack = mapaGrafo.calcularRutaOptima(
                        r.nodoActual, nodoRack, obtenerNodosOcupadosPorOtros(r.id, true), true, r.getTamanoHuella());
                    if (rutaRack.empty()) {
                        r.rutaNodos.clear();
                        r.bloqueadoSinRuta = true;
                        registrarEvento("ALERT", r.nombre + " sin ruta hacia estanteria por bloqueo de pasillo.");
                    } else {
                        r.rutaNodos = std::move(rutaRack);
                        r.bloqueadoSinRuta = false;
                        registrarEvento("INFO", r.nombre + " recogio #" + std::to_string(recogido.id) + " de cinta -> estanteria.");
                    }
                } else {
                    r.estado = EstadoAMR::IDLE;
                    r.rutaNodos.clear();
                    r.indicePasoRuta = 0;
                    r.progresoSegmento = 0.0f;
                    r.progresoTarea = 0.0;
                    r.ticksEsperando = 0;
                }
            } else if (r.ticksEsperando > 0) {
                resolverBloqueoRobot(r);
            }
        }
        else if (r.estado == EstadoAMR::GUARDANDO_EN_RACK) {
            if (r.bloqueadoSinRuta) {
                continue;
            }
            r.bateria = std::max(0.0, r.bateria - ((r.perfil == PerfilAMR::EXPERTO) ? 0.25 : 0.40));
            const float pasoSeg = (r.perfil == PerfilAMR::EXPERTO) ? 0.85f : 0.65f;

            if (avanzarRobotEnRuta(r, pasoSeg)) {
                if (r.cargaPedido.has_value()) {
                    Pedido pk = r.cargaPedido.value();
                    if (manager.depositarPedidoEnRackDesdeRobot(pk, metricas.tiempoSimuladoSeg)) {
                        almacenados++;
                        registrarEvento("OK", r.nombre + " guardo #" + std::to_string(pk.id) + " en " + pk.categoria + ".");
                    }
                    r.cargaPedido.reset();
                }
                r.idPedidoObjetivo = -1;
                r.nodoDestinoRack = -1;
                r.estado = EstadoAMR::IDLE;
                r.progresoTarea = 0.0;
                r.rutaNodos.clear();
                r.indicePasoRuta = 0;
                r.progresoSegmento = 0.0f;
                r.bloqueadoSinRuta = false;
                r.ticksEsperando = 0;

                if (r.bateria <= r.umbralBateriaCarga) {
                    r.alertaBateriaBaja = true;
                    iniciarRutaRecarga(r);
                } else if (!iniciarRetornoAEstacion(r)) {
                    despejarPuntoCriticoSiIDLE(r);
                }
            } else if (r.ticksEsperando > 0) {
                resolverBloqueoRobot(r);
            }
        }
        else if (r.estado == EstadoAMR::RECOGIENDO_RACK) {
            if (r.bloqueadoSinRuta) {
                continue;
            }
            r.bateria = std::max(0.0, r.bateria - ((r.perfil == PerfilAMR::EXPERTO) ? 0.25 : 0.45));
            const float pasoSeg = (r.perfil == PerfilAMR::EXPERTO) ? 0.85f : 0.65f;

            if (avanzarRobotEnRuta(r, pasoSeg)) {
                Pedido extraido;
                if (manager.extraerPedidoDeCarrilParaWES(r.carrilObjetivo, r.idPedidoObjetivo, extraido)) {
                    r.cargaPedido = extraido;
                    r.estado = EstadoAMR::LLEVANDO_A_SALIDA;
                    r.progresoTarea = 0.0;
                    r.indicePasoRuta = 0;
                    r.progresoSegmento = 0.0f;
                    r.ticksEsperando = 0;

                    const int nodoMuelle = mapaGrafo.getNodoAccesoMuelle(r.idLineaDestino);
                    std::vector<int> rutaMuelle = mapaGrafo.calcularRutaOptima(
                        r.nodoActual, nodoMuelle, obtenerNodosOcupadosPorOtros(r.id, true), true, r.getTamanoHuella());
                    if (rutaMuelle.empty()) {
                        r.rutaNodos.clear();
                        r.bloqueadoSinRuta = true;
                        registrarEvento("ALERT", r.nombre + " sin ruta hacia muelle de salida por bloqueo de pasillo.");
                    } else {
                        r.rutaNodos = std::move(rutaMuelle);
                        r.bloqueadoSinRuta = false;
                    }
                } else {
                    pedidosEnCursoAMR.erase(r.idPedidoObjetivo);
                    r.idPedidoObjetivo = -1;
                    r.idTareaActiva = -1;
                    r.estado = EstadoAMR::IDLE;
                    r.progresoTarea = 0.0;
                    r.rutaNodos.clear();
                    r.indicePasoRuta = 0;
                    r.progresoSegmento = 0.0f;
                    r.bloqueadoSinRuta = false;
                    r.ticksEsperando = 0;
                }
            } else if (r.ticksEsperando > 0) {
                resolverBloqueoRobot(r);
            }
        }
        else if (r.estado == EstadoAMR::LLEVANDO_A_SALIDA) {
            if (r.bloqueadoSinRuta) {
                continue;
            }
            r.bateria = std::max(0.0, r.bateria - ((r.perfil == PerfilAMR::EXPERTO) ? 0.35 : 0.55));
            const float pasoSeg = (r.perfil == PerfilAMR::EXPERTO) ? 0.85f : 0.65f;

            if (avanzarRobotEnRuta(r, pasoSeg)) {
                if (r.cargaPedido.has_value()) {
                    Pedido ped = r.cargaPedido.value();
                    pedidosEnCursoAMR.erase(ped.id);

                    int idxLinea = std::clamp(r.idLineaDestino - 1, 0, 2);
                    lineasSalida[static_cast<size_t>(idxLinea)].colaEntrega.enqueue(ped);
                    entregados++;

                    double espera = std::max(0.0, metricas.tiempoSimuladoSeg - ped.tiempoIngresoRack);
                    sumaTiemposEspera += espera;

                    manager.registrarEntregaWES(ped.id, r.nombre, false,
                        "Listo en " + lineasSalida[static_cast<size_t>(idxLinea)].nombre + " (" + ped.sectorDestino + ")");

                    r.paquetesEntregados++;
                    metricas.pedidosCompletados++;
                    r.cargaPedido.reset();

                    registrarEvento("OK", r.nombre + " dejo #" + std::to_string(ped.id) +
                        " en " + lineasSalida[static_cast<size_t>(idxLinea)].nombre);

                    if (modoAutomatico && lineasSalida[static_cast<size_t>(idxLinea)].colaEntrega.size() >= 5) {
                        despacharLineaAMensajero(idxLinea + 1);
                    }
                }

                r.idPedidoObjetivo = -1;
                r.idTareaActiva = -1;
                r.progresoTarea = 0.0;
                r.rutaNodos.clear();
                r.indicePasoRuta = 0;
                r.progresoSegmento = 0.0f;
                r.bloqueadoSinRuta = false;
                r.ticksEsperando = 0;

                if (r.bateria <= r.umbralBateriaCarga) {
                    if (!r.alertaBateriaBaja) {
                        r.alertaBateriaBaja = true;
                        metricas.alertasBateriaEmitidas++;
                    }
                    registrarEvento("ALERT", r.nombre + " bajo a " + std::to_string(static_cast<int>(r.bateria)) +
                        "% -> Yendo a recarga.");
                    iniciarRutaRecarga(r);
                } else {
                    r.estado = EstadoAMR::IDLE;
                    if (!iniciarRetornoAEstacion(r)) {
                        despejarPuntoCriticoSiIDLE(r);
                    }
                }
            } else if (r.ticksEsperando > 0) {
                resolverBloqueoRobot(r);
            }
        }
        else if (r.estado == EstadoAMR::YENDO_A_RECARGA) {
            if (r.bloqueadoSinRuta) {
                continue;
            }
            const float pasoSeg = (r.perfil == PerfilAMR::EXPERTO) ? 0.85f : 0.65f;
            if (avanzarRobotEnRuta(r, pasoSeg)) {
                r.estado = EstadoAMR::RECARGANDO;
                r.rutaNodos.clear();
                r.indicePasoRuta = 0;
                r.progresoSegmento = 0.0f;
                r.bloqueadoSinRuta = false;
                r.ticksEsperando = 0;
                r.progresoTarea = r.bateria / 100.0;
                registrarEvento("WARN", r.nombre + " llego a estacion de recarga.");
            } else if (r.ticksEsperando > 0) {
                resolverBloqueoRobot(r);
            }
        }
        else if (r.estado == EstadoAMR::RECARGANDO) {
            r.bateria = std::min(100.0, r.bateria + 16.0);
            r.progresoTarea = r.bateria / 100.0;
            if (r.bateria >= 100.0 - 1e-5) {
                r.bateria = 100.0;
                r.alertaBateriaBaja = false;
                r.recargasRealizadas++;
                metricas.totalRecargas++;
                r.progresoTarea = 0.0;
                r.estacionCargaObjetivo = -1;
                r.ticksEsperando = 0;
                r.cediendoPaso = false;
                r.ticksCediendo = 0;
                r.estado = EstadoAMR::IDLE;
                registrarEvento("OK", r.nombre + " recargado al 100% y disponible.");
            }
        }
        else if (r.estado == EstadoAMR::VOLVIENDO_A_ESTACION) {
            if (r.bloqueadoSinRuta) {
                r.estado = EstadoAMR::IDLE;
                r.estacionCargaObjetivo = -1;
                r.nodoDestinoRack = -1;
                r.rutaNodos.clear();
                r.bloqueadoSinRuta = false;
                continue;
            }
            const float pasoSeg = (r.perfil == PerfilAMR::EXPERTO) ? 0.85f : 0.65f;
            if (avanzarRobotEnRuta(r, pasoSeg)) {
                r.estado = EstadoAMR::IDLE;
                r.estacionCargaObjetivo = -1;
                r.nodoDestinoRack = -1;
                r.rutaNodos.clear();
                r.indicePasoRuta = 0;
                r.progresoSegmento = 0.0f;
                r.progresoTarea = 0.0;
                r.ticksEsperando = 0;
                r.bloqueadoSinRuta = false;
            } else if (r.ticksEsperando > 0) {
                resolverBloqueoRobot(r);
            }
        }
        else if (r.estado == EstadoAMR::IDLE) {
            despejarPuntoCriticoSiIDLE(r);
            if (r.estado == EstadoAMR::IDLE && !r.cediendoPaso && r.progresoSegmento == 0.0f) {
                const auto estaciones = mapaGrafo.getNodosEstacionesCarga();
                bool enEstacion = false;
                for (int est : estaciones) {
                    if (GrafoAlmacen::huellaCubreNodo(r.nodoActual, r.getTamanoHuella(), est)) {
                        enEstacion = true;
                        break;
                    }
                }
                if (r.bateria < 100.0 - 1e-5) {
                    if (enEstacion) {
                        r.estado = EstadoAMR::RECARGANDO;
                        r.progresoTarea = r.bateria / 100.0;
                    } else if (!r.alertaBateriaBaja) {
                        iniciarRetornoAEstacion(r);
                    }
                } else if (enEstacion) {
                    // Ya esta al 100%: desalojar estacion hacia espacio rompecabezas/tetris
                    iniciarRetornoAEstacion(r);
                } else {
                    const int filaAct = GrafoAlmacen::filaDeNodo(r.nodoActual);
                    if (filaAct < 19) {
                        iniciarRetornoAEstacion(r);
                    }
                }
            }
        }
    }

    reconstruirMonticuloSalida();
    actualizarMetricas();

    std::string resumen = "[PASO #" + std::to_string(tickActual) + "] ";
    if (almacenados == 0 && asignados == 0 && movidosAMR == 0 && entregados == 0) {
        resumen += "Sin cambios (cinta vacia y sin pedidos de repartidor).";
    } else {
        resumen += "Cinta->Est: +" + std::to_string(almacenados)
                 + " | Asignados: " + std::to_string(asignados)
                 + " | Robots activos: " + std::to_string(movidosAMR)
                 + " | Entregas: " + std::to_string(entregados);
    }
    return resumen;
}

void WESController::actualizarMetricas() {
    double mins = metricas.tiempoSimuladoSeg / 60.0;
    metricas.throughputPorMin = (mins > 0.05) ? (metricas.pedidosCompletados / mins) : 0.0;
    metricas.tiempoEsperaPromedioSeg = (metricas.pedidosCompletados > 0)
        ? (sumaTiemposEspera / metricas.pedidosCompletados) : 0.0;

    if (!flotaAMR.empty() && metricas.tiempoSimuladoSeg > 0.1) {
        double sumaUso = 0.0;
        for (const auto& r : flotaAMR) {
            sumaUso += (r.tiempoActivoTotal / metricas.tiempoSimuladoSeg) * 100.0;
        }
        metricas.utilizacionFlotaPct = std::min(100.0, sumaUso / flotaAMR.size());
    }
}

void WESController::actualizar(float dtReal) {
    if (pausado || paradaEmergencia) return;

    float dtSim = dtReal * FACTOR_VELOCIDAD_BASE * velocidadSim;
    metricas.tiempoSimuladoSeg += dtSim;

    acumuladorTick += dtSim;
    int maxTicksPorFrame = 4;
    while (acumuladorTick >= intervaloTickSeg && maxTicksPorFrame-- > 0) {
        acumuladorTick -= intervaloTickSeg;
        avanzarUnTickLogico();
    }

    if (metricas.tiempoSimuladoSeg - ultimoExportJson >= 5.0) {
        ultimoExportJson = metricas.tiempoSimuladoSeg;
        exportarMetricasJSON();
    }
}

std::string WESController::avanzarPasoManual() {
    if (paradaEmergencia) {
        return "[E-STOP ACTIVO] Flota detenida por parada de emergencia.";
    }
    if (modoAutomatico && !pausado) {
        pausado = true;
    }
    metricas.tiempoSimuladoSeg += intervaloTickSeg;
    std::string resumen = avanzarUnTickLogico(true);
    registrarEvento("INFO", resumen);
    return resumen;
}

void WESController::exportarMetricasJSON(const std::string& rutaArchivo) const {
    try {
        fs::path p(rutaArchivo);
        if (p.has_parent_path()) fs::create_directories(p.parent_path());

        nlohmann::json j;
        j["sistema"] = "Smart Warehouse - Repuestos Automotrices";
        j["modo_automatico"] = modoAutomatico;
        j["velocidad"] = velocidadSim;
        j["factor_velocidad_base"] = FACTOR_VELOCIDAD_BASE;
        j["tick_actual"] = tickActual;

        j["metricas"]["tiempo_simulado_seg"] = metricas.tiempoSimuladoSeg;
        j["metricas"]["pedidos_completados"] = metricas.pedidosCompletados;
        j["metricas"]["throughput_pedidos_min"] = metricas.throughputPorMin;
        j["metricas"]["utilizacion_flota_pct"] = metricas.utilizacionFlotaPct;
        j["metricas"]["tiempo_espera_promedio_seg"] = metricas.tiempoEsperaPromedioSeg;
        j["metricas"]["alertas_bateria"] = metricas.alertasBateriaEmitidas;

        std::ofstream out(rutaArchivo);
        if (out.is_open()) {
            out << j.dump(2);
            out.close();
        }
    } catch (...) {}
}
