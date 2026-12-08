/**
 * @file WarehouseManager.cpp
 * @brief Gestor de inventario automotriz con Cinta de Entrada, 3 Racks por Categoria Fisica,
 *        Diccionario Hash por ID y Zonas de Reparto, Pila de Reversion y Autocompletado Trie.
 */

#include "WarehouseManager.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

static std::string obtenerCategoriaPorIndice(int idx) {
    const char* categorias[3] = { "Delicado", "Pesado", "Irregular" };
    return categorias[idx % 3];
}

static std::string obtenerZonaPorIndice(int idx) {
    const char* zonas[3] = { "Zona Norte", "Zona Centro", "Zona Sur" };
    return zonas[idx % 3];
}

static std::string obtenerSectorPorIndice(int idx) {
    const char* sectores[3] = { "Sector A", "Sector B", "Sector C" };
    return sectores[idx % 3];
}

static std::string sanitizarCSV(std::string texto) {
    for (char& ch : texto) {
        if (ch == ',' || ch == '\n' || ch == '\r') ch = ';';
    }
    return texto;
}

static std::string aMinusculas(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

struct CatalogoRepuestoBase {
    const char* nombre;
    const char* categoria;
};

static const CatalogoRepuestoBase REPUESTOS_AUTOPARTES[] = {
    // Delicado (vidrios, opticos, electronica, sensores, espejos)
    { "Faro LED Delantero", "Delicado" },
    { "Faro Antiniebla Derecho", "Delicado" },
    { "Parabrisas Laminado", "Delicado" },
    { "Vidrio Puerta Trasera", "Delicado" },
    { "Espejo Retrovisor Electrico", "Delicado" },
    { "Tablero Instrumentos Digital", "Delicado" },
    { "Sensor Oxigeno Lambda", "Delicado" },
    { "Sensor ABS Rueda", "Delicado" },
    { "Modulo ECU Inyeccion", "Delicado" },
    { "Perilla Aire Acondicionado", "Delicado" },
    { "Perilla Palanca Cambios", "Delicado" },
    { "Perilla Luces Tablero", "Delicado" },
    { "Stop Trasero LED", "Delicado" },
    { "Pantalla Multimedia 9p", "Delicado" },
    { "Camara Reversa HD", "Delicado" },

    // Pesado (motores, transmision, frenos, suspension, baterias)
    { "Motor 2.0 Turbo", "Pesado" },
    { "Motor 1.6 Gasolina", "Pesado" },
    { "Motor Arranque 12V", "Pesado" },
    { "Alternador 120A", "Pesado" },
    { "Caja Cambios Manual 5V", "Pesado" },
    { "Embrague Kit Completo", "Pesado" },
    { "Disco Freno Ventilado", "Pesado" },
    { "Pastillas Freno Ceramica", "Pesado" },
    { "Amortiguador Hidraulico", "Pesado" },
    { "Bateria AGM 12V 75Ah", "Pesado" },
    { "Bomba Agua Motor", "Pesado" },
    { "Bomba Direccion Hidraulica", "Pesado" },
    { "Culata Cilindros Aluminio", "Pesado" },
    { "Volante Inercia Motor", "Pesado" },
    { "Compresor Aire Acondicionado", "Pesado" },

    // Irregular (puertas, tapas, mangueras, parachoques, escapes)
    { "Puerta Delantera Izquierda", "Irregular" },
    { "Puerta Delantera Derecha", "Irregular" },
    { "Puerta Trasera Completa", "Irregular" },
    { "Tapa Baul Trasera", "Irregular" },
    { "Tapa Valvulas Motor", "Irregular" },
    { "Tapa Distribucion Frontal", "Irregular" },
    { "Tapa Tanque Combustible", "Irregular" },
    { "Manguera Radiador Superior", "Irregular" },
    { "Manguera Radiador Inferior", "Irregular" },
    { "Manguera Direccion Hidraulica", "Irregular" },
    { "Manguera Freno Flexible", "Irregular" },
    { "Manguera Turbo Intercooler", "Irregular" },
    { "Parachoques Delantero", "Irregular" },
    { "Capo Delantero Acero", "Irregular" },
    { "Tubo Escape Completo", "Irregular" },
    { "Radiador Aluminio", "Irregular" }
};

int WarehouseManager::getCarrilPorCategoria(const std::string& categoria) {
    if (categoria == "Delicado") return 1;
    if (categoria == "Pesado")   return 2;
    return 3;
}

int WarehouseManager::getLineaPorZona(const std::string& zona) {
    if (zona == "Zona Norte")  return 1;
    if (zona == "Zona Centro") return 2;
    return 3;
}

std::string WarehouseManager::getNombreCategoriaCarril(int idCarril) {
    int idx = std::clamp(idCarril - 1, 0, 2);
    return obtenerCategoriaPorIndice(idx);
}

std::string WarehouseManager::sugerirCategoriaPorRepuesto(const std::string& desc) {
    std::string low = aMinusculas(desc);
    for (const auto& item : REPUESTOS_AUTOPARTES) {
        if (aMinusculas(item.nombre) == low) {
            return item.categoria;
        }
    }
    if (low.find("faro") != std::string::npos || low.find("vidrio") != std::string::npos ||
        low.find("parabrisas") != std::string::npos || low.find("espejo") != std::string::npos ||
        low.find("sensor") != std::string::npos || low.find("perilla") != std::string::npos ||
        low.find("modulo") != std::string::npos || low.find("tablero") != std::string::npos ||
        low.find("camara") != std::string::npos || low.find("pantalla") != std::string::npos ||
        low.find("stop") != std::string::npos) {
        return "Delicado";
    }
    if (low.find("motor") != std::string::npos || low.find("caja") != std::string::npos ||
        low.find("embrague") != std::string::npos || low.find("disco") != std::string::npos ||
        low.find("freno") != std::string::npos || low.find("amortiguador") != std::string::npos ||
        low.find("bateria") != std::string::npos || low.find("alternador") != std::string::npos ||
        low.find("bomba") != std::string::npos || low.find("culata") != std::string::npos ||
        low.find("compresor") != std::string::npos || low.find("volante") != std::string::npos) {
        return "Pesado";
    }
    if (low.find("puerta") != std::string::npos || low.find("tapa") != std::string::npos ||
        low.find("manguera") != std::string::npos || low.find("parachoques") != std::string::npos ||
        low.find("capo") != std::string::npos || low.find("escape") != std::string::npos ||
        low.find("radiador") != std::string::npos || low.find("tubo") != std::string::npos) {
        return "Irregular";
    }
    return "Pesado";
}

void WarehouseManager::precargarCatalogoTrie() {
    for (const auto& rep : REPUESTOS_AUTOPARTES) {
        trieProductos.insertar(rep.nombre);
    }
}

WarehouseManager::WarehouseManager(int cantidadRobots, int capacidadMaximaRack, int capMaxRobot)
    : totalRobots(cantidadRobots),
      capacidadRack(capacidadMaximaRack >= 3 ? capacidadMaximaRack : 3),
      capacidadRobotDefault(capMaxRobot),
      modoTiempoReal(false),
      umbralAgingSegundos(16.0),
      umbralTimeoutRobotSegundos(25.0)
{
    for (int i = 0; i < totalRobots; i++) {
        Robot r;
        r.nombre = "Robot-" + std::to_string(i + 1);
        r.categoriaAsignada = obtenerCategoriaPorIndice(i);
        r.capacidadMaxima = capacidadRobotDefault;
        r.entregasActuales = 0;
        r.entregasTotalesAcumuladas = 0;
        r.viajesRealizados = 0;
        r.tiempoInicioEspera = 0.0;
        r.estado = "Disponible";
        flotaRobots.push_back(r);
    }

    precargarCatalogoTrie();
}

void WarehouseManager::registrarIncidencia(const Pedido& p, const std::string& evento) {
    auto itCat = indiceCatalogo.find(p.id);
    if (itCat != indiceCatalogo.end()) {
        catalogoGlobal[itCat->second].ultimoEvento = evento;
    }

    bool esNuevo = (mapaIncidencias.find(p.id) == mapaIncidencias.end());
    RegistroIncidencia& reg = mapaIncidencias[p.id];
    reg.idPedido = p.id;
    reg.descripcion = p.descripcion;
    reg.categoria = p.categoria;
    reg.prioridadInicial = p.prioridadInicial;
    reg.prioridadActual = p.prioridad;
    reg.promocionesAging = p.promocionesAging;
    reg.ultimoEvento = evento;

    if (esNuevo) {
        ordenIncidencias.push_back(p.id);
    }
}

bool WarehouseManager::existeID(int id) const {
    return indiceCatalogo.find(id) != indiceCatalogo.end();
}

int WarehouseManager::obtenerSiguienteIdLibre(int inicio) const {
    int id = std::max(1, inicio);
    while (existeID(id)) {
        id++;
    }
    return id;
}

bool WarehouseManager::registrarPedido(int id, const std::string& descripcion, int prioridad,
                                       const std::string& categoria, const std::string& zona,
                                       const std::string& sector) {
    if (id <= 0 || existeID(id)) return false;
    prioridad = std::clamp(prioridad, 1, 3);

    std::string descLimpia = sanitizarCSV(descripcion);
    if (descLimpia.empty()) return false;

    std::string zonaVal = (zona == "Zona Norte" || zona == "Zona Centro" || zona == "Zona Sur")
        ? zona : "Zona Norte";
    std::string sectorVal = (sector == "Sector A" || sector == "Sector B" || sector == "Sector C")
        ? sector : "Sector A";

    Pedido p;
    p.id = id;
    p.descripcion = descLimpia;
    p.prioridad = prioridad;
    p.prioridadInicial = prioridad;
    p.categoria = (categoria == "Delicado" || categoria == "Pesado" || categoria == "Irregular")
        ? categoria : sugerirCategoriaPorRepuesto(descLimpia);
    p.zonaDestino = zonaVal;
    p.sectorDestino = sectorVal;
    p.lineaSalidaAsignada = 0;
    p.estado = "En Espera";
    p.robotAsignado = "N/A";
    p.tiempoIngresoRack = -1.0;
    p.promocionesAging = 0;
    p.ultimoEvento = "";
    p.solicitadoPorMensajero = false;

    cintaRecepcion.enqueue(p);
    sincronizarCintasPorCategoria();
    catalogoGlobal.push_back(p);
    indiceCatalogo[id] = catalogoGlobal.size() - 1;
    diccionarioZonas[p.zonaDestino].push_back(id);

    trieProductos.insertar(descLimpia);
    trieBusquedaPedidos.insertar(std::to_string(id) + " - " + descLimpia);
    trieBusquedaPedidos.insertar(descLimpia + " (#" + std::to_string(id) + ")");

    guardarEnCSV();
    return true;
}

bool WarehouseManager::extraerSiguienteDeCintaParaRobot(const std::string& categoriaPermitida, bool esExperto, Pedido& salida) {
    if (cintaRecepcion.estaVacia() || getEspaciosLibresTotales() <= 0) return false;

    int n = cintaRecepcion.size();
    bool encontrado = false;
    for (int i = 0; i < n; i++) {
        Pedido candidato = cintaRecepcion.dequeue();
        int idCarril = getCarrilPorCategoria(candidato.categoria);
        bool catOk = esExperto || (candidato.categoria == categoriaPermitida);
        if (!encontrado && catOk && getEspaciosLibresCarril(idCarril) > 0) {
            salida = candidato;
            encontrado = true;
        } else {
            cintaRecepcion.enqueue(candidato);
        }
    }
    if (encontrado) {
        sincronizarCintasPorCategoria();
    }
    return encontrado;
}

bool WarehouseManager::depositarPedidoEnRackDesdeRobot(Pedido& p, double tiempoActual) {
    int idCarril = getCarrilPorCategoria(p.categoria);
    if (getEspaciosLibresCarril(idCarril) <= 0) {
        cintaRecepcion.enqueue(p);
        sincronizarCintasPorCategoria();
        return false;
    }

    p.estado = "Almacenado";
    p.tiempoIngresoRack = std::max(0.0, tiempoActual);

    int idxCarril = idCarril - 1;
    carrilesRack[idxCarril].enqueue(p);
    historialUndo.push(p);

    auto it = indiceCatalogo.find(p.id);
    if (it != indiceCatalogo.end()) {
        Pedido& item = catalogoGlobal[it->second];
        item.estado = p.estado;
        item.tiempoIngresoRack = p.tiempoIngresoRack;
        item.robotAsignado = p.robotAsignado;
    }

    guardarEnCSV();
    return true;
}

bool WarehouseManager::procesarAlmacenamiento(double tiempoActual) {
    if (cintaRecepcion.estaVacia()) return false;
    if (getEspaciosLibresTotales() <= 0) return false;

    int n = cintaRecepcion.size();
    bool almacenado = false;
    Pedido elegido;

    for (int i = 0; i < n; i++) {
        Pedido candidato = cintaRecepcion.dequeue();
        int idCarril = getCarrilPorCategoria(candidato.categoria);
        if (!almacenado && getEspaciosLibresCarril(idCarril) > 0) {
            elegido = candidato;
            almacenado = true;
        } else {
            cintaRecepcion.enqueue(candidato);
        }
    }

    if (!almacenado) return false;
    sincronizarCintasPorCategoria();

    elegido.estado = "Almacenado";
    elegido.tiempoIngresoRack = std::max(0.0, tiempoActual);

    int idxCarril = getCarrilPorCategoria(elegido.categoria) - 1;
    carrilesRack[idxCarril].enqueue(elegido);
    historialUndo.push(elegido);

    auto it = indiceCatalogo.find(elegido.id);
    if (it != indiceCatalogo.end()) {
        Pedido& item = catalogoGlobal[it->second];
        item.estado = elegido.estado;
        item.tiempoIngresoRack = elegido.tiempoIngresoRack;
    }

    guardarEnCSV();
    return true;
}

bool WarehouseManager::actualizarSimulacion(double tiempoActual, std::string& msgEvento) {
    bool huboCambio = false;

    for (int c = 0; c < 3; c++) {
        if (!carrilesRack[c].estaVacia()) {
            Pedido& frente = carrilesRack[c].peek();
            if (frente.prioridad < 3 &&
                frente.tiempoIngresoRack >= 0.0 &&
                (tiempoActual - frente.tiempoIngresoRack) >= umbralAgingSegundos) {

                int prioAnterior = frente.prioridad;
                frente.prioridad++;
                frente.promocionesAging++;
                frente.tiempoIngresoRack = tiempoActual;

                std::string evento = "Demora en Rack " + frente.categoria + ": Urgencia subio " +
                                     std::to_string(prioAnterior) + " -> " + std::to_string(frente.prioridad);
                frente.ultimoEvento = evento;

                auto it = indiceCatalogo.find(frente.id);
                if (it != indiceCatalogo.end()) {
                    Pedido& item = catalogoGlobal[it->second];
                    item.prioridad = frente.prioridad;
                    item.promocionesAging = frente.promocionesAging;
                    item.tiempoIngresoRack = frente.tiempoIngresoRack;
                    item.ultimoEvento = evento;
                }

                registrarIncidencia(frente, evento);

                msgEvento = "[PRIORIDAD] #" + std::to_string(frente.id) + " (" + frente.descripcion +
                            ") subio a urgencia " + std::to_string(frente.prioridad) + " por tiempo de espera.";
                huboCambio = true;
            }
        }
    }

    for (size_t i = 0; i < flotaRobots.size(); i++) {
        Robot& bot = flotaRobots[i];
        if (bot.estado == "Cargando Lote" && !bot.colaCargaActual.estaVacia()) {
            if ((tiempoActual - bot.tiempoInicioEspera) >= umbralTimeoutRobotSegundos) {
                ejecutarViajeRobot(static_cast<int>(i), true, msgEvento);
                huboCambio = true;
            }
        }
    }

    if (huboCambio) {
        guardarEnCSV();
    }
    return huboCambio;
}

void WarehouseManager::ejecutarViajeRobot(int idxRobot, bool fuePorTimeout, std::string& msgEvento) {
    if (idxRobot < 0 || idxRobot >= static_cast<int>(flotaRobots.size())) return;
    Robot& bot = flotaRobots[idxRobot];
    if (bot.colaCargaActual.estaVacia()) return;

    int paquetesEnViaje = bot.colaCargaActual.size();
    while (!bot.colaCargaActual.estaVacia()) {
        Pedido p = bot.colaCargaActual.dequeue();
        p.estado = "Despachado";
        p.robotAsignado = bot.nombre;

        auto it = indiceCatalogo.find(p.id);
        if (it != indiceCatalogo.end()) {
            Pedido& item = catalogoGlobal[it->second];
            item.estado = "Despachado";
            item.robotAsignado = bot.nombre;
        }

        if (fuePorTimeout) {
            registrarIncidencia(p, "Despacho parcial por tiempo limite en " + bot.nombre);
        }
    }

    bot.entregasTotalesAcumuladas += paquetesEnViaje;
    bot.viajesRealizados++;
    bot.entregasActuales = 0;
    bot.tiempoInicioEspera = 0.0;
    bot.estado = "En Recarga";

    if (fuePorTimeout) {
        msgEvento = bot.nombre + " (" + bot.categoriaAsignada +
                    ") salio con " + std::to_string(paquetesEnViaje) + " repuesto(s).";
    } else {
        msgEvento = bot.nombre + " (" + bot.categoriaAsignada +
                    ") completo lote (" + std::to_string(paquetesEnViaje) + "/" +
                    std::to_string(bot.capacidadMaxima) + ").";
    }
}

bool WarehouseManager::despacharARobot(double tiempoActual, std::string& msgDetalle) {
    if (getCantidadEnRack() == 0 || flotaRobots.empty()) {
        msgDetalle = "Los estantes estan vacios o no hay robots activos.";
        return false;
    }

    int mejorCarril = -1;
    int mejorRobotIdx = -1;
    int mayorPrioridad = -1;

    for (int c = 0; c < 3; c++) {
        if (carrilesRack[c].estaVacia()) continue;
        const Pedido& frente = carrilesRack[c].peek();

        for (size_t r = 0; r < flotaRobots.size(); r++) {
            const Robot& bot = flotaRobots[r];
            if (bot.categoriaAsignada == frente.categoria &&
                bot.estado != "En Recarga" &&
                bot.entregasActuales < bot.capacidadMaxima) {
                if (frente.prioridad > mayorPrioridad) {
                    mayorPrioridad = frente.prioridad;
                    mejorCarril = c;
                    mejorRobotIdx = static_cast<int>(r);
                }
                break;
            }
        }
    }

    if (mejorCarril == -1 || mejorRobotIdx == -1) {
        msgDetalle = "Sin robots disponibles para las categorias en espera.";
        return false;
    }

    Pedido candidato = carrilesRack[mejorCarril].dequeue();
    Robot& bot = flotaRobots[mejorRobotIdx];
    candidato.estado = "En Robot";
    candidato.robotAsignado = bot.nombre;

    if (bot.colaCargaActual.estaVacia()) {
        bot.tiempoInicioEspera = tiempoActual;
        bot.estado = "Cargando Lote";
    }
    bot.colaCargaActual.enqueue(candidato);
    bot.entregasActuales = bot.colaCargaActual.size();

    auto it = indiceCatalogo.find(candidato.id);
    if (it != indiceCatalogo.end()) {
        Pedido& item = catalogoGlobal[it->second];
        item.estado = candidato.estado;
        item.robotAsignado = candidato.robotAsignado;
    }

    msgDetalle = "Repuesto #" + std::to_string(candidato.id) + " -> " + bot.nombre;
    if (bot.entregasActuales >= bot.capacidadMaxima) {
        ejecutarViajeRobot(mejorRobotIdx, false, msgDetalle);
    }

    guardarEnCSV();
    return true;
}

int WarehouseManager::despacharPorLotes(int cantidad, double tiempoActual, std::string& msgDetalle) {
    int procesados = 0;
    std::string ultimoMsg;
    for (int i = 0; i < cantidad; i++) {
        if (despacharARobot(tiempoActual, ultimoMsg)) procesados++;
        else break;
    }
    msgDetalle = (procesados > 0)
        ? ("Lote procesado: " + std::to_string(procesados) + " repuesto(s).")
        : (ultimoMsg.empty() ? "No se pudieron transferir repuestos." : ultimoMsg);
    return procesados;
}

bool WarehouseManager::forzarSalidaRobot(int idxRobot, std::string& msgDetalle) {
    if (idxRobot < 0 || idxRobot >= static_cast<int>(flotaRobots.size())) return false;
    if (flotaRobots[idxRobot].colaCargaActual.estaVacia()) return false;
    ejecutarViajeRobot(idxRobot, false, msgDetalle);
    guardarEnCSV();
    return true;
}

bool WarehouseManager::deshacerAccion() {
    if (historialUndo.empty()) return false;
    Pedido p = historialUndo.top();
    historialUndo.pop();

    int idxCarril = getCarrilPorCategoria(p.categoria) - 1;
    bool removido = false;
    int n = carrilesRack[idxCarril].size();
    for (int i = 0; i < n; i++) {
        Pedido actual = carrilesRack[idxCarril].dequeue();
        if (!removido && actual.id == p.id) {
            removido = true;
        } else {
            carrilesRack[idxCarril].enqueue(actual);
        }
    }

    if (removido) {
        p.estado = "En Espera";
        p.tiempoIngresoRack = -1.0;
        cintaRecepcion.enqueue(p);
        sincronizarCintasPorCategoria();
        auto it = indiceCatalogo.find(p.id);
        if (it != indiceCatalogo.end()) {
            Pedido& item = catalogoGlobal[it->second];
            item.estado = "En Espera";
            item.robotAsignado = "N/A";
            item.tiempoIngresoRack = -1.0;
        }
        guardarEnCSV();
        return true;
    }
    return false;
}

bool WarehouseManager::rastrearPedido(int id, Pedido& pedidoEncontrado, int& posicionEnCola) const {
    posicionEnCola = -1;

    auto it = indiceCatalogo.find(id);
    if (it == indiceCatalogo.end()) return false;

    pedidoEncontrado = catalogoGlobal[it->second];

    if (pedidoEncontrado.estado == "Almacenado") {
        int idxCarril = getCarrilPorCategoria(pedidoEncontrado.categoria) - 1;
        auto vec = carrilesRack[idxCarril].exportarVector();
        for (size_t i = 0; i < vec.size(); i++) {
            if (vec[i].id == id) {
                posicionEnCola = static_cast<int>(i) + 1;
                break;
            }
        }
    }
    return true;
}

void WarehouseManager::generarCargaSimulada(int cantidad) {
    const int totalCatalogo = static_cast<int>(sizeof(REPUESTOS_AUTOPARTES) / sizeof(REPUESTOS_AUTOPARTES[0]));
    int creados = 0;
    while (creados < cantidad) {
        int idAleatorio = 1000 + (rand() % 9000);
        if (!existeID(idAleatorio)) {
            int idxRep = rand() % totalCatalogo;
            std::string desc = REPUESTOS_AUTOPARTES[idxRep].nombre;
            std::string cat = REPUESTOS_AUTOPARTES[idxRep].categoria;
            std::string zona = obtenerZonaPorIndice(rand() % 3);
            std::string sector = obtenerSectorPorIndice(rand() % 3);

            // En Entrada todos ingresan con urgencia base 1; la urgencia opera en Salida
            registrarPedido(idAleatorio, desc, 1, cat, zona, sector);
            creados++;
        }
    }
}

std::vector<std::string> WarehouseManager::sugerirProductos(const std::string& prefijo, size_t limite) const {
    return trieProductos.autocompletar(prefijo, limite);
}

std::vector<std::string> WarehouseManager::sugerirPedidos(const std::string& prefijo, size_t limite) const {
    return trieBusquedaPedidos.autocompletar(prefijo, limite);
}

int WarehouseManager::getTotalTerminosTrie() const {
    return trieProductos.getTotalPalabras() + trieBusquedaPedidos.getTotalPalabras();
}

std::vector<Pedido> WarehouseManager::obtenerDisponiblesPorZona(const std::string& zona) const {
    std::vector<Pedido> resultado;
    auto itZona = diccionarioZonas.find(zona);
    if (itZona == diccionarioZonas.end()) return resultado;

    for (int id : itZona->second) {
        auto itCat = indiceCatalogo.find(id);
        if (itCat == indiceCatalogo.end()) continue;
        const Pedido& p = catalogoGlobal[itCat->second];
        if (p.estado == "Almacenado" || p.estado == "En Espera") {
            resultado.push_back(p);
        }
    }

    // Agrupar por sector cercano (Sector A, Sector B, Sector C) y luego por estado/ID
    std::sort(resultado.begin(), resultado.end(), [](const Pedido& a, const Pedido& b) {
        if (a.sectorDestino != b.sectorDestino) return a.sectorDestino < b.sectorDestino;
        if (a.solicitadoPorMensajero != b.solicitadoPorMensajero) return a.solicitadoPorMensajero > b.solicitadoPorMensajero;
        return a.id < b.id;
    });

    return resultado;
}

bool WarehouseManager::marcarSolicitadoPorMensajero(int idPedido, int idLinea, int urgenciaSalida, double tiempoSolicitud) {
    auto it = indiceCatalogo.find(idPedido);
    if (it == indiceCatalogo.end()) return false;

    Pedido& item = catalogoGlobal[it->second];
    if (item.estado == "Despachado" || item.estado == "En Transito AMR") {
        return false;
    }

    int urgencia = std::clamp(urgenciaSalida, 1, 3);
    int lineaFinal = (idLinea >= 1 && idLinea <= 3) ? idLinea : getLineaPorZona(item.zonaDestino);

    item.solicitadoPorMensajero = true;
    if (item.tiempoSolicitudMensajero < 0.0 && tiempoSolicitud >= 0.0) {
        item.tiempoSolicitudMensajero = tiempoSolicitud;
    }
    item.lineaSalidaAsignada = lineaFinal;
    item.prioridad = std::max(item.prioridad, urgencia);

    if (item.estado == "En Espera") {
        // Si aun estaba en Cinta de Entrada y hay espacio en su estanteria, lo pasamos de una vez
        int idCarril = getCarrilPorCategoria(item.categoria);
        bool movidoARack = false;
        if (getEspaciosLibresCarril(idCarril) > 0) {
            int n = cintaRecepcion.size();
            Pedido elegido;
            for (int i = 0; i < n; i++) {
                Pedido actual = cintaRecepcion.dequeue();
                if (!movidoARack && actual.id == idPedido) {
                    elegido = actual;
                    movidoARack = true;
                } else {
                    cintaRecepcion.enqueue(actual);
                }
            }
            if (movidoARack) {
                elegido.estado = "Almacenado";
                elegido.tiempoIngresoRack = 0.0;
                elegido.solicitadoPorMensajero = true;
                elegido.tiempoSolicitudMensajero = item.tiempoSolicitudMensajero;
                elegido.lineaSalidaAsignada = lineaFinal;
                elegido.prioridad = item.prioridad;
                carrilesRack[idCarril - 1].enqueue(elegido);
                item.estado = "Almacenado";
                item.tiempoIngresoRack = 0.0;
            }
        }
        if (!movidoARack) {
            int n = cintaRecepcion.size();
            for (int i = 0; i < n; i++) {
                Pedido actual = cintaRecepcion.dequeue();
                if (actual.id == idPedido) {
                    actual.solicitadoPorMensajero = true;
                    actual.tiempoSolicitudMensajero = item.tiempoSolicitudMensajero;
                    actual.lineaSalidaAsignada = lineaFinal;
                    actual.prioridad = item.prioridad;
                }
                cintaRecepcion.enqueue(actual);
            }
            sincronizarCintasPorCategoria();
        }
    } else if (item.estado == "Almacenado") {
        int idxCarril = getCarrilPorCategoria(item.categoria) - 1;
        int n = carrilesRack[idxCarril].size();
        for (int i = 0; i < n; i++) {
            Pedido actual = carrilesRack[idxCarril].dequeue();
            if (actual.id == idPedido) {
                actual.solicitadoPorMensajero = true;
                actual.lineaSalidaAsignada = lineaFinal;
                actual.prioridad = item.prioridad;
            }
            carrilesRack[idxCarril].enqueue(actual);
        }
    }

    registrarIncidencia(item, "Pedido por repartidor (" + item.zonaDestino + " / " + item.sectorDestino + ")");
    guardarEnCSV();
    return true;
}

int WarehouseManager::getCantidadEnRack() const {
    return carrilesRack[0].size() + carrilesRack[1].size() + carrilesRack[2].size();
}

int WarehouseManager::getCantidadEnCarril(int idCarril) const {
    int idx = std::clamp(idCarril - 1, 0, 2);
    return carrilesRack[idx].size();
}

int WarehouseManager::getCapacidadPorCarril(int idCarril) const {
    if (capacidadRack <= 3) return 1;
    int capIrregular = std::max(1, (capacidadRack * 15) / 100); // 15%: voluminosos/asimetricos (45 en 300)
    int capPesado    = std::max(1, (capacidadRack * 25) / 100); // 25%: grandes/pesados (75 en 300)
    int capDelicado  = std::max(1, capacidadRack - capPesado - capIrregular); // 60%: compactos (180 en 300)

    if (idCarril == 1) return capDelicado;
    if (idCarril == 2) return capPesado;
    return capIrregular;
}

int WarehouseManager::getEspaciosLibresCarril(int idCarril) const {
    return std::max(0, getCapacidadPorCarril(idCarril) - getCantidadEnCarril(idCarril));
}

int WarehouseManager::getEspaciosLibresTotales() const {
    return getEspaciosLibresCarril(1) + getEspaciosLibresCarril(2) + getEspaciosLibresCarril(3);
}

bool WarehouseManager::hayAlertaCapacidad() const {
    int libresTotales = getEspaciosLibresTotales();
    int umbralMinimo = std::max(1, capacidadRack / 5);
    bool algunRackLleno = (getEspaciosLibresCarril(1) == 0) ||
                          (getEspaciosLibresCarril(2) == 0) ||
                          (getEspaciosLibresCarril(3) == 0);
    return (libresTotales <= umbralMinimo) || (algunRackLleno && getCantidadEnRack() > 0);
}

float WarehouseManager::getPorcentajeOcupacionRack() const {
    if (capacidadRack == 0) return 0.0f;
    return (static_cast<float>(getCantidadEnRack()) / capacidadRack) * 100.0f;
}

void WarehouseManager::getDistribucionPrioridades(int& prio1, int& prio2, int& prio3) const {
    prio1 = 0; prio2 = 0; prio3 = 0;
    for (const auto& p : catalogoGlobal) {
        if (p.prioridad == 1) prio1++;
        else if (p.prioridad == 2) prio2++;
        else if (p.prioridad == 3) prio3++;
    }
}

void WarehouseManager::getDistribucionCategorias(int& delicados, int& pesados, int& irregulares) const {
    delicados = 0; pesados = 0; irregulares = 0;
    for (const auto& p : catalogoGlobal) {
        if (p.categoria == "Delicado") delicados++;
        else if (p.categoria == "Pesado") pesados++;
        else irregulares++;
    }
}

void WarehouseManager::getDistribucionZonas(int& norte, int& centro, int& sur) const {
    norte = 0; centro = 0; sur = 0;
    for (const auto& p : catalogoGlobal) {
        if (p.estado == "Despachado") continue;
        if (p.zonaDestino == "Zona Norte") norte++;
        else if (p.zonaDestino == "Zona Centro") centro++;
        else sur++;
    }
}

void WarehouseManager::reconfigurarParametros(int nuevosRobots, int nuevaCapMaxRobot, int nuevaCapMaxRack) {
    totalRobots = std::max(1, nuevosRobots);
    capacidadRobotDefault = std::max(1, nuevaCapMaxRobot);
    capacidadRack = std::max(3, nuevaCapMaxRack);

    flotaRobots.clear();
    for (int i = 0; i < totalRobots; i++) {
        Robot r;
        r.nombre = "Robot-" + std::to_string(i + 1);
        r.categoriaAsignada = obtenerCategoriaPorIndice(i);
        r.capacidadMaxima = capacidadRobotDefault;
        r.entregasActuales = 0;
        r.entregasTotalesAcumuladas = 0;
        r.viajesRealizados = 0;
        r.tiempoInicioEspera = 0.0;
        r.estado = "Disponible";
        flotaRobots.push_back(r);
    }

    guardarEnCSV();
}

void WarehouseManager::alternarModoTiempo(double tiempoActual) {
    modoTiempoReal = !modoTiempoReal;
    if (modoTiempoReal) {
        umbralAgingSegundos = 120.0;
        umbralTimeoutRobotSegundos = 300.0;
    } else {
        umbralAgingSegundos = 16.0;
        umbralTimeoutRobotSegundos = 25.0;
    }

    for (auto& bot : flotaRobots) {
        if (bot.estado == "Cargando Lote") {
            bot.tiempoInicioEspera = tiempoActual;
        }
    }
}

int WarehouseManager::recargarRobotsFueraDeServicio() {
    int recargados = 0;
    for (auto& bot : flotaRobots) {
        if (bot.estado == "En Recarga") {
            bot.entregasActuales = 0;
            bot.colaCargaActual.limpiar();
            bot.tiempoInicioEspera = 0.0;
            bot.estado = "Disponible";
            recargados++;
        }
    }
    return recargados;
}

bool WarehouseManager::eliminarHistorialYCSV(const std::string& rutaArchivo) {
    cintaRecepcion.limpiar();
    for (int c = 0; c < 3; c++) {
        cintasPorCategoria[c].limpiar();
        carrilesRack[c].limpiar();
    }
    while (!historialUndo.empty()) historialUndo.pop();
    catalogoGlobal.clear();
    indiceCatalogo.clear();
    diccionarioZonas.clear();
    mapaIncidencias.clear();
    ordenIncidencias.clear();
    trieBusquedaPedidos.limpiar();
    trieProductos.limpiar();
    precargarCatalogoTrie();

    for (auto& bot : flotaRobots) {
        bot.colaCargaActual.limpiar();
        bot.entregasActuales = 0;
        bot.entregasTotalesAcumuladas = 0;
        bot.viajesRealizados = 0;
        bot.tiempoInicioEspera = 0.0;
        bot.estado = "Disponible";
    }

    std::remove(rutaArchivo.c_str());
    return true;
}

void WarehouseManager::guardarEnCSV(const std::string& rutaArchivo) {
    try {
        fs::path pathObj(rutaArchivo);
        if (pathObj.has_parent_path()) {
            fs::create_directories(pathObj.parent_path());
        }
    } catch (...) {}

    std::ofstream archivo(rutaArchivo);
    if (!archivo.is_open()) return;

    archivo << "#CONFIG," << totalRobots << "," << capacidadRobotDefault << "," << capacidadRack << "\n";
    archivo << "id,descripcion,prioridad,categoria,estado,robotAsignado,prioridadInicial,promocionesAging,zonaDestino,sectorDestino\n";

    for (const auto& p : catalogoGlobal) {
        archivo << p.id << ","
                << sanitizarCSV(p.descripcion) << ","
                << p.prioridad << ","
                << p.categoria << ","
                << p.estado << ","
                << p.robotAsignado << ","
                << p.prioridadInicial << ","
                << p.promocionesAging << ","
                << sanitizarCSV(p.zonaDestino) << ","
                << sanitizarCSV(p.sectorDestino) << "\n";
    }
    archivo.close();
}

bool WarehouseManager::cargarDesdeCSV(const std::string& rutaArchivo, double tiempoActual) {
    std::ifstream archivo(rutaArchivo);
    if (!archivo.is_open()) return false;

    std::string linea;
    cintaRecepcion.limpiar();
    for (int c = 0; c < 3; c++) {
        cintasPorCategoria[c].limpiar();
        carrilesRack[c].limpiar();
    }
    while (!historialUndo.empty()) historialUndo.pop();
    catalogoGlobal.clear();
    indiceCatalogo.clear();
    diccionarioZonas.clear();
    mapaIncidencias.clear();
    ordenIncidencias.clear();
    trieBusquedaPedidos.limpiar();
    trieProductos.limpiar();
    precargarCatalogoTrie();

    while (std::getline(archivo, linea)) {
        if (linea.empty()) continue;

        if (linea.rfind("#CONFIG", 0) == 0) {
            try {
                std::stringstream ss(linea);
                std::string tag, sRobots, sCapBot, sCapRack;
                std::getline(ss, tag, ',');
                std::getline(ss, sRobots, ',');
                std::getline(ss, sCapBot, ',');
                std::getline(ss, sCapRack, ',');

                if (!sRobots.empty()) totalRobots = std::max(1, std::stoi(sRobots));
                if (!sCapBot.empty()) capacidadRobotDefault = std::max(1, std::stoi(sCapBot));
                if (!sCapRack.empty()) {
                    int capLeida = std::stoi(sCapRack);
                    capacidadRack = (capLeida <= 20) ? 300 : std::max(3, capLeida);
                }

                flotaRobots.clear();
                for (int i = 0; i < totalRobots; i++) {
                    Robot r;
                    r.nombre = "Robot-" + std::to_string(i + 1);
                    r.categoriaAsignada = obtenerCategoriaPorIndice(i);
                    r.capacidadMaxima = capacidadRobotDefault;
                    flotaRobots.push_back(r);
                }
            } catch (...) {}
            continue;
        }

        if (linea.rfind("id,", 0) == 0) continue;

        std::stringstream ss(linea);
        std::vector<std::string> cols;
        std::string item;
        while (std::getline(ss, item, ',')) {
            cols.push_back(item);
        }

        if (cols.size() < 5 || cols[0].empty()) continue;

        Pedido p;
        try {
            p.id = std::stoi(cols[0]);
            if (p.id <= 0 || existeID(p.id)) continue;
            p.descripcion = cols[1].empty() ? "Repuesto Automotriz" : cols[1];
            p.prioridad = std::clamp(std::stoi(cols[2]), 1, 3);

            if (cols.size() >= 6) {
                p.categoria = (cols[3] == "Delicado" || cols[3] == "Pesado" || cols[3] == "Irregular")
                    ? cols[3] : sugerirCategoriaPorRepuesto(p.descripcion);
                p.estado = cols[4];
                p.robotAsignado = cols[5];
                p.prioridadInicial = (cols.size() >= 7 && !cols[6].empty()) ? std::clamp(std::stoi(cols[6]), 1, 3) : p.prioridad;
                p.promocionesAging = (cols.size() >= 8 && !cols[7].empty()) ? std::max(0, std::stoi(cols[7])) : 0;
            } else {
                p.categoria = sugerirCategoriaPorRepuesto(p.descripcion);
                p.estado = cols[3];
                p.robotAsignado = cols[4];
                p.prioridadInicial = p.prioridad;
                p.promocionesAging = 0;
            }
        } catch (...) {
            continue; // Salta cualquier linea corrupta sin cerrar la app
        }

        p.zonaDestino = (cols.size() >= 9 && (cols[8] == "Zona Norte" || cols[8] == "Zona Centro" || cols[8] == "Zona Sur"))
            ? cols[8] : obtenerZonaPorIndice(p.id);
        p.sectorDestino = (cols.size() >= 10 && (cols[9] == "Sector A" || cols[9] == "Sector B" || cols[9] == "Sector C"))
            ? cols[9] : obtenerSectorPorIndice(p.id);

        if (p.estado == "En Robot" || p.estado == "En Transito AMR") {
            p.estado = "Almacenado";
            p.robotAsignado = "N/A";
        }
        p.tiempoIngresoRack = (p.estado == "Almacenado") ? std::max(0.0, tiempoActual) : -1.0;

        if (p.promocionesAging > 0) {
            p.ultimoEvento = "Historial: " + std::to_string(p.promocionesAging) + " ascenso(s) por espera";
        }

        catalogoGlobal.push_back(p);
        indiceCatalogo[p.id] = catalogoGlobal.size() - 1;
        diccionarioZonas[p.zonaDestino].push_back(p.id);

        trieProductos.insertar(p.descripcion);
        trieBusquedaPedidos.insertar(std::to_string(p.id) + " - " + p.descripcion);
        trieBusquedaPedidos.insertar(p.descripcion + " (#" + std::to_string(p.id) + ")");

        if (p.estado == "En Espera") {
            cintaRecepcion.enqueue(p);
        } else if (p.estado == "Almacenado") {
            int idxCarril = getCarrilPorCategoria(p.categoria) - 1;
            carrilesRack[idxCarril].enqueue(p);
        }

        if (p.promocionesAging > 0) {
            registrarIncidencia(p, p.ultimoEvento);
        }
    }
    archivo.close();
    sincronizarCintasPorCategoria();
    return true;
}

void WarehouseManager::sincronizarCintasPorCategoria() {
    for (int c = 0; c < 3; c++) {
        cintasPorCategoria[c].limpiar();
    }
    const auto items = cintaRecepcion.exportarVector();
    for (const auto& p : items) {
        int idx = std::clamp(getCarrilPorCategoria(p.categoria) - 1, 0, 2);
        cintasPorCategoria[idx].enqueue(p);
    }
}

bool WarehouseManager::buscarIncidencia(int idPedido, RegistroIncidencia& salida) const {
    auto it = mapaIncidencias.find(idPedido);
    if (it == mapaIncidencias.end()) return false;
    salida = it->second;
    return true;
}

std::vector<RegistroIncidencia> WarehouseManager::getIncidenciasVector() const {
    std::vector<RegistroIncidencia> lista;
    lista.reserve(ordenIncidencias.size());
    for (int id : ordenIncidencias) {
        auto it = mapaIncidencias.find(id);
        if (it != mapaIncidencias.end()) {
            lista.push_back(it->second);
        }
    }
    return lista;
}

std::vector<Pedido> WarehouseManager::getColaRecepcionVector() const {
    return cintaRecepcion.exportarVector();
}

std::vector<Pedido> WarehouseManager::getCintaCategoriaVector(int idCarril) const {
    int idx = std::clamp(idCarril - 1, 0, 2);
    return cintasPorCategoria[idx].exportarVector();
}

std::vector<Pedido> WarehouseManager::getCarrilRackVector(int idCarril) const {
    int idx = std::clamp(idCarril - 1, 0, 2);
    return carrilesRack[idx].exportarVector();
}

std::vector<Pedido> WarehouseManager::getRackCompletoVector() const {
    std::vector<Pedido> total;
    for (int c = 0; c < 3; c++) {
        auto v = carrilesRack[c].exportarVector();
        total.insert(total.end(), v.begin(), v.end());
    }
    return total;
}

std::vector<Pedido> WarehouseManager::getHistorialUndoVector() const {
    std::stack<Pedido> copia = historialUndo;
    std::vector<Pedido> res;
    while (!copia.empty()) {
        res.push_back(copia.top());
        copia.pop();
    }
    return res;
}

bool WarehouseManager::extraerPedidoDeCarrilParaWES(int idCarrilCategoria, int idPedido, Pedido& pedidoSalida) {
    int idx = std::clamp(idCarrilCategoria - 1, 0, 2);
    if (carrilesRack[idx].estaVacia()) return false;

    bool encontrado = false;
    if (carrilesRack[idx].peek().id == idPedido) {
        pedidoSalida = carrilesRack[idx].dequeue();
        encontrado = true;
    } else {
        int n = carrilesRack[idx].size();
        for (int i = 0; i < n; i++) {
            Pedido actual = carrilesRack[idx].dequeue();
            if (!encontrado && actual.id == idPedido) {
                pedidoSalida = actual;
                encontrado = true;
            } else {
                carrilesRack[idx].enqueue(actual);
            }
        }
    }

    if (!encontrado) return false;

    auto it = indiceCatalogo.find(idPedido);
    if (it != indiceCatalogo.end()) {
        catalogoGlobal[it->second].estado = "En Transito AMR";
    }

    guardarEnCSV();
    return true;
}

bool WarehouseManager::registrarEntregaWES(int idPedido, const std::string& nombreAMR, bool porTimeout, const std::string& detalleEvento) {
    auto it = indiceCatalogo.find(idPedido);
    if (it == indiceCatalogo.end()) return false;

    Pedido& item = catalogoGlobal[it->second];
    item.estado = "Despachado";
    item.robotAsignado = nombreAMR;

    if (porTimeout || item.promocionesAging > 0 || item.solicitadoPorMensajero || !detalleEvento.empty()) {
        std::string evento = detalleEvento.empty()
            ? ("Entregado en linea de salida por " + nombreAMR)
            : detalleEvento;
        registrarIncidencia(item, evento);
    }

    guardarEnCSV();
    return true;
}
