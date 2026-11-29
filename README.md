# Smart Warehouse — Sistema de Gestión Inteligente de Almacenes

Plataforma de escritorio en **C++17 y Raylib** para la gestión de un almacén automatizado de repuestos automotrices con cinta de ingreso, estanterías escaladas según el volumen físico real (`300` espacios), flota de robots autónomos, despacho por zonas de reparto, buscador instantáneo, auditoría completa y persistencia automática en `CSV` / `JSON`.

---

## Descarga directa para Windows (Sin instalar nada)

> **[DESCARGAR SMART WAREHOUSE PARA WINDOWS (ZIP PORTABLE)](https://github.com/mrodriguezpo/Sistema-Gestion-Almacenes/raw/master/dist/SmartWarehouse-Windows-x64.zip)**

### Cómo ejecutarlo en 3 pasos
1. Haz clic en el enlace de **Descargar** de arriba para bajar `SmartWarehouse-Windows-x64.zip`.
2. Haz clic derecho sobre el archivo descargado y elige **Extraer todo...** en cualquier carpeta.
3. Abre la carpeta extraída y haz **doble clic en `SmartWarehouse.exe`**.

> **Nota de Windows:** Al ser un proyecto académico sin firma digital comercial, Windows Defender SmartScreen puede mostrar una advertencia la primera vez. Haz clic en **"Más información"** → **"Ejecutar de todas formas"**.
> No muevas `SmartWarehouse.exe` fuera de su carpeta junto a la subcarpeta `assets/`, ya que ahí están las tipografías de la interfaz. Los datos (`data/`) y registros (`logs/`) se crean automáticamente al usar el programa.

---

## Módulos de la Aplicación

La aplicación inicia directamente en **pantalla completa** y en **Modo Normal** (limpio para el operario final), organizado en **5 pestañas dedicadas**:

| Pestaña | Tecla | Qué puedes hacer |
| :--- | :---: | :--- |
| **1. Entrada** | `F1` | Registrar repuestos automotrices con ID 100% automático, sugerencias de autocompletado en vivo, selección automática de categoría física (`Delicado`, `Pesado`, `Irregular`), zona/sector de entrega y botón **Revertir Último** para deshacer errores de ingreso. |
| **2. Almacén** | `F2` | Monitorear los **300 espacios reales** con matriz visual y barras por volumen (**60% Delicado / 25% Pesado / 15% Irregular**), gestionar la flota de robots autónomos (`+ Delicado`, `+ Pesado`, `+ Irregular`, `+ Experto`, recarga al 100%) y hacer **clic en cualquier estantería** para abrir su catálogo filtrado. |
| **3. Salida** | `F3` | Los repuestos permanecen guardados hasta que un repartidor los solicite. Cada línea (`Zona Norte`, `Zona Centro`, `Zona Sur`) abre un menú para pedir piezas individuales o un **grupo cercano por sector**, priorizando entregas por urgencia y tiempo de espera. |
| **4. Mapa** | `F4` | Vista resumen *(En Desarrollo)* reservada para la simulación espacial 2D con grafos y ruteo de robots en la entrega final. |
| **5. Auditoría** | `F5` | **Buscador instantáneo** por nombre o ID, **Catálogo Completo** con filtros por categoría/estado/zona y ordenamiento (`Recientes`, `ID`, `Nombre`, `Categoría`, `Zona`), e historial de **Demoras y Pedidos**. |

---

## Atajos de Teclado y Modo Debug

### Controles generales
- `F1` – `F5`: Cambiar entre los 5 módulos.
- `F11`: Alternar entre pantalla completa y ventana (`1100x700` adaptativa).
- `ESC`: Cerrar menús emergentes o salir de pantalla completa.
- `M`: Recargar toda la flota de robots al 100%.

### Modo Debug / Sustentación (`Ctrl + D`)
La aplicación oculta las herramientas de prueba por defecto. Presiona **`Ctrl + D`** en cualquier momento para activar o desactivar el **Modo Debug**, que habilita:
- Barra superior con controles **`AUTO / MANUAL (Debug)`**, **`ACTIVO / PAUSA (Debug)`**, ajuste fino de velocidad (`-` / `+` sobre una base realista reducida un 30%) y **`+1 Paso (Debug)`** (también con `Espacio`).
- Botones de prueba en Entrada/Salida (`+ Rafaga 5 (Debug)`, paso manual de cinta o despacho) e ingreso manual de ID.
- Subpestaña **`Ajustes (Debug)`** en Auditoría con presets rápidos de velocidad (`0.25x` a `4x`), cambio de reloj *Real (2m) / Demo (16s)*, registro en vivo y reinicio completo.

---

## Estructuras de Datos Implementadas

| Estructura | Implementación | Uso en el sistema |
| :--- | :--- | :--- |
| **Colas (orden de llegada)** | `ColaFIFO<T>` propia (`include/ColaFIFO.hpp`) | Cinta de recepción, las 3 estanterías físicas por categoría y las 3 líneas de entrega de repartidores. |
| **Pila (reversión)** | `std::stack<Pedido>` | Historial de últimos ingresos para revertir el movimiento más reciente. |
| **Arreglos dinámicos** | `std::vector<T>` | Catálogo global ordenado por llegada y gestión dinámica de la flota de robots. |
| **Árbol de prefijos (Trie)** | `ArbolTrie` propia (`include/ArbolTrie.hpp`) | Autocompletado instantáneo de repuestos automotrices en Entrada y búsqueda en Auditoría. |
| **Tablas Hash / Diccionarios** | `std::unordered_map` | Acceso `O(1)` por ID (`indiceCatalogo`), agrupación por zonas de reparto (`diccionarioZonas`) e historial de novedades (`mapaIncidencias`). |
| **Montículo de Prioridad** | `std::priority_queue<TareaSalida>` | Orquestación de **Salida** según solicitudes de repartidores, urgencia y aumento progresivo de prioridad por espera. |

---

## Compilación desde Código Fuente (Desarrolladores)

### Requisitos
- Compilador **C++17** (MinGW-w64 GCC o MSVC).
- **CMake 3.16+**.
- Conexión a internet en la primera configuración para que CMake descargue `nlohmann/json v3.11.3` y `spdlog v1.14.1` (Raylib 6.2 ya viene incluido en `vendor/raylib`).

### Comandos (Windows + MinGW)
```powershell
cmake -B build -G "MinGW Makefiles"
cmake --build build -j 4
.\build\SmartWarehouse.exe
```

---

## Estructura del Repositorio

```text
├── assets/          # Tipografías incluidas para la interfaz
├── data/            # Persistencia automática (inventario.csv)
├── dist/            # Paquete portable listo para descargar en Windows
├── docs/            # Documentación académica y manuales del proyecto
├── include/         # Encabezados y estructuras de datos propias (ColaFIFO, ArbolTrie, etc.)
├── src/             # Código fuente C++ (main.cpp, WarehouseManager.cpp, WESController.cpp)
├── vendor/raylib/   # Librería gráfica Raylib precompilada (MinGW y MSVC)
├── CMakeLists.txt   # Configuración de compilación multiplataforma
└── README.md
```
