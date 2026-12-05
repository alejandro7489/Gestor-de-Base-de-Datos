# Pruebas del motor musical

Desde la raíz del repositorio con Visual Studio Build Tools instalado, configura, compila y ejecuta las pruebas.

```powershell
cmake -S . -B build
cmake --build build --config Debug
Push-Location build
ctest -C Debug --output-on-failure
Pop-Location
```

Puedes dejar que CMake use la ruta predeterminada del dataset u ofrecer una ruta absoluta. Con MinGW, GCC o Clang y un generador de una configuración, los ejecutables quedan en `build` y se puede omitir `-C Debug` al ejecutar las pruebas.

| Prueba | Qué verifica |
| --- | --- |
| `storage` | CSV entrecomillado, opcionales, enteros de 64 bits, UTF-8, formato binario, páginas truncadas, lecturas y escrituras fuera de rango. |
| `tabla_hash` | Colisiones forzadas, inserción, búsqueda, eliminación, actualización, orden de cadenas y copias independientes. |
| `hash_dataset` | Inserción y búsqueda de los 1.000 IDs reales, actualización, eliminación y claves ausentes. |
| `monday` | Comparación de los 16 campos de los 1.000 registros, reapertura, reconstrucción del índice y consultas. Prueba copias y extremos de LRU, pines, fallos de lectura y decodificación, reinicio y consistencia del índice de residentes. |
| `trazabilidad` | Lectura de los primeros diez registros, comprobación de sus prefijos, paginación, cadenas reales, consulta y reemplazo LRU. |

Con dos frames, `0,1,0,2` debe producir **1 HIT, 3 MISS, 3 lecturas y 1 reemplazo**, con páginas 0 y 2 residentes. `lecturasDisco` mide llamadas exitosas del Buffer Pool a `Almacenamiento::leerPagina`. Las lecturas directas al reconstruir el índice se realizan fuera del Buffer Pool.

## Trazabilidad de los primeros diez registros

Ejecuta desde PowerShell con el generador de Visual Studio:

```powershell
cmd /d /c 'build\Debug\trazabilidad.exe ..\datasets\spotify_sample_1000.csv > build\trazabilidad.txt'
```

La herramienta muestra el tamaño de cada texto en UTF-8, los indicadores opcionales y el costo de los 16 atributos. Traza cada operación del Hash, el bucket y los nodos reales antes y después de la inserción. El desglose de la consulta se contrasta con `GestorMusical::buscarPorId()`.

Los diez registros de la muestra caben en una página de **4096 bytes**. Para mostrar el reemplazo, la herramienta calcula una página académica de **256 bytes** con 4 de cabecera, 4 de prefijo y 248 del registro más grande. Cada ejecución escribe sus propios binarios temporales.
