#pragma once
#include <string>
#include <optional>
#include "Pedido.hpp"

/**
 * @file RobotAMR.hpp
 * @brief Entidad simplificada de Robot AMR para el orquestador WES (arquitectura KISS).
 */

enum class EstadoAMR {
    IDLE,
    RECOGIENDO_RACK,
    LLEVANDO_A_SALIDA,
    RECARGANDO
};

enum class PerfilAMR {
    ESTANDAR, // Alerta y recarga automatica al 20%
    EXPERTO   // Multi-categoria optimizado con umbral menor al 15%
};

struct RobotAMR {
    int id = 1;
    std::string nombre = "AMR-1";
    std::string categoriaAsignada = "Delicado"; // "Delicado", "Pesado", "Irregular", "Experto"
    PerfilAMR perfil = PerfilAMR::ESTANDAR;

    double bateria = 100.0;
    double umbralBateriaCarga = 20.0;
    bool alertaBateriaBaja = false;

    EstadoAMR estado = EstadoAMR::IDLE;
    std::optional<Pedido> cargaPedido;

    int idTareaActiva = -1;
    int carrilObjetivo = 1;    // 1: Delicado, 2: Pesado, 3: Irregular
    int idPedidoObjetivo = -1;
    int idLineaDestino = 1;    // 1..3
    double progresoTarea = 0.0; // 0.0 -> 1.0

    int paquetesEntregados = 0;
    int recargasRealizadas = 0;
    double tiempoActivoTotal = 0.0;

    bool puedeAtender(const std::string& categoriaPedido) const {
        if (perfil == PerfilAMR::EXPERTO || categoriaAsignada == "Experto") {
            return true;
        }
        return categoriaAsignada == categoriaPedido;
    }

    const char* getEstadoTexto() const {
        switch (estado) {
            case EstadoAMR::IDLE: return "DISPONIBLE";
            case EstadoAMR::RECOGIENDO_RACK: return "RECOGIENDO";
            case EstadoAMR::LLEVANDO_A_SALIDA: return "A SALIDA";
            case EstadoAMR::RECARGANDO: return "RECARGANDO";
        }
        return "DISPONIBLE";
    }
};
