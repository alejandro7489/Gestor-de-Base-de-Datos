cmake_minimum_required(VERSION 3.16)
project(SpotifyDatabaseManager VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED YES)
set(CMAKE_CXX_EXTENSIONS NO)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(spotify_motor STATIC
    src/LectorCSV.cpp
    src/Almacenamiento.cpp
    src/Pagina.cpp
    src/TablaHash.cpp
    src/BPlusTree.cpp
    src/ListaLRU.cpp
    src/BufferPool.cpp
    src/GestorMusical.cpp
)
target_include_directories(spotify_motor PUBLIC include)

add_executable(spotify_dbms src/main.cpp src/InterfazConsola.cpp)
target_link_libraries(spotify_dbms PRIVATE spotify_motor)

add_executable(trazabilidad tests/trazabilidad.cpp)
target_link_libraries(trazabilidad PRIVATE spotify_motor)

include(CTest)
if(BUILD_TESTING)
    foreach(prueba storage tabla_hash hash_dataset monday)
        add_executable(${prueba} tests/${prueba}.cpp)
        target_link_libraries(${prueba} PRIVATE spotify_motor)
    endforeach()
    add_test(NAME storage COMMAND storage)
    add_test(NAME tabla_hash COMMAND tabla_hash)

    set(SPOTIFY_DATASET "${CMAKE_CURRENT_SOURCE_DIR}/../datasets/spotify_sample_1000.csv"
        CACHE FILEPATH "Ruta local del CSV para la integración y la trazabilidad")
    foreach(prueba hash_dataset monday trazabilidad)
        add_test(NAME ${prueba} COMMAND ${prueba} "${SPOTIFY_DATASET}")
        if(NOT EXISTS "${SPOTIFY_DATASET}")
            set_tests_properties(${prueba} PROPERTIES DISABLED TRUE)
        endif()
    endforeach()
    if(NOT EXISTS "${SPOTIFY_DATASET}")
        message(STATUS "CSV ausente. Configura SPOTIFY_DATASET para las pruebas con datos reales.")
    endif()
endif()
