#pragma once
#include <string>
#include <optional>
#include <vector>
#include "Pedido.hpp"

/**
 * @file RobotAMR.hpp
 * @brief Entidad simplificada de Robot AMR para el orquestador WES (arquitectura KISS).
 */

enum class EstadoAMR {
    IDLE,
    VOLVIENDO_A_ESTACION,
    YENDO_A_CINTA,
    GUARDANDO_EN_RACK,
    RECOGIENDO_RACK,
    LLEVANDO_A_SALIDA,
    YENDO_A_RECARGA,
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
    int nodoDestinoRack = -1;  // Casilla exacta de estanteria para guardar/recoger
    double progresoTarea = 0.0; // 0.0 -> 1.0

    // Pose 2D continua y estado de navegacion en GrafoAlmacen
    float posX = 2.0f;                  // Celda X continua (columna)
    float posY = 5.0f;                  // Celda Y continua (fila)
    int nodoActual = 102;               // Nodo actual en GrafoAlmacen (fila * 20 + col)
    std::vector<int> rutaNodos;         // Secuencia de nodos de la ruta activa
    size_t indicePasoRuta = 0;          // Indice actual dentro de rutaNodos
    float progresoSegmento = 0.0f;      // Progreso [0..1] entre rutaNodos[i] y rutaNodos[i+1]
    bool bloqueadoSinRuta = false;      // True si un bloqueo dejo al robot sin ruta valida
    int estacionCargaObjetivo = -1;     // Indice (0..3) de estacion de recarga asignada
    int ticksEsperando = 0;             // Ticks consecutivos esperando por celda ocupada
    int ticksCediendo = 0;              // Cuenta regresiva de maniobra para ceder paso
    bool cediendoPaso = false;          // True mientras ejecuta maniobra de desvio/yield

    int paquetesEntregados = 0;
    int recargasRealizadas = 0;
    double tiempoActivoTotal = 0.0;

    float getPosXMetros() const { return posX * 1.5f; }
    float getPosYMetros() const { return posY * 1.5f; }

    int getTamanoHuella() const {
        if (perfil == PerfilAMR::EXPERTO ||
            categoriaAsignada == "Experto" ||
            categoriaAsignada == "Pesado" ||
            categoriaAsignada == "Irregular") {
            return 2;
        }
        return 1;
    }

    bool puedeAtender(const std::string& categoriaPedido) const {
        if (perfil == PerfilAMR::EXPERTO || categoriaAsignada == "Experto") {
            return true;
        }
        return categoriaAsignada == categoriaPedido;
    }

    const char* getEstadoTexto() const {
        switch (estado) {
            case EstadoAMR::IDLE: return "DISPONIBLE";
            case EstadoAMR::VOLVIENDO_A_ESTACION: return "A ESTACION";
            case EstadoAMR::YENDO_A_CINTA: return "A CINTA";
            case EstadoAMR::GUARDANDO_EN_RACK: return "A ESTANTE";
            case EstadoAMR::RECOGIENDO_RACK: return "RECOGIENDO";
            case EstadoAMR::LLEVANDO_A_SALIDA: return "A SALIDA";
            case EstadoAMR::YENDO_A_RECARGA: return "A RECARGA";
            case EstadoAMR::RECARGANDO: return "RECARGANDO";
        }
        return "DISPONIBLE";
    }
};
