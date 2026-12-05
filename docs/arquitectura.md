# Arquitectura de Spotify Database Manager

`main()` inicia `InterfazConsola::ejecutar()`. La consola contiene un `optional<GestorMusical>`. El gestor coordina el lector, el almacenamiento, el índice de canciones y el Buffer Pool. Las relaciones del diagrama de clases se conservan en el código.

```mermaid
classDiagram
    InterfazConsola "1" *-- "0..1" GestorMusical
    GestorMusical *-- LectorCSV
    GestorMusical *-- Almacenamiento
    GestorMusical *-- TablaHash : índice de canciones
    GestorMusical *-- BufferPool
    BufferPool *-- TablaHash : índice de residentes
    BufferPool *-- ListaLRU
    BufferPool *-- EstadisticasBuffer
    BufferPool "1" *-- "1..*" Frame
    Frame *-- Pagina
    BufferPool ..> Almacenamiento : leerPagina en MISS
    Almacenamiento ..> Pagina
    Pagina ..> Cancion : codifica y deserializa
```

## Estructuras de datos

| TAD o representación | Interfaz y operaciones | Implementación, memoria y complejidad | Función |
| --- | --- | --- | --- |
| Diccionario | `TablaHash::insertar`, `buscar`, `eliminar` | Vector de `B` buckets con listas simplemente enlazadas. Calcular el Hash cuesta O(`L`) para una clave de `L` bytes. Buscar en una cadena de `k` nodos hace hasta `k` comparaciones de hasta `L` bytes cada una. Espacio O(`B + N`) más los bytes de las claves. | Asocia canciones con páginas y páginas residentes con frames en instancias separadas. |
| Lista simplemente enlazada | Operaciones privadas de `TablaHash` | Cada nodo mantiene su clave, su valor y el enlace siguiente. Insertar al frente y desenlazar un nodo localizado cuestan O(1). Recorrer cuesta O(`k`). Cada tabla libera sus nodos y la copia preserva el orden. | Resuelve colisiones de claves en un mismo bucket. |
| Lista doblemente enlazada | `ListaLRU::registrarFrame`, `actualizarUso`, `eliminarFrame`, `menosReciente`, `masReciente`, `orden` | Cada nodo dinámico contiene un índice y dos enlaces. Encontrar el nodo cuesta O(`F`) y moverlo o quitarlo tras localizarlo cuesta O(1). Consultar cualquiera de los extremos cuesta O(1). Espacio O(`F`). Las copias poseen nodos independientes. | Mantiene los frames ocupados en orden de uso. Cada acceso exitoso deja el frame en MRU. |
| Secuencia de bytes | `Pagina::agregarCancion` y `leerCanciones` | `vector<byte>` contiguo de `P` bytes. Acceso por posición O(1). Insertar recorre las longitudes anteriores y serializa el registro nuevo. Leer deserializa todos los registros y cuesta O(`U`), con `U` bytes ocupados. | Representa una página en disco y en un frame. |
| Secuencia de frames | `BufferPool::obtenerPagina`, `liberarPagina`, `estaResidente` y `estadoFrames` | `vector<Frame>` preasignado de `F` frames. Acceso por índice O(1). Localizar un frame libre o una víctima cuesta O(`F`) en el peor caso. Los bytes de las páginas ocupan O(`F × P`). | Limita la cantidad de páginas en memoria y guarda pines y estado dirty. |
| Archivo paginado | `Almacenamiento::crear`, `abrir`, `leerPagina`, `escribirPagina` | Cabecera `SDB1` de 8 bytes seguida de páginas de tamaño fijo. Calcular el offset cuesta O(1), leer o escribir mueve O(`P`) bytes y el archivo de `M` páginas mide `8 + M × P`. | Persiste los registros entre ejecuciones. |

`F` es la capacidad del buffer, `P` el tamaño de página y `N` el número de claves. La tasa de colisiones depende de la distribución y del cociente `N/B`. Con 101 buckets fijos para canciones, una tabla grande puede tener cadenas largas.

## Del CSV al archivo

`LectorCSV::leerSiguiente()` lee y valida los 16 campos. `Pagina::agregarCancion()` coloca un prefijo de 4 bytes antes de cada registro. Las cadenas usan longitud y bytes UTF-8. Los opcionales usan un byte de presencia, seguido por su valor si existe. La página empieza con un contador de 4 bytes y finaliza con relleno. El offset de la página `id` es `8 + id × tamanoPagina`.

`GestorMusical::importarCSV()` conserva la primera aparición de cada ID y escribe una página completa cuando el siguiente registro ya no cabe. Si el registro excede el espacio de una página vacía, la importación falla. Al reabrir, el gestor reconstruye el índice leyendo directamente el binario y reinicia el Buffer Pool con sus dos estructuras vacías.

## Consulta por ID y reemplazo

1. `GestorMusical::buscarPorId()` usa el índice `track_id → pageId`. El polinomio procesa los bytes en orden con `h = h × 31 + byte`, en aritmética módulo 2⁶⁴. El bucket del índice de canciones es `h % 101` y la cadena se recorre comparando claves completas.
2. `BufferPool::obtenerPagina()` consulta `pageId → frameId` usando el ID decimal como clave. Un HIT fija la página y mueve su frame al extremo MRU.
3. En un MISS, el buffer elige primero un frame libre. Si todos están ocupados, recorre desde LRU hacia MRU y toma el primero con `pinCount == 0` y `dirtyBit == false`.
4. Tras leer una página válida, el buffer registra su asociación, retira la anterior si hubo reemplazo y actualiza contadores, frame y lista. Si falta una víctima o falla la lectura, conserva el estado previo.
5. `GestorMusical::leerCancionesConBuffer()` deserializa los registros, libera el pin y entrega las copias para comparar sus `track_id`. También libera el pin si la deserialización lanza una excepción.

La secuencia `0, 1, 0, 2` con dos frames, liberando cada acceso, produce un HIT, tres MISS y un reemplazo. El tercer acceso deja la página 0 como MRU y el cuarto expulsa la página 1. La herramienta muestra los pasos con el dataset local. [Pruebas y trazabilidad](../tests/README.md)
