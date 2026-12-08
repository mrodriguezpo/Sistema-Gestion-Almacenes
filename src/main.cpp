/**
 * @file main.cpp
 * @brief Interfaz KISS en Raylib para Almacen de Repuestos Automotrices (5 Submenus).
 * @details - Inicia en pantalla completa sin bordes; ESC sale de pantalla completa (o cierra popup activo).
 *          - Visualizacion didactica limpia de filas de cinta/estanteria, columna apilada de reversion
 *            y diagrama jerarquico de proximo despacho sin jerga tecnica de estructuras.
 *          - 5 submenus: Entrada, Almacen (robots y estadisticas), Salida (repartidores por zona), Mapa y Auditoria.
 */

#define NOGDI
#define NOUSER

#include <vector>
#include <string>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cctype>
#include <algorithm>
#include "WarehouseManager.hpp"
#include "WESController.hpp"

#if defined(DrawText)
#undef DrawText
#endif

#include "raylib.h"

#if defined(DrawText)
#undef DrawText
#endif

static void DrawTextClean(Font font, const char* text, Vector2 pos, float fontSize, Color color) {
    DrawTextEx(font, text, pos, fontSize, 1.0f, color);
}

static bool DrawBtn(Font font, Rectangle rect, const char* label, Color bg, Color border, Color textCol, float fontSize, Vector2 mousePos) {
    bool hovered = CheckCollisionPointRec(mousePos, rect);
    Color drawBg = hovered ? ColorBrightness(bg, 0.16f) : bg;
    DrawRectangleRounded(rect, 0.16f, 6, drawBg);
    DrawRectangleRoundedLines(rect, 0.16f, 6, hovered ? WHITE : border);

    Vector2 ts = MeasureTextEx(font, label, fontSize, 1.0f);
    float tx = rect.x + (rect.width - ts.x) * 0.5f;
    float ty = rect.y + (rect.height - ts.y) * 0.5f;
    if (tx < rect.x + 6.0f) tx = rect.x + 6.0f;
    DrawTextClean(font, label, { tx, ty }, fontSize, textCol);

    return hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static Color GetCatColor(const std::string& cat) {
    if (cat == "Delicado") return GetColor(0x00ACC1FF);
    if (cat == "Pesado")   return GetColor(0xFB8C00FF);
    if (cat == "Experto")  return GetColor(0xFDD835FF);
    return GetColor(0x9C27B0FF);
}

static Color GetPrioColor(int prio) {
    if (prio == 3) return GetColor(0xE53935FF);
    if (prio == 2) return GetColor(0xFFB300FF);
    return GetColor(0x1E88E5FF);
}

static const char* GetPrioNombre(int prio) {
    if (prio == 3) return "Urgente";
    if (prio == 2) return "Prioritario";
    return "Normal";
}

struct TexturasRepuestos {
    Texture2D motor{};
    Texture2D manguera{};
    Texture2D faro{};
    Texture2D vidrio{};
    Texture2D sensor{};
    Texture2D freno{};
    Texture2D bateria{};
    Texture2D puerta{};
    Texture2D tapa{};
    Texture2D radiador{};
    Texture2D transmision{};
};

static Texture2D CargarTexRepuesto(const char* archivo) {
    const std::string appDir = GetApplicationDirectory();
    const std::string candidatos[4] = {
        std::string("assets/parts/") + archivo,
        std::string("../assets/parts/") + archivo,
        appDir + "assets/parts/" + archivo,
        appDir + "../assets/parts/" + archivo
    };
    Texture2D t{};
    for (const auto& ruta : candidatos) {
        if (FileExists(ruta.c_str())) {
            t = LoadTexture(ruta.c_str());
            if (t.id > 0) {
                SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
                return t;
            }
        }
    }
    return t;
}

static Texture2D ObtenerTexturaRepuesto(const std::string& desc, const TexturasRepuestos& tex) {
    std::string low = desc;
    for (char& ch : low) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    auto has = [&](const char* kw) { return low.find(kw) != std::string::npos; };
    if (has("motor") || has("alternador") || has("compresor") || has("bomba") || has("culata") || has("volante")) return tex.motor;
    if (has("manguera") || has("tubo")) return tex.manguera;
    if (has("faro") || has("stop")) return tex.faro;
    if (has("vidrio") || has("parabrisas") || has("espejo")) return tex.vidrio;
    if (has("sensor") || has("modulo") || has("tablero") || has("pantalla") || has("camara")) return tex.sensor;
    if (has("freno") || has("disco") || has("pastillas") || has("embrague")) return tex.freno;
    if (has("bateria")) return tex.bateria;
    if (has("puerta") || has("parachoques")) return tex.puerta;
    if (has("tapa") || has("capo")) return tex.tapa;
    if (has("radiador")) return tex.radiador;
    return tex.transmision;
}

static void DrawRepuestoIcon(const std::string& desc, Rectangle box, Color accent) {
    std::string low = desc;
    for (char& ch : low) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    auto has = [&](const char* kw) { return low.find(kw) != std::string::npos; };

    const float cx = box.x + box.width * 0.5f;
    const float cy = box.y + box.height * 0.5f;
    const float u = std::min(box.width, box.height) * 0.36f;
    const Color metal = GetColor(0xCFD8DCFF);
    const Color darkMetal = GetColor(0x455A64FF);

    if (has("motor") || has("alternador") || has("compresor") || has("bomba") || has("culata") || has("volante")) {
        // Bloque de motor general con polea y tapa superior
        DrawRectangleRounded({ cx - u * 0.9f, cy - u * 0.5f, u * 1.8f, u * 1.15f }, 0.18f, 4, darkMetal);
        DrawRectangleRoundedLinesEx({ cx - u * 0.9f, cy - u * 0.5f, u * 1.8f, u * 1.15f }, 0.18f, 4, 2.0f, accent);
        DrawRectangleRec({ cx - u * 0.55f, cy - u * 0.85f, u * 1.1f, u * 0.35f }, metal);
        DrawCircleV({ cx + u * 0.32f, cy + u * 0.08f }, u * 0.36f, metal);
        DrawCircleV({ cx + u * 0.32f, cy + u * 0.08f }, u * 0.16f, darkMetal);
        DrawLineEx({ cx - u * 0.65f, cy - u * 0.1f }, { cx - u * 0.2f, cy - u * 0.1f }, 2.2f, accent);
        DrawLineEx({ cx - u * 0.65f, cy + u * 0.25f }, { cx - u * 0.2f, cy + u * 0.25f }, 2.2f, accent);
    } else if (has("manguera") || has("tubo")) {
        // Manguera/tubo curvo en S con abrazaderas
        DrawLineEx({ cx - u * 0.9f, cy - u * 0.55f }, { cx + u * 0.1f, cy - u * 0.55f }, u * 0.32f, darkMetal);
        DrawLineEx({ cx + u * 0.1f, cy - u * 0.55f }, { cx - u * 0.1f, cy + u * 0.55f }, u * 0.32f, darkMetal);
        DrawLineEx({ cx - u * 0.1f, cy + u * 0.55f }, { cx + u * 0.9f, cy + u * 0.55f }, u * 0.32f, darkMetal);
        DrawCircleV({ cx + u * 0.1f, cy - u * 0.55f }, u * 0.16f, darkMetal);
        DrawCircleV({ cx - u * 0.1f, cy + u * 0.55f }, u * 0.16f, darkMetal);
        DrawRectangleRec({ cx - u * 0.95f, cy - u * 0.78f, u * 0.24f, u * 0.46f }, accent);
        DrawRectangleRec({ cx + u * 0.72f, cy + u * 0.32f, u * 0.24f, u * 0.46f }, accent);
    } else if (has("faro") || has("stop")) {
        // Faro optico con haz de luz
        DrawCircleSector({ cx - u * 0.2f, cy }, u * 0.65f, 90.0f, 270.0f, 12, accent);
        DrawRectangleRec({ cx - u * 0.24f, cy - u * 0.65f, u * 0.22f, u * 1.3f }, metal);
        DrawLineEx({ cx + u * 0.18f, cy - u * 0.35f }, { cx + u * 0.9f, cy - u * 0.55f }, 2.2f, GetColor(0xFFF176FF));
        DrawLineEx({ cx + u * 0.18f, cy }, { cx + u * 0.95f, cy }, 2.2f, GetColor(0xFFF176FF));
        DrawLineEx({ cx + u * 0.18f, cy + u * 0.35f }, { cx + u * 0.9f, cy + u * 0.55f }, 2.2f, GetColor(0xFFF176FF));
    } else if (has("vidrio") || has("parabrisas") || has("espejo")) {
        // Vidrio / parabrisas con reflejo diagonal
        DrawRectangleRounded({ cx - u * 0.9f, cy - u * 0.6f, u * 1.8f, u * 1.2f }, 0.22f, 4, GetColor(0x1E3A5FFF));
        DrawRectangleRoundedLinesEx({ cx - u * 0.9f, cy - u * 0.6f, u * 1.8f, u * 1.2f }, 0.22f, 4, 2.2f, accent);
        DrawLineEx({ cx - u * 0.55f, cy + u * 0.32f }, { cx - u * 0.05f, cy - u * 0.35f }, 2.2f, WHITE);
        DrawLineEx({ cx - u * 0.15f, cy + u * 0.32f }, { cx + u * 0.25f, cy - u * 0.25f }, 1.6f, ColorAlpha(WHITE, 0.7f));
    } else if (has("sensor") || has("modulo") || has("tablero") || has("pantalla") || has("camara")) {
        // Electronica / modulo / sensor con pines
        DrawRectangleRounded({ cx - u * 0.7f, cy - u * 0.65f, u * 1.4f, u * 1.3f }, 0.14f, 4, darkMetal);
        DrawRectangleRoundedLinesEx({ cx - u * 0.7f, cy - u * 0.65f, u * 1.4f, u * 1.3f }, 0.14f, 4, 2.0f, accent);
        DrawRectangleRec({ cx - u * 0.38f, cy - u * 0.35f, u * 0.76f, u * 0.7f }, ColorAlpha(accent, 0.35f));
        for (int p = -1; p <= 1; ++p) {
            DrawLineEx({ cx + p * u * 0.36f, cy - u * 0.9f }, { cx + p * u * 0.36f, cy - u * 0.65f }, 2.0f, metal);
            DrawLineEx({ cx + p * u * 0.36f, cy + u * 0.65f }, { cx + p * u * 0.36f, cy + u * 0.9f }, 2.0f, metal);
        }
    } else if (has("freno") || has("disco") || has("pastillas") || has("embrague")) {
        // Disco de freno / embrague con mordaza
        DrawCircleV({ cx, cy }, u * 0.8f, metal);
        DrawCircleV({ cx, cy }, u * 0.32f, darkMetal);
        DrawCircleLinesV({ cx, cy }, u * 0.55f, darkMetal);
        DrawRectangleRounded({ cx + u * 0.3f, cy - u * 0.72f, u * 0.55f, u * 0.72f }, 0.2f, 4, accent);
    } else if (has("bateria")) {
        // Bateria 12V con bornes + y -
        DrawRectangleRounded({ cx - u * 0.85f, cy - u * 0.5f, u * 1.7f, u * 1.15f }, 0.12f, 4, darkMetal);
        DrawRectangleRoundedLinesEx({ cx - u * 0.85f, cy - u * 0.5f, u * 1.7f, u * 1.15f }, 0.12f, 4, 2.0f, accent);
        DrawRectangleRec({ cx - u * 0.58f, cy - u * 0.76f, u * 0.3f, u * 0.26f }, GetColor(0xE53935FF));
        DrawRectangleRec({ cx + u * 0.28f, cy - u * 0.76f, u * 0.3f, u * 0.26f }, metal);
        DrawLineEx({ cx - u * 0.43f, cy + u * 0.08f }, { cx - u * 0.15f, cy + u * 0.08f }, 2.2f, WHITE);
        DrawLineEx({ cx - u * 0.29f, cy - u * 0.06f }, { cx - u * 0.29f, cy + u * 0.22f }, 2.2f, WHITE);
        DrawLineEx({ cx + u * 0.18f, cy + u * 0.08f }, { cx + u * 0.48f, cy + u * 0.08f }, 2.2f, WHITE);
    } else if (has("puerta") || has("tapa") || has("parachoques") || has("capo")) {
        // Carroceria / puerta / tapa
        DrawRectangleRounded({ cx - u * 0.8f, cy - u * 0.75f, u * 1.6f, u * 1.5f }, 0.16f, 4, darkMetal);
        DrawRectangleRoundedLinesEx({ cx - u * 0.8f, cy - u * 0.75f, u * 1.6f, u * 1.5f }, 0.16f, 4, 2.0f, accent);
        DrawRectangleRec({ cx - u * 0.56f, cy - u * 0.55f, u * 1.12f, u * 0.55f }, GetColor(0x1E3A5FFF));
        DrawRectangleRec({ cx + u * 0.25f, cy + u * 0.18f, u * 0.35f, u * 0.14f }, metal);
    } else if (has("radiador")) {
        // Radiador con rejillas de enfriamiento
        DrawRectangleRounded({ cx - u * 0.85f, cy - u * 0.7f, u * 1.7f, u * 1.4f }, 0.1f, 4, darkMetal);
        DrawRectangleRoundedLinesEx({ cx - u * 0.85f, cy - u * 0.7f, u * 1.7f, u * 1.4f }, 0.1f, 4, 2.0f, accent);
        for (int r = -2; r <= 2; ++r) {
            DrawLineEx({ cx - u * 0.65f, cy + r * u * 0.22f }, { cx + u * 0.65f, cy + r * u * 0.22f }, 1.6f, metal);
        }
        DrawRectangleRec({ cx + u * 0.28f, cy - u * 0.9f, u * 0.32f, u * 0.2f }, accent);
    } else {
        // Transmision / suspension / engranaje general
        DrawCircleV({ cx, cy }, u * 0.65f, darkMetal);
        DrawCircleLinesV({ cx, cy }, u * 0.65f, accent);
        DrawCircleV({ cx, cy }, u * 0.26f, metal);
        for (int k = 0; k < 4; ++k) {
            float ang = static_cast<float>(k) * 0.785398f;
            float dx = std::cos(ang) * u * 0.82f;
            float dy = std::sin(ang) * u * 0.82f;
            DrawLineEx({ cx - dx, cy - dy }, { cx + dx, cy + dy }, 2.6f, accent);
        }
    }
}

static Color GetZonaColor(const std::string& zona) {
    if (zona == "Zona Norte")  return GetColor(0x26A69AFF);
    if (zona == "Zona Centro") return GetColor(0x42A5F5FF);
    return GetColor(0xAB47BCFF);
}

static int ExtraerIdDeTexto(const std::string& txt) {
    std::string digitos;
    bool leyendo = false;
    for (unsigned char c : txt) {
        if (std::isdigit(c)) {
            digitos += static_cast<char>(c);
            leyendo = true;
        } else if (leyendo) {
            break;
        }
    }
    if (digitos.empty()) return -1;
    try { return std::stoi(digitos); } catch (...) { return -1; }
}

static void CapturarTexto(char* buf, size_t maxLen, bool soloNumeros, bool* rechazoCaracter = nullptr) {
    int k = GetCharPressed();
    while (k > 0) {
        size_t len = strlen(buf);
        bool valido = soloNumeros ? (k >= '0' && k <= '9') : (k >= 32 && k <= 125);
        if (valido) {
            if (len < maxLen) {
                buf[len] = static_cast<char>(k);
                buf[len + 1] = '\0';
            }
        } else if (soloNumeros && k >= 32 && k <= 125 && rechazoCaracter != nullptr) {
            *rechazoCaracter = true;
        }
        k = GetCharPressed();
    }
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
        size_t len = strlen(buf);
        if (len > 0) buf[len - 1] = '\0';
    }
}

static bool EstaEnPantallaCompleta() {
    return IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) || IsWindowFullscreen();
}

static void SalirDePantallaCompleta() {
    if (IsWindowFullscreen()) {
        ToggleFullscreen();
    } else if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) {
        ToggleBorderlessWindowed();
    }
    int mon = GetCurrentMonitor();
    int mw = GetMonitorWidth(mon);
    int mh = GetMonitorHeight(mon);
    int winW = 1100;
    int winH = 700;
    SetWindowSize(winW, winH);
    if (mw >= winW && mh >= winH) {
        Vector2 mPos = GetMonitorPosition(mon);
        SetWindowPosition(static_cast<int>(mPos.x) + (mw - winW) / 2,
                          static_cast<int>(mPos.y) + (mh - winH) / 2);
    }
}

static void AlternarPantallaCompleta() {
    if (EstaEnPantallaCompleta()) {
        SalirDePantallaCompleta();
    } else {
        ToggleBorderlessWindowed();
    }
}

enum SubmenuPrincipal {
    MENU_ENTRADA = 0,
    MENU_ALMACEN = 1,
    MENU_SALIDA = 2,
    MENU_MAPA = 3,
    MENU_AUDITORIA = 4
};

enum SubtabAuditoria {
    AUD_BUSCADOR = 0,
    AUD_CATALOGO = 1,
    AUD_DEMORAS = 2,
    AUD_AJUSTES = 3
};

