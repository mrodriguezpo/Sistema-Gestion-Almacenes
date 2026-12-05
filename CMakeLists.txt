cmake_minimum_required(VERSION 3.16)
project(SmartWarehouse CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# 1. Dependencias modernas C++17 via FetchContent (nlohmann/json y spdlog)
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/archive/refs/tags/v3.11.3.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

set(SPDLOG_BUILD_EXAMPLE OFF CACHE INTERNAL "")
set(SPDLOG_BUILD_TESTS OFF CACHE INTERNAL "")
set(SPDLOG_BUILD_BENCH OFF CACHE INTERNAL "")
FetchContent_Declare(
    spdlog
    URL https://github.com/gabime/spdlog/archive/refs/tags/v1.14.1.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(nlohmann_json spdlog)

# 2. Encabezados del proyecto y de Raylib
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/vendor/raylib/include
)

# 3. Compilar los archivos fuente (capas base intactas + orquestador WES/FMS)
add_executable(SmartWarehouse
    src/main.cpp
    src/WarehouseManager.cpp
    src/WESController.cpp
    src/GrafoAlmacen.cpp
)

# 4. Seleccion de libreria estatica de Raylib segun compilador (KISS: MSVC y MinGW)
if(MSVC)
    set(RAYLIB_STATIC_LIB "${CMAKE_SOURCE_DIR}/vendor/raylib/lib/raylib.lib")
else()
    set(RAYLIB_STATIC_LIB "${CMAKE_SOURCE_DIR}/vendor/raylib/lib/libraylib.a")
endif()

target_link_libraries(SmartWarehouse PRIVATE
    "${RAYLIB_STATIC_LIB}"
    nlohmann_json::nlohmann_json
    spdlog::spdlog_header_only
    opengl32
    winmm
    gdi32
    user32
    shell32
)

if(MINGW)
    target_link_options(SmartWarehouse PRIVATE
        -static
        -static-libgcc
        -static-libstdc++
        -s
        -mwindows
    )
endif()

# 5. Suite de pruebas unitarias e integrales (headless, sin Raylib ni -mwindows)
enable_testing()

add_executable(test_wes
    tests/test_wes.cpp
    src/WarehouseManager.cpp
    src/WESController.cpp
    src/GrafoAlmacen.cpp
)

target_include_directories(test_wes PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)

target_compile_definitions(test_wes PRIVATE
    REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries(test_wes PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog_header_only
)

if(MINGW)
    target_link_options(test_wes PRIVATE
        -static
        -static-libgcc
        -static-libstdc++
    )
endif()

add_test(NAME SmartWarehouseTests COMMAND test_wes)
