# Contratos técnicos compartidos — Storage + Buffer Pool

Este documento recoge el contrato de integración de la entrega final. El plan del 23 de noviembre de 2026 conserva el reparto de la primera exposición.

Relacionado: [Plan y responsabilidades](PLAN_DE_TRABAJO_IA.md) · [Arquitectura existente](arquitectura.md)

## 1. Reglas generales

- Lenguaje: **C++17**. Conservar el scaffold que ya existe en `main`; **no regenerarlo**.
- CSV de entrada: `spotify_reduced.csv`; para pruebas, `spotify_sample_1000.csv` si está disponible localmente. Ningún CSV ni binario pesado debe subirse a Git.
- Página de **4096 bytes por defecto**, configurable antes de importar; todas las páginas de un mismo archivo tienen igual tamaño.
- Cantidad de frames del Buffer Pool configurable e independiente del tamaño del disco.
- Consultas de **solo lectura**. El Buffer Pool usa LRU y las modificaciones persistentes de registros quedan para otra fase.
- Los métodos existentes con `logic_error("Pendiente")` no representan funcionalidades implementadas.

## 2. Contrato del CSV

Estas son las 16 columnas, en el **orden exacto**:

```text
name,track_artists,album_name,album_release_date,duration_ms,genres,explicit,track_id,track_track_number,album_total_tracks,streams,artist_followers,artist_popularity,track_album_album,popularity,tempo
```

`LectorCSV::leerSiguiente()` devuelve una canción por llamada y `std::nullopt` al llegar a EOF. Valida el encabezado, el UTF-8 de los campos y los registros con comas, comillas escapadas y saltos de línea entrecomillados. Los enteros se leen en base diez con validación exacta del rango y admiten una fracción formada por ceros, como `123.0`. Los opcionales quedan ausentes si la celda está vacía. Los errores señalan el número de registro, contando el encabezado como 1. El nombre C++ de `explicit` es `es_explicita`.

## 3. Contrato del archivo binario

**Cabecera de 8 bytes**, seguida por páginas contiguas:

| Offset | Longitud | Contenido |
|---|---:|---|
| `0` | 4 bytes | ASCII `SDB1` |
| `4` | 4 bytes | Tamaño de página `uint32_t` little-endian |
| `8` | N × tamaño de página | Páginas consecutivas, IDs desde 0 |

Offset de una página `id`: `8 + id * tamanoPagina`.

El tamaño configurado debe admitir la cabecera de página y caber en `uint32_t` y `streamsize`. `abrir()` comprueba la firma, el tamaño configurado, las páginas completas y la alineación `(tamanoArchivo - 8) % tamanoPagina == 0`. `crear()` reserva una ruta nueva de forma exclusiva. `escribirPagina()` permite sobrescribir una página válida o agregar la siguiente página contigua.

### Estructura de una página

```text
[recordCount: uint32 LE]
[recordLength: uint32 LE][recordPayload...]
[recordLength: uint32 LE][recordPayload...]
...
[padding con ceros hasta completar tamanoPagina]
```

Una página almacena **varios registros de longitud variable**. No cortar una canción entre páginas. `Pagina::agregarCancion()` devuelve `false` sin modificar la página si el registro no cabe; el importador inicia una página nueva. Si tampoco cabe en una página vacía, devolver error claro que incluya el `track_id`. `Pagina::leerCanciones()` debe validar las longitudes antes de leer.

### Serialización de canción

Se serializan los 16 campos **en el orden del CSV**, no los bytes crudos de un objeto `Cancion`:

- `string`: `uint32 LE` de longitud seguido por esa cantidad de bytes UTF-8.
- `optional<T>`: un byte de presencia 0/1, seguido por el valor solo si está presente.
- Enteros `uint32_t`, `uint64_t`, `int32_t`: ancho fijo, little-endian, rango validado.
- `bool`: byte 0/1 (después del byte de presencia, al ser opcional).
- `tempo` (`double`): representación IEEE-754 binary64, 8 bytes little-endian; no usar `sizeof(Cancion)` como formato persistente.

Los tipos de cada campo deben seguir `include/Cancion.h`: `duration_ms`, `streams`, `artist_followers` son `optional<uint64_t>`; `track_track_number`, `album_total_tracks`, `optional<uint32_t>`; `artist_popularity`, `popularity`, `optional<int>` (codificar como int32); `es_explicita`, `optional<bool>`; `tempo`, `optional<double>`; el resto, cadenas.

**Este formato es una decisión de nuestro equipo** para simplificar la implementación; no es una especificación oficial de Spotify ni un formato proporcionado por la docente.

## 4. Interfaces compartidas

Estas son las firmas de la ruta de importación y consulta:

