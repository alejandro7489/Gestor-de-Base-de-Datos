# Spotify Database Manager

Gestor de bases de datos musicales en **C++17** para el curso de Estructura de Datos. Importa canciones de un CSV de 16 columnas a un archivo binario paginado y permite buscar por ID, nombre, artista y álbum desde la consola.

## Estado actual

- `LectorCSV` procesa una canción por llamada y conserva la diferencia entre un campo opcional vacío y un cero o falso.
- `GestorMusical` importa los registros únicos y reconstruye el índice de canciones al reabrir el binario.
- `BufferPool` localiza las páginas residentes mediante su propia instancia de `TablaHash` y aplica LRU con una lista doblemente enlazada. Los pines y el indicador dirty determinan qué páginas pueden reemplazarse.
- La consola muestra los frames, las canciones residentes, el orden LRU, los hits, los misses, las lecturas y los reemplazos.

## Compilar y ejecutar

Necesitas CMake 3.16 o posterior y un compilador C++17. Ejecuta los comandos desde la raíz del repositorio.

### Windows con Visual Studio Build Tools

```powershell
cmake -S . -B build
cmake --build build --config Debug
Push-Location build
ctest -C Debug --output-on-failure
Pop-Location
.\build\Debug\spotify_dbms.exe
```

### Linux o macOS con GCC o Clang

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
(cd build && ctest --output-on-failure)
./build/spotify_dbms
```

## Dataset y demostración

La consola ofrece `../datasets/spotify_sample_1000.csv` como ruta predeterminada. En **Operaciones [4] → Importar CSV [4]** puedes indicar otra ruta. La consola usa `data/canciones-demo.bin`, páginas de **4096 bytes** y **dos frames**. Los CSV y los binarios se guardan localmente.

1. Importa el CSV o reabre el binario en **Operaciones [4] → Reabrir [5]** para empezar con el buffer vacío.
2. En **Buscar música [1] → Por ID [1]**, presiona Enter para probar el primer ID de la base. Repite la consulta para observar el HIT.
3. Abre **Monitor del Buffer Pool [5]**. Elige un frame ocupado para listar sus canciones. El orden se muestra del menos al más reciente.
4. Para seguir todos los cálculos de los primeros diez registros y observar la secuencia que expulsa la página 1, ejecuta el programa independiente `trazabilidad`. [Comandos y pruebas](tests/README.md)

Configura `SPOTIFY_DATASET` con `-DSPOTIFY_DATASET="ruta/spotify_sample_1000.csv"` si el CSV de prueba está en otra ubicación. La fuente del dataset es [Almost a Million Spotify Tracks](https://zenodo.org/records/11453410).

## Arquitectura general

La importación conecta `LectorCSV`, `Pagina` y `Almacenamiento`. Cada consulta por ID usa primero el diccionario **`track_id → pageId`**. Después, el Buffer Pool usa el diccionario **`pageId → frameId`** para decidir si devuelve bytes residentes o solicita una página al almacenamiento. La guía explica el flujo, la memoria y la complejidad de cada estructura. [Arquitectura](docs/arquitectura.md) · [Contratos técnicos](docs/contratos.md)

## Equipo

- Esteban Villagarcia · Hash, consultas e integración
- Fernando Lizarraga · Storage y almacenamiento paginado
- Leonardo Cuadros · Buffer Pool
