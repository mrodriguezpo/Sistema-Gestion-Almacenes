#pragma once
#include <vector>
#include <string>
#include <stack>
#include <unordered_map>
#include "Pedido.hpp"
#include "ColaFIFO.hpp"
#include "ArbolTrie.hpp"

struct RegistroIncidencia {
    int idPedido = 0;
    std::string descripcion;
    std::string categoria;
    int prioridadInicial = 1;
    int prioridadActual = 1;
    int promocionesAging = 0;
    std::string ultimoEvento;
};

struct Robot {
    std::string nombre;
    std::string categoriaAsignada = "Pesado"; // "Delicado", "Pesado", "Irregular"
    ColaFIFO<Pedido> colaCargaActual;
    int entregasActuales = 0;
    int capacidadMaxima = 3;
    int entregasTotalesAcumuladas = 0;
    int viajesRealizados = 0;
    double tiempoInicioEspera = 0.0;
    std::string estado = "Disponible";
};

class WarehouseManager {
private:
    ColaFIFO<Pedido> cintaRecepcion;          // Cinta general de entrada
    ColaFIFO<Pedido> cintasPorCategoria[3];   // Cintas dedicadas: [0]: Delicado, [1]: Pesado, [2]: Irregular
    ColaFIFO<Pedido> carrilesRack[3];         // [0]: Delicado(1), [1]: Pesado(2), [2]: Irregular(3)
    std::stack<Pedido> historialUndo;         // Pila de reversion
    std::vector<Pedido> catalogoGlobal;       // Orden de llegada para CSV y paginacion
    std::unordered_map<int, size_t> indiceCatalogo;               // Tabla Hash: idPedido -> indice en catalogoGlobal
    std::unordered_map<std::string, std::vector<int>> diccionarioZonas; // Diccionario Hash: zona -> IDs de pedidos
    std::vector<Robot> flotaRobots;

    std::unordered_map<int, RegistroIncidencia> mapaIncidencias;
    std::vector<int> ordenIncidencias;
    ArbolTrie trieProductos;
    ArbolTrie trieBusquedaPedidos;

    int totalRobots;
    int capacidadRack;
    int capacidadRobotDefault;

    bool modoTiempoReal;
    double umbralAgingSegundos;
    double umbralTimeoutRobotSegundos;

    void precargarCatalogoTrie();
    void sincronizarCintasPorCategoria();
    void registrarIncidencia(const Pedido& p, const std::string& evento);
    void ejecutarViajeRobot(int idxRobot, bool fuePorTimeout, std::string& msgEvento);

public:
    WarehouseManager(int cantidadRobots = 3, int capacidadMaximaRack = 300, int capMaxRobot = 3);

    bool actualizarSimulacion(double tiempoActual, std::string& msgEvento);

    bool existeID(int id) const;
    int obtenerSiguienteIdLibre(int inicio = 1001) const;
    bool registrarPedido(int id, const std::string& descripcion, int prioridad,
                         const std::string& categoria = "Pesado",
                         const std::string& zona = "Zona Norte",
                         const std::string& sector = "Sector A");

    bool procesarAlmacenamiento(double tiempoActual);
    bool extraerSiguienteDeCintaParaRobot(const std::string& categoriaPermitida, bool esExperto, Pedido& salida);
    bool depositarPedidoEnRackDesdeRobot(Pedido& p, double tiempoActual);

    bool despacharARobot(double tiempoActual, std::string& msgDetalle);
    int despacharPorLotes(int cantidad, double tiempoActual, std::string& msgDetalle);
    bool forzarSalidaRobot(int idxRobot, std::string& msgDetalle);

    bool deshacerAccion();
    bool rastrearPedido(int id, Pedido& pedidoEncontrado, int& posicionEnCola) const;
    void generarCargaSimulada(int cantidad);

    // Autocompletado Trie de repuestos automotrices y pedidos
    std::vector<std::string> sugerirProductos(const std::string& prefijo, size_t limite = 6) const;
    std::vector<std::string> sugerirPedidos(const std::string& prefijo, size_t limite = 6) const;
    int getTotalTerminosTrie() const;
    static std::string sugerirCategoriaPorRepuesto(const std::string& desc);

    // Consulta en diccionario Hash por zona de reparto (agrupado por sector cercano)
    std::vector<Pedido> obtenerDisponiblesPorZona(const std::string& zona) const;
    bool marcarSolicitadoPorMensajero(int idPedido, int idLinea = 0, int urgenciaSalida = 3, double tiempoSolicitud = -1.0);

    // Estadisticas de almacen y capacidad
    float getPorcentajeOcupacionRack() const;
    void getDistribucionPrioridades(int& prio1, int& prio2, int& prio3) const;
    void getDistribucionCategorias(int& delicados, int& pesados, int& irregulares) const;
    void getDistribucionZonas(int& norte, int& centro, int& sur) const;
    int getCapacidadPorCarril(int idCarril) const;
    int getEspaciosLibresCarril(int idCarril) const;
    int getEspaciosLibresTotales() const;
    bool hayAlertaCapacidad() const;

    void reconfigurarParametros(int nuevosRobots, int nuevaCapMaxRobot, int nuevaCapMaxRack);
    void alternarModoTiempo(double tiempoActual);
    bool esModoTiempoReal() const { return modoTiempoReal; }
    double getUmbralAging() const { return umbralAgingSegundos; }
    double getUmbralTimeoutRobot() const { return umbralTimeoutRobotSegundos; }

    int recargarRobotsFueraDeServicio();
    bool eliminarHistorialYCSV(const std::string& rutaArchivo = "data/inventario.csv");

    void guardarEnCSV(const std::string& rutaArchivo = "data/inventario.csv");
    bool cargarDesdeCSV(const std::string& rutaArchivo = "data/inventario.csv", double tiempoActual = 0.0);

    int getTotalRobots() const { return totalRobots; }
    int getCapacidadRack() const { return capacidadRack; }
    int getCapacidadRobotDefault() const { return capacidadRobotDefault; }
    std::vector<Pedido> getColaRecepcionVector() const;
    std::vector<Pedido> getCintaCategoriaVector(int idCarril) const;
    std::vector<Pedido> getCarrilRackVector(int idCarril) const;
    std::vector<Pedido> getRackCompletoVector() const;
    std::vector<Pedido> getHistorialUndoVector() const;
    const std::vector<Pedido>& getCatalogoGlobal() const { return catalogoGlobal; }
    const std::vector<Robot>& getFlotaRobots() const { return flotaRobots; }
    bool buscarIncidencia(int idPedido, RegistroIncidencia& salida) const;
    std::vector<RegistroIncidencia> getIncidenciasVector() const;
    int getTotalIncidencias() const { return static_cast<int>(mapaIncidencias.size()); }
    int getCantidadEnRecepcion() const { return cintaRecepcion.size(); }
    int getCantidadEnRack() const;
    int getCantidadEnCarril(int idCarril) const;

    static int getCarrilPorCategoria(const std::string& categoria);
    static int getLineaPorZona(const std::string& zona);
    static std::string getNombreCategoriaCarril(int idCarril);

    bool extraerPedidoDeCarrilParaWES(int idCarrilCategoria, int idPedido, Pedido& pedidoSalida);
    bool registrarEntregaWES(int idPedido, const std::string& nombreAMR, bool porTimeout = false, const std::string& detalleEvento = "");
};
