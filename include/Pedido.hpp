#pragma once
#include <string>

struct Pedido {
    int id = 0;
    std::string descripcion = "";
    int prioridad = 1;                // 1: Normal, 2: Prioritaria, 3: Urgente (solo en Salida)
    int prioridadInicial = 1;
    std::string categoria = "Pesado"; // "Delicado", "Pesado", "Irregular"
    std::string zonaDestino = "Zona Norte";  // "Zona Norte", "Zona Centro", "Zona Sur"
    std::string sectorDestino = "Sector A";  // "Sector A", "Sector B", "Sector C" (cercania)
    int lineaSalidaAsignada = 0;      // 0: sin asignar, 1..3: linea del repartidor que lo pidio
    std::string estado = "En Espera"; // "En Espera", "Almacenado", "En Transito AMR", "Despachado"
    std::string robotAsignado = "N/A";
    double tiempoIngresoRack = -1.0;  // < 0.0 si aun no ingresa al Rack
    double tiempoSolicitudMensajero = -1.0; // Instante simulado en que el repartidor lo solicito
    int promocionesAging = 0;
    std::string ultimoEvento = "";
    bool solicitadoPorMensajero = false;

    bool operator<(const Pedido& otro) const {
        return prioridad < otro.prioridad; // Criterio de prioridad para Monticulo en Salida
    }
};
