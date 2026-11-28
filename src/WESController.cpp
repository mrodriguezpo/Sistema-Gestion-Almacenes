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

    flotaAMR.push_back(bot);
    registrarEvento("OK", bot.nombre + " (" + cat + ", alerta bateria " +
        std::to_string(static_cast<int>(bot.umbralBateriaCarga)) + "%) agregado.");
}

void WESController::setPausado(bool p) {
    pausado = p;
    registrarEvento("WARN", pausado ? "Operacion PAUSADA." : "Operacion REANUDADA.");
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
        if (r.bateria < 100.0) {
            r.bateria = 100.0;
            r.alertaBateriaBaja = false;
            r.recargasRealizadas++;
            if (r.estado == EstadoAMR::RECARGANDO) {
                r.estado = EstadoAMR::IDLE;
                r.progresoTarea = 0.0;
            }
            rec++;
        }
    }
    manager.recargarRobotsFueraDeServicio();
    registrarEvento("OK", "Recarga completa en " + std::to_string(rec) + " robot(s).");
}

void WESController::reiniciarEstadoWES() {
    pedidosEnCursoAMR.clear();
    while (!monticuloSalida.empty()) monticuloSalida.pop();
    inicializarLineasSalida();
    metricas = MetricasWES{};
    sumaTiemposEspera = 0.0;
    tickActual = 0;
    inicializarFlotaBase();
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

bool WESController::asignarSiguienteDeMonticulo() {
    std::vector<TareaSalida> pospuestas;
    bool asignado = false;

    while (!monticuloSalida.empty() && !asignado) {
        TareaSalida tarea = monticuloSalida.top();
        monticuloSalida.pop();

        if (pedidosEnCursoAMR.count(tarea.pedido.id) > 0) continue;

        int mejorIdx = -1;
        for (size_t i = 0; i < flotaAMR.size(); i++) {
            const RobotAMR& r = flotaAMR[i];
            if (r.estado == EstadoAMR::IDLE && !r.alertaBateriaBaja && r.puedeAtender(tarea.pedido.categoria)) {
                if (mejorIdx == -1 || r.categoriaAsignada == tarea.pedido.categoria) {
                    mejorIdx = static_cast<int>(i);
                    if (r.categoriaAsignada == tarea.pedido.categoria) break;
                }
            }
        }

        if (mejorIdx != -1) {
            RobotAMR& bot = flotaAMR[mejorIdx];
            pedidosEnCursoAMR.insert(tarea.pedido.id);
            bot.idTareaActiva = tarea.idTarea;
            bot.carrilObjetivo = tarea.idCarrilRack;
            bot.idPedidoObjetivo = tarea.pedido.id;
            bot.idLineaDestino = tarea.idLineaDestino;
            bot.estado = EstadoAMR::RECOGIENDO_RACK;
            bot.progresoTarea = 0.0;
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
            r.estado = EstadoAMR::RECARGANDO;
            r.progresoTarea = 0.0;
            registrarEvento("WARN", r.nombre + " entro en estacion de recarga.");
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
        if (manager.getCantidadEnRecepcion() > 0 && manager.getEspaciosLibresTotales() > 0) {
            if (manager.procesarAlmacenamiento(metricas.tiempoSimuladoSeg)) {
                almacenados++;
                registrarEvento("INFO", "Repuesto guardado en estanteria.");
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
            movidosAMR++;
        }

        if (r.estado == EstadoAMR::RECOGIENDO_RACK) {
            r.progresoTarea += (r.perfil == PerfilAMR::EXPERTO) ? 0.45 : 0.34;
            r.bateria = std::max(0.0, r.bateria - ((r.perfil == PerfilAMR::EXPERTO) ? 1.8 : 2.8));

            if (r.progresoTarea >= 1.0) {
                Pedido extraido;
                if (manager.extraerPedidoDeCarrilParaWES(r.carrilObjetivo, r.idPedidoObjetivo, extraido)) {
                    r.cargaPedido = extraido;
                    r.estado = EstadoAMR::LLEVANDO_A_SALIDA;
                    r.progresoTarea = 0.0;
                } else {
                    pedidosEnCursoAMR.erase(r.idPedidoObjetivo);
                    r.idPedidoObjetivo = -1;
                    r.estado = EstadoAMR::IDLE;
                    r.progresoTarea = 0.0;
                }
            }
        }
        else if (r.estado == EstadoAMR::LLEVANDO_A_SALIDA) {
            r.progresoTarea += (r.perfil == PerfilAMR::EXPERTO) ? 0.42 : 0.32;
            r.bateria = std::max(0.0, r.bateria - ((r.perfil == PerfilAMR::EXPERTO) ? 2.0 : 3.2));

            if (r.progresoTarea >= 1.0) {
                if (r.cargaPedido.has_value()) {
                    Pedido ped = r.cargaPedido.value();
                    pedidosEnCursoAMR.erase(ped.id);

                    int idxLinea = std::clamp(r.idLineaDestino - 1, 0, 2);
                    lineasSalida[idxLinea].colaEntrega.enqueue(ped);
                    entregados++;

                    double espera = std::max(0.0, metricas.tiempoSimuladoSeg - ped.tiempoIngresoRack);
                    sumaTiemposEspera += espera;

                    manager.registrarEntregaWES(ped.id, r.nombre, false,
                        "Listo en " + lineasSalida[idxLinea].nombre + " (" + ped.sectorDestino + ")");

                    r.paquetesEntregados++;
                    metricas.pedidosCompletados++;
                    r.cargaPedido.reset();

                    registrarEvento("OK", r.nombre + " dejo #" + std::to_string(ped.id) +
                        " en " + lineasSalida[idxLinea].nombre);

                    if (modoAutomatico && lineasSalida[idxLinea].colaEntrega.size() >= 5) {
                        despacharLineaAMensajero(idxLinea + 1);
                    }
                }

                r.idPedidoObjetivo = -1;
                r.idTareaActiva = -1;
                r.progresoTarea = 0.0;
                r.estado = EstadoAMR::IDLE;

                if (r.bateria <= r.umbralBateriaCarga) {
                    if (!r.alertaBateriaBaja) {
                        r.alertaBateriaBaja = true;
                        metricas.alertasBateriaEmitidas++;
                    }
                    r.estado = EstadoAMR::RECARGANDO;
                    registrarEvento("ALERT", r.nombre + " bajo a " + std::to_string(static_cast<int>(r.bateria)) +
                        "% -> En recarga.");
                }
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
    if (pausado) return;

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