int main() {
    srand(static_cast<unsigned int>(time(NULL)));
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1100, 700, "Smart Warehouse - Repuestos Automotrices");
    SetWindowMinSize(1100, 700);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    // Iniciar siempre en pantalla completa sin bordes
    if (!EstaEnPantallaCompleta()) {
        ToggleBorderlessWindowed();
    }

    Font fontReg, fontBold;
    if (FileExists("assets/arial.ttf")) fontReg = LoadFontEx("assets/arial.ttf", 48, NULL, 0);
    else if (FileExists("../assets/arial.ttf")) fontReg = LoadFontEx("../assets/arial.ttf", 48, NULL, 0);
    else fontReg = GetFontDefault();

    if (FileExists("assets/arialbd.ttf")) fontBold = LoadFontEx("assets/arialbd.ttf", 48, NULL, 0);
    else if (FileExists("../assets/arialbd.ttf")) fontBold = LoadFontEx("../assets/arialbd.ttf", 48, NULL, 0);
    else fontBold = fontReg;

    if (fontReg.texture.id > 0) SetTextureFilter(fontReg.texture, TEXTURE_FILTER_BILINEAR);
    if (fontBold.texture.id > 0) SetTextureFilter(fontBold.texture, TEXTURE_FILTER_BILINEAR);

    TexturasRepuestos texRepuestos;
    texRepuestos.motor       = CargarTexRepuesto("motor.png");
    texRepuestos.manguera    = CargarTexRepuesto("manguera.png");
    texRepuestos.faro        = CargarTexRepuesto("faro.png");
    texRepuestos.vidrio      = CargarTexRepuesto("vidrio.png");
    texRepuestos.sensor      = CargarTexRepuesto("sensor.png");
    texRepuestos.freno       = CargarTexRepuesto("freno.png");
    texRepuestos.bateria     = CargarTexRepuesto("bateria.png");
    texRepuestos.puerta      = CargarTexRepuesto("puerta.png");
    texRepuestos.tapa        = CargarTexRepuesto("tapa.png");
    texRepuestos.radiador    = CargarTexRepuesto("radiador.png");
    texRepuestos.transmision = CargarTexRepuesto("transmision.png");

    WarehouseManager manager(3, 300, 3);
    manager.cargarDesdeCSV("data/inventario.csv", 0.0);
    WESController wes(manager);
    if (manager.getCatalogoGlobal().empty()) {
        wes.inyectarRafagaPedidos(12);
    }

    SubmenuPrincipal menuActual = MENU_ENTRADA;
    SubtabAuditoria tabAud = AUD_BUSCADOR;
    bool mostrarGuia = false;
    bool confirmarReset = false;
    int lineaMiniMenu = 0; // 0 = cerrado, 1..3 = mini-menu abierto del repartidor
    int urgenciaRepartidor = 3;
    bool modoDebug = false; // Inicia en Modo Normal; Ctrl+D alterna Modo Debug
    bool mostrarRedMinima = false;
    bool salir = false;

    // Estado de Entrada
    char bufInID[12] = "";
    snprintf(bufInID, sizeof(bufInID), "%d", manager.obtenerSiguienteIdLibre(1001));
    char bufInDesc[48] = "";
    int campoEntrada = 1; // 0 = ID, 1 = Repuesto
    int catSel = 0;       // 0: Delicado, 1: Pesado, 2: Irregular
    int zonaSel = 0;      // 0: Zona Norte, 1: Zona Centro, 2: Zona Sur
    int sectorSel = 0;    // 0: Sector A, 1: Sector B, 2: Sector C
    const char* cats[3] = { "Delicado", "Pesado", "Irregular" };
    const char* zonas[3] = { "Zona Norte", "Zona Centro", "Zona Sur" };
    const char* sectores[3] = { "Sector A", "Sector B", "Sector C" };
    std::string msgEntrada = "";
    Color colMsgEntrada = GREEN;

    // Estado de Almacen (0: Columnas 3 Pisos, 1..3: Piso 1..3, 4: Completa 180/75/45 por defecto)
    int vistaAlmacen = 4;
    int paginaFlota = 0;

    // Estado de Salida
    std::string msgSalida = "";
    Color colMsgSalida = GREEN;

    // Estado de Auditoria
    char bufAudBusq[32] = "";
    bool focusAudBusq = true;
    int paginaCat = 0;
    int filtroCat = 0;    // 0: Todas, 1: Delicado, 2: Pesado, 3: Irregular
    int filtroEstado = 0; // 0: Todos, 1: Almacenado, 2: En Espera, 3: Despachado
    int filtroZona = 0;   // 0: Todas, 1: Zona Norte, 2: Zona Centro, 3: Zona Sur
    int ordenCat = 0;     // 0: Recientes, 1: ID (Asc), 2: Nombre (A-Z), 3: Categoria, 4: Zona
    int paginaInc = 0;
    Pedido pedEncontrado;
    int posEnCola = -1;
    bool hayResultadoBusq = false;
    bool busqSinResultado = false;
    RegistroIncidencia incEncontrada;
    bool hayIncEncontrada = false;

    char bufCfgCap[12] = "";
    snprintf(bufCfgCap, sizeof(bufCfgCap), "%d", manager.getCapacidadRack());
    bool focusCfgCap = false;

    float timerCursor = 0.0f;
    std::string toastDebug = "";
    float timerToastDebug = 0.0f;

    Color bgDark    = GetColor(0x11141BFF);
    Color headerBg  = GetColor(0x191E2AFF);
    Color panelBg   = GetColor(0x161B26FF);
    Color cardBg    = GetColor(0x202736FF);
    Color borderCol = GetColor(0x323E52FF);
    Color textMain  = GetColor(0xF1F5F9FF);
    Color textSub   = GetColor(0x94A3B8FF);
    Color blueCol   = GetColor(0x1E88E5FF);
    Color greenCol  = GetColor(0x2E7D32FF);
    Color amberCol  = GetColor(0xEF6C00FF);
    Color redCol    = GetColor(0xC62828FF);

    while (!WindowShouldClose() && !salir) {
        float dt = GetFrameTime();
        timerCursor += dt;
        if (timerToastDebug > 0.0f) timerToastDebug = std::max(0.0f, timerToastDebug - dt);
        bool cursorVis = (static_cast<int>(timerCursor * 2.4f) % 2 == 0);

        int sw = GetScreenWidth();
        int sh = GetScreenHeight();
        float scale = std::min(static_cast<float>(sw) / 1100.0f, static_cast<float>(sh) / 700.0f);
        if (scale < 0.92f) scale = 0.92f;

        float fHero   = 23.0f * scale;
        float fTitle  = 18.5f * scale;
        float fBody   = 15.5f * scale;
        float fHelper = 13.5f * scale;

        Vector2 mousePos = GetMousePosition();
        wes.actualizar(dt);

        // Alternar Modo Normal / Modo Debug con Ctrl + D (disponible en todo momento)
        bool ctrlPresionado = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        if (ctrlPresionado && IsKeyPressed(KEY_D)) {
            modoDebug = !modoDebug;
            if (!modoDebug) {
                if (tabAud == AUD_AJUSTES) {
                    tabAud = AUD_BUSCADOR;
                    focusCfgCap = false;
                }
                if (!wes.esModoAutomatico()) wes.setModoAutomatico(true);
                if (wes.estaPausado()) wes.setPausado(false);
            }
        }

        // Gestion de tecla ESC y F11 (prioridad: cerrar popup -> salir de pantalla completa)
        bool escConsumido = false;
        if (IsKeyPressed(KEY_F11)) {
            AlternarPantallaCompleta();
        }
        if (IsKeyPressed(KEY_ESCAPE)) {
            if (mostrarGuia) {
                mostrarGuia = false;
                escConsumido = true;
            } else if (confirmarReset) {
                confirmarReset = false;
                escConsumido = true;
            } else if (lineaMiniMenu > 0) {
                lineaMiniMenu = 0;
                escConsumido = true;
            } else if (EstaEnPantallaCompleta()) {
                SalirDePantallaCompleta();
                escConsumido = true;
            }
        }
        (void)escConsumido;

        bool hayPopup = mostrarGuia || confirmarReset || (lineaMiniMenu > 0);
        if (!hayPopup) {
            if (IsKeyPressed(KEY_F1)) menuActual = MENU_ENTRADA;
            if (IsKeyPressed(KEY_F2)) menuActual = MENU_ALMACEN;
            if (IsKeyPressed(KEY_F3)) menuActual = MENU_SALIDA;
            if (IsKeyPressed(KEY_F4)) menuActual = MENU_MAPA;
            if (IsKeyPressed(KEY_F5)) menuActual = MENU_AUDITORIA;

            bool escribiendo = (menuActual == MENU_ENTRADA) ||
                               (menuActual == MENU_AUDITORIA && tabAud == AUD_BUSCADOR && focusAudBusq) ||
                               (menuActual == MENU_AUDITORIA && tabAud == AUD_AJUSTES && focusCfgCap);
            if (!escribiendo) {
                if (modoDebug) {
                    if (IsKeyPressed(KEY_P)) wes.alternarPausa();
                    if (IsKeyPressed(KEY_A)) wes.alternarModoAutomatico();
                    if (IsKeyPressed(KEY_V)) wes.rotarVelocidad();
                    if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) wes.ajustarVelocidad(-0.25f);
                    if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) wes.ajustarVelocidad(+0.25f);
                    if (IsKeyPressed(KEY_SPACE)) {
                        toastDebug = wes.avanzarPasoManual();
                        timerToastDebug = 3.5f;
                    }
                }
                if (IsKeyPressed(KEY_M)) wes.recargarTodosRobots();
            }
        }

        BeginDrawing();
        ClearBackground(bgDark);

        // =========================================================================
        // 1. BARRA SUPERIOR GLOBAL
        // =========================================================================
        float headerH = 54.0f * scale;
        DrawRectangle(0, 0, sw, static_cast<int>(headerH), headerBg);
        DrawRectangle(0, static_cast<int>(headerH) - 2, sw, 2, modoDebug ? amberCol : borderCol);

        DrawTextClean(fontBold, "SMART WAREHOUSE", { 16 * scale, 14 * scale }, fHero, textMain);

        float gx = 246 * scale;
        if (!modoDebug) {
            DrawTextClean(fontReg, TextFormat("Modo Normal  |  Vel %.2fx  |  Ctrl+D: Modo Debug", wes.getVelocidad()),
                { gx, 18 * scale }, fHelper, textSub);
        } else {
            Rectangle rBtnAuto = { gx, 9 * scale, 132 * scale, 36 * scale };
            if (DrawBtn(fontBold, rBtnAuto, wes.esModoAutomatico() ? "AUTO (Debug)" : "MANUAL (Debug)",
                wes.esModoAutomatico() ? greenCol : amberCol, borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                wes.alternarModoAutomatico();
            }

            Rectangle rBtnPausa = { rBtnAuto.x + rBtnAuto.width + 5 * scale, 9 * scale, 114 * scale, 36 * scale };
            if (DrawBtn(fontBold, rBtnPausa, wes.estaPausado() ? "PAUSA (Debug)" : "ACTIVO (Debug)",
                wes.estaPausado() ? redCol : blueCol, borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                wes.alternarPausa();
            }

            Rectangle rBtnVelMenos = { rBtnPausa.x + rBtnPausa.width + 5 * scale, 9 * scale, 30 * scale, 36 * scale };
            if (DrawBtn(fontBold, rBtnVelMenos, "-", cardBg, borderCol, textMain, fBody, mousePos) && !hayPopup) {
                wes.ajustarVelocidad(-0.25f);
            }

            Rectangle rBtnVel = { rBtnVelMenos.x + rBtnVelMenos.width + 3 * scale, 9 * scale, 96 * scale, 36 * scale };
            if (DrawBtn(fontBold, rBtnVel, TextFormat("Vel %.2fx", wes.getVelocidad()),
                cardBg, blueCol, textMain, fHelper, mousePos) && !hayPopup) {
                wes.rotarVelocidad();
            }

            Rectangle rBtnVelMas = { rBtnVel.x + rBtnVel.width + 3 * scale, 9 * scale, 30 * scale, 36 * scale };
            if (DrawBtn(fontBold, rBtnVelMas, "+", cardBg, borderCol, textMain, fBody, mousePos) && !hayPopup) {
                wes.ajustarVelocidad(+0.25f);
            }

            Rectangle rBtnPaso = { rBtnVelMas.x + rBtnVelMas.width + 5 * scale, 9 * scale, 122 * scale, 36 * scale };
            if (DrawBtn(fontBold, rBtnPaso, "+1 Paso (Debug)",
                (!wes.esModoAutomatico() || wes.estaPausado()) ? amberCol : cardBg, borderCol, textMain, fHelper, mousePos) && !hayPopup) {
                toastDebug = wes.avanzarPasoManual();
                timerToastDebug = 3.5f;
            }
        }

        Rectangle rBtnSalir = { sw - 86 * scale, 9 * scale, 74 * scale, 36 * scale };
        Rectangle rBtnGuia  = { rBtnSalir.x - 96 * scale, 9 * scale, 88 * scale, 36 * scale };
        Rectangle rBtnFull  = { rBtnGuia.x - 116 * scale, 9 * scale, 108 * scale, 36 * scale };
        if (DrawBtn(fontBold, rBtnFull, EstaEnPantallaCompleta() ? "[F11] Ventana" : "[F11] Full",
            cardBg, borderCol, textMain, fHelper, mousePos) && !hayPopup) {
            AlternarPantallaCompleta();
        }
        if (DrawBtn(fontBold, rBtnGuia, "[?] Ayuda", cardBg, blueCol, textMain, fHelper, mousePos) && !hayPopup) {
            mostrarGuia = true;
        }
        if (DrawBtn(fontBold, rBtnSalir, "Salir", redCol, borderCol, WHITE, fHelper, mousePos)) {
            salir = true;
        }

        // =========================================================================
        // 2. BARRA DE 5 SUBMENUS DEDICADOS (KISS)
        // =========================================================================
        float tabY = headerH + 8 * scale;
        float tabH = 44 * scale;
        float pad = 12 * scale;
        float tabW = (sw - pad * 6.0f) / 5.0f;
        const char* titulosTabs[5] = {
            "[F1] 1. ENTRADA",
            "[F2] 2. ALMACEN",
            "[F3] 3. SALIDA",
            "[F4] 4. MAPA",
            "[F5] 5. AUDITORIA"
        };

        for (int t = 0; t < 5; t++) {
            Rectangle rTab = { pad + t * (tabW + pad), tabY, tabW, tabH };
            bool activo = (static_cast<int>(menuActual) == t);
            if (DrawBtn(fontBold, rTab, titulosTabs[t],
                activo ? blueCol : cardBg, activo ? WHITE : borderCol, WHITE, fBody, mousePos) && !hayPopup) {
                menuActual = static_cast<SubmenuPrincipal>(t);
            }
        }

        float bodyY = tabY + tabH + 10 * scale;
        float bodyH = sh - bodyY - 12 * scale;
        float bodyW = sw - pad * 2.0f;

        // =========================================================================
        // SUBMENU 1: ENTRADA (REPUESTOS DE CARROS + CINTA HORIZONTAL + PILA VERTICAL)
        // =========================================================================
        if (menuActual == MENU_ENTRADA) {
            float leftW = bodyW * 0.47f;
            float rightW = bodyW - leftW - pad;

            Rectangle rLeft = { pad, bodyY, leftW, bodyH };
            Rectangle rRight = { pad + leftW + pad, bodyY, rightW, bodyH };
            DrawRectangleRounded(rLeft, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rLeft, 0.02f, 6, borderCol);
            DrawRectangleRounded(rRight, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rRight, 0.02f, 6, borderCol);

            // --- PANEL IZQUIERDO: INGRESO DE REPUESTO ---
            DrawTextClean(fontBold, "INGRESO DE REPUESTOS AUTOMOTRICES", { rLeft.x + 16 * scale, rLeft.y + 12 * scale }, fTitle, GetColor(0x64B5F6FF));
            DrawTextClean(fontReg, "Escanee el repuesto, su categoria fisica y la zona de envio.", { rLeft.x + 16 * scale, rLeft.y + 38 * scale }, fHelper, textSub);

            if (modoDebug) {
                DrawTextClean(fontBold, "Codigo / ID Numerico (Debug):", { rLeft.x + 16 * scale, rLeft.y + 64 * scale }, fBody, textMain);
                Rectangle rInID = { rLeft.x + 16 * scale, rLeft.y + 88 * scale, leftW - 158 * scale, 36 * scale };
                Rectangle rBtnAutoID = { rInID.x + rInID.width + 10 * scale, rInID.y, 116 * scale, 36 * scale };
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, rInID) && !hayPopup) campoEntrada = 0;
                DrawRectangleRec(rInID, campoEntrada == 0 ? cardBg : headerBg);
                DrawRectangleLinesEx(rInID, 2.0f, campoEntrada == 0 ? blueCol : borderCol);
                if (strlen(bufInID) == 0) {
                    const char* phID = (campoEntrada == 0 && cursorVis) ? "| Solo numeros (ej: 1001)" : "Solo numeros (ej: 1001)";
                    DrawTextClean(fontReg, phID, { rInID.x + 10 * scale, rInID.y + 9 * scale }, fHelper, textSub);
                } else {
                    std::string sID = bufInID;
                    if (campoEntrada == 0 && cursorVis) sID += "|";
                    DrawTextClean(fontBold, sID.c_str(), { rInID.x + 10 * scale, rInID.y + 8 * scale }, fBody, textMain);
                }

                if (DrawBtn(fontBold, rBtnAutoID, "Auto ID (Debug)", cardBg, blueCol, textMain, 12.0f * scale, mousePos) && !hayPopup) {
                    int baseAuto = 1001;
                    if (strlen(bufInID) > 0) {
                        try {
                            int actualID = std::stoi(bufInID);
                            if (actualID >= 1001) baseAuto = actualID + 1;
                        } catch (...) {}
                    }
                    int nuevoID = manager.obtenerSiguienteIdLibre(baseAuto);
                    snprintf(bufInID, sizeof(bufInID), "%d", nuevoID);
                    campoEntrada = 1;
                    msgEntrada = "ID automatico asignado: #" + std::to_string(nuevoID);
                    colMsgEntrada = GetColor(0x90CAF9FF);
                }
            } else {
                campoEntrada = 1;
            }

            float descLblY = modoDebug ? (rLeft.y + 132 * scale) : (rLeft.y + 68 * scale);
            float descBoxY = modoDebug ? (rLeft.y + 156 * scale) : (rLeft.y + 92 * scale);
            DrawTextClean(fontBold, "Nombre del Repuesto:", { rLeft.x + 16 * scale, descLblY }, fBody, textMain);
            Rectangle rInDesc = { rLeft.x + 16 * scale, descBoxY, leftW - 32 * scale, 36 * scale };
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, rInDesc) && !hayPopup) campoEntrada = 1;
            DrawRectangleRec(rInDesc, campoEntrada == 1 ? cardBg : headerBg);
            DrawRectangleLinesEx(rInDesc, 2.0f, campoEntrada == 1 ? blueCol : borderCol);
            std::string sDesc = bufInDesc;
            if (campoEntrada == 1 && cursorVis) sDesc += "|";
            DrawTextClean(fontBold, sDesc.empty() ? "Ej: Motor, Perilla, Manguera, Puerta..." : sDesc.c_str(),
                { rInDesc.x + 10 * scale, rInDesc.y + 8 * scale }, fHelper, sDesc.empty() ? textSub : textMain);

            if (!hayPopup) {
                if (modoDebug && IsKeyPressed(KEY_TAB)) campoEntrada = (campoEntrada == 0) ? 1 : 0;
                if (modoDebug && campoEntrada == 0) {
                    bool rechazoNoNum = false;
                    CapturarTexto(bufInID, 8, true, &rechazoNoNum);
                    if (rechazoNoNum) {
                        msgEntrada = "El ID solo acepta numeros (ej: 1001). Use 'Auto ID' para generarlo.";
                        colMsgEntrada = amberCol;
                    }
                } else {
                    CapturarTexto(bufInDesc, 36, false);
                }
            }

            // Sugerencias en vivo del catalogo de repuestos
            auto sugerencias = manager.sugerirProductos(bufInDesc, 4);
            float sugY = rInDesc.y + 42 * scale;
            float sugW = (leftW - 42 * scale) / 2.0f;
            for (size_t i = 0; i < sugerencias.size() && i < 4; i++) {
                float sxChip = rLeft.x + 16 * scale + (i % 2) * (sugW + 10 * scale);
                float syChip = sugY + (i / 2) * 32 * scale;
                Rectangle rChip = { sxChip, syChip, sugW, 28 * scale };
                if (DrawBtn(fontReg, rChip, sugerencias[i].c_str(), GetColor(0x1E293BFF), blueCol, GetColor(0x90CAF9FF), fHelper, mousePos) && !hayPopup) {
                    snprintf(bufInDesc, sizeof(bufInDesc), "%s", sugerencias[i].c_str());
                    std::string catSug = WarehouseManager::sugerirCategoriaPorRepuesto(sugerencias[i]);
                    if (catSug == "Delicado") catSel = 0;
                    else if (catSug == "Pesado") catSel = 1;
                    else catSel = 2;
                }
            }

            // Categoria Fisica
            float catY = sugY + 70 * scale;
            DrawTextClean(fontBold, "Categoria Fisica:", { rLeft.x + 16 * scale, catY }, fBody, textMain);
            float b3W = (leftW - 52 * scale) / 3.0f;
            for (int c = 0; c < 3; c++) {
                Rectangle rC = { rLeft.x + 16 * scale + c * (b3W + 10 * scale), catY + 22 * scale, b3W, 36 * scale };
                if (DrawBtn(fontBold, rC, cats[c], catSel == c ? GetCatColor(cats[c]) : cardBg,
                    catSel == c ? WHITE : borderCol, WHITE, fBody, mousePos) && !hayPopup) {
                    catSel = c;
                }
            }

            // Zona de Envio y Sector Cercano (sin urgencia en Entrada)
            float znY = catY + 66 * scale;
            DrawTextClean(fontBold, "Zona de Destino:", { rLeft.x + 16 * scale, znY }, fBody, textMain);
            for (int z = 0; z < 3; z++) {
                Rectangle rZ = { rLeft.x + 16 * scale + z * (b3W + 10 * scale), znY + 22 * scale, b3W, 34 * scale };
                if (DrawBtn(fontBold, rZ, zonas[z], zonaSel == z ? GetZonaColor(zonas[z]) : cardBg,
                    zonaSel == z ? WHITE : borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                    zonaSel = z;
                }
            }

            float secY = znY + 64 * scale;
            DrawTextClean(fontBold, "Sector de Entrega (Cercania):", { rLeft.x + 16 * scale, secY }, fBody, textMain);
            for (int s = 0; s < 3; s++) {
                Rectangle rS = { rLeft.x + 16 * scale + s * (b3W + 10 * scale), secY + 22 * scale, b3W, 32 * scale };
                if (DrawBtn(fontBold, rS, sectores[s], sectorSel == s ? blueCol : cardBg,
                    sectorSel == s ? WHITE : borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                    sectorSel = s;
                }
            }

            if (!msgEntrada.empty()) {
                DrawTextClean(fontBold, msgEntrada.c_str(), { rLeft.x + 16 * scale, secY + 62 * scale }, fHelper, colMsgEntrada);
            }

            float actY = rLeft.y + rLeft.height - 54 * scale;
            float b2W = modoDebug ? ((leftW - 42 * scale) * 0.56f) : (leftW - 32 * scale);
            float b2W2 = (leftW - 42 * scale) - b2W;
            Rectangle rBtnReg = { rLeft.x + 16 * scale, actY, b2W, 42 * scale };
            Rectangle rBtnRaf = { rBtnReg.x + b2W + 10 * scale, actY, b2W2, 42 * scale };

            auto registrar = [&]() {
                if (strlen(bufInDesc) == 0) {
                    msgEntrada = "Ingrese el nombre del repuesto.";
                    colMsgEntrada = GetColor(0xFF8A80FF);
                    return;
                }
                if (!modoDebug || strlen(bufInID) == 0) {
                    snprintf(bufInID, sizeof(bufInID), "%d", manager.obtenerSiguienteIdLibre(1001));
                }
                int idN = 0;
                try { idN = std::stoi(bufInID); } catch (...) { idN = 0; }
                if (idN <= 0) {
                    msgEntrada = "El ID debe ser mayor que 0.";
                    colMsgEntrada = GetColor(0xFF8A80FF);
                    return;
                }
                // Urgencia inicial siempre base 1; la urgencia aplica en Salida
                if (manager.registrarPedido(idN, bufInDesc, 1, cats[catSel], zonas[zonaSel], sectores[sectorSel])) {
                    msgEntrada = "Repuesto #" + std::to_string(idN) + " agregado a cinta (" + std::string(zonas[zonaSel]) + ").";
                    colMsgEntrada = GetColor(0x81C784FF);
                    snprintf(bufInID, sizeof(bufInID), "%d", manager.obtenerSiguienteIdLibre(idN + 1));
                    bufInDesc[0] = '\0';
                } else {
                    msgEntrada = "El ID #" + std::to_string(idN) + " ya existe.";
                    colMsgEntrada = GetColor(0xFF8A80FF);
                }
            };

            if (!hayPopup && (DrawBtn(fontBold, rBtnReg, "INGRESAR A CINTA", greenCol, WHITE, WHITE, fBody, mousePos) || IsKeyPressed(KEY_ENTER))) {
                registrar();
            }
            if (modoDebug && !hayPopup && DrawBtn(fontBold, rBtnRaf, "+ Rafaga 5 (Debug)", blueCol, WHITE, WHITE, fBody, mousePos)) {
                wes.inyectarRafagaPedidos(5);
                msgEntrada = "Se generaron 5 repuestos variados en la cinta.";
                colMsgEntrada = GetColor(0x81C784FF);
            }

            // --- PANEL DERECHO: VISUALIZACION DIDACTICA DE CINTA (COLA HORIZONTAL) Y REVERSION (PILA VERTICAL) ---
            DrawTextClean(fontBold, "FLUJO DE RECEPCION Y REVERSION", { rRight.x + 16 * scale, rRight.y + 12 * scale }, fTitle, GetColor(0xFFB74DFF));

            // 1) 3 Cintas Dedicadas por Categoria (Delicado, Pesado, Irregular)
            float cintaH = modoDebug ? 212.0f * scale : 170.0f * scale;
            Rectangle rCintaBox = { rRight.x + 16 * scale, rRight.y + 42 * scale, rightW - 32 * scale, cintaH };
            DrawRectangleRounded(rCintaBox, 0.06f, 6, cardBg);
            DrawRectangleRoundedLines(rCintaBox, 0.06f, 6, amberCol);

            auto cintaTotalVec = manager.getColaRecepcionVector();
            DrawTextClean(fontBold, TextFormat("Cintas de Escaneo por Tipo: %d en fila  (Sale primero ->)", static_cast<int>(cintaTotalVec.size())),
                { rCintaBox.x + 12 * scale, rCintaBox.y + 8 * scale }, fBody, textMain);

            float beltStartY = rCintaBox.y + 34 * scale;
            float beltRowH = 40.0f * scale;
            float beltLblW = 108.0f * scale;
            int slotsCinta = 4;
            float slotAreaW = rCintaBox.width - 24 * scale - beltLblW - 8 * scale;
            float slotCW = (slotAreaW - (slotsCinta - 1) * 5 * scale) / slotsCinta;

            for (int c = 1; c <= 3; c++) {
                std::string nomCat = WarehouseManager::getNombreCategoriaCarril(c);
                Color cCat = GetCatColor(nomCat);
                auto cintaCat = manager.getCintaCategoriaVector(c);
                float by = beltStartY + (c - 1) * (beltRowH + 4 * scale);

                DrawRectangleRounded({ rCintaBox.x + 12 * scale, by, beltLblW, beltRowH }, 0.16f, 4, ColorAlpha(cCat, 0.20f));
                DrawRectangleRoundedLinesEx({ rCintaBox.x + 12 * scale, by, beltLblW, beltRowH }, 0.16f, 4, 1.2f, cCat);
                DrawTextClean(fontBold, TextFormat("%s (%d)", nomCat.c_str(), static_cast<int>(cintaCat.size())),
                    { rCintaBox.x + 18 * scale, by + 11 * scale }, 12.0f * scale, cCat);

                for (int i = 0; i < slotsCinta; i++) {
                    Rectangle rSlot = {
                        rCintaBox.x + 12 * scale + beltLblW + 8 * scale + i * (slotCW + 5 * scale),
                        by,
                        slotCW,
                        beltRowH
                    };
                    bool occ = (i < static_cast<int>(cintaCat.size()));
                    Color sCol = occ ? cCat : headerBg;
                    DrawRectangleRounded(rSlot, 0.16f, 4, sCol);
                    DrawRectangleRoundedLines(rSlot, 0.16f, 4, (i == 0 && occ) ? WHITE : borderCol);
                    if (occ) {
                        DrawTextClean(fontBold, TextFormat("#%d", cintaCat[i].id),
                            { rSlot.x + 6 * scale, rSlot.y + 4 * scale }, 11.5f * scale, WHITE);
                        DrawTextClean(fontReg, cintaCat[i].descripcion.substr(0, 7).c_str(),
                            { rSlot.x + 6 * scale, rSlot.y + 20 * scale }, 10.0f * scale, ColorAlpha(WHITE, 0.9f));
                    } else {
                        DrawTextClean(fontReg, "Libre",
                            { rSlot.x + 10 * scale, rSlot.y + 12 * scale }, 11.0f * scale, textSub);
                    }
                }
            }

            if (modoDebug && DrawBtn(fontBold, { rCintaBox.x + 12 * scale, rCintaBox.y + 168 * scale, rCintaBox.width - 24 * scale, 34 * scale },
                "Enviar Primero a Estanteria -> (Debug)", blueCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                wes.forzarAlmacenamientoManual();
            }

            // 2) Parte inferior derecha dividida: Izq = Destino en 3 Estanterias | Der = Columna Apilada Vertical (Ultimo arriba)
            float lowY = rCintaBox.y + rCintaBox.height + 12 * scale;
            float lowH = rRight.y + rRight.height - lowY - 12 * scale;
            float racksW = (rightW - 44 * scale) * 0.58f;
            float pilaW  = (rightW - 44 * scale) - racksW;

            // 3 Estanterias compactas como filas horizontales
            Rectangle rRkResumen = { rRight.x + 16 * scale, lowY, racksW, lowH };
            DrawRectangleRounded(rRkResumen, 0.05f, 6, cardBg);
            DrawRectangleRoundedLines(rRkResumen, 0.05f, 6, borderCol);
            DrawTextClean(fontBold, "Destino por Categoria:", { rRkResumen.x + 12 * scale, rRkResumen.y + 10 * scale }, fBody, textMain);

            float rowRkH = (lowH - 48 * scale) / 3.0f;
            for (int c = 1; c <= 3; c++) {
                std::string nomCat = WarehouseManager::getNombreCategoriaCarril(c);
                Color cCat = GetCatColor(nomCat);
                int ocupC = manager.getCantidadEnCarril(c);
                int capC  = manager.getCapacidadPorCarril(c);
                int pctC  = (capC > 0) ? static_cast<int>((static_cast<float>(ocupC) / static_cast<float>(capC)) * 100.0f + 0.5f) : 0;
                float ry  = rRkResumen.y + 38 * scale + (c - 1) * rowRkH;

                DrawTextClean(fontBold, TextFormat("%s: %d / %d (%d%%)", nomCat.c_str(), ocupC, capC, pctC),
                    { rRkResumen.x + 12 * scale, ry }, fHelper, cCat);

                float ratioC = (capC > 0) ? std::clamp(static_cast<float>(ocupC) / static_cast<float>(capC), 0.0f, 1.0f) : 0.0f;
                Rectangle rBarC = { rRkResumen.x + 12 * scale, ry + 20 * scale, rRkResumen.width - 24 * scale, 12 * scale };
                DrawRectangleRounded(rBarC, 0.5f, 4, headerBg);
                DrawRectangleRoundedLines(rBarC, 0.5f, 4, borderCol);
                if (ratioC > 0.0f) {
                    Rectangle rFillC = { rBarC.x, rBarC.y, std::max(6 * scale, rBarC.width * ratioC), rBarC.height };
                    DrawRectangleRounded(rFillC, 0.5f, 4, cCat);
                }

                auto vRk = manager.getCarrilRackVector(c);
                if (!vRk.empty()) {
                    DrawTextClean(fontReg, TextFormat("Primero: #%d %s", vRk[0].id, vRk[0].descripcion.substr(0, 24).c_str()),
                        { rRkResumen.x + 12 * scale, ry + 36 * scale }, 11.5f * scale, textSub);
                } else {
                    DrawTextClean(fontReg, TextFormat("Disponible (%d espacios)", capC),
                        { rRkResumen.x + 12 * scale, ry + 36 * scale }, 11.5f * scale, textSub);
                }
            }

            // Visualizacion didactica vertical (Ultimo arriba) para Revertir Ultimo Ingreso
            Rectangle rUndoBox = { rRkResumen.x + racksW + 12 * scale, lowY, pilaW, lowH };
            DrawRectangleRounded(rUndoBox, 0.05f, 6, cardBg);
            DrawRectangleRoundedLines(rUndoBox, 0.05f, 6, borderCol);
            DrawTextClean(fontBold, "Ultimos Ingresos", { rUndoBox.x + 12 * scale, rUndoBox.y + 10 * scale }, fBody, textMain);
            DrawTextClean(fontReg, "(El de arriba sale primero)", { rUndoBox.x + 12 * scale, rUndoBox.y + 30 * scale }, 11.5f * scale, textSub);

            auto undoVec = manager.getHistorialUndoVector();
            int maxStack = 4;
            float stBoxH = (lowH - 112 * scale) / maxStack;
            for (int i = 0; i < maxStack; i++) {
                float sy = rUndoBox.y + 52 * scale + i * (stBoxH + 4 * scale);
                Rectangle rSt = { rUndoBox.x + 12 * scale, sy, pilaW - 24 * scale, stBoxH - 4 * scale };
                bool occ = (i < static_cast<int>(undoVec.size()));
                DrawRectangleRounded(rSt, 0.16f, 4, occ ? (i == 0 ? blueCol : GetCatColor(undoVec[i].categoria)) : headerBg);
                DrawRectangleRoundedLines(rSt, 0.16f, 4, (i == 0 && occ) ? WHITE : borderCol);
                if (occ) {
                    DrawTextClean(fontBold, TextFormat("%s#%d", (i == 0 ? "ULTIMO " : ""), undoVec[i].id),
                        { rSt.x + 8 * scale, rSt.y + 6 * scale }, fHelper, WHITE);
                } else {
                    DrawTextClean(fontReg, "---", { rSt.x + 10 * scale, rSt.y + 6 * scale }, fHelper, textSub);
                }
            }

            if (DrawBtn(fontBold, { rUndoBox.x + 12 * scale, rUndoBox.y + rUndoBox.height - 46 * scale, pilaW - 24 * scale, 36 * scale },
                "Revertir Ultimo", amberCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                if (manager.deshacerAccion()) {
                    msgEntrada = "Ultimo ingreso devuelto a la cinta.";
                    colMsgEntrada = GetColor(0x90CAF9FF);
                } else {
                    msgEntrada = "No hay movimientos recientes para revertir.";
                    colMsgEntrada = textSub;
                }
            }
        }

        // =========================================================================
        // SUBMENU 2: ALMACEN (ESTADISTICAS + 3 ESTANTERIAS + GESTION DE ROBOTS)
        // =========================================================================
        else if (menuActual == MENU_ALMACEN) {
            // Franja superior con 4 tarjetas KPI claras
            float kpiH = 92.0f * scale;
            float kpiW = (bodyW - pad * 3.0f) / 4.0f;
            int libresTot = manager.getEspaciosLibresTotales();
            int enAlmacen = manager.getCantidadEnRack();
            int zn = 0, zc = 0, zs = 0;
            manager.getDistribucionZonas(zn, zc, zs);

            const char* kTit[4] = { "REPUESTOS EN ESTANTERIA", "ESPACIO DISPONIBLE", "ENTREGADOS / DESPACHADOS", "POR ZONA (N / C / S)" };
            std::string kVals[4] = {
                std::to_string(enAlmacen) + " / " + std::to_string(manager.getCapacidadRack()),
                std::to_string(libresTot) + " libres (" + std::to_string(static_cast<int>(100.0f - manager.getPorcentajeOcupacionRack())) + "%)",
                std::to_string(wes.getMetricas().pedidosCompletados),
                std::to_string(zn) + "  /  " + std::to_string(zc) + "  /  " + std::to_string(zs)
            };
            Color kCols[4] = { blueCol, manager.hayAlertaCapacidad() ? redCol : greenCol, GetColor(0x00ACC1FF), amberCol };

            for (int i = 0; i < 4; i++) {
                Rectangle rK = { pad + i * (kpiW + pad), bodyY, kpiW, kpiH };
                DrawRectangleRounded(rK, 0.08f, 6, panelBg);
                DrawRectangleRoundedLines(rK, 0.08f, 6, kCols[i]);
                DrawTextClean(fontBold, kTit[i], { rK.x + 14 * scale, rK.y + 12 * scale }, fHelper, textSub);
                DrawTextClean(fontBold, kVals[i].c_str(), { rK.x + 14 * scale, rK.y + 42 * scale }, fHero, kCols[i]);
            }

            float lowerY = bodyY + kpiH + pad;
            float lowerH = bodyH - kpiH - pad;
            float racksW = bodyW * 0.54f;
            float botsW  = bodyW - racksW - pad;

            // --- IZQUIERDA: 3 ESTANTERIAS DIDACTICAS DEL ALMACEN ---
            Rectangle rEstBox = { pad, lowerY, racksW, lowerH };
            DrawRectangleRounded(rEstBox, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rEstBox, 0.02f, 6, borderCol);
            DrawTextClean(fontBold, "ESTANTERIAS DEL ALMACEN", { rEstBox.x + 16 * scale, rEstBox.y + 12 * scale }, fTitle, GetColor(0x64B5F6FF));

            const char* lblsVistaAlm[5] = {
                "Vista: Pisos (Columnas)",
                "Vista: Piso 1",
                "Vista: Piso 2",
                "Vista: Piso 3",
                "Vista: Completa (180/75/45)"
            };
            Rectangle rBtnVistaAlm = {
                rEstBox.x + racksW - 216 * scale,
                rEstBox.y + 8 * scale,
                200 * scale,
                28 * scale
            };
            if (DrawBtn(fontBold, rBtnVistaAlm, lblsVistaAlm[vistaAlmacen],
                        cardBg, blueCol, WHITE, 12.0f * scale, mousePos) && !hayPopup) {
                vistaAlmacen = (vistaAlmacen + 1) % 5;
            }

            float estTopY = rEstBox.y + 48 * scale;
            float estH = (lowerH - 64 * scale - 20 * scale) / 3.0f;
            for (int c = 1; c <= 3; c++) {
                float ey = estTopY + (c - 1) * (estH + 10 * scale);
                Rectangle rE = { rEstBox.x + 16 * scale, ey, racksW - 32 * scale, estH };
                std::string catNom = WarehouseManager::getNombreCategoriaCarril(c);
                Color cCat = GetCatColor(catNom);
                int ocup = manager.getCantidadEnCarril(c);
                int cap  = manager.getCapacidadPorCarril(c);

                bool hoverEst = !hayPopup && CheckCollisionPointRec(mousePos, rE);
                DrawRectangleRounded(rE, 0.08f, 6, hoverEst ? ColorBrightness(cardBg, 0.08f) : cardBg);
                DrawRectangleRoundedLines(rE, 0.08f, 6, hoverEst ? WHITE : cCat);

                if (hoverEst && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    filtroCat = c;
                    filtroEstado = 0;
                    filtroZona = 0;
                    paginaCat = 0;
                    menuActual = MENU_AUDITORIA;
                    tabAud = AUD_CATALOGO;
                }

                const char* tituloEst = (c == 1)
                    ? "Estanteria Delicado (Compactos - 60%)"
                    : ((c == 2) ? "Estanteria Pesado (Grandes - 25%)"
                                : "Estanteria Irregular (Voluminosos - 15%)");
                DrawTextClean(fontBold, tituloEst, { rE.x + 14 * scale, rE.y + 8 * scale }, 14.5f * scale, cCat);

                int pctOcup = (cap > 0) ? static_cast<int>((static_cast<float>(ocup) / static_cast<float>(cap)) * 100.0f + 0.5f) : 0;
                const char* lblEstadoEst = TextFormat("Ocup: %d/%d (%d%%) | Libre: %d", ocup, cap, pctOcup, std::max(0, cap - ocup));
                float fEstInfo = 12.5f * scale;
                Vector2 szEstadoEst = MeasureTextEx(fontBold, lblEstadoEst, fEstInfo, 1.0f);
                DrawTextClean(fontBold, lblEstadoEst,
                    { rE.x + rE.width - szEstadoEst.x - 16 * scale, rE.y + 9 * scale }, fEstInfo, textMain);

                // Barra de ocupacion proporcional al volumen real de la estanteria
                float ratioEst = (cap > 0) ? std::clamp(static_cast<float>(ocup) / static_cast<float>(cap), 0.0f, 1.0f) : 0.0f;
                Rectangle rBarBg = { rE.x + 14 * scale, rE.y + 30 * scale, rE.width - 28 * scale, 6 * scale };
                DrawRectangleRounded(rBarBg, 0.5f, 4, headerBg);
                if (ratioEst > 0.0f) {
                    Rectangle rBarFill = { rBarBg.x, rBarBg.y, std::max(6 * scale, rBarBg.width * ratioEst), rBarBg.height };
                    DrawRectangleRounded(rBarFill, 0.5f, 4, cCat);
                }

                // Matriz con tamanos reales en tiles:
                // Delicado = 1 tile (1x1), Pesado = 2 tiles (2x1), Irregular = 4 tiles (2x2).
                // Soporta Vista Columnas (3 pisos apilados con barrita que se enrojece), Piso 1..3 o Completa (180/75/45).
                auto vRk = manager.getCarrilRackVector(c);
                const int tileW = (c == 1) ? 1 : 2;
                const int tileH = (c == 3) ? 2 : 1;
                constexpr int NUM_PISOS = 3;

                int pedidosRep = 0;
                for (const auto& pk : vRk) {
                    if (pk.solicitadoPorMensajero) pedidosRep++;
                }

                float matX = rE.x + 14 * scale;
                float matY = rE.y + 42 * scale;
                float matW = rE.width - 28 * scale;
                float matH = estH - 64 * scale;
                float gap = 2.0f * scale;
                Color gridFreeBorder = GetColor(0x2B3648FF);

                auto lerpColor = [](Color a, Color b, float t) -> Color {
                    t = std::clamp(t, 0.0f, 1.0f);
                    return Color{
                        static_cast<unsigned char>(a.r + (b.r - a.r) * t),
                        static_cast<unsigned char>(a.g + (b.g - a.g) * t),
                        static_cast<unsigned char>(a.b + (b.b - a.b) * t),
                        255
                    };
                };

                if (vistaAlmacen == 0) {
                    // Vista Columnas (3 pisos apilados por columna, con barrita vertical y color enrojecido)
                    int numColsLogicas = std::max(1, (cap + NUM_PISOS - 1) / NUM_PISOS);
                    int colsPorFila = (c == 1) ? 30 : ((c == 2) ? 25 : 15);
                    int filasLogicas = std::max(1, (numColsLogicas + colsPorFila - 1) / colsPorFila);
                    int totalTileCols = colsPorFila * tileW;
                    int totalTileRows = filasLogicas * tileH;
                    float unitW = (matW - (totalTileCols - 1) * gap) / static_cast<float>(totalTileCols);
                    float unitH = (matH - (totalTileRows - 1) * gap) / static_cast<float>(totalTileRows);

                    for (int colIdx = 0; colIdx < numColsLogicas; colIdx++) {
                        int rLog = colIdx / colsPorFila;
                        int cLog = colIdx % colsPorFila;
                        float x = matX + (cLog * tileW) * (unitW + gap);
                        float y = matY + (rLog * tileH) * (unitH + gap);
                        float w = tileW * unitW + (tileW - 1) * gap;
                        float h = tileH * unitH + (tileH - 1) * gap;
                        Rectangle rCol = { x, y, w, h };

                        int pisosOcup = 0;
                        bool tienePedido = false;
                        for (int p = 0; p < NUM_PISOS; p++) {
                            int itemIdx = p * numColsLogicas + colIdx;
                            if (itemIdx < ocup) {
                                pisosOcup++;
                                if (itemIdx < static_cast<int>(vRk.size()) && vRk[itemIdx].solicitadoPorMensajero) {
                                    tienePedido = true;
                                }
                            }
                        }

                        DrawRectangleRec(rCol, headerBg);
                        if (pisosOcup > 0) {
                            float frac = static_cast<float>(pisosOcup) / static_cast<float>(NUM_PISOS);
                            Color fillCol = (frac <= 0.5f)
                                ? lerpColor(cCat, GetColor(0xFF7043FF), frac * 1.4f)
                                : lerpColor(GetColor(0xFF7043FF), GetColor(0xE53935FF), (frac - 0.5f) * 2.0f);
                            float fillH = std::max(3.0f, h * frac);
                            DrawRectangleRec({ rCol.x, rCol.y + h - fillH, w, fillH }, fillCol);
                        }

                        if (tileW == 2) {
                            float midX = x + unitW + gap * 0.5f;
                            DrawLineEx({ midX, y + 1.0f }, { midX, y + h - 1.0f }, 1.0f, ColorAlpha(BLACK, 0.30f));
                        }
                        if (tileH == 2) {
                            float midY = y + unitH + gap * 0.5f;
                            DrawLineEx({ x + 1.0f, midY }, { x + w - 1.0f, midY }, 1.0f, ColorAlpha(BLACK, 0.30f));
                        }
                        DrawRectangleLinesEx(rCol, tienePedido ? 1.8f : 1.0f,
                            tienePedido ? GOLD : (pisosOcup > 0 ? ColorAlpha(WHITE, 0.45f) : gridFreeBorder));
                    }
                } else {
                    // Vista Piso 1..3 o Completa (180 / 75 / 45 cuadros exactos con 1 / 2 / 4 tiles)
                    int itemsPorPiso = std::max(1, (cap + NUM_PISOS - 1) / NUM_PISOS);
                    int idxInicio = (vistaAlmacen == 4) ? 0 : ((vistaAlmacen - 1) * itemsPorPiso);
                    int totalMostrar = (vistaAlmacen == 4)
                        ? std::max(1, cap)
                        : std::max(1, std::min(itemsPorPiso, cap - idxInicio));

                    int colsLogicas = (vistaAlmacen == 4)
                        ? ((c == 1) ? 36 : ((c == 2) ? 25 : 15))
                        : ((c == 1) ? 20 : ((c == 2) ? 13 : 15));
                    int filasLogicas = std::max(1, (totalMostrar + colsLogicas - 1) / colsLogicas);
                    int totalTileCols = colsLogicas * tileW;
                    int totalTileRows = filasLogicas * tileH;

                    float unitW = (matW - (totalTileCols - 1) * gap) / static_cast<float>(totalTileCols);
                    float unitH = (matH - (totalTileRows - 1) * gap) / static_cast<float>(totalTileRows);

                    for (int localIdx = 0; localIdx < totalMostrar; localIdx++) {
                        int itemIdx = idxInicio + localIdx;
                        int rLog = localIdx / colsLogicas;
                        int cLog = localIdx % colsLogicas;
                        float x = matX + (cLog * tileW) * (unitW + gap);
                        float y = matY + (rLog * tileH) * (unitH + gap);
                        float w = tileW * unitW + (tileW - 1) * gap;
                        float h = tileH * unitH + (tileH - 1) * gap;
                        Rectangle rCel = { x, y, w, h };

                        bool cellOcc = (itemIdx < ocup);
                        bool cellPed = cellOcc && (itemIdx < static_cast<int>(vRk.size()) && vRk[itemIdx].solicitadoPorMensajero);
                        Color cellCol = cellOcc ? (cellPed ? GOLD : cCat) : headerBg;

                        DrawRectangleRec(rCel, cellCol);
                        if (tileW == 2) {
                            float midX = x + unitW + gap * 0.5f;
                            DrawLineEx({ midX, y + 1.0f }, { midX, y + h - 1.0f },
                                       1.0f, cellOcc ? ColorAlpha(BLACK, 0.25f) : gridFreeBorder);
                        }
                        if (tileH == 2) {
                            float midY = y + unitH + gap * 0.5f;
                            DrawLineEx({ x + 1.0f, midY }, { x + w - 1.0f, midY },
                                       1.0f, cellOcc ? ColorAlpha(BLACK, 0.25f) : gridFreeBorder);
                        }
                        DrawRectangleLinesEx(rCel, 1.0f, cellOcc ? ColorAlpha(WHITE, 0.35f) : gridFreeBorder);
                    }
                }

                // Pie compacto con resumen del frente de cola y acceso directo al catalogo
                float footY = rE.y + estH - 18 * scale;
                if (!vRk.empty()) {
                    DrawTextClean(fontReg, TextFormat("Primero: #%d %s (%s)  |  Pedidos: %d",
                        vRk[0].id, vRk[0].descripcion.substr(0, 18).c_str(), vRk[0].zonaDestino.substr(5).c_str(), pedidosRep),
                        { rE.x + 14 * scale, footY }, 12.0f * scale, textSub);
                } else {
                    DrawTextClean(fontReg, "Estanteria disponible sin repuestos guardados.",
                        { rE.x + 14 * scale, footY }, 12.0f * scale, textSub);
                }

                const char* lblVer = "Ver catalogo ->";
                Vector2 szVer = MeasureTextEx(hoverEst ? fontBold : fontReg, lblVer, 11.5f * scale, 1.0f);
                DrawTextClean(hoverEst ? fontBold : fontReg, lblVer,
                    { rE.x + rE.width - szVer.x - 16 * scale, footY }, 11.5f * scale,
                    hoverEst ? GetColor(0x90CAF9FF) : textSub);
            }

            // --- DERECHA: GESTION DE ROBOTS Y SUS TIPOS ---
            Rectangle rBotPanel = { pad + racksW + pad, lowerY, botsW, lowerH };
            DrawRectangleRounded(rBotPanel, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rBotPanel, 0.02f, 6, borderCol);

            DrawTextClean(fontBold, TextFormat("CONTROL DE FLOTA ROBOTICA (%d activos)", static_cast<int>(wes.getFlotaAMR().size())),
                { rBotPanel.x + 16 * scale, rBotPanel.y + 12 * scale }, fTitle, GetColor(0x81C784FF));
            DrawTextClean(fontReg, "Agregue robots por especialidad o recargue sus baterias.", { rBotPanel.x + 16 * scale, rBotPanel.y + 36 * scale }, fHelper, textSub);

            // 4 botones para agregar por tipo
            float abW = (botsW - 50 * scale) / 4.0f;
            const char* tiposBot[4] = { "Delicado", "Pesado", "Irregular", "Experto" };
            const char* labelsAdd[4] = { "+ Delicado", "+ Pesado", "+ Irregular", "+ Experto" };
            for (int t = 0; t < 4; t++) {
                Rectangle rAdd = { rBotPanel.x + 16 * scale + t * (abW + 6 * scale), rBotPanel.y + 62 * scale, abW, 36 * scale };
                if (DrawBtn(fontBold, rAdd, labelsAdd[t], GetCatColor(tiposBot[t]), WHITE, BLACK, fHelper, mousePos) && !hayPopup) {
                    wes.agregarRobotDinamico(tiposBot[t]);
                }
            }

            // Lista de robots con paginacion y rueda del mouse para ver toda la flota
            const auto& flota = wes.getFlotaAMR();
            float listTopY = rBotPanel.y + 108 * scale;
            float botH = 48.0f * scale;
            int maxBotsSinPag = std::max(1, static_cast<int>((rBotPanel.y + rBotPanel.height - listTopY - 58 * scale) / (botH + 6 * scale)));
            bool necesitaPag = static_cast<int>(flota.size()) > maxBotsSinPag;
            int maxBots = necesitaPag
                ? std::max(1, static_cast<int>((rBotPanel.y + rBotPanel.height - listTopY - 94 * scale) / (botH + 6 * scale)))
                : maxBotsSinPag;
            int totalPagsFlota = std::max(1, (static_cast<int>(flota.size()) + maxBots - 1) / maxBots);
            paginaFlota = std::clamp(paginaFlota, 0, totalPagsFlota - 1);

            if (necesitaPag && !hayPopup && CheckCollisionPointRec(mousePos, rBotPanel)) {
                float wheel = GetMouseWheelMove();
                if (wheel < 0.0f && paginaFlota + 1 < totalPagsFlota) paginaFlota++;
                else if (wheel > 0.0f && paginaFlota > 0) paginaFlota--;
            }

            size_t inicioFlota = static_cast<size_t>(paginaFlota) * static_cast<size_t>(maxBots);
            size_t finFlota = std::min(flota.size(), inicioFlota + static_cast<size_t>(maxBots));
            for (size_t i = inicioFlota; i < finFlota; i++) {
                const auto& r = flota[i];
                int filaLocal = static_cast<int>(i - inicioFlota);
                Rectangle rB = { rBotPanel.x + 16 * scale, listTopY + filaLocal * (botH + 6 * scale), botsW - 32 * scale, botH };
                Color stC = (r.alertaBateriaBaja || r.bloqueadoSinRuta)
                    ? redCol
                    : ((r.estado == EstadoAMR::RECARGANDO || r.estado == EstadoAMR::YENDO_A_RECARGA)
                        ? GOLD
                        : GetCatColor(r.categoriaAsignada));
                DrawRectangleRounded(rB, 0.1f, 4, cardBg);
                DrawRectangleRoundedLines(rB, 0.1f, 4, stC);

                const char* prof = (r.perfil == PerfilAMR::EXPERTO) ? "Multi-Categoria (15%)" : "Especialista (20%)";
                DrawTextClean(fontBold, TextFormat("%s - %s [%s]", r.nombre.c_str(), r.categoriaAsignada.c_str(), prof),
                    { rB.x + 10 * scale, rB.y + 5 * scale }, fHelper, textMain);
                DrawTextClean(fontReg, TextFormat("Estado: %s  |  Entregas: %d  |  Bat: %.0f%%",
                    r.getEstadoTexto(), r.paquetesEntregados, r.bateria),
                    { rB.x + 10 * scale, rB.y + 24 * scale }, fHelper, r.alertaBateriaBaja ? GetColor(0xFF8A80FF) : textSub);

                float delBtnSz = 24.0f * scale;
                Rectangle rDelBot = { rB.x + rB.width - delBtnSz - 8 * scale, rB.y + (botH - delBtnSz) * 0.5f, delBtnSz, delBtnSz };
                float bxBar = rDelBot.x - 86 * scale;
                DrawRectangleRec({ bxBar, rB.y + 17 * scale, 76 * scale, 14 * scale }, headerBg);
                DrawRectangleRec({ bxBar, rB.y + 17 * scale, 76.0f * scale * static_cast<float>(r.bateria / 100.0), 14 * scale },
                    r.bateria <= r.umbralBateriaCarga ? redCol : (r.bateria < 45 ? amberCol : greenCol));

                if (DrawBtn(fontBold, rDelBot, "X", flota.size() > 1 ? redCol : headerBg, borderCol, WHITE, 12.0f * scale, mousePos) &&
                    !hayPopup && flota.size() > 1) {
                    wes.eliminarRobot(r.id);
                    break;
                }
            }

            if (necesitaPag) {
                float pagY = rBotPanel.y + rBotPanel.height - 86 * scale;
                float pagBtnW = 94 * scale;
                Rectangle rPrevF = { rBotPanel.x + 16 * scale, pagY, pagBtnW, 28 * scale };
                Rectangle rNextF = { rBotPanel.x + botsW - 16 * scale - pagBtnW, pagY, pagBtnW, 28 * scale };
                if (DrawBtn(fontBold, rPrevF, "< Anterior", cardBg, borderCol,
                            paginaFlota > 0 ? textMain : textSub, 12.0f * scale, mousePos) && !hayPopup && paginaFlota > 0) {
                    paginaFlota--;
                }
                const char* lblPagF = TextFormat("Pag %d / %d", paginaFlota + 1, totalPagsFlota);
                Vector2 szPagF = MeasureTextEx(fontBold, lblPagF, 12.5f * scale, 1.0f);
                DrawTextClean(fontBold, lblPagF,
                    { rBotPanel.x + (botsW - szPagF.x) * 0.5f, pagY + 6 * scale }, 12.5f * scale, textMain);
                if (DrawBtn(fontBold, rNextF, "Siguiente >", cardBg, borderCol,
                            paginaFlota + 1 < totalPagsFlota ? textMain : textSub, 12.0f * scale, mousePos) &&
                    !hayPopup && paginaFlota + 1 < totalPagsFlota) {
                    paginaFlota++;
                }
            }

            if (DrawBtn(fontBold, { rBotPanel.x + 16 * scale, rBotPanel.y + rBotPanel.height - 50 * scale, botsW - 32 * scale, 38 * scale },
                "[M] Recargar Toda la Flota al 100%", amberCol, WHITE, WHITE, fBody, mousePos) && !hayPopup) {
                wes.recargarTodosRobots();
            }
        }

        // =========================================================================
        // SUBMENU 3: SALIDA (ARBOL JERARQUICO PROXIMO + 3 LINEAS POR ZONA + MINI MENU)
        // =========================================================================
        else if (menuActual == MENU_SALIDA) {
            float leftW = bodyW * 0.44f;
            float rightW = bodyW - leftW - pad;

            Rectangle rLeft = { pad, bodyY, leftW, bodyH };
            Rectangle rRight = { pad + leftW + pad, bodyY, rightW, bodyH };
            DrawRectangleRounded(rLeft, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rLeft, 0.02f, 6, borderCol);
            DrawRectangleRounded(rRight, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rRight, 0.02f, 6, borderCol);

            // --- PANEL IZQUIERDO: ORDEN DE SALIDA (VISUALIZACION JERARQUICA) ---
            DrawTextClean(fontBold, "ORDEN DE DESPACHO A SALIDA", { rLeft.x + 16 * scale, rLeft.y + 12 * scale }, fTitle, GetColor(0x64B5F6FF));
            DrawTextClean(fontReg, "El paquete arriba tiene mayor urgencia, espera o pedido de repartidor.",
                { rLeft.x + 16 * scale, rLeft.y + 36 * scale }, fHelper, textSub);

            bool hayHoverPedidoSalida = false;
            Pedido pedHoverSalida;
            double hoverEsperaSalida = 0.0;
            double hoverPuntajeSalida = 0.0;

            auto vistaHeap = wes.obtenerVistaMonticuloSalida();
            if (vistaHeap.empty()) {
                DrawTextClean(fontReg, "Inventario guardado en estanterias.",
                    { rLeft.x + 16 * scale, rLeft.y + 90 * scale }, fBody, textMain);
                DrawTextClean(fontReg, "Esperando que un repartidor solicite paquetes con 'Elegir Paquetes'.",
                    { rLeft.x + 16 * scale, rLeft.y + 118 * scale }, fHelper, textSub);
            } else {
                // Leyenda de aging (entre mas espera, mas rojo el nodo)
                float legY = rLeft.y + 58 * scale;
                DrawTextClean(fontReg, TextFormat("Nodos en monticulo: %d  |  Aging:", static_cast<int>(vistaHeap.size())),
                    { rLeft.x + 16 * scale, legY }, 11.5f * scale, textSub);
                float barX = rLeft.x + 225 * scale;
                float barW = std::max(60.0f * scale, std::min(110.0f * scale, leftW - 285 * scale));
                if (barX + barW + 38 * scale < rLeft.x + leftW) {
                    DrawRectangleGradientH(static_cast<int>(barX), static_cast<int>(legY + 3 * scale),
                        static_cast<int>(barW), static_cast<int>(9 * scale),
                        GetColor(0x1E293BFF), GetColor(0xE53935FF));
                    DrawRectangleLinesEx({ barX, legY + 3 * scale, barW, 9 * scale }, 1.0f, borderCol);
                    DrawTextClean(fontReg, "60s+", { barX + barW + 5 * scale, legY }, 11.0f * scale, GetColor(0xEF9A9AFF));
                }

                const int totalNodos = static_cast<int>(vistaHeap.size());
                const int maxVis = std::min(totalNodos, 31); // Hasta 5 niveles completos (1+2+4+8+16)
                int maxNivel = 0;
                while ((1 << (maxNivel + 1)) - 1 < maxVis) maxNivel++;

                float treeX = rLeft.x + 12 * scale;
                float treeW = leftW - 24 * scale;
                float treeTop = rLeft.y + 82 * scale;
                float bottomReserved = (modoDebug ? 124.0f : 70.0f) * scale;
                float treeH = std::max(140.0f * scale, rLeft.height - (treeTop - rLeft.y) - bottomReserved);
                float levelH = treeH / static_cast<float>(std::max(1, maxNivel + 1));

                auto lerpColHeap = [](Color a, Color b, float t) -> Color {
                    t = std::clamp(t, 0.0f, 1.0f);
                    return Color{
                        static_cast<unsigned char>(a.r + (b.r - a.r) * t),
                        static_cast<unsigned char>(a.g + (b.g - a.g) * t),
                        static_cast<unsigned char>(a.b + (b.b - a.b) * t),
                        255
                    };
                };

                std::vector<Vector2> centros(static_cast<size_t>(maxVis));
                for (int i = 0; i < maxVis; ++i) {
                    int lvl = 0;
                    while (((1 << (lvl + 1)) - 1) <= i) lvl++;
                    int firstInLvl = (1 << lvl) - 1;
                    int posInLvl = i - firstInLvl;
                    int countInLvl = 1 << lvl;
                    float cx = treeX + treeW * (static_cast<float>(posInLvl) + 0.5f) / static_cast<float>(countInLvl);
                    float cy = treeTop + (static_cast<float>(lvl) + 0.5f) * levelH;
                    centros[static_cast<size_t>(i)] = { cx, cy };
                }

                // 1. Aristas padre -> hijo primero
                for (int i = 1; i < maxVis; ++i) {
                    int padre = (i - 1) / 2;
                    float agingChild = std::clamp(static_cast<float>(vistaHeap[static_cast<size_t>(i)].tiempoEspera / 60.0), 0.0f, 1.0f);
                    Color edgeCol = lerpColHeap(borderCol, GetColor(0xEF5350FF), agingChild * 0.75f);
                    DrawLineEx(centros[static_cast<size_t>(padre)], centros[static_cast<size_t>(i)], 1.6f * scale, edgeCol);
                }

                // 2. Nodos del arbol completo con coloracion progresiva por aging
                for (int i = 0; i < maxVis; ++i) {
                    const auto& item = vistaHeap[static_cast<size_t>(i)];
                    int lvl = 0;
                    while (((1 << (lvl + 1)) - 1) <= i) lvl++;
                    int countInLvl = 1 << lvl;

                    float agingT = std::clamp(static_cast<float>(item.tiempoEspera / 60.0), 0.0f, 1.0f);
                    Color fillBase = cardBg;
                    Color fillAging = (agingT < 0.5f)
                        ? lerpColHeap(fillBase, GetColor(0x8E2424FF), agingT * 2.0f)
                        : lerpColHeap(GetColor(0x8E2424FF), GetColor(0xD32F2FFF), (agingT - 0.5f) * 2.0f);
                    Color baseBorder = item.pedido.solicitadoPorMensajero ? GOLD : GetPrioColor(item.pedido.prioridad);
                    Color nodeBorder = lerpColHeap(baseBorder, GetColor(0xFF5252FF), agingT * 0.85f);

                    Vector2 cPos = centros[static_cast<size_t>(i)];
                    if (lvl <= 2) {
                        float maxBoxW = (treeW / static_cast<float>(countInLvl)) - 8.0f * scale;
                        float boxW = std::min(maxBoxW, (lvl == 0 ? 230.0f : (lvl == 1 ? 160.0f : 96.0f)) * scale);
                        float boxH = std::min(levelH - 8.0f * scale, (lvl == 0 ? 48.0f : (lvl == 1 ? 42.0f : 34.0f)) * scale);
                        Rectangle rN = { cPos.x - boxW * 0.5f, cPos.y - boxH * 0.5f, boxW, boxH };
                        DrawRectangleRounded(rN, 0.18f, 6, fillAging);
                        DrawRectangleRoundedLinesEx(rN, 0.18f, 6, (i == 0 ? 2.2f : 1.5f), nodeBorder);

                        if (!hayPopup && CheckCollisionPointRec(mousePos, rN)) {
                            hayHoverPedidoSalida = true;
                            pedHoverSalida = item.pedido;
                            hoverEsperaSalida = item.tiempoEspera;
                            hoverPuntajeSalida = item.puntajePrioridad;
                        }

                        if (lvl == 0) {
                            DrawTextClean(fontBold, TextFormat("#%d %s", item.pedido.id, item.pedido.descripcion.substr(0, 16).c_str()),
                                { rN.x + 8 * scale, rN.y + 5 * scale }, 12.0f * scale, WHITE);
                            DrawTextClean(fontReg, TextFormat("%s | +%.0fs | %s",
                                GetPrioNombre(item.pedido.prioridad), item.tiempoEspera, item.pedido.zonaDestino.c_str()),
                                { rN.x + 8 * scale, rN.y + 24 * scale }, 11.0f * scale,
                                agingT > 0.35f ? GetColor(0xFFCDD2FF) : nodeBorder);
                        } else if (lvl == 1) {
                            DrawTextClean(fontBold, TextFormat("#%d %s", item.pedido.id, item.pedido.descripcion.substr(0, 10).c_str()),
                                { rN.x + 7 * scale, rN.y + 4 * scale }, 11.5f * scale, WHITE);
                            DrawTextClean(fontReg, TextFormat("P%d | +%.0fs", item.pedido.prioridad, item.tiempoEspera),
                                { rN.x + 7 * scale, rN.y + 21 * scale }, 10.5f * scale,
                                agingT > 0.35f ? GetColor(0xFFCDD2FF) : nodeBorder);
                        } else {
                            DrawTextClean(fontBold, TextFormat("#%d", item.pedido.id),
                                { rN.x + 6 * scale, rN.y + 3 * scale }, 10.5f * scale, WHITE);
                            DrawTextClean(fontReg, TextFormat("+%.0fs", item.tiempoEspera),
                                { rN.x + 6 * scale, rN.y + 17 * scale }, 9.5f * scale,
                                agingT > 0.35f ? GetColor(0xFFCDD2FF) : nodeBorder);
                        }
                    } else {
                        float maxR = std::min((treeW / static_cast<float>(countInLvl * 2)) - 2.0f * scale, (levelH - 6.0f * scale) * 0.5f);
                        float rad = std::clamp(maxR, 8.0f * scale, 18.0f * scale);
                        DrawCircleV(cPos, rad, fillAging);
                        DrawCircleLinesV(cPos, rad, nodeBorder);
                        if (!hayPopup && CheckCollisionPointCircle(mousePos, cPos, rad + 2.0f)) {
                            hayHoverPedidoSalida = true;
                            pedHoverSalida = item.pedido;
                            hoverEsperaSalida = item.tiempoEspera;
                            hoverPuntajeSalida = item.puntajePrioridad;
                        }
                        const char* lblId = TextFormat("%d", item.pedido.id);
                        float fsNode = std::clamp(rad * 0.85f, 8.0f * scale, 11.0f * scale);
                        Vector2 tsN = MeasureTextEx(fontBold, lblId, fsNode, 0.5f);
                        DrawTextClean(fontBold, lblId, { cPos.x - tsN.x * 0.5f, cPos.y - tsN.y * 0.5f }, fsNode, WHITE);
                    }
                }

                if (totalNodos > maxVis) {
                    DrawTextClean(fontReg, TextFormat("+ %d paquete(s) adicionales en cola...", totalNodos - maxVis),
                        { rLeft.x + 16 * scale, treeTop + treeH + 2 * scale }, 11.0f * scale, textSub);
                }
            }

            // Paquetes que acaban de salir del arbol y estan en camino con un AMR hacia la cinta del repartidor
            {
                std::string enCamino;
                int cntCamino = 0;
                const char* nomZonas[3] = { "Norte", "Centro", "Sur" };
                for (const auto& bot : wes.getFlotaAMR()) {
                    if (bot.estado == EstadoAMR::RECOGIENDO_RACK || bot.estado == EstadoAMR::LLEVANDO_A_SALIDA) {
                        int idP = (bot.estado == EstadoAMR::LLEVANDO_A_SALIDA && bot.cargaPedido.has_value())
                            ? bot.cargaPedido->id
                            : bot.idPedidoObjetivo;
                        if (idP > 0) {
                            int zIdx = std::clamp(bot.idLineaDestino - 1, 0, 2);
                            if (cntCamino > 0) enCamino += "  |  ";
                            enCamino += "#" + std::to_string(idP) + " (" + bot.nombre + " -> " + nomZonas[zIdx] + ")";
                            cntCamino++;
                            if (cntCamino >= 3) break;
                        }
                    }
                }
                if (!enCamino.empty()) {
                    float trY = rLeft.y + rLeft.height - (modoDebug ? 116.0f : 64.0f) * scale;
                    DrawTextClean(fontReg, ("En transito a cintas: " + enCamino).c_str(),
                        { rLeft.x + 16 * scale, trY }, 11.0f * scale, GetColor(0xFFD54FFF));
                }
            }

            if (!msgSalida.empty()) {
                float msgY = modoDebug ? (rLeft.y + rLeft.height - 92 * scale) : (rLeft.y + rLeft.height - 40 * scale);
                DrawTextClean(fontBold, msgSalida.c_str(), { rLeft.x + 16 * scale, msgY }, fHelper, colMsgSalida);
            }

            if (modoDebug && DrawBtn(fontBold, { rLeft.x + 16 * scale, rLeft.y + rLeft.height - 54 * scale, leftW - 32 * scale, 42 * scale },
                "Enviar Proximo a Linea -> (Debug)", blueCol, WHITE, WHITE, fBody, mousePos) && !hayPopup) {
                wes.forzarDespachoCimaMonticulo();
            }

            // --- PANEL DERECHO: 3 LINEAS IGUALES DE REPARTIDORES POR ZONA ---
            DrawTextClean(fontBold, "3 LINEAS DE REPARTIDORES POR ZONA", { rRight.x + 16 * scale, rRight.y + 12 * scale }, fTitle, GetColor(0x81C784FF));
            DrawTextClean(fontReg, "Haga clic en 'Elegir Paquetes' para abrir el menu del repartidor de esa zona.",
                { rRight.x + 16 * scale, rRight.y + 36 * scale }, fHelper, textSub);

            const auto& lineas = wes.getLineasSalida();
            float lTopY = rRight.y + 64 * scale;
            float lH = (rRight.y + rRight.height - lTopY - 28 * scale) / 3.0f;

            for (size_t i = 0; i < lineas.size(); i++) {
                const auto& lm = lineas[i];
                Rectangle rL = { rRight.x + 16 * scale, lTopY + i * (lH + 10 * scale), rightW - 32 * scale, lH };
                Color zCol = GetZonaColor(lm.zonaAsignada);
                DrawRectangleRounded(rL, 0.08f, 6, cardBg);
                DrawRectangleRoundedLines(rL, 0.08f, 6, zCol);

                DrawTextClean(fontBold, lm.nombre.c_str(), { rL.x + 14 * scale, rL.y + 10 * scale }, fBody, zCol);
                DrawTextClean(fontReg, TextFormat("En mostrador: %d   |   Entregados: %d",
                    lm.colaEntrega.size(), lm.entregadosAMensajero),
                    { rL.x + 14 * scale, rL.y + 34 * scale }, fHelper, textMain);

                // Casillas horizontales de paquetes esperando al repartidor en esta linea
                auto vecEnt = lm.colaEntrega.exportarVector();
                int maxSlots = std::max(5, std::min(10, static_cast<int>(vecEnt.size())));
                float sW = (rL.width - 28 * scale - (maxSlots - 1) * 5 * scale) / maxSlots;
                float sY = rL.y + 60 * scale;
                for (int s = 0; s < maxSlots; s++) {
                    Rectangle rSl = { rL.x + 14 * scale + s * (sW + 5 * scale), sY, sW, lH - 114 * scale };
                    bool occ = (s < static_cast<int>(vecEnt.size()));
                    DrawRectangleRounded(rSl, 0.16f, 4, occ ? zCol : headerBg);
                    DrawRectangleRoundedLines(rSl, 0.16f, 4, occ ? WHITE : borderCol);
                    if (occ) {
                        DrawTextClean(fontBold, TextFormat("#%d", vecEnt[s].id), { rSl.x + 5 * scale, rSl.y + 6 * scale },
                            maxSlots > 6 ? 11.5f * scale : fHelper, WHITE);
                        if (!hayPopup && CheckCollisionPointRec(mousePos, rSl)) {
                            hayHoverPedidoSalida = true;
                            pedHoverSalida = vecEnt[s];
                            hoverEsperaSalida = 0.0;
                            hoverPuntajeSalida = 0.0;
                        }
                    } else {
                        DrawTextClean(fontReg, "---", { rSl.x + 8 * scale, rSl.y + 6 * scale }, fHelper, textSub);
                    }
                }

                float btnLY = rL.y + rL.height - 44 * scale;
                float bLW = (rL.width - 38 * scale) / 2.0f;
                if (DrawBtn(fontBold, { rL.x + 14 * scale, btnLY, bLW, 34 * scale },
                    "Elegir Paquetes", amberCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                    lineaMiniMenu = lm.idLinea;
                }
                if (DrawBtn(fontBold, { rL.x + 24 * scale + bLW, btnLY, bLW, 34 * scale },
                    "Entregar Ruta ->", greenCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                    int nEnt = wes.despacharLineaAMensajero(lm.idLinea);
                    msgSalida = (nEnt > 0) ? (lm.nombre + ": retiro " + std::to_string(nEnt) + " paquete(s).") : "Mostrador vacio.";
                    colMsgSalida = (nEnt > 0) ? GetColor(0x81C784FF) : textSub;
                }
            }

            if (hayHoverPedidoSalida) {
                float tipW = 310.0f * scale;
                float tipH = (hoverPuntajeSalida > 0.0 ? 116.0f : 98.0f) * scale;
                float tipX = std::min(static_cast<float>(sw) - tipW - 12.0f, mousePos.x + 16.0f * scale);
                float tipY = std::min(static_cast<float>(sh) - tipH - 12.0f, mousePos.y + 16.0f * scale);
                Rectangle rTip = { tipX, tipY, tipW, tipH };
                Color catTipCol = GetCatColor(pedHoverSalida.categoria);
                DrawRectangleRounded(rTip, 0.10f, 6, headerBg);
                DrawRectangleRoundedLinesEx(rTip, 0.10f, 6, 1.8f, catTipCol);
                DrawTextClean(fontBold, TextFormat("#%d - %s", pedHoverSalida.id, pedHoverSalida.descripcion.c_str()),
                    { rTip.x + 12 * scale, rTip.y + 10 * scale }, 13.0f * scale, catTipCol);
                DrawTextClean(fontReg, TextFormat("Categoria: %s  |  Prioridad: %s",
                    pedHoverSalida.categoria.c_str(), GetPrioNombre(pedHoverSalida.prioridad)),
                    { rTip.x + 12 * scale, rTip.y + 34 * scale }, 12.0f * scale, textMain);
                DrawTextClean(fontReg, TextFormat("Destino: %s (%s)",
                    pedHoverSalida.zonaDestino.c_str(), pedHoverSalida.sectorDestino.c_str()),
                    { rTip.x + 12 * scale, rTip.y + 54 * scale }, 12.0f * scale, textSub);
                DrawTextClean(fontReg, TextFormat("Robot: %s  |  Estado: %s",
                    pedHoverSalida.robotAsignado.c_str(), pedHoverSalida.estado.c_str()),
                    { rTip.x + 12 * scale, rTip.y + 74 * scale }, 11.5f * scale, textSub);
                if (hoverPuntajeSalida > 0.0) {
                    DrawTextClean(fontBold, TextFormat("Aging (espera): %.0fs  |  Puntaje: %.1f",
                        hoverEsperaSalida, hoverPuntajeSalida),
                        { rTip.x + 12 * scale, rTip.y + 93 * scale }, 11.5f * scale, GetColor(0xEF9A9AFF));
                }
            }
        }

        // =========================================================================
        // SUBMENU 4: MAPA (PLANO OPERATIVO EN VIVO, BLOQUEOS, RED MINIMA Y E-STOP)
        // =========================================================================
        else if (menuActual == MENU_MAPA) {
            float leftW = bodyW * 0.72f;
            float rightW = bodyW - leftW - pad;

            Rectangle rLeft = { pad, bodyY, leftW, bodyH };
            Rectangle rRight = { pad + leftW + pad, bodyY, rightW, bodyH };
            DrawRectangleRounded(rLeft, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rLeft, 0.02f, 6, wes.estaEnParadaEmergencia() ? redCol : borderCol);
            DrawRectangleRounded(rRight, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rRight, 0.02f, 6, borderCol);

            const auto& grafo = wes.getGrafoAlmacen();
            const auto& conn = wes.getConectividadMapa();
            const auto& redMin = wes.getRedMinimaMapa();
            const auto& flotaMapa = wes.getFlotaAMR();
            Color emeraldCol = GetColor(0x10B981FF);

            // --- PANEL IZQUIERDO: PLANO 42x23 (63m x 34.5m) ---
            DrawTextClean(fontBold, "PLANO OPERATIVO DEL ALMACEN (63m x 34.5m)",
                { rLeft.x + 16 * scale, rLeft.y + 12 * scale }, fTitle, GetColor(0x64B5F6FF));
            DrawTextClean(fontReg, "Haga clic izquierdo en cualquier pasillo para bloquear o habilitar el paso.",
                { rLeft.x + 16 * scale, rLeft.y + 36 * scale }, fHelper, textSub);

            if (mostrarRedMinima) {
                const char* lblRed = TextFormat("Red Minima: %.1f m", redMin.pesoTotalMetros);
                Vector2 szRed = MeasureTextEx(fontBold, lblRed, fHelper, 1.0f);
                Rectangle rBadgeRed = { rLeft.x + leftW - szRed.x - 36 * scale, rLeft.y + 12 * scale, szRed.x + 20 * scale, 26 * scale };
                DrawRectangleRounded(rBadgeRed, 0.3f, 6, ColorAlpha(emeraldCol, 0.22f));
                DrawRectangleRoundedLines(rBadgeRed, 0.3f, 6, emeraldCol);
                DrawTextClean(fontBold, lblRed, { rBadgeRed.x + 10 * scale, rBadgeRed.y + 5 * scale }, fHelper, emeraldCol);
            }
            if (modoDebug) {
                const char* lblDbgG = "Nodos y conexiones (Debug)";
                Vector2 szDbgG = MeasureTextEx(fontBold, lblDbgG, 11.5f * scale, 1.0f);
                DrawTextClean(fontBold, lblDbgG,
                    { rLeft.x + leftW - szDbgG.x - 16 * scale, rLeft.y + 42 * scale }, 11.5f * scale, SKYBLUE);
            }

            float availW = leftW - 32.0f * scale;
            float availH = bodyH - 86.0f * scale;
            float cellSize = std::min(availW / static_cast<float>(GrafoAlmacen::COLUMNAS),
                                      availH / static_cast<float>(GrafoAlmacen::FILAS));
            float gridW = cellSize * static_cast<float>(GrafoAlmacen::COLUMNAS);
            float gridH = cellSize * static_cast<float>(GrafoAlmacen::FILAS);
            float gridX = rLeft.x + (leftW - gridW) * 0.5f;
            float gridY = rLeft.y + 66.0f * scale + (availH - gridH) * 0.5f;
            Rectangle rGridBounds = { gridX, gridY, gridW, gridH };

            auto getCellCenter = [&](int nodo) -> Vector2 {
                int fn = GrafoAlmacen::filaDeNodo(nodo);
                int cn = GrafoAlmacen::colDeNodo(nodo);
                return {
                    gridX + (static_cast<float>(cn) + 0.5f) * cellSize,
                    gridY + (static_cast<float>(fn) + 0.5f) * cellSize
                };
            };

            // Dibujar las 880 celdas del plano (40x22)
            for (int f = 0; f < GrafoAlmacen::FILAS; f++) {
                for (int c = 0; c < GrafoAlmacen::COLUMNAS; c++) {
                    TipoCeldaMapa tipo = grafo.getCelda(f, c);
                    Rectangle rCell = {
                        gridX + static_cast<float>(c) * cellSize,
                        gridY + static_cast<float>(f) * cellSize,
                        cellSize,
                        cellSize
                    };

                    Color colCel = GetColor(0x1B2230FF);
                    switch (tipo) {
                        case TipoCeldaMapa::PASILLO:              colCel = GetColor(0x1B2230FF); break;
                        case TipoCeldaMapa::PASILLO_PRINCIPAL:    colCel = GetColor(0x253042FF); break;
                        case TipoCeldaMapa::ENTRADA:              colCel = GetColor(0x1565C0FF); break;
                        case TipoCeldaMapa::ESTANTERIA_DELICADO:  colCel = GetColor(0x112534FF); break;
                        case TipoCeldaMapa::ESTANTERIA_PESADO:    colCel = GetColor(0x2A1D12FF); break;
                        case TipoCeldaMapa::ESTANTERIA_IRREGULAR: colCel = GetColor(0x25142CFF); break;
                        case TipoCeldaMapa::CARGA_BATERIA:        colCel = GetColor(0xFDD835FF); break;
                        case TipoCeldaMapa::MUELLE_NORTE:         colCel = GetColor(0x26A69AFF); break;
                        case TipoCeldaMapa::MUELLE_CENTRO:        colCel = GetColor(0x42A5F5FF); break;
                        case TipoCeldaMapa::MUELLE_SUR:           colCel = GetColor(0xAB47BCFF); break;
                        case TipoCeldaMapa::BLOQUEO_MANTENIMIENTO: colCel = GetColor(0xC62828FF); break;
                    }

                    bool hoverCell = !hayPopup && grafo.esPasilloBloqueable(f, c) && CheckCollisionPointRec(mousePos, rCell);
                    if (hoverCell) {
                        colCel = ColorBrightness(colCel, 0.22f);
                    }
                    DrawRectangleRec(rCell, colCel);
                    DrawRectangleLinesEx(rCell, 1.0f, hoverCell ? WHITE : ColorAlpha(borderCol, 0.35f));

                    if (tipo == TipoCeldaMapa::BLOQUEO_MANTENIMIENTO) {
                        float padX = cellSize * 0.22f;
                        DrawLineEx({ rCell.x + padX, rCell.y + padX },
                                   { rCell.x + cellSize - padX, rCell.y + cellSize - padX },
                                   2.6f * scale, WHITE);
                        DrawLineEx({ rCell.x + cellSize - padX, rCell.y + padX },
                                   { rCell.x + padX, rCell.y + cellSize - padX },
                                   2.6f * scale, WHITE);
                    }
                }
            }

            // Modulos fisicos de estanterias en el plano (1x1 azul, 2x1 naranja, 2x2 morado) con 3 pisos y enrojecimiento
            {
                auto lerpColMapa = [](Color a, Color b, float t) -> Color {
                    t = std::clamp(t, 0.0f, 1.0f);
                    return Color{
                        static_cast<unsigned char>(a.r + (b.r - a.r) * t),
                        static_cast<unsigned char>(a.g + (b.g - a.g) * t),
                        static_cast<unsigned char>(a.b + (b.b - a.b) * t),
                        255
                    };
                };
                auto drawSlotModulo = [&](int f0, int c0, int wTiles, int hTiles, int slotIdx, int numSlots, int ocupRack, Color baseCol) {
                    float padSlot = std::max(1.0f, cellSize * 0.07f);
                    Rectangle rSlot = {
                        gridX + static_cast<float>(c0) * cellSize + padSlot,
                        gridY + static_cast<float>(f0) * cellSize + padSlot,
                        static_cast<float>(wTiles) * cellSize - 2.0f * padSlot,
                        static_cast<float>(hTiles) * cellSize - 2.0f * padSlot
                    };
                    int pisosOcup = 0;
                    for (int p = 0; p < 3; p++) {
                        if (p * numSlots + slotIdx < ocupRack) pisosOcup++;
                    }
                    DrawRectangleRec(rSlot, ColorAlpha(baseCol, 0.22f));
                    if (pisosOcup > 0) {
                        float frac = static_cast<float>(pisosOcup) / 3.0f;
                        Color fillCol = (frac <= 0.5f)
                            ? lerpColMapa(baseCol, GetColor(0xFF7043FF), frac * 1.4f)
                            : lerpColMapa(GetColor(0xFF7043FF), GetColor(0xE53935FF), (frac - 0.5f) * 2.0f);
                        float fillH = std::max(2.0f, rSlot.height * frac);
                        DrawRectangleRec({ rSlot.x, rSlot.y + rSlot.height - fillH, rSlot.width, fillH }, fillCol);
                    }
                    DrawRectangleLinesEx(rSlot, 1.1f, ColorAlpha(baseCol, 0.85f));
                };

                const int ocupDel = manager.getCantidadEnCarril(1);
                const int ocupPes = manager.getCantidadEnCarril(2);
                const int ocupIrr = manager.getCantidadEnCarril(3);

                // Delicado: 60 slots 1x1 (fila 2 + pasillo de 2 filas en 3..4 + filas 5..6, cols 10..29)
                for (int idx = 0; idx < 60; idx++) {
                    int rowIdx = idx / 20;
                    int fDel = (rowIdx == 0) ? 2 : (rowIdx + 4);
                    drawSlotModulo(fDel, 10 + (idx % 20), 1, 1, idx, 60, ocupDel, GetColor(0x00ACC1FF));
                }
                // Pesado: 25 slots 2x1 (13 en f=9 cols 10..35, 12 en f=10 cols 10..33)
                for (int idx = 0; idx < 25; idx++) {
                    int f = (idx < 13) ? 9 : 10;
                    int c0 = 10 + ((idx < 13) ? idx : (idx - 13)) * 2;
                    drawSlotModulo(f, c0, 2, 1, idx, 25, ocupPes, GetColor(0xFB8C00FF));
                }
                // Irregular: 15 slots 2x2 (8 en f=13..14, 7 en f=15..16, cols 10..25)
                for (int idx = 0; idx < 15; idx++) {
                    int f0 = (idx < 8) ? 13 : 15;
                    int c0 = 10 + ((idx < 8) ? idx : (idx - 8)) * 2;
                    drawSlotModulo(f0, c0, 2, 2, idx, 15, ocupIrr, GetColor(0x9C27B0FF));
                }

                // 3 Cintas fisicas desde Entrada (col 2..5) con paquetes a escala real (1x1, 2x1, 2x2)
                auto drawCintaHorizontal = [&](int fila0, int filasAlto, int pkgW, int pkgH, Color colCinta, const char* lblCinta, int cantEnCinta) {
                    float x0 = gridX + 2.0f * cellSize + 1.0f;
                    float y0 = gridY + static_cast<float>(fila0) * cellSize + 2.0f;
                    float wBelt = 4.0f * cellSize - 2.0f;
                    float hBelt = static_cast<float>(filasAlto) * cellSize - 4.0f;
                    Rectangle rBelt = { x0, y0, wBelt, hBelt };
                    DrawRectangleRounded(rBelt, 0.16f, 4, GetColor(0x131B26FF));
                    DrawRectangleRoundedLinesEx(rBelt, 0.16f, 4, 1.8f, colCinta);

                    // Rodillos animados horizontales
                    float fase = std::fmod(static_cast<float>(GetTime()) * 20.0f, 12.0f);
                    for (float dx = fase + 5.0f; dx < rBelt.width - 5.0f; dx += 12.0f) {
                        DrawLineEx({ rBelt.x + dx, rBelt.y + 3.0f }, { rBelt.x + dx, rBelt.y + rBelt.height - 3.0f },
                                   1.2f, ColorAlpha(colCinta, 0.40f));
                    }

                    // Paquetes vivos sobre la cinta al tamano real (1x1, 2x1, 2x2)
                    float pw = static_cast<float>(pkgW) * cellSize * 0.80f;
                    float ph = static_cast<float>(pkgH) * cellSize * 0.80f;
                    float gapPk = std::max(3.0f, cellSize * 0.14f);
                    int maxVis = std::max(1, static_cast<int>((wBelt - 6.0f) / (pw + gapPk)));
                    int mostrar = std::min(cantEnCinta, maxVis);
                    for (int m = 0; m < mostrar; m++) {
                        float px = rBelt.x + rBelt.width - (static_cast<float>(m + 1) * pw) - (static_cast<float>(m) * gapPk) - 4.0f;
                        if (px < rBelt.x + 3.0f) break;
                        Rectangle rPk = { px, y0 + (hBelt - ph) * 0.5f, pw, ph };
                        DrawRectangleRec(rPk, colCinta);
                        if (pkgW == 2) {
                            DrawLineEx({ rPk.x + pw * 0.5f, rPk.y + 1.0f }, { rPk.x + pw * 0.5f, rPk.y + ph - 1.0f }, 1.0f, ColorAlpha(BLACK, 0.35f));
                        }
                        if (pkgH == 2) {
                            DrawLineEx({ rPk.x + 1.0f, rPk.y + ph * 0.5f }, { rPk.x + pw - 1.0f, rPk.y + ph * 0.5f }, 1.0f, ColorAlpha(BLACK, 0.35f));
                        }
                        DrawRectangleLinesEx(rPk, 1.2f, WHITE);
                    }

                    // Punto de recogida del robot al final de la cinta (col 6)
                    float yPick = gridY + (static_cast<float>(fila0) + static_cast<float>(filasAlto) * 0.5f) * cellSize;
                    DrawCircleV({ gridX + 6.25f * cellSize, yPick }, std::max(3.5f, cellSize * 0.16f), colCinta);
                    DrawTextClean(fontBold, lblCinta,
                        { rBelt.x + 4.0f, rBelt.y - std::max(11.0f, cellSize * 0.38f) },
                        std::max(8.5f * scale, cellSize * 0.32f), colCinta);
                };

                drawCintaHorizontal(4,  1, 1, 1, GetColor(0x00ACC1FF), "CINTA DELICADO (1x1)",
                                    static_cast<int>(manager.getCintaCategoriaVector(1).size()));
                drawCintaHorizontal(9,  1, 2, 1, GetColor(0xFB8C00FF), "CINTA PESADO (2x1)",
                                    static_cast<int>(manager.getCintaCategoriaVector(2).size()));
                drawCintaHorizontal(13, 2, 2, 2, GetColor(0x9C27B0FF), "CINTA IRREGULAR (2x2)",
                                    static_cast<int>(manager.getCintaCategoriaVector(3).size()));
            }

            // Etiquetas nitidas por zona sobre el plano
            auto drawZoneLabel = [&](int fMin, int fMax, int cMin, int cMax, const char* lbl, Color tCol) {
                Rectangle rZ = {
                    gridX + static_cast<float>(cMin) * cellSize,
                    gridY + static_cast<float>(fMin) * cellSize,
                    static_cast<float>(cMax - cMin + 1) * cellSize,
                    static_cast<float>(fMax - fMin + 1) * cellSize
                };
                DrawRectangleLinesEx(rZ, 2.0f, ColorAlpha(WHITE, 0.45f));
                float fs = std::max(10.0f * scale, std::min(14.5f * scale, cellSize * 0.55f));
                Vector2 ts = MeasureTextEx(fontBold, lbl, fs, 1.0f);
                if (ts.x > rZ.width - 4.0f) {
                    fs = fs * ((rZ.width - 4.0f) / ts.x);
                    ts = MeasureTextEx(fontBold, lbl, fs, 1.0f);
                }
                DrawTextClean(fontBold, lbl,
                    { rZ.x + (rZ.width - ts.x) * 0.5f, rZ.y + (rZ.height - ts.y) * 0.5f }, fs, tCol);
            };

            auto drawRackBadge = [&](int fTop, int cMin, const char* lbl, Color accentCol) {
                float fs = std::max(9.5f * scale, std::min(12.5f * scale, cellSize * 0.46f));
                Vector2 ts = MeasureTextEx(fontBold, lbl, fs, 0.8f);
                Rectangle rB = {
                    gridX + static_cast<float>(cMin) * cellSize + 2.0f,
                    gridY + static_cast<float>(fTop) * cellSize - ts.y - 4.0f,
                    ts.x + 12.0f,
                    ts.y + 3.0f
                };
                DrawRectangleRounded(rB, 0.3f, 4, ColorAlpha(headerBg, 0.92f));
                DrawRectangleRoundedLinesEx(rB, 0.3f, 4, 1.2f, accentCol);
                DrawTextClean(fontBold, lbl, { rB.x + 6.0f, rB.y + 1.5f }, fs, accentCol);
            };

            auto drawChargingStationLabel = [&](int cMin, int cMax, const char* tipoLbl, Color accentCol) {
                Rectangle rZ = {
                    gridX + static_cast<float>(cMin) * cellSize,
                    gridY + 21.0f * cellSize,
                    static_cast<float>(cMax - cMin + 1) * cellSize,
                    2.0f * cellSize
                };
                DrawRectangleRec({ rZ.x + 1.0f, rZ.y + 1.0f, rZ.width - 2.0f, std::max(5.0f, cellSize * 0.24f) }, accentCol);
                DrawRectangleLinesEx(rZ, 2.0f, ColorAlpha(WHITE, 0.55f));
                float fsTop = std::max(8.5f * scale, std::min(11.5f * scale, cellSize * 0.42f));
                float fsSub = std::max(8.5f * scale, std::min(12.0f * scale, cellSize * 0.44f));
                Vector2 ts1 = MeasureTextEx(fontBold, "EST. CARGA", fsTop, 0.8f);
                if (ts1.x > rZ.width - 6.0f) {
                    fsTop *= (rZ.width - 6.0f) / ts1.x;
                    ts1 = MeasureTextEx(fontBold, "EST. CARGA", fsTop, 0.8f);
                }
                Vector2 ts2 = MeasureTextEx(fontBold, tipoLbl, fsSub, 0.8f);
                if (ts2.x > rZ.width - 6.0f) {
                    fsSub *= (rZ.width - 6.0f) / ts2.x;
                    ts2 = MeasureTextEx(fontBold, tipoLbl, fsSub, 0.8f);
                }
                float topY = rZ.y + (rZ.height - (ts1.y + ts2.y + 2.0f)) * 0.5f + cellSize * 0.08f;
                DrawTextClean(fontBold, "EST. CARGA",
                    { rZ.x + (rZ.width - ts1.x) * 0.5f, topY }, fsTop, BLACK);
                DrawTextClean(fontBold, tipoLbl,
                    { rZ.x + (rZ.width - ts2.x) * 0.5f, topY + ts1.y + 2.0f }, fsSub, BLACK);
            };

            drawZoneLabel(3, 15, 0, 1, "ENTRADA", WHITE);
            drawChargingStationLabel(2,  3,  "DELICADO 1",  GetColor(0x00ACC1FF));
            drawChargingStationLabel(6,  7,  "DELICADO 2",  GetColor(0x00ACC1FF));
            drawChargingStationLabel(10, 11, "PESADO 1",    GetColor(0xFB8C00FF));
            drawChargingStationLabel(14, 15, "PESADO 2",    GetColor(0xFB8C00FF));
            drawChargingStationLabel(18, 19, "IRREGULAR 1", GetColor(0x9C27B0FF));
            drawChargingStationLabel(22, 23, "IRREGULAR 2", GetColor(0x9C27B0FF));
            drawChargingStationLabel(26, 27, "EXPERTO 1",   GetColor(0xF57F17FF));
            drawChargingStationLabel(30, 31, "EXPERTO 2",   GetColor(0xF57F17FF));
            drawZoneLabel(2, 4, 40, 41, "NORTE", WHITE);
            drawZoneLabel(9, 11, 40, 41, "CENTRO", WHITE);
            drawZoneLabel(16, 18, 40, 41, "SUR", WHITE);

            // Overlay del grafo exclusivamente en Modo Debug (Ctrl + D)
            if (modoDebug) {
                const auto& ady = grafo.getAdyacencia();
                for (int u = 0; u < GrafoAlmacen::TOTAL_NODOS; u++) {
                    if (!grafo.esTransitableNodo(u)) continue;
                    Vector2 pu = getCellCenter(u);
                    for (const auto& ar : ady[u]) {
                        if (ar.destino > u && grafo.esTransitableNodo(ar.destino)) {
                            Vector2 pv = getCellCenter(ar.destino);
                            DrawLineEx(pu, pv, 1.4f * scale, ColorAlpha(SKYBLUE, 0.28f));
                        }
                    }
                }
                for (int u = 0; u < GrafoAlmacen::TOTAL_NODOS; u++) {
                    if (!grafo.esTransitableNodo(u)) continue;
                    DrawCircleV(getCellCenter(u), std::max(2.0f, cellSize * 0.08f), ColorAlpha(SKYBLUE, 0.45f));
                }
            }

            // Capa opcional de Red Troncal Minima
            if (mostrarRedMinima) {
                for (const auto& ar : redMin.aristas) {
                    for (size_t i = 0; i + 1 < ar.rutaNodos.size(); i++) {
                        DrawLineEx(getCellCenter(ar.rutaNodos[i]), getCellCenter(ar.rutaNodos[i + 1]),
                            4.0f * scale, ColorAlpha(emeraldCol, 0.85f));
                    }
                }
                for (const auto& pc : grafo.getPuntosCriticos()) {
                    if (grafo.esTransitableNodo(pc.nodoAcceso)) {
                        Vector2 pa = getCellCenter(pc.nodoAcceso);
                        float dotRad = std::max(4.0f, cellSize * 0.16f);
                        DrawCircleV(pa, dotRad, emeraldCol);
                        DrawCircleLinesV(pa, dotRad, WHITE);
                    }
                }
            }

            // Rutas activas de los robots AMR (centradas en la huella s x s de cada robot)
            for (const auto& r : flotaMapa) {
                if (r.rutaNodos.empty() || r.indicePasoRuta >= r.rutaNodos.size()) continue;
                int s = r.getTamanoHuella();
                Color rCol = ColorAlpha(GetCatColor(r.categoriaAsignada), 0.78f);
                Vector2 prevPt = {
                    gridX + (r.posX + static_cast<float>(s) * 0.5f) * cellSize,
                    gridY + (r.posY + static_cast<float>(s) * 0.5f) * cellSize
                };
                for (size_t k = r.indicePasoRuta + 1; k < r.rutaNodos.size(); k++) {
                    int fn = GrafoAlmacen::filaDeNodo(r.rutaNodos[k]);
                    int cn = GrafoAlmacen::colDeNodo(r.rutaNodos[k]);
                    Vector2 nextPt = {
                        gridX + (static_cast<float>(cn) + static_cast<float>(s) * 0.5f) * cellSize,
                        gridY + (static_cast<float>(fn) + static_cast<float>(s) * 0.5f) * cellSize
                    };
                    DrawLineEx(prevPt, nextPt, 2.4f * scale, rCol);
                    prevPt = nextPt;
                }
                DrawCircleV(prevPt, std::max(3.0f, cellSize * 0.12f), rCol);
            }

            // Robots AMR animados sobre el plano con huella exacta (ancla arriba-izquierda [posX, posX+s) x [posY, posY+s)):
            // Delicado = 1 tile (1x1), Pesado / Irregular / Experto = 4 tiles (2x2)
            for (const auto& r : flotaMapa) {
                int s = r.getTamanoHuella();
                Rectangle rBot = {
                    gridX + (r.posX + 0.12f) * cellSize,
                    gridY + (r.posY + 0.12f) * cellSize,
                    (static_cast<float>(s) - 0.24f) * cellSize,
                    (static_cast<float>(s) - 0.24f) * cellSize
                };
                Vector2 rPos = {
                    gridX + (r.posX + static_cast<float>(s) * 0.5f) * cellSize,
                    gridY + (r.posY + static_cast<float>(s) * 0.5f) * cellSize
                };
                Color bodyCol = GetCatColor(r.categoriaAsignada);
                Color ringCol = WHITE;
                if (r.bloqueadoSinRuta || wes.estaEnParadaEmergencia()) {
                    ringCol = redCol;
                } else if (r.estado == EstadoAMR::RECARGANDO || r.estado == EstadoAMR::YENDO_A_RECARGA) {
                    ringCol = GOLD;
                }

                DrawRectangleRounded(rBot, 0.18f, 6, bodyCol);
                if (s == 2) {
                    DrawLineEx({ rPos.x, rBot.y + 3.0f }, { rPos.x, rBot.y + rBot.height - 3.0f }, 1.4f * scale, ColorAlpha(BLACK, 0.35f));
                    DrawLineEx({ rBot.x + 3.0f, rPos.y }, { rBot.x + rBot.width - 3.0f, rPos.y }, 1.4f * scale, ColorAlpha(BLACK, 0.35f));
                }
                DrawRectangleRoundedLinesEx(rBot, 0.18f, 6, (r.bloqueadoSinRuta || wes.estaEnParadaEmergencia()) ? 2.5f * scale : 1.8f * scale, ringCol);

                // Indicador de carga cuando transporta un repuesto
                if (r.cargaPedido.has_value()) {
                    float pkgSz = std::max(6.0f, cellSize * 0.24f);
                    Rectangle rPkg = { rBot.x + rBot.width - pkgSz * 0.85f, rBot.y - pkgSz * 0.25f, pkgSz, pkgSz };
                    DrawRectangleRec(rPkg, GOLD);
                    DrawRectangleLinesEx(rPkg, 1.0f, BLACK);
                }

                // Nombre del robot (AMR-N)
                float lblSize = std::max(9.5f * scale, std::min(12.0f * scale, cellSize * 0.28f));
                Vector2 szNom = MeasureTextEx(fontBold, r.nombre.c_str(), lblSize, 1.0f);
                DrawTextClean(fontBold, r.nombre.c_str(),
                    { rPos.x - szNom.x * 0.5f, rBot.y - lblSize - 1.0f }, lblSize, textMain);

                // Mini barra de bateria
                float batW = std::max(rBot.width, cellSize * 0.68f);
                float batH = std::max(3.5f, 4.0f * scale);
                float batX = rPos.x - batW * 0.5f;
                float batY = rBot.y + rBot.height + 2.0f;
                float batRatio = std::clamp(static_cast<float>(r.bateria / 100.0), 0.0f, 1.0f);
                Color batCol = (r.bateria <= r.umbralBateriaCarga) ? redCol : ((r.bateria < 45.0) ? amberCol : greenCol);
                DrawRectangleRec({ batX, batY, batW, batH }, headerBg);
                if (batRatio > 0.0f) {
                    DrawRectangleRec({ batX, batY, batW * batRatio, batH }, batCol);
                }
                DrawRectangleLinesEx({ batX, batY, batW, batH }, 1.0f, borderCol);
            }

            // Clic izquierdo estricto dentro del grid 40x22 para bloquear/desbloquear pasillo
            if (!hayPopup && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, rGridBounds)) {
                int colClick = static_cast<int>((mousePos.x - gridX) / cellSize);
                int filaClick = static_cast<int>((mousePos.y - gridY) / cellSize);
                if (colClick >= 0 && colClick < GrafoAlmacen::COLUMNAS &&
                    filaClick >= 0 && filaClick < GrafoAlmacen::FILAS) {
                    wes.alternarBloqueoCelda(filaClick, colClick);
                }
            }

            // --- PANEL DERECHO: CONECTIVIDAD, METRICAS, CONTROLES Y LEYENDA ---
            float rx = rRight.x + 14 * scale;
            float rw = rightW - 28 * scale;
            float ry = rRight.y + 12 * scale;

            // 1) Banner de Conectividad
            float connBaseH = conn.todoConectado ? (68 * scale) : std::min(148 * scale, (78 + static_cast<float>(conn.alertas.size()) * 18) * scale);
            Rectangle rBannerConn = { rx, ry, rw, connBaseH };
            Color bannerCol = conn.todoConectado ? greenCol : redCol;
            DrawRectangleRounded(rBannerConn, 0.08f, 6, ColorAlpha(bannerCol, 0.22f));
            DrawRectangleRoundedLines(rBannerConn, 0.08f, 6, bannerCol);

            if (conn.todoConectado) {
                DrawTextClean(fontBold, "100% Conectado", { rx + 12 * scale, ry + 12 * scale }, fTitle, GetColor(0x81C784FF));
                DrawTextClean(fontReg, "Todas las zonas operativas accesibles.",
                    { rx + 12 * scale, ry + 38 * scale }, fHelper, textMain);
            } else {
                DrawTextClean(fontBold, TextFormat("ALERTA DE AISLAMIENTO (%.0f%%)", conn.porcentajeConectividad),
                    { rx + 12 * scale, ry + 10 * scale }, fBody, GetColor(0xFF8A80FF));
                for (size_t i = 0; i < conn.alertas.size() && i < 4; i++) {
                    DrawTextClean(fontReg, conn.alertas[i].c_str(),
                        { rx + 12 * scale, ry + (36 + static_cast<float>(i) * 18) * scale }, 12.0f * scale, textMain);
                }
            }
            ry += connBaseH + 10 * scale;

            // 2) Tarjeta de Metricas Espaciales en Vivo
            int robotsEnRuta = 0;
            int robotsBloqueados = 0;
            for (const auto& r : flotaMapa) {
                if (!r.rutaNodos.empty() &&
                    (r.estado == EstadoAMR::VOLVIENDO_A_ESTACION ||
                     r.estado == EstadoAMR::YENDO_A_CINTA ||
                     r.estado == EstadoAMR::GUARDANDO_EN_RACK ||
                     r.estado == EstadoAMR::RECOGIENDO_RACK ||
                     r.estado == EstadoAMR::LLEVANDO_A_SALIDA ||
                     r.estado == EstadoAMR::YENDO_A_RECARGA)) {
                    robotsEnRuta++;
                }
                if (r.bloqueadoSinRuta) robotsBloqueados++;
            }

            float metH = (robotsBloqueados > 0 ? 124.0f : 104.0f) * scale;
            Rectangle rMetCard = { rx, ry, rw, metH };
            DrawRectangleRounded(rMetCard, 0.06f, 6, cardBg);
            DrawRectangleRoundedLines(rMetCard, 0.06f, 6, borderCol);

            float my = ry + 10 * scale;
            DrawTextClean(fontBold, TextFormat("Red Troncal Minima: %.1f m", redMin.pesoTotalMetros),
                { rx + 12 * scale, my }, fHelper, emeraldCol);
            my += 22 * scale;
            DrawTextClean(fontReg, TextFormat("Pasillos Bloqueados: %d", grafo.contarBloqueos()),
                { rx + 12 * scale, my }, fHelper, textMain);
            my += 22 * scale;
            DrawTextClean(fontReg, TextFormat("Robots en Ruta: %d / %d", robotsEnRuta, static_cast<int>(flotaMapa.size())),
                { rx + 12 * scale, my }, fHelper, textMain);
            if (robotsBloqueados > 0) {
                my += 20 * scale;
                DrawTextClean(fontBold, TextFormat("Robots sin ruta: %d", robotsBloqueados),
                    { rx + 12 * scale, my }, fHelper, GetColor(0xFF8A80FF));
            }
            my += 22 * scale;
            DrawTextClean(fontBold, TextFormat("Estado Seguridad: %s", wes.estaEnParadaEmergencia() ? "DETENIDO (E-STOP)" : "OPERATIVO"),
                { rx + 12 * scale, my }, fHelper, wes.estaEnParadaEmergencia() ? GetColor(0xFF8A80FF) : GetColor(0x81C784FF));

            ry += metH + 10 * scale;

            if (robotsEnRuta == 0 && !wes.estaEnParadaEmergencia()) {
                DrawTextClean(fontReg,
                    manager.getCantidadEnRack() > 0
                        ? "Flota en espera: solicite piezas en [F3] Salida."
                        : "Flota en espera: ingrese y solicite piezas.",
                    { rx + 4 * scale, ry }, 11.5f * scale, amberCol);
                ry += 18 * scale;
            }

            // 3) Botones de Control Operativo
            float btnH = 36.0f * scale;
            if (DrawBtn(fontBold, { rx, ry, rw, btnH },
                mostrarRedMinima ? "Ocultar Red Minima" : "Mostrar Red Minima",
                mostrarRedMinima ? emeraldCol : cardBg, mostrarRedMinima ? WHITE : emeraldCol,
                mostrarRedMinima ? BLACK : textMain, fHelper, mousePos) && !hayPopup) {
                mostrarRedMinima = !mostrarRedMinima;
            }
            ry += btnH + 8 * scale;

            if (DrawBtn(fontBold, { rx, ry, rw, btnH }, "Limpiar Bloqueos",
                cardBg, borderCol, textMain, fHelper, mousePos) && !hayPopup) {
                wes.limpiarBloqueosMapa();
            }
            ry += btnH + 8 * scale;

            bool estopOn = wes.estaEnParadaEmergencia();
            if (DrawBtn(fontBold, { rx, ry, rw, btnH + 4 * scale },
                estopOn ? "REANUDAR OPERACION" : "PARADA EMERGENCIA (E-STOP)",
                estopOn ? greenCol : redCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                wes.setParadaEmergencia(!estopOn);
            }
            ry += btnH + 12 * scale;

            if (modoDebug) {
                if (DrawBtn(fontBold, { rx, ry, rw, btnH - 2 * scale }, "Despachar Demo (Debug)",
                    blueCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                    if (wes.estaEnParadaEmergencia()) wes.setParadaEmergencia(false);
                    if (wes.estaPausado()) wes.setPausado(false);
                    if (manager.getCantidadEnRack() < 3) {
                        wes.inyectarRafagaPedidos(5);
                        for (int k = 0; k < 5; k++) manager.procesarAlmacenamiento(wes.getTiempoSimulado());
                    }
                    int despachados = 0;
                    for (int c = 1; c <= 3; c++) {
                        auto v = manager.getCarrilRackVector(c);
                        for (const auto& pk : v) {
                            if (!pk.solicitadoPorMensajero) {
                                int linea = WarehouseManager::getLineaPorZona(pk.zonaDestino);
                                if (wes.solicitarPaqueteRepartidor(pk.id, linea, 3)) {
                                    despachados++;
                                    break;
                                }
                            }
                        }
                    }
                    if (despachados == 0) {
                        auto v = manager.getRackCompletoVector();
                        if (!v.empty() && !v[0].solicitadoPorMensajero) {
                            wes.solicitarPaqueteRepartidor(v[0].id, WarehouseManager::getLineaPorZona(v[0].zonaDestino), 3);
                        }
                    }
                }
                ry += btnH + 6 * scale;
            }

            // 4) Leyenda Compacta (2 columnas x 4 filas para adaptarse sin solaparse)
            float legH = rRight.y + rRight.height - ry - 10 * scale;
            if (legH >= 74 * scale) {
                Rectangle rLeg = { rx, ry, rw, legH };
                DrawRectangleRounded(rLeg, 0.06f, 6, cardBg);
                DrawRectangleRoundedLines(rLeg, 0.06f, 6, borderCol);
                DrawTextClean(fontBold, "LEYENDA DEL PLANO", { rx + 12 * scale, ry + 8 * scale }, fHelper, textSub);

                struct ItemLeyenda { Color col; const char* txt; };
                const ItemLeyenda items[8] = {
                    { GetColor(0x1565C0FF), "Entrada" },
                    { GetColor(0x00ACC1FF), "Delicado" },
                    { GetColor(0xFB8C00FF), "Pesado" },
                    { GetColor(0x9C27B0FF), "Irregular" },
                    { GetColor(0xFDD835FF), "Estacion Carga" },
                    { GetColor(0x26A69AFF), "Muelles N/C/S" },
                    { GetColor(0xC62828FF), "Bloqueo" },
                    { emeraldCol,           "Red Minima" }
                };

                float lyBase = ry + 30 * scale;
                float colLegW = (rw - 24 * scale) * 0.5f;
                float stepY = std::min(24.0f * scale, std::max(14.0f * scale, (legH - 36.0f * scale) / 4.0f));
                for (int i = 0; i < 8; i++) {
                    int colIdx = i / 4;
                    int rowIdx = i % 4;
                    float ix = rx + 12 * scale + static_cast<float>(colIdx) * colLegW;
                    float iy = lyBase + static_cast<float>(rowIdx) * stepY;
                    DrawRectangleRec({ ix, iy + 2 * scale, 11 * scale, 11 * scale }, items[i].col);
                    DrawRectangleLinesEx({ ix, iy + 2 * scale, 11 * scale, 11 * scale }, 1.0f, WHITE);
                    DrawTextClean(fontReg, items[i].txt, { ix + 17 * scale, iy }, 11.5f * scale, textMain);
                }
            }
        }

        // =========================================================================
        // SUBMENU 5: AUDITORIA Y AJUSTES
        // =========================================================================
        else if (menuActual == MENU_AUDITORIA) {
            Rectangle rAud = { pad, bodyY, bodyW, bodyH };
            DrawRectangleRounded(rAud, 0.02f, 6, panelBg);
            DrawRectangleRoundedLines(rAud, 0.02f, 6, borderCol);

            int numSubTabs = modoDebug ? 4 : 3;
            if (!modoDebug && tabAud == AUD_AJUSTES) {
                tabAud = AUD_BUSCADOR;
                focusCfgCap = false;
            }
            float stW = (bodyW - 28 * scale - (numSubTabs - 1) * 7 * scale) / static_cast<float>(numSubTabs);
            const char* stNames[4] = { "Buscador de Repuestos", "Catalogo Completo", "Demoras y Pedidos", "Ajustes (Debug)" };
            for (int s = 0; s < numSubTabs; s++) {
                Rectangle rS = { rAud.x + 14 * scale + s * (stW + 7 * scale), rAud.y + 12 * scale, stW, 36 * scale };
                if (DrawBtn(fontBold, rS, stNames[s], static_cast<int>(tabAud) == s ? blueCol : cardBg,
                    static_cast<int>(tabAud) == s ? WHITE : borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                    tabAud = static_cast<SubtabAuditoria>(s);
                }
            }

            float subY = rAud.y + 62 * scale;

            // --- TAB 5.1: BUSCADOR ---
            if (tabAud == AUD_BUSCADOR) {
                DrawTextClean(fontBold, "BUSCADOR DE REPUESTOS POR NOMBRE O ID:",
                    { rAud.x + 18 * scale, subY }, fBody, GetColor(0x64B5F6FF));

                Rectangle rInBusq = { rAud.x + 18 * scale, subY + 28 * scale, bodyW - 190 * scale, 40 * scale };
                Rectangle rBtnBusq = { rInBusq.x + rInBusq.width + 10 * scale, rInBusq.y, 144 * scale, 40 * scale };
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !hayPopup) focusAudBusq = CheckCollisionPointRec(mousePos, rInBusq);
                if (focusAudBusq && !hayPopup) CapturarTexto(bufAudBusq, 28, false);

                DrawRectangleRec(rInBusq, focusAudBusq ? cardBg : headerBg);
                DrawRectangleLinesEx(rInBusq, 2.0f, focusAudBusq ? blueCol : borderCol);
                std::string sB = bufAudBusq;
                if (focusAudBusq && cursorVis) sB += "|";
                DrawTextClean(fontBold, sB.empty() ? "Escriba ID o nombre del repuesto..." : sB.c_str(),
                    { rInBusq.x + 12 * scale, rInBusq.y + 10 * scale }, fBody, sB.empty() ? textSub : textMain);

                auto ejecutarBusq = [&](int idB) {
                    if (idB <= 0) {
                        auto resSug = manager.sugerirPedidos(bufAudBusq, 1);
                        if (!resSug.empty()) idB = ExtraerIdDeTexto(resSug[0]);
                    }
                    if (idB > 0 && manager.rastrearPedido(idB, pedEncontrado, posEnCola)) {
                        hayResultadoBusq = true;
                        busqSinResultado = false;
                        hayIncEncontrada = manager.buscarIncidencia(idB, incEncontrada);
                    } else {
                        hayResultadoBusq = false;
                        busqSinResultado = (strlen(bufAudBusq) > 0);
                    }
                };

                if (!hayPopup && (DrawBtn(fontBold, rBtnBusq, "Buscar", blueCol, WHITE, WHITE, fHelper, mousePos) ||
                    (focusAudBusq && IsKeyPressed(KEY_ENTER)))) {
                    ejecutarBusq(ExtraerIdDeTexto(bufAudBusq));
                }

                float colW = (bodyW - 50 * scale) / 2.0f;
                DrawTextClean(fontBold, "Coincidencias sugeridas:", { rAud.x + 18 * scale, subY + 82 * scale }, fHelper, textSub);
                auto sugAud = manager.sugerirPedidos(bufAudBusq, 6);
                for (size_t i = 0; i < sugAud.size() && i < 6; i++) {
                    Rectangle rSG = { rAud.x + 18 * scale, subY + (108 + i * 44) * scale, colW, 38 * scale };
                    if (DrawBtn(fontReg, rSG, sugAud[i].c_str(), cardBg, blueCol, GetColor(0x90CAF9FF), fHelper, mousePos) && !hayPopup) {
                        int idSug = ExtraerIdDeTexto(sugAud[i]);
                        snprintf(bufAudBusq, sizeof(bufAudBusq), "%d", idSug);
                        ejecutarBusq(idSug);
                    }
                }

                Rectangle rExp = { rAud.x + 32 * scale + colW, subY + 82 * scale, colW, bodyH - 160 * scale };
                DrawRectangleRounded(rExp, 0.06f, 6, cardBg);
                DrawRectangleRoundedLines(rExp, 0.06f, 6, borderCol);
                if (hayResultadoBusq) {
                    DrawTextClean(fontBold, TextFormat("FICHA DE REPUESTO #%d", pedEncontrado.id), { rExp.x + 16 * scale, rExp.y + 16 * scale }, fTitle, amberCol);
                    DrawTextClean(fontBold, pedEncontrado.descripcion.c_str(), { rExp.x + 16 * scale, rExp.y + 46 * scale }, fBody, textMain);
                    DrawTextClean(fontReg, TextFormat("Estanteria: %s", pedEncontrado.categoria.c_str()), { rExp.x + 16 * scale, rExp.y + 80 * scale }, fBody, GetCatColor(pedEncontrado.categoria));
                    DrawTextClean(fontReg, TextFormat("Destino: %s - %s", pedEncontrado.zonaDestino.c_str(), pedEncontrado.sectorDestino.c_str()),
                        { rExp.x + 16 * scale, rExp.y + 110 * scale }, fBody, GetZonaColor(pedEncontrado.zonaDestino));
                    DrawTextClean(fontReg, TextFormat("Urgencia actual: %s", GetPrioNombre(pedEncontrado.prioridad)),
                        { rExp.x + 16 * scale, rExp.y + 140 * scale }, fBody, GetPrioColor(pedEncontrado.prioridad));
                    DrawTextClean(fontReg, TextFormat("Estado: %s  |  Robot: %s", pedEncontrado.estado.c_str(), pedEncontrado.robotAsignado.c_str()),
                        { rExp.x + 16 * scale, rExp.y + 170 * scale }, fBody, GetColor(0x81C784FF));
                    if (pedEncontrado.estado == "Almacenado") {
                        DrawTextClean(fontReg, TextFormat("Turno en estanteria: #%d", posEnCola), { rExp.x + 16 * scale, rExp.y + 200 * scale }, fBody, textMain);
                    }
                    if (hayIncEncontrada) {
                        DrawTextClean(fontBold, TextFormat("Nota: %s", incEncontrada.ultimoEvento.c_str()),
                            { rExp.x + 16 * scale, rExp.y + 234 * scale }, fHelper, GOLD);
                    }
                } else if (busqSinResultado) {
                    DrawTextClean(fontBold, "Repuesto no encontrado con ese ID o nombre.",
                        { rExp.x + 16 * scale, rExp.y + 24 * scale }, fBody, GetColor(0xFF8A80FF));
                } else {
                    DrawTextClean(fontReg, "Elija una sugerencia o busque por ID para ver el detalle completo.",
                        { rExp.x + 16 * scale, rExp.y + 24 * scale }, fHelper, textSub);
                }
            }

            // --- TAB 5.2: CATALOGO COMPLETO (CON FILTROS Y ORDENAMIENTO) ---
            else if (tabAud == AUD_CATALOGO) {
                float fx = rAud.x + 18 * scale;
                float fy = subY;
                float fh = 34.0f * scale;
                float fGap = 8.0f * scale;
                float limW = 110.0f * scale;
                float filtroW = (bodyW - 36.0f * scale - limW - fGap * 4.0f) / 4.0f;

                const char* catFilVals[4] = { "", "Delicado", "Pesado", "Irregular" };
                const char* catFilLbls[4] = { "Categoria: Todas", "Cat: Delicado", "Cat: Pesado", "Cat: Irregular" };
                Rectangle rCatFil = { fx, fy, filtroW, fh };
                Color bgCatFil = (filtroCat > 0) ? GetCatColor(catFilVals[filtroCat]) : cardBg;
                if (DrawBtn(fontBold, rCatFil, catFilLbls[filtroCat], bgCatFil,
                    filtroCat > 0 ? WHITE : borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                    filtroCat = (filtroCat + 1) % 4;
                    paginaCat = 0;
                }
                fx += filtroW + fGap;

                const char* estLbls[4] = { "Estado: Todos", "Almacenado", "En Espera", "Despachado" };
                Rectangle rEstFil = { fx, fy, filtroW, fh };
                if (DrawBtn(fontBold, rEstFil, estLbls[filtroEstado],
                    filtroEstado > 0 ? blueCol : cardBg, filtroEstado > 0 ? WHITE : borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                    filtroEstado = (filtroEstado + 1) % 4;
                    paginaCat = 0;
                }
                fx += filtroW + fGap;

                const char* zonFilLbls[4] = { "Zona: Todas", "Zona Norte", "Zona Centro", "Zona Sur" };
                Rectangle rZonFil = { fx, fy, filtroW, fh };
                Color zFilCol = (filtroZona > 0) ? GetZonaColor(zonFilLbls[filtroZona]) : cardBg;
                if (DrawBtn(fontBold, rZonFil, zonFilLbls[filtroZona], zFilCol,
                    filtroZona > 0 ? WHITE : borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                    filtroZona = (filtroZona + 1) % 4;
                    paginaCat = 0;
                }
                fx += filtroW + fGap;

                const char* ordLbls[5] = { "Orden: Recientes", "Orden: ID", "Orden: Nombre", "Orden: Categoria", "Orden: Zona" };
                Rectangle rOrd = { fx, fy, filtroW, fh };
                if (DrawBtn(fontBold, rOrd, ordLbls[ordenCat],
                    ordenCat > 0 ? amberCol : cardBg, ordenCat > 0 ? WHITE : borderCol, WHITE, fHelper, mousePos) && !hayPopup) {
                    ordenCat = (ordenCat + 1) % 5;
                    paginaCat = 0;
                }
                fx += filtroW + fGap;

                if (DrawBtn(fontBold, { fx, fy, limW, fh }, "Limpiar",
                    cardBg, borderCol, textSub, fHelper, mousePos) && !hayPopup) {
                    filtroCat = 0;
                    filtroEstado = 0;
                    filtroZona = 0;
                    ordenCat = 0;
                    paginaCat = 0;
                }

                const auto& cat = manager.getCatalogoGlobal();
                std::vector<Pedido> catFiltrado;
                catFiltrado.reserve(cat.size());
                for (const auto& p : cat) {
                    if (filtroCat > 0 && p.categoria != catFilVals[filtroCat]) continue;
                    if (filtroEstado == 1 && p.estado != "Almacenado") continue;
                    if (filtroEstado == 2 && p.estado != "En Espera") continue;
                    if (filtroEstado == 3 && p.estado != "Despachado") continue;
                    if (filtroZona > 0 && p.zonaDestino != zonFilLbls[filtroZona]) continue;
                    catFiltrado.push_back(p);
                }

                if (ordenCat == 0) {
                    std::reverse(catFiltrado.begin(), catFiltrado.end());
                } else if (ordenCat == 1) {
                    std::sort(catFiltrado.begin(), catFiltrado.end(), [](const Pedido& a, const Pedido& b) {
                        return a.id < b.id;
                    });
                } else if (ordenCat == 2) {
                    std::sort(catFiltrado.begin(), catFiltrado.end(), [](const Pedido& a, const Pedido& b) {
                        if (a.descripcion != b.descripcion) return a.descripcion < b.descripcion;
                        return a.id < b.id;
                    });
                } else if (ordenCat == 3) {
                    std::sort(catFiltrado.begin(), catFiltrado.end(), [](const Pedido& a, const Pedido& b) {
                        if (a.categoria != b.categoria) return a.categoria < b.categoria;
                        return a.id < b.id;
                    });
                } else if (ordenCat == 4) {
                    std::sort(catFiltrado.begin(), catFiltrado.end(), [](const Pedido& a, const Pedido& b) {
                        if (a.zonaDestino != b.zonaDestino) return a.zonaDestino < b.zonaDestino;
                        if (a.sectorDestino != b.sectorDestino) return a.sectorDestino < b.sectorDestino;
                        return a.id < b.id;
                    });
                }

                const int colsGrid = 4;
                const int rowsGrid = 2;
                int porPag = colsGrid * rowsGrid;
                int totPag = catFiltrado.empty() ? 1 : static_cast<int>(ceil(static_cast<double>(catFiltrado.size()) / porPag));
                paginaCat = std::clamp(paginaCat, 0, totPag - 1);

                float listCatY = subY + 46 * scale;
                float gridAreaH = (rAud.y + rAud.height - 62 * scale) - listCatY;
                float gapCard = 12 * scale;
                float cardW = (bodyW - 36 * scale - (colsGrid - 1) * gapCard) / colsGrid;
                float cardH = std::max(125 * scale, (gridAreaH - (rowsGrid - 1) * gapCard) / rowsGrid);

                if (catFiltrado.empty()) {
                    DrawTextClean(fontReg, "No hay repuestos que coincidan con los filtros seleccionados.",
                        { rAud.x + 20 * scale, listCatY + 24 * scale }, fBody, textSub);
                } else {
                    int ini = paginaCat * porPag;
                    int fin = std::min(static_cast<int>(catFiltrado.size()), ini + porPag);
                    for (int i = ini; i < fin; i++) {
                        const auto& p = catFiltrado[i];
                        int idxInPag = i - ini;
                        int colG = idxInPag % colsGrid;
                        int rowG = idxInPag / colsGrid;
                        Rectangle rCard = {
                            rAud.x + 18 * scale + colG * (cardW + gapCard),
                            listCatY + rowG * (cardH + gapCard),
                            cardW,
                            cardH
                        };
                        Color cRowCat = GetCatColor(p.categoria);
                        DrawRectangleRounded(rCard, 0.08f, 6, cardBg);
                        DrawRectangleRoundedLinesEx(rCard, 0.08f, 6, 1.5f, p.solicitadoPorMensajero ? GOLD : borderCol);
                        DrawRectangleRec({ rCard.x + 10 * scale, rCard.y + 4 * scale, rCard.width - 20 * scale, 4 * scale }, cRowCat);

                        // Encabezado: #ID y Estado
                        DrawTextClean(fontBold, TextFormat("#%d", p.id),
                            { rCard.x + 12 * scale, rCard.y + 13 * scale }, 12.5f * scale, cRowCat);
                        const char* estTxt = p.solicitadoPorMensajero ? "PEDIDO" : p.estado.c_str();
                        Color estCol = p.solicitadoPorMensajero ? GOLD
                            : (p.estado == "Almacenado" ? GetColor(0x81C784FF)
                            : (p.estado == "Despachado" ? GetColor(0x64B5F6FF) : textSub));
                        Vector2 tsEst = MeasureTextEx(fontBold, estTxt, 11.0f * scale, 0.5f);
                        DrawTextClean(fontBold, estTxt,
                            { rCard.x + rCard.width - tsEst.x - 12 * scale, rCard.y + 14 * scale }, 11.0f * scale, estCol);

                        // Cuadro grafico con fotografia real del tipo de repuesto
                        float iconBoxH = std::max(46 * scale, cardH - 86 * scale);
                        Rectangle rIcon = { rCard.x + 14 * scale, rCard.y + 32 * scale, rCard.width - 28 * scale, iconBoxH };
                        DrawRectangleRounded(rIcon, 0.12f, 6, headerBg);
                        Texture2D texPart = ObtenerTexturaRepuesto(p.descripcion, texRepuestos);
                        if (texPart.id > 0) {
                            float padImg = 4.0f * scale;
                            float availW = std::max(10.0f, rIcon.width - 2.0f * padImg);
                            float availH = std::max(10.0f, rIcon.height - 2.0f * padImg);
                            float aspect = static_cast<float>(texPart.width) / static_cast<float>(std::max(1, texPart.height));
                            float drawW = availW;
                            float drawH = drawW / aspect;
                            if (drawH > availH) {
                                drawH = availH;
                                drawW = drawH * aspect;
                            }
                            Rectangle dst = {
                                rIcon.x + (rIcon.width - drawW) * 0.5f,
                                rIcon.y + (rIcon.height - drawH) * 0.5f,
                                drawW,
                                drawH
                            };
                            DrawTexturePro(texPart,
                                { 0.0f, 0.0f, static_cast<float>(texPart.width), static_cast<float>(texPart.height) },
                                dst, { 0.0f, 0.0f }, 0.0f, WHITE);
                        } else {
                            DrawRepuestoIcon(p.descripcion, rIcon, cRowCat);
                        }
                        DrawRectangleRoundedLinesEx(rIcon, 0.12f, 6, 1.0f, ColorAlpha(cRowCat, 0.45f));

                        // Nombre y detalles debajo del cuadro
                        float textY = rIcon.y + rIcon.height + 7 * scale;
                        std::string nombreCorto = p.descripcion.size() > 26
                            ? (p.descripcion.substr(0, 23) + "...")
                            : p.descripcion;
                        DrawTextClean(fontBold, nombreCorto.c_str(),
                            { rCard.x + 12 * scale, textY }, 12.5f * scale, textMain);
                        DrawTextClean(fontReg, TextFormat("%s  |  %s (%s)",
                            p.categoria.c_str(), p.zonaDestino.c_str(), p.sectorDestino.c_str()),
                            { rCard.x + 12 * scale, textY + 18 * scale }, 11.0f * scale, textSub);
                    }
                }

                float py = rAud.y + rAud.height - 52 * scale;
                if (DrawBtn(fontBold, { rAud.x + 18 * scale, py, 120 * scale, 38 * scale }, "< Anterior", cardBg, borderCol, textMain, fHelper, mousePos) && !hayPopup && paginaCat > 0) paginaCat--;
                if (DrawBtn(fontBold, { rAud.x + 148 * scale, py, 120 * scale, 38 * scale }, "Siguiente >", cardBg, borderCol, textMain, fHelper, mousePos) && !hayPopup && paginaCat < totPag - 1) paginaCat++;
                DrawTextClean(fontBold, TextFormat("Pagina %d / %d (Mostrando: %d de %d)",
                    paginaCat + 1, totPag, static_cast<int>(catFiltrado.size()), static_cast<int>(cat.size())),
                    { rAud.x + 286 * scale, py + 10 * scale }, fHelper, textSub);
            }

            // --- TAB 5.3: DEMORAS Y PEDIDOS ---
            else if (tabAud == AUD_DEMORAS) {
                auto incVec = manager.getIncidenciasVector();
                int porPag = 7;
                int totPag = incVec.empty() ? 1 : static_cast<int>(ceil(static_cast<double>(incVec.size()) / porPag));
                paginaInc = std::clamp(paginaInc, 0, totPag - 1);

                if (incVec.empty()) {
                    DrawTextClean(fontReg, "Aun no hay novedades ni demoras registradas.", { rAud.x + 20 * scale, subY + 20 * scale }, fBody, textSub);
                } else {
                    int ini = paginaInc * porPag;
                    int fin = std::min(static_cast<int>(incVec.size()), ini + porPag);
                    for (int i = ini; i < fin; i++) {
                        const auto& rg = incVec[i];
                        Rectangle rRow = { rAud.x + 18 * scale, subY + (i - ini) * 52 * scale, bodyW - 36 * scale, 46 * scale };
                        DrawRectangleRounded(rRow, 0.1f, 4, cardBg);
                        DrawRectangleRoundedLines(rRow, 0.1f, 4, borderCol);
                        DrawTextClean(fontBold, TextFormat("#%d (%s - %s) | %s",
                            rg.idPedido, rg.descripcion.c_str(), rg.categoria.c_str(), rg.ultimoEvento.c_str()),
                            { rRow.x + 12 * scale, rRow.y + 14 * scale }, fHelper, GetColor(0xFFD54FFF));
                    }
                }

                float py = rAud.y + rAud.height - 52 * scale;
                if (DrawBtn(fontBold, { rAud.x + 18 * scale, py, 120 * scale, 38 * scale }, "< Anterior", cardBg, borderCol, textMain, fHelper, mousePos) && !hayPopup && paginaInc > 0) paginaInc--;
                if (DrawBtn(fontBold, { rAud.x + 148 * scale, py, 120 * scale, 38 * scale }, "Siguiente >", cardBg, borderCol, textMain, fHelper, mousePos) && !hayPopup && paginaInc < totPag - 1) paginaInc++;
                DrawTextClean(fontBold, TextFormat("Pagina %d / %d (Registros: %d)", paginaInc + 1, totPag, static_cast<int>(incVec.size())),
                    { rAud.x + 286 * scale, py + 10 * scale }, fHelper, textSub);
            }

            // --- TAB 5.4: AJUSTES Y REGISTRO ---
            else if (tabAud == AUD_AJUSTES) {
                float colW = (bodyW - 48 * scale) * 0.45f;
                float logW = (bodyW - 48 * scale) - colW;

                DrawTextClean(fontBold, "Capacidad Total de Estanterias:", { rAud.x + 18 * scale, subY }, fBody, textMain);
                Rectangle rCfg = { rAud.x + 18 * scale, subY + 28 * scale, colW - 140 * scale, 40 * scale };
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !hayPopup) focusCfgCap = CheckCollisionPointRec(mousePos, rCfg);
                if (focusCfgCap && !hayPopup) CapturarTexto(bufCfgCap, 4, true);

                DrawRectangleRec(rCfg, focusCfgCap ? cardBg : headerBg);
                DrawRectangleLinesEx(rCfg, 2.0f, focusCfgCap ? blueCol : borderCol);
                std::string sCap = bufCfgCap;
                if (focusCfgCap && cursorVis) sCap += "|";
                DrawTextClean(fontBold, sCap.c_str(), { rCfg.x + 12 * scale, rCfg.y + 10 * scale }, fBody, textMain);

                if (DrawBtn(fontBold, { rCfg.x + rCfg.width + 10 * scale, rCfg.y, 130 * scale, 40 * scale },
                    "Aplicar", greenCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                    if (strlen(bufCfgCap) > 0) {
                        try {
                            int nc = std::max(3, std::stoi(bufCfgCap));
                            manager.reconfigurarParametros(manager.getTotalRobots(), manager.getCapacidadRobotDefault(), nc);
                        } catch (...) {}
                    }
                    focusCfgCap = false;
                }

                if (DrawBtn(fontBold, { rAud.x + 18 * scale, subY + 86 * scale, colW, 42 * scale },
                    manager.esModoTiempoReal() ? "Reloj: REAL 2m (Debug)" : "Reloj: DEMO 16s (Debug)",
                    blueCol, WHITE, WHITE, fHelper, mousePos) && !hayPopup) {
                    manager.alternarModoTiempo(wes.getTiempoSimulado());
                }

                if (DrawBtn(fontBold, { rAud.x + 18 * scale, subY + 142 * scale, colW, 42 * scale },
                    "Reiniciar Inventario y CSV (Debug)", redCol, WHITE, WHITE, fBody, mousePos) && !hayPopup) {
                    confirmarReset = true;
                }

                DrawTextClean(fontBold, "Velocidad de Funcionamiento (Debug):",
                    { rAud.x + 18 * scale, subY + 202 * scale }, fBody, textMain);
                DrawTextClean(fontReg, TextFormat("Multiplicador: %.2fx  |  Base realista -30%% (Efectiva: %.2fx)",
                    wes.getVelocidad(), wes.getVelocidadEfectiva()),
                    { rAud.x + 18 * scale, subY + 228 * scale }, fHelper, textSub);

                const float presetsVel[7] = { 0.25f, 0.50f, 0.75f, 1.00f, 1.50f, 2.00f, 4.00f };
                float pvW = (colW - 6 * 4 * scale) / 7.0f;
                for (int v = 0; v < 7; v++) {
                    Rectangle rPv = { rAud.x + 18 * scale + v * (pvW + 4 * scale), subY + 256 * scale, pvW, 36 * scale };
                    bool actVel = (wes.getVelocidad() >= presetsVel[v] - 0.04f && wes.getVelocidad() <= presetsVel[v] + 0.04f);
                    if (DrawBtn(fontBold, rPv, TextFormat("%.2gx", presetsVel[v]),
                        actVel ? amberCol : cardBg, actVel ? WHITE : borderCol, WHITE, 12.0f * scale, mousePos) && !hayPopup) {
                        wes.setVelocidad(presetsVel[v]);
                    }
                }

                float lx = rAud.x + 32 * scale + colW;
                DrawTextClean(fontBold, "REGISTRO DE EVENTOS (Debug):", { lx, subY }, fBody, GetColor(0xFFD54FFF));
                Rectangle rLogArea = { lx, subY + 26 * scale, logW, bodyH - 110 * scale };
                BeginScissorMode(static_cast<int>(rLogArea.x), static_cast<int>(rLogArea.y),
                                 static_cast<int>(rLogArea.width), static_cast<int>(rLogArea.height));
                const auto& logs = wes.getLogNotificaciones();
                for (size_t i = 0; i < logs.size() && i < 12; i++) {
                    Color lc = textMain;
                    if (logs[i].nivel == "ALERT") lc = GetColor(0xFF8A80FF);
                    else if (logs[i].nivel == "WARN") lc = GetColor(0xFFD54FFF);
                    else if (logs[i].nivel == "OK") lc = GetColor(0x81C784FF);
                    DrawTextClean(fontReg, TextFormat("[%.0fs] %s", logs[i].tiempoSim, logs[i].mensaje.c_str()),
                        { lx, subY + (28 + i * 28) * scale }, fHelper, lc);
                }
                EndScissorMode();
            }
        }

        // =========================================================================
        // MINI-MENU EMERGENTE DEL REPARTIDOR (SOLO PAQUETES DE SU ZONA, POR CERCANIA)
        // =========================================================================
        if (lineaMiniMenu >= 1 && lineaMiniMenu <= 3) {
            DrawRectangle(0, 0, sw, sh, GetColor(0x000000D5));
            float mw = 740 * scale;
            float mh = 520 * scale;
            Rectangle rMM = { (sw - mw) * 0.5f, (sh - mh) * 0.5f, mw, mh };
            const auto& lineaObj = wes.getLineasSalida()[lineaMiniMenu - 1];
            Color zCol = GetZonaColor(lineaObj.zonaAsignada);

            DrawRectangleRounded(rMM, 0.03f, 8, panelBg);
            DrawRectangleRoundedLines(rMM, 0.03f, 8, zCol);

            DrawTextClean(fontBold, TextFormat("PEDIDOS DE %s - %s", lineaObj.nombre.c_str(), lineaObj.zonaAsignada.c_str()),
                { rMM.x + 20 * scale, rMM.y + 16 * scale }, fTitle, zCol);
            DrawTextClean(fontReg, "El repartidor solo solicita repuestos destinados a su zona (agrupados por sector cercano).",
                { rMM.x + 20 * scale, rMM.y + 42 * scale }, fHelper, textSub);

            // Selector de urgencia del pedido en salida
            DrawTextClean(fontBold, "Urgencia del pedido:", { rMM.x + 20 * scale, rMM.y + 76 * scale }, fHelper, textMain);
            for (int p = 1; p <= 3; p++) {
                Rectangle rUp = { rMM.x + 178 * scale + (p - 1) * 116 * scale, rMM.y + 70 * scale, 108 * scale, 32 * scale };
                if (DrawBtn(fontBold, rUp, GetPrioNombre(p), urgenciaRepartidor == p ? GetPrioColor(p) : cardBg,
                    urgenciaRepartidor == p ? WHITE : borderCol, WHITE, fHelper, mousePos)) {
                    urgenciaRepartidor = p;
                }
            }

            // Boton destacado para pedir un grupo cercano en el mismo sector
            if (DrawBtn(fontBold, { rMM.x + 20 * scale, rMM.y + 112 * scale, mw - 40 * scale, 38 * scale },
                "Pedir Grupo Cercano (Mismo Sector, hasta 3 repuestos)", greenCol, WHITE, WHITE, fBody, mousePos)) {
                int cantPed = wes.solicitarGrupoCercanoZona(lineaMiniMenu, urgenciaRepartidor, 3);
                msgSalida = (cantPed > 0)
                    ? (lineaObj.nombre + " pidio grupo cercano (" + std::to_string(cantPed) + " repuestos).")
                    : ("No hay repuestos disponibles para " + lineaObj.zonaAsignada + ".");
                colMsgSalida = (cantPed > 0) ? GetColor(0x81C784FF) : amberCol;
                lineaMiniMenu = 0;
            }

            // Lista de disponibles para esa zona agrupados por Sector A / B / C
            auto disponibles = manager.obtenerDisponiblesPorZona(lineaObj.zonaAsignada);
            float listY = rMM.y + 162 * scale;
            if (disponibles.empty()) {
                DrawTextClean(fontReg, "No hay repuestos disponibles en almacen para esta zona.",
                    { rMM.x + 24 * scale, listY + 30 * scale }, fBody, textSub);
            } else {
                for (size_t i = 0; i < disponibles.size() && i < 6; i++) {
                    const auto& pk = disponibles[i];
                    Rectangle rRow = { rMM.x + 20 * scale, listY + i * 48 * scale, mw - 40 * scale, 42 * scale };
                    DrawRectangleRounded(rRow, 0.1f, 4, cardBg);
                    DrawRectangleRoundedLines(rRow, 0.1f, 4, pk.solicitadoPorMensajero ? GOLD : borderCol);

                    DrawTextClean(fontBold, TextFormat("[%s] #%d %s (%s) - %s",
                        pk.sectorDestino.c_str(), pk.id, pk.descripcion.c_str(), pk.categoria.c_str(), pk.estado.c_str()),
                        { rRow.x + 12 * scale, rRow.y + 11 * scale }, fHelper, textMain);

                    Rectangle rBtnPed = { rRow.x + rRow.width - 118 * scale, rRow.y + 5 * scale, 106 * scale, 32 * scale };
                    const char* lblPed = pk.solicitadoPorMensajero ? "Solicitado" : "Pedir";
                    if (DrawBtn(fontBold, rBtnPed, lblPed, pk.solicitadoPorMensajero ? GOLD : blueCol,
                        WHITE, pk.solicitadoPorMensajero ? BLACK : WHITE, fHelper, mousePos)) {
                        if (wes.solicitarPaqueteRepartidor(pk.id, lineaMiniMenu, urgenciaRepartidor)) {
                            msgSalida = "Solicitado #" + std::to_string(pk.id) + " (" + pk.sectorDestino + ") para " + lineaObj.zonaAsignada + ".";
                            colMsgSalida = GetColor(0x81C784FF);
                        }
                    }
                }
            }

            if (DrawBtn(fontBold, { rMM.x + (mw - 180 * scale) * 0.5f, rMM.y + mh - 52 * scale, 180 * scale, 38 * scale },
                "Cerrar (ESC)", cardBg, borderCol, textMain, fBody, mousePos)) {
                lineaMiniMenu = 0;
            }
        }

        // =========================================================================
        // MODALES GLOBALES (AYUDA Y REINICIO)
        // =========================================================================
        if (mostrarGuia) {
            DrawRectangle(0, 0, sw, sh, GetColor(0x000000DD));
            Rectangle rG = { (sw - 800 * scale) * 0.5f, (sh - 500 * scale) * 0.5f, 800 * scale, 500 * scale };
            DrawRectangleRounded(rG, 0.03f, 8, panelBg);
            DrawRectangleRoundedLines(rG, 0.03f, 8, blueCol);
            DrawTextClean(fontBold, "GUIA RAPIDA DEL ALMACEN DE REPUESTOS", { rG.x + 24 * scale, rG.y + 18 * scale }, fTitle, textMain);

            const char* gl[8] = {
                "1. ENTRADA [F1]: Registre repuestos automotrices con sugerencias rapidas, categoria y zona.",
                "   La cinta horizontal ingresa cada repuesto a su estanteria; 'Revertir' saca el ultimo.",
                "2. ALMACEN [F2]: Vea espacio disponible por estanteria, zonas y administre los robots.",
                "3. SALIDA [F3]: Use 'Elegir Paquetes' en cualquier linea de repartidor para pedir repuestos",
                "   cercanos de su zona con la urgencia deseada.",
                "4. MAPA [F4]: Plano en vivo; clic en pasillos para bloquear, ver red minima y usar E-STOP.",
                "5. AUDITORIA [F5]: Buscador de repuestos, catalogo completo con filtros y demoras.",
                "6. ATAJOS: [Ctrl+D] Modo Normal / Debug (velocidad y pasos), [ESC]/[F11] Pantalla."
            };
            for (int i = 0; i < 8; i++) {
                bool esLineaTitulo = (i != 1 && i != 4);
                DrawTextClean(esLineaTitulo ? fontBold : fontReg, gl[i],
                    { rG.x + 24 * scale, rG.y + (62 + i * 42) * scale }, fHelper, esLineaTitulo ? textMain : textSub);
            }
            if (DrawBtn(fontBold, { rG.x + (rG.width - 180 * scale) * 0.5f, rG.y + rG.height - 60 * scale, 180 * scale, 42 * scale },
                "Cerrar (ESC)", blueCol, WHITE, WHITE, fBody, mousePos)) {
                mostrarGuia = false;
            }
        }

        if (confirmarReset) {
            DrawRectangle(0, 0, sw, sh, GetColor(0x000000DD));
            Rectangle rC = { (sw - 580 * scale) * 0.5f, (sh - 240 * scale) * 0.5f, 580 * scale, 240 * scale };
            DrawRectangleRounded(rC, 0.04f, 8, panelBg);
            DrawRectangleRoundedLines(rC, 0.04f, 8, redCol);
            DrawTextClean(fontBold, "¿Reiniciar todo el almacen y borrar inventario.csv?", { rC.x + 28 * scale, rC.y + 56 * scale }, fTitle, textMain);
            if (DrawBtn(fontBold, { rC.x + 40 * scale, rC.y + 150 * scale, 220 * scale, 46 * scale }, "Si, Reiniciar", redCol, WHITE, WHITE, fBody, mousePos)) {
                manager.eliminarHistorialYCSV();
                wes.reiniciarEstadoWES();
                snprintf(bufInID, sizeof(bufInID), "%d", manager.obtenerSiguienteIdLibre(1001));
                confirmarReset = false;
            }
            if (DrawBtn(fontBold, { rC.x + 310 * scale, rC.y + 150 * scale, 220 * scale, 46 * scale }, "Cancelar (ESC)", cardBg, borderCol, textMain, fBody, mousePos)) {
                confirmarReset = false;
            }
        }

        if (modoDebug && timerToastDebug > 0.0f && !toastDebug.empty()) {
            Vector2 szToast = MeasureTextEx(fontBold, toastDebug.c_str(), fHelper, 1.0f);
            float tw = std::min(static_cast<float>(sw) - 32 * scale, szToast.x + 28 * scale);
            Rectangle rToast = { sw - tw - 16 * scale, sh - 44 * scale, tw, 32 * scale };
            DrawRectangleRounded(rToast, 0.18f, 6, panelBg);
            DrawRectangleRoundedLines(rToast, 0.18f, 6, amberCol);
            DrawTextClean(fontBold, toastDebug.c_str(), { rToast.x + 14 * scale, rToast.y + 8 * scale }, fHelper, GetColor(0xFFD54FFF));
        }

        EndDrawing();
    }

    manager.guardarEnCSV("data/inventario.csv");
    wes.exportarMetricasJSON("data/wes_metrics.json");
    if (fontReg.texture.id > 0) UnloadFont(fontReg);
    if (fontBold.texture.id > 0 && fontBold.texture.id != fontReg.texture.id) UnloadFont(fontBold);
    for (Texture2D t : { texRepuestos.motor, texRepuestos.manguera, texRepuestos.faro, texRepuestos.vidrio,
                         texRepuestos.sensor, texRepuestos.freno, texRepuestos.bateria, texRepuestos.puerta,
                         texRepuestos.tapa, texRepuestos.radiador, texRepuestos.transmision }) {
        if (t.id > 0) UnloadTexture(t);
    }
    CloseWindow();
    return 0;
}
