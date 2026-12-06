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
        {19, 7}, {19, 15}, {19, 23}, {19, 31}
    };
    static constexpr int spawnExtra[5][2] = {
        {1, 3}, {3, 3}, {7, 3}, {12, 3}, {17, 3}
    };
    int spawnFila = 4;
    int spawnCol = 3;
    if (contadorRobots <= 4) {
        spawnFila = spawnBase[contadorRobots - 1][0];
        spawnCol = spawnBase[contadorRobots - 1][1];
    } else {
        const int idxExtra = (contadorRobots - 5) % 5;
        spawnFila = spawnExtra[idxExtra][0];
        spawnCol = spawnExtra[idxExtra][1];
    }
    if (!mapaGrafo.esTransitable(spawnFila, spawnCol)) {
        bool hallado = false;
        for (int k = 0; k < 4 && !hallado; ++k) {
            if (mapaGrafo.esTransitable(spawnBase[k][0], spawnBase[k][1])) {
                spawnFila = spawnBase[k][0];
                spawnCol = spawnBase[k][1];
                hallado = true;
            }
        }
        for (int k = 0; k < 5 && !hallado; ++k) {
            if (mapaGrafo.esTransitable(spawnExtra[k][0], spawnExtra[k][1])) {
                spawnFila = spawnExtra[k][0];
                spawnCol = spawnExtra[k][1];
                hallado = true;
            }
        }
    }

    bot.posX = static_cast<float>(spawnCol);
    bot.posY = static_cast<float>(spawnFila);
    bot.nodoActual = GrafoAlmacen::nodoId(spawnFila, spawnCol);
    bot.rutaNodos.clear();
    bot.indicePasoRuta = 0;
    bot.progresoSegmento = 0.0f;
    bot.bloqueadoSinRuta = false;
    bot.estacionCargaObjetivo = -1;

    flotaAMR.push_back(bot);
    registrarEvento("OK", bot.nombre + " (" + cat + ", alerta bateria " +
        std::to_string(static_cast<int>(bot.umbralBateriaCarga)) + "%) agregado.");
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
            const bool enCelda = (bot.nodoActual == nodoObjetivo);
            const bool interpolandoHaciaCelda =
                (bot.progresoSegmento > 0.0f) &&
                (bot.indicePasoRuta + 1 < bot.rutaNodos.size()) &&
                (bot.rutaNodos[bot.indicePasoRuta + 1] == nodoObjetivo);
            if (enCelda || interpolandoHaciaCelda) {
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
    if (!manager.marcarSolicitadoPorMensajero(idPedido, idLinea, urgenciaSalida)) {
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
            if (manager.marcarSolicitadoPorMensajero(p.id, idLinea, urgenciaSalida)) {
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
            r.bloqueadoSinRuta = false;
            r.alertaBateriaBaja = false;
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
            t.tiempoEspera = std::max(0.0, metricas.tiempoSimuladoSeg - p.tiempoIngresoRack);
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

std::vector<int> WESController::obtenerNodosOcupadosPorOtros(int idRobotExcluir) const {
    std::vector<int> ocupados;
    ocupados.reserve(flotaAMR.size() * 2);
    for (const auto& otro : flotaAMR) {
        if (otro.id == idRobotExcluir) {
            continue;
        }
        ocupados.push_back(otro.nodoActual);
        if (otro.progresoSegmento > 0.0f && otro.indicePasoRuta + 1 < otro.rutaNodos.size()) {
            ocupados.push_back(otro.rutaNodos[otro.indicePasoRuta + 1]);
        }
    }
    return ocupados;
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
            const bool enEstacion = (otro.nodoActual == estaciones[s]);
            const bool asignadaOtro =
                (otro.estado == EstadoAMR::YENDO_A_RECARGA || otro.estado == EstadoAMR::RECARGANDO) &&
                (otro.estacionCargaObjetivo == static_cast<int>(s));
            if (enEstacion || asignadaOtro) {
                estacionOcupada[s] = true;
            }
        }
    }

    const std::vector<int> nodosOcupados = obtenerNodosOcupadosPorOtros(r.id);

    int idxPreferida = -1;
    if (r.categoriaAsignada == "Delicado") idxPreferida = 0;
    else if (r.categoriaAsignada == "Pesado") idxPreferida = 1;
    else if (r.categoriaAsignada == "Irregular") idxPreferida = 2;
    else if (r.categoriaAsignada == "Experto" || r.perfil == PerfilAMR::EXPERTO) idxPreferida = 3;

    int mejorLibreIdx = -1;
    float mejorLibreMetros = 1e9f;
    std::vector<int> mejorLibreRuta;

    int mejorFallbackIdx = -1;
    float mejorFallbackMetros = 1e9f;
    std::vector<int> mejorFallbackRuta;

    for (size_t s = 0; s < estaciones.size(); ++s) {
        std::vector<int> ruta = mapaGrafo.calcularRutaOptima(
            r.nodoActual, estaciones[s], nodosOcupados, true);
        if (ruta.empty()) {
            continue;
        }
        const float dist = mapaGrafo.calcularLongitudRutaMetros(ruta);
        if (!estacionOcupada[s]) {
            if (static_cast<int>(s) == idxPreferida) {
                mejorLibreIdx = static_cast<int>(s);
                mejorLibreMetros = dist;
                mejorLibreRuta = std::move(ruta);
                break;
            }
            if (mejorLibreIdx == -1 || dist < mejorLibreMetros) {
                mejorLibreIdx = static_cast<int>(s);
                mejorLibreMetros = dist;
                mejorLibreRuta = std::move(ruta);
            }
        } else {
            if (mejorFallbackIdx == -1 || dist < mejorFallbackMetros) {
                mejorFallbackIdx = static_cast<int>(s);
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
    r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
    r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
    r.indicePasoRuta = 0;
    r.progresoSegmento = 0.0f;
    r.progresoTarea = 0.0;

    if (elegidoIdx == -1 || rutaElegida.empty()) {
        r.rutaNodos.clear();
        r.estacionCargaObjetivo = 0;
        r.bloqueadoSinRuta = true;
        if (emitirAlertaSiBloqueado) {
            registrarEvento("ALERT", r.nombre + " sin ruta disponible hacia estacion de recarga.");
        }
        return false;
    }

    r.estacionCargaObjetivo = elegidoIdx;
    r.rutaNodos = std::move(rutaElegida);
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
        r.progresoTarea = 1.0;
        return true;
    }

    r.progresoSegmento += pasoSegmento;
    while (r.progresoSegmento >= 1.0f && r.indicePasoRuta + 1 < r.rutaNodos.size()) {
        r.progresoSegmento -= 1.0f;
        r.indicePasoRuta++;
        r.nodoActual = r.rutaNodos[r.indicePasoRuta];
    }

    if (r.indicePasoRuta + 1 >= r.rutaNodos.size()) {
        r.nodoActual = r.rutaNodos.back();
        r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
        r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
        r.progresoSegmento = 0.0f;
        r.progresoTarea = 1.0;
        return true;
    }

    const int nodoA = r.rutaNodos[r.indicePasoRuta];
    const int nodoB = r.rutaNodos[r.indicePasoRuta + 1];
    const float ax = static_cast<float>(GrafoAlmacen::colDeNodo(nodoA));
    const float ay = static_cast<float>(GrafoAlmacen::filaDeNodo(nodoA));
    const float bx = static_cast<float>(GrafoAlmacen::colDeNodo(nodoB));
    const float by = static_cast<float>(GrafoAlmacen::filaDeNodo(nodoB));

    r.posX = ax + (bx - ax) * r.progresoSegmento;
    r.posY = ay + (by - ay) * r.progresoSegmento;

    const size_t totalSegmentos = r.rutaNodos.size() - 1;
    const double avance = (static_cast<double>(r.indicePasoRuta) + static_cast<double>(r.progresoSegmento)) /
                          static_cast<double>(totalSegmentos);
    r.progresoTarea = std::clamp(avance, 0.0, 0.999);
    return false;
}

void WESController::recalcularRutasActivasPorBloqueo() {
    const std::vector<int> estaciones = mapaGrafo.getNodosEstacionesCarga();

    for (auto& r : flotaAMR) {
        if (r.estado != EstadoAMR::YENDO_A_CINTA &&
            r.estado != EstadoAMR::GUARDANDO_EN_RACK &&
            r.estado != EstadoAMR::RECOGIENDO_RACK &&
            r.estado != EstadoAMR::LLEVANDO_A_SALIDA &&
            r.estado != EstadoAMR::YENDO_A_RECARGA) {
            continue;
        }

        const bool estabaBloqueado = r.bloqueadoSinRuta;

        if (r.estado == EstadoAMR::YENDO_A_RECARGA) {
            int nodoObjetivo = -1;
            if (r.estacionCargaObjetivo >= 0 &&
                r.estacionCargaObjetivo < static_cast<int>(estaciones.size())) {
                nodoObjetivo = estaciones[static_cast<size_t>(r.estacionCargaObjetivo)];
            }
            if (nodoObjetivo != -1) {
                std::vector<int> nuevaRuta = mapaGrafo.calcularRutaOptima(
                    r.nodoActual, nodoObjetivo, obtenerNodosOcupadosPorOtros(r.id), true);
                if (!nuevaRuta.empty()) {
                    r.rutaNodos = std::move(nuevaRuta);
                    r.indicePasoRuta = 0;
                    r.progresoSegmento = 0.0f;
                    r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
                    r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));
                    r.bloqueadoSinRuta = false;
                    continue;
                }
            }
            iniciarRutaRecarga(r, !estabaBloqueado);
            continue;
        }

        int nodoDestino = -1;
        if (r.estado == EstadoAMR::YENDO_A_CINTA) {
            nodoDestino = mapaGrafo.getNodoAccesoCinta(r.carrilObjetivo);
        } else if (r.estado == EstadoAMR::GUARDANDO_EN_RACK || r.estado == EstadoAMR::RECOGIENDO_RACK) {
            nodoDestino = mapaGrafo.getNodoAccesoCarril(r.carrilObjetivo);
        } else {
            nodoDestino = mapaGrafo.getNodoAccesoMuelle(r.idLineaDestino);
        }

        std::vector<int> nuevaRuta = mapaGrafo.calcularRutaOptima(
            r.nodoActual, nodoDestino, obtenerNodosOcupadosPorOtros(r.id), true);

        r.indicePasoRuta = 0;
        r.progresoSegmento = 0.0f;
        r.posX = static_cast<float>(GrafoAlmacen::colDeNodo(r.nodoActual));
        r.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(r.nodoActual));

        if (!nuevaRuta.empty()) {
            r.rutaNodos = std::move(nuevaRuta);
            r.bloqueadoSinRuta = false;
        } else {
            r.rutaNodos.clear();
            r.bloqueadoSinRuta = true;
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
            if (r.estado == EstadoAMR::IDLE && !r.alertaBateriaBaja && r.puedeAtender(tarea.pedido.categoria)) {
                std::vector<int> rutaCand = mapaGrafo.calcularRutaOptima(
                    r.nodoActual, nodoDestinoRack, obtenerNodosOcupadosPorOtros(r.id), true);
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

        if (r.estado == EstadoAMR::IDLE && r.alertaBateriaBaja) {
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

    if (ejecutarFlujo) {
        // Despachar robots disponibles hacia las cintas de entrada para recoger paquetes y guardarlos en estanterias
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
                if (bot.estado != EstadoAMR::IDLE || bot.alertaBateriaBaja) continue;
                int carrilElegido = -1;
                for (int c = 1; c <= 3; c++) {
                    std::string nomCat = WarehouseManager::getNombreCategoriaCarril(c);
                    if (enCintaPorCarril[c] > 0 && manager.getEspaciosLibresCarril(c) > 0 && bot.puedeAtender(nomCat)) {
                        carrilElegido = c;
                        break;
                    }
                }
                if (carrilElegido == -1) continue;

                const int nodoCinta = mapaGrafo.getNodoAccesoCinta(carrilElegido);
                std::vector<int> rutaCinta = mapaGrafo.calcularRutaOptima(
                    bot.nodoActual, nodoCinta, obtenerNodosOcupadosPorOtros(bot.id), true);
                if (!rutaCinta.empty()) {
                    enCintaPorCarril[carrilElegido]--;
                    bot.estado = EstadoAMR::YENDO_A_CINTA;
                    bot.carrilObjetivo = carrilElegido;
                    bot.rutaNodos = std::move(rutaCinta);
                    bot.indicePasoRuta = 0;
                    bot.progresoSegmento = 0.0f;
                    bot.posX = static_cast<float>(GrafoAlmacen::colDeNodo(bot.nodoActual));
                    bot.posY = static_cast<float>(GrafoAlmacen::filaDeNodo(bot.nodoActual));
                    bot.bloqueadoSinRuta = false;
                    bot.estacionCargaObjetivo = -1;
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

    for (auto& r : flotaAMR) {
        if (r.estado != EstadoAMR::IDLE && r.estado != EstadoAMR::RECARGANDO) {
            r.tiempoActivoTotal += intervaloTickSeg;
            if (!r.bloqueadoSinRuta) {
                movidosAMR++;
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

                    const int nodoRack = mapaGrafo.getNodoAccesoCarril(r.carrilObjetivo);
                    std::vector<int> rutaRack = mapaGrafo.calcularRutaOptima(
                        r.nodoActual, nodoRack, obtenerNodosOcupadosPorOtros(r.id), true);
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
                }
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
                r.estado = EstadoAMR::IDLE;
                r.progresoTarea = 0.0;
                r.rutaNodos.clear();
                r.indicePasoRuta = 0;
                r.progresoSegmento = 0.0f;
                r.bloqueadoSinRuta = false;

                if (r.bateria <= r.umbralBateriaCarga) {
                    r.alertaBateriaBaja = true;
                    iniciarRutaRecarga(r);
                }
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

                    const int nodoMuelle = mapaGrafo.getNodoAccesoMuelle(r.idLineaDestino);
                    std::vector<int> rutaMuelle = mapaGrafo.calcularRutaOptima(
                        r.nodoActual, nodoMuelle, obtenerNodosOcupadosPorOtros(r.id), true);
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
                }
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
                }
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
                r.progresoTarea = r.bateria / 100.0;
                registrarEvento("WARN", r.nombre + " llego a estacion de recarga.");
            }
        }
        else if (r.estado == EstadoAMR::RECARGANDO) {
            r.bateria = std::min(100.0, r.bateria + 16.0);
            r.progresoTarea = r.bateria / 100.0;
            if (r.bateria >= 100.0) {
                r.bateria = 100.0;
                r.alertaBateriaBaja = false;
                r.recargasRealizadas++;
                metricas.totalRecargas++;
                r.progresoTarea = 0.0;
                r.estacionCargaObjetivo = -1;
                r.estado = EstadoAMR::IDLE;
                registrarEvento("OK", r.nombre + " recargado al 100% y disponible.");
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
