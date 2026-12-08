#pragma once
#include <vector>
#include <queue>
#include <unordered_set>
#include <string>
#include <memory>
#include "WarehouseManager.hpp"
#include "RobotAMR.hpp"
#include "ColaFIFO.hpp"
#include "GrafoAlmacen.hpp"

namespace spdlog { class logger; }

struct TareaSalida {
    int idTarea = 0;
    Pedido pedido;
    int idCarrilRack = 1;    // 1: Delicado, 2: Pesado, 3: Irregular
    int idLineaDestino = 1;  // 1: Zona Norte, 2: Zona Centro, 3: Zona Sur
    double tiempoEspera = 0.0;
    double puntajePrioridad = 0.0;

    bool operator<(const TareaSalida& otra) const {
        return puntajePrioridad < otra.puntajePrioridad;
    }
};

struct LineaMensajero {
    int idLinea = 1;
    std::string nombre;
    std::string zonaAsignada;      // "Zona Norte", "Zona Centro", "Zona Sur"
    ColaFIFO<Pedido> colaEntrega;  // Paquetes listos para retirar en esta linea
    int entregadosAMensajero = 0;
};

struct EventoLogWES {
    double tiempoSim = 0.0;
    std::string nivel = "INFO"; // "INFO", "OK", "WARN", "ALERT"
    std::string mensaje;
};

struct MetricasWES {
    double tiempoSimuladoSeg = 0.0;
    int pedidosCompletados = 0;
    double throughputPorMin = 0.0;
    double utilizacionFlotaPct = 0.0;
    double tiempoEsperaPromedioSeg = 0.0;
    int alertasBateriaEmitidas = 0;
    int totalRecargas = 0;
};

class WESController {
private:
    WarehouseManager& manager;
    std::vector<RobotAMR> flotaAMR;
    std::vector<LineaMensajero> lineasSalida;

    std::priority_queue<TareaSalida> monticuloSalida;
    std::unordered_set<int> pedidosEnCursoAMR;

    std::vector<EventoLogWES> logNotificaciones;
    MetricasWES metricas;

    double w1Urgencia = 15.0;
    double w2AgingEspera = 1.2;
    double bonoMensajero = 500.0;

    bool modoAutomatico = true;
    bool pausado = false;
    float velocidadSim = 1.0f;
    static constexpr float FACTOR_VELOCIDAD_BASE = 0.70f; // Velocidad base realista (-30%)
    int tickActual = 0;
    double acumuladorTick = 0.0;
    double intervaloTickSeg = 0.25;
    double ultimoExportJson = 0.0;
    double sumaTiemposEspera = 0.0;
    int contadorIdTareas = 1;
    int contadorRobots = 0;

    std::shared_ptr<spdlog::logger> logger;

    GrafoAlmacen mapaGrafo;
    ResultadoConectividad cacheConectividad;
    ResultadoKruskal cacheRedMinima;
    bool paradaEmergencia = false;

    void inicializarLogger();
    void inicializarLineasSalida();
    void inicializarFlotaBase();
    void registrarEvento(const std::string& nivel, const std::string& msg);
    void reconstruirMonticuloSalida();
    bool asignarSiguienteDeMonticulo();
    void verificarAlertasBateria();
    std::vector<int> obtenerCeldasHuellaRobot(const RobotAMR& r) const;
    std::vector<int> obtenerNodosOcupadosPorOtros(int idRobotExcluir, bool incluirRutasFuturas = false) const;
    bool huellaLibreParaRobot(int idRobot, int nodoAnchor, int tamHuella) const;
    static int prioridadDerechoPaso(const RobotAMR& r);
    static bool tieneMayorPrioridad(const RobotAMR& a, const RobotAMR& b);
    int calcularNodoFrenteSlot(int idCarril, int slotIdx, int tamHuella) const;
    int obtenerNodoDestinoObjetivo(const RobotAMR& r) const;
    bool recomputarRutaPrimaria(
        RobotAMR& r,
        const std::vector<int>& nodosBloqueados = {},
        bool permitirFallbackSinBloqueos = true,
        bool exigirSiguientePasoLibre = false);
    bool iniciarManiobraCederPaso(
        RobotAMR& cedente,
        const RobotAMR& solicitante,
        bool ignorarCorredorMeta = false,
        const RobotAMR* solicitanteRaiz = nullptr);
    bool cederEnCascada(RobotAMR& bloqueado, const RobotAMR& solicitante, int maxProfundidad = 3);
    bool despejarPuntoCriticoSiIDLE(RobotAMR& r);
    void resolverBloqueoRobot(RobotAMR& r);
    bool iniciarRetornoAEstacion(RobotAMR& r);
    bool iniciarRutaRecarga(RobotAMR& r, bool emitirAlertaSiBloqueado = true);
    bool avanzarRobotEnRuta(RobotAMR& r, float pasoSegmento);
    void recalcularRutasActivasPorBloqueo();
    std::string avanzarUnTickLogico(bool pasoForzado = false);
    void actualizarMetricas();

public:
    explicit WESController(WarehouseManager& warehouseMgr);
    ~WESController();

    void actualizar(float dtReal);
    std::string avanzarPasoManual();

    void setPausado(bool p);
    bool estaPausado() const { return pausado; }
    void alternarPausa() { setPausado(!pausado); }

    void setParadaEmergencia(bool activar);
    bool estaEnParadaEmergencia() const { return paradaEmergencia; }

    bool alternarBloqueoCelda(int fila, int col);
    void limpiarBloqueosMapa();
    const GrafoAlmacen& getGrafoAlmacen() const { return mapaGrafo; }
    const ResultadoConectividad& getConectividadMapa() const { return cacheConectividad; }
    const ResultadoKruskal& getRedMinimaMapa() const { return cacheRedMinima; }

    void setModoAutomatico(bool autoOn);
    bool esModoAutomatico() const { return modoAutomatico; }
    void alternarModoAutomatico() { setModoAutomatico(!modoAutomatico); }

    void rotarVelocidad();
    void setVelocidad(float nuevaVel);
    void ajustarVelocidad(float delta);
    float getVelocidad() const { return velocidadSim; }
    float getVelocidadEfectiva() const { return velocidadSim * FACTOR_VELOCIDAD_BASE; }

    void agregarRobotDinamico(const std::string& categoriaOpcional = "");
    bool eliminarRobot(int idRobot);
    void inyectarRafagaPedidos(int cantidad = 5);
    void forzarAlmacenamientoManual();
    void forzarDespachoCimaMonticulo();
    bool solicitarPaqueteParaMensajero(int idPedido);
    bool solicitarPaqueteRepartidor(int idPedido, int idLinea, int urgenciaSalida = 3);
    int solicitarGrupoCercanoZona(int idLinea, int urgenciaSalida = 3, int maxPaquetes = 3);
    int despacharLineaAMensajero(int idLinea);
    void recargarTodosRobots();
    void reiniciarEstadoWES();
    void exportarMetricasJSON(const std::string& rutaArchivo = "data/wes_metrics.json") const;

    const std::vector<RobotAMR>& getFlotaAMR() const { return flotaAMR; }
    const std::vector<LineaMensajero>& getLineasSalida() const { return lineasSalida; }
    std::vector<TareaSalida> obtenerVistaMonticuloSalida() const;
    const std::vector<EventoLogWES>& getLogNotificaciones() const { return logNotificaciones; }
    const MetricasWES& getMetricas() const { return metricas; }
    int getTickActual() const { return tickActual; }
    double getTiempoSimulado() const { return metricas.tiempoSimuladoSeg; }
};