```cpp
// Fernando: CSV, página y almacenamiento
std::optional<Cancion> LectorCSV::leerSiguiente();
bool Pagina::agregarCancion(const Cancion& cancion);       // nueva
std::vector<Cancion> Pagina::leerCanciones() const;       // nueva
bool Almacenamiento::abrir();
bool Almacenamiento::crear();                             // nueva
std::size_t Almacenamiento::cantidadPaginas() const;      // nueva
Pagina Almacenamiento::leerPagina(IdPagina id);
void Almacenamiento::escribirPagina(const Pagina& pagina);

// Leonardo: Buffer Pool
const Pagina& BufferPool::obtenerPagina(IdPagina id, Almacenamiento& almacenamiento);
void BufferPool::liberarPagina(IdPagina id);              // nueva
EstadisticasBuffer BufferPool::estadisticas() const;
std::vector<size_t> BufferPool::ordenLRU() const;

// Esteban: Hash y gestor
void TablaHash::insertar(const std::string& clave, std::size_t posicion);
std::optional<std::size_t> TablaHash::buscar(const std::string& clave) const;
bool TablaHash::eliminar(const std::string& clave);
void GestorMusical::importarCSV();
std::optional<Cancion> GestorMusical::buscarPorId(const std::string& trackId);
std::vector<size_t> GestorMusical::ordenLRUBuffer() const;
```

### Buffer Pool: semántica obligatoria

- `Frame` contiene su `Pagina`, el campo `ocupado`, `pinCount = 0` y `dirtyBit = false`. El `frameId` puede representarse mediante el índice en el array, sin duplicarlo.
- Cada página ocupada tiene una asociación de su ID decimal con el índice de frame en `tablaPaginas_`. Cada frame ocupado aparece una vez en la lista.
- **HIT** incrementa el contador y el pin y mueve el frame a MRU. Las lecturas de página permanecen iguales.
- **MISS exitoso** lee la página, instala su asociación e incrementa el contador de MISS y lecturas. La página empieza limpia con un pin y su frame queda en MRU.
- Se usa un frame libre antes de buscar una víctima. Si todos están ocupados, el buffer recorre desde LRU hacia MRU y elige el primero con `pinCount == 0 && dirtyBit == false`. Retira del Hash la asociación de la página expulsada e incrementa el contador de reemplazos.
- Una solicitud fallida conserva frames, pines, orden, índice y contadores.
- Cada solicitud exitosa debe tener **exactamente una liberación** mediante `liberarPagina()`. No permitir liberar sin pin. La referencia devuelta solo es válida mientras la página está fijada.
- Las páginas de esta entrega permanecen limpias. El selector de víctimas sigue comprobando `dirtyBit`.
- Liberar un pin conserva el orden de recencia. Reiniciar el buffer vacía sus asociaciones, su lista y sus contadores.

### Hash y consultas

- `TablaHash`: implementación propia con buckets y resolución de colisiones por encadenamiento; claves completas, inserciones repetidas **actualizan**. Capacidad constructor = cantidad de buckets, no número máximo de entradas.
- La función procesa cada byte sin signo con `h = h × 31 + byte`, descarta el desbordamiento de 64 bits y al final aplica el módulo del tamaño de la tabla. El índice de canciones conserva 101 buckets y el de residentes usa tantos buckets como frames. Las copias mantienen el orden de inserción por cabeza de cada cadena.
- Índice principal `track_id → pageId`, no una copia de las canciones. Los registros dentro de una página se identifican comparando `track_id` al decodificarlos.
- IDs repetidos durante la importación: **conservar la primera aparición**.
- Al reabrir el archivo binario, reconstruir el Hash recorriendo páginas de disco directamente, sin llenar de antemano el Buffer Pool: la primera consulta debe poder producir un miss.
- Un ID inexistente devuelve `nullopt` sin solicitar páginas ni modificar estadísticas. Una consulta exitosa debe liberar su pin incluso si la decodificación falla.

## 5. Pruebas de aceptación

| Prueba | Resultado esperado |
|---|---|
| CSV entrecomillado, vacíos, `123.0`, error en registro | Campos válidos se conservan; errores se señalan con contexto |
| Registro cabe exactamente / se pasa a página nueva / excede tamaño máximo | Sin truncamientos ni registros partidos |
| Importar, cerrar, reabrir y leer páginas | Datos idénticos; error en binario truncado o tamaño incompatible |
| Buffer con 2 frames y secuencia `0,1,0,2`, liberando cada acceso | 1 HIT, 3 MISS, 3 lecturas y 1 reemplazo. Se expulsa la página 1. |
| Buffer 2 frames fijados; solicitar una tercera página | Falla sin reemplazar ninguna hasta que se libere una |
| Hash forzado a un bucket | Inserción, colisiones, actualización, búsqueda y eliminación correctas |
| ID conocido dos veces e ID desconocido | Primero miss, luego hit; ID inexistente no cambia contadores |

**Regla de integración:** si alguien necesita cambiar una firma, estructura o formato, lo comunica al grupo y modifica este documento **antes de fusionar ramas**. Evitar correcciones silenciosas en archivos ajenos.
