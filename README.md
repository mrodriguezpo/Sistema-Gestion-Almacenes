# Smart Warehouse — Sistema de Gestión Inteligente de Almacenes

Plataforma de escritorio en **C++17 y Raylib** para la gestión integral y simulación operativa de un almacén automatizado de repuestos automotrices. Incluye cinta de ingreso, estanterías escaladas según el volumen físico real (`300` espacios), flota simulada de robots autónomos (AMR) con navegación espacial sobre plano 2D, despacho por zonas de reparto, buscador instantáneo, auditoría completa y persistencia automática en `CSV` / `JSON`.

---

## Descarga directa para Windows (Sin instalar nada)

> **[DESCARGAR SMART WAREHOUSE PARA WINDOWS (ZIP PORTABLE)](https://github.com/mrodriguezpo/Sistema-Gestion-Almacenes/raw/master/dist/SmartWarehouse-Windows-x64.zip)**

El paquete `dist/SmartWarehouse-Windows-x64.zip` incluye el ejecutable compilado en **Release** con enlace estático (`SmartWarehouse/SmartWarehouse.exe`) sin consola negra ni dependencias externas de MinGW, junto a las tipografías requeridas en `SmartWarehouse/assets/`.

### Cómo ejecutarlo en 3 pasos
1. Haz clic en el enlace de **Descargar** de arriba para bajar `SmartWarehouse-Windows-x64.zip`.
2. Haz clic derecho sobre el archivo descargado y elige **Extraer todo...** en cualquier carpeta.
3. Abre la carpeta `SmartWarehouse` extraída y haz **doble clic en `SmartWarehouse.exe`**.

> **Nota de Windows:** Al ser un proyecto académico sin firma digital comercial, Windows Defender SmartScreen puede mostrar una advertencia la primera vez. Haz clic en **"Más información"** → **"Ejecutar de todas formas"**.
> Mantén `SmartWarehouse.exe` dentro de la misma carpeta junto a `assets/` (`arial.ttf` y `arialbd.ttf`), ya que ahí residen las tipografías de la interfaz. Los datos (`data/`) y registros (`logs/`) se generan automáticamente al usar el programa.

---

## Módulos de la Aplicación

La aplicación inicia en **pantalla completa** y en **Modo Normal** (lenguaje operativo claro para el usuario final), organizada en **5 pestañas dedicadas**:

| Pestaña | Tecla | Funcionalidad principal |
| :--- | :---: | :--- |
| **1. Entrada** | `F1` | Registro de repuestos automotrices con ID 100% automático, autocompletado en vivo, clasificación física (`Delicado`, `Pesado`, `Irregular`), zona de entrega y botón **Revertir Último** para deshacer ingresos recientes. |
| **2. Almacén** | `F2` | Monitoreo de los **300 espacios reales** (**60% Delicado = 180 / 25% Pesado = 75 / 15% Irregular = 45**), gestión de flota AMR (`+ Delicado`, `+ Pesado`, `+ Irregular`, `+ Experto`, recarga al 100%) y clic en cualquier estantería para abrir su catálogo filtrado. |
| **3. Salida** | `F3` | Retención de repuestos en estanterías hasta que un repartidor los solicite (`Zona Norte`, `Zona Centro`, `Zona Sur`), con pedidos individuales o por **grupo cercano por sector** priorizados por urgencia y tiempo de espera. |
| **4. Mapa** | `F4` | **Plano operativo interactivo 2D (`20 × 12` celdas = `30m × 18m`)** en vivo con zonas etiquetadas (`ENTRADA`, estanterías, estaciones `CARGA 1 / 2` y muelles `NORTE`, `CENTRO`, `SUR`), robots AMR animados sobre sus rutas, bloqueo/desbloqueo de pasillos por clic izquierdo con recálculo inmediato, indicador de conectividad en tiempo real, capa opcional **Red Mínima** en metros y control **Parada de Emergencia (`E-STOP`)**. |
| **5. Auditoría** | `F5` | **Buscador instantáneo** por nombre o ID, **Catálogo Completo** con filtros y ordenamiento (`Recientes`, `ID`, `Nombre`, `Categoría`, `Zona`), historial de **Demoras y Pedidos** y registro de eventos del sistema. |

---

## Simulación AMR, Mapa Interactivo `[F4]` y `E-STOP`

El proyecto opera **estrictamente como simulador** (sin protocolos ni transporte hacia robots físicos reales):

- **Plano 2D (`20 × 12` celdas de `1.5 m × 1.5 m`):** Cada robot AMR se desplaza de forma continua hacia el acceso de la estantería asignada, transporta el pedido al muelle correspondiente (`Norte`, `Centro` o `Sur`) y, al caer por debajo del umbral de batería (`20%` especialista / `15%` experto), navega físicamente hasta una estación de recarga libre (`Carga 1` o `Carga 2`).
- **Bloqueos en vivo:** Al hacer **clic izquierdo** sobre cualquier pasillo del mapa en `[F4]`, se alterna un bloqueo de mantenimiento. El sistema recalcula al instante las rutas activas de los robots y verifica con **Conjuntos Disjuntos** si todas las zonas críticas siguen conectadas (`100% Conectado` o `ALERTA DE AISLAMIENTO` indicando la zona afectada).
- **Red Mínima:** El botón `Mostrar / Ocultar Red Minima` traza en verde esmeralda la red troncal mínima que conecta las 9 zonas críticas y muestra su longitud total en metros; `Limpiar Bloqueos` restablece todos los pasillos cerrados.
- **Parada de Emergencia (`E-STOP`):** El botón `PARADA EMERGENCIA (E-STOP)` / `REANUDAR OPERACION` detiene de inmediato toda la flota simulada (tanto en modo automático como en paso manual) y registra una alerta en el historial hasta que se reanude la operación.

---

## Atajos de Teclado y Modo Debug

### Controles generales
- `F1` – `F5`: Cambiar entre los 5 módulos (`Entrada`, `Almacén`, `Salida`, `Mapa`, `Auditoría`).
- `F11`: Alternar entre pantalla completa y ventana (`1100x700` adaptativa).
- `ESC`: Cerrar menús emergentes o salir de pantalla completa.
- `M`: Recargar toda la flota de robots al 100%.

### Modo Debug / Sustentación (`Ctrl + D`)
La aplicación oculta las herramientas de prueba por defecto. Presiona **`Ctrl + D`** para activar o desactivar el **Modo Debug**, que habilita:
- Barra superior con controles **`AUTO / MANUAL (Debug)`**, **`ACTIVO / PAUSA (Debug)`**, ajuste fino de velocidad (`-` / `+` sobre una base realista reducida un 30%) y **`+1 Paso (Debug)`** (también con `Espacio`, sincronizado con el avance de los robots en `[F4] Mapa`).
- Botones de prueba en Entrada/Salida (`+ Rafaga 5 (Debug)`, paso manual de cinta o despacho) e ingreso manual de ID.
- Superposición sutil de **nodos y conexiones del grafo (`Debug`)** sobre el plano 2D en `[F4] 4. MAPA`.
- Subpestaña **`Ajustes (Debug)`** en Auditoría con presets rápidos de velocidad (`0.25x` a `4x`), cambio de reloj *Real (2m) / Demo (16s)*, registro en vivo y reinicio completo.

---

## Estructuras de Datos Implementadas (8 Estructuras)

| # | Estructura | Implementación | Uso en el sistema |
| :---: | :--- | :--- | :--- |
| 1 | **Colas FIFO** | `ColaFIFO<T>` propia (`include/ColaFIFO.hpp`) | Cinta de recepción, las 3 estanterías físicas por categoría (`180 / 75 / 45`) y las 3 líneas de entrega de repartidores. |
| 2 | **Pila (LIFO)** | `std::stack<Pedido>` | Historial de últimos ingresos para revertir el movimiento más reciente (`Revertir Último`). |
| 3 | **Arreglos dinámicos** | `std::vector<T>` | Catálogo global ordenado por llegada (`catalogoGlobal`) y gestión dinámica de la flota AMR (`flotaAMR`). |
| 4 | **Árbol de prefijos (Trie)** | `ArbolTrie` propio (`include/ArbolTrie.hpp`) | Autocompletado instantáneo de repuestos automotrices en Entrada y búsqueda en Auditoría. |
| 5 | **Tablas Hash / Diccionarios** | `std::unordered_map` | Acceso `O(1)` por ID (`indiceCatalogo`), agrupación por zonas de reparto (`diccionarioZonas`) e historial de novedades (`mapaIncidencias`). |
| 6 | **Montículo de Prioridad** | `std::priority_queue<TareaSalida>` | Orquestación exclusiva de **Salida** según solicitudes de repartidores, urgencia y aumento progresivo de prioridad por espera (*Aging*). |
| 7 | **Conjuntos Disjuntos (DSU)** | `UnionFind` propio (`include/UnionFind.hpp`) | Compresión de caminos y unión por rango para verificar en `O(α(N))` la conectividad de zonas críticas ante bloqueos y respaldar el algoritmo de Kruskal. |
| 8 | **Grafo Espacial Ponderado** | `GrafoAlmacen` propio (`include/GrafoAlmacen.hpp`, `src/GrafoAlmacen.cpp`) | Modelo del plano `20 × 12` (`30m × 18m`) con lista de adyacencia, ruteo óptimo **A\*** / **Dijkstra** con penalización dinámica por congestión y red troncal mínima con **Kruskal MST**. |

---

## Compilación y Pruebas desde Código Fuente (Desarrolladores)

### Requisitos
- Compilador **C++17** (MinGW-w64 GCC o MSVC).
- **CMake 3.16+**.
- Conexión a internet en la primera configuración para que CMake descargue `nlohmann/json v3.11.3` y `spdlog v1.14.1` (Raylib 6.2 ya viene incluido en `vendor/raylib`).

### Compilación y Ejecución de Pruebas (Windows + MinGW)
```powershell
cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure
.\build\SmartWarehouse.exe
```

También puedes ejecutar directamente el binario de la suite de pruebas integrales:
```powershell
.\build\test_wes.exe
```

---

## Estructura del Repositorio

```text
├── assets/          # Tipografías incluidas para la interfaz
├── data/            # Persistencia automática (inventario.csv)
├── dist/            # Paquete portable listo para descargar en Windows (SmartWarehouse-Windows-x64.zip)
├── docs/            # Documentación académica y manuales del proyecto
├── include/         # Encabezados y estructuras de datos propias (ColaFIFO, ArbolTrie, UnionFind, GrafoAlmacen, etc.)
├── src/             # Código fuente C++ (main.cpp, WarehouseManager.cpp, WESController.cpp, GrafoAlmacen.cpp)
├── tests/           # Suite de pruebas unitarias e integrales (test_wes.cpp)
├── vendor/raylib/   # Librería gráfica Raylib precompilada (MinGW y MSVC)
├── CMakeLists.txt   # Configuración de compilación multiplataforma y CTest
└── README.md
```
