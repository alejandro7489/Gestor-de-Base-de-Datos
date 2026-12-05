#include "Almacenamiento.h"
#include "LectorCSV.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace std;
namespace {
void comprobar(bool ok,const string& mensaje){ if(!ok) throw runtime_error(mensaje); }
struct Temporales {
    filesystem::path dir;
    Temporales(){ dir=filesystem::temp_directory_path()/("spotify-storage-"+to_string(chrono::steady_clock::now().time_since_epoch().count())); comprobar(filesystem::create_directory(dir),"No se creó directorio temporal."); }
    ~Temporales(){ error_code e; filesystem::remove_all(dir,e); }
};
string encabezado(){ return "name,track_artists,album_name,album_release_date,duration_ms,genres,explicit,track_id,track_track_number,album_total_tracks,streams,artist_followers,artist_popularity,track_album_album,popularity,tempo\n"; }
void probarCSV(const filesystem::path& dir){
    const auto ruta=dir/"entrada.csv";
    { ofstream f(ruta,ios::binary); f<<"\xEF\xBB\xBF"<<encabezado()<<"\"Tema, uno\",Artista,Álbum,2024,123.0,,true,id-1,1.0,12,999,45,80,Álbum,90,123.5\n"<<"\"Nombre\ncon línea\",A,B,2020,,,,id-2,,,,,,,,\n"; }
    LectorCSV lector(ruta.string()); comprobar(lector.abrir(),"No abrió CSV.");
    const auto a=lector.leerSiguiente(); comprobar(a && a->name=="Tema, uno" && a->duration_ms==123 && a->es_explicita==true && a->tempo==123.5,"No parseó comillas/números.");
    const auto b=lector.leerSiguiente(); comprobar(b && b->name=="Nombre\ncon línea" && !b->streams && !b->popularity,"No conservó salto o campo vacío.");
    comprobar(!lector.leerSiguiente(),"EOF debe devolver nullopt."); lector.cerrar();
    const auto malo=dir/"malo.csv";
    for (const string campo : {"1.2", " "}) {
        { ofstream f(malo); f << encabezado() << "a,b,c,d," << campo << ",,,id,,,,,,,,\n"; }
        LectorCSV lectorMalo(malo.string());
        comprobar(lectorMalo.abrir(),"No abrió CSV inválido.");
        bool error=false;
        try { (void)lectorMalo.leerSiguiente(); }
        catch(const runtime_error& e) {
            const string mensaje = e.what();
            error = mensaje.find("registro CSV 2") != string::npos
                    && mensaje.find("duration_ms") != string::npos;
        }
        comprobar(error,"Debe señalar el campo numérico inválido.");
    }

    {
        ofstream f(malo, ios::binary);
        f << encabezado()
          << "a,b,c,d,9007199254740993.0,,,id,,,,,,,,\n"
          << "a,b,c,d,18446744073709551615,,,id,,,,,,,,\n"
          << "a,b,c,d,18446744073709551616,,,id,,,,,,,,\n";
    }
    LectorCSV limites(malo.string());
    comprobar(limites.abrir(), "No abrió el CSV con los límites de enteros.");
    const auto exacto = limites.leerSiguiente();
    const auto maximo = limites.leerSiguiente();
    comprobar(exacto && exacto->duration_ms == 9007199254740993ULL && maximo &&
              maximo->duration_ms == numeric_limits<uint64_t>::max(), "Se perdió precisión en uint64.");
    bool fueraDeRango = false;
    try { (void)limites.leerSiguiente(); }
    catch (const runtime_error& e) {
        fueraDeRango = string(e.what()).find("registro CSV 4") != string::npos;
    }
    comprobar(fueraDeRango, "Debe rechazar el valor superior al máximo de uint64.");
    limites.cerrar();

    for (const string nombre : {"\"a\"b", "\xC0\xAF"}) {
        { ofstream f(malo, ios::binary); f << encabezado() << nombre << ",b,c,d,,,,id,,,,,,,,\n"; }
        LectorCSV invalido(malo.string());
        comprobar(invalido.abrir(), "No abrió el CSV con texto inválido.");
        bool rechazo = false;
        try { (void)invalido.leerSiguiente(); }
        catch (const runtime_error&) { rechazo = true; }
        comprobar(rechazo, "Debe rechazar comillas mal ubicadas y UTF-8 inválido.");
    }
}
void probarPaginaYArchivo(const filesystem::path& dir){
    Cancion c; c.name="Tema"; c.track_artists="Artista"; c.album_name="Álbum"; c.album_release_date="2024"; c.duration_ms=123; c.genres="pop"; c.es_explicita=false; c.track_id="id-1"; c.track_track_number=1; c.album_total_tracks=10; c.streams=999; c.artist_followers=45; c.artist_popularity=80; c.track_album_album="Álbum"; c.popularity=90; c.tempo=123.5;
    Pagina pagina(0,512); comprobar(pagina.agregarCancion(c),"No agregó canción.");
    const auto canciones=pagina.leerCanciones(); comprobar(canciones.size()==1 && canciones[0].track_id==c.track_id && canciones[0].tempo==c.tempo && canciones[0].es_explicita==c.es_explicita,"Falló round-trip de página.");
    Cancion grande; grande.track_id="no-cabe"; grande.name=string(1000,'x'); comprobar(!pagina.agregarCancion(grande) && pagina.leerCanciones().size()==1,"Página debe rechazar sin modificar cuando no cabe.");
    const auto ruta=dir/"datos.bin";
    Almacenamiento db(ruta.string(),512);
    comprobar(db.crear(),"No creó binario.");
    db.escribirPagina(pagina);
    comprobar(db.cantidadPaginas()==1,"Cantidad de páginas incorrecta.");
    bool lecturaInvalida = false;
    try { (void)db.leerPagina(1); }
    catch (const out_of_range&) { lecturaInvalida = true; }
    bool escrituraInvalida = false;
    try { db.escribirPagina(Pagina(2, 512)); }
    catch (const out_of_range&) { escrituraInvalida = true; }
    comprobar(lecturaInvalida && escrituraInvalida && db.cantidadPaginas() == 1,
              "Una operación fuera de rango alteró el archivo.");
    db.cerrar();
    comprobar(!db.crear() && !db.estaAbierto(),"crear no debe sobrescribir un archivo existente.");
    Almacenamiento reabierto(ruta.string(),512); comprobar(reabierto.abrir(),"No reabrió binario."); const auto recuperada=reabierto.leerPagina(0).leerCanciones(); comprobar(recuperada.size()==1 && recuperada[0].track_id=="id-1","Falló lectura del binario."); reabierto.cerrar();
    Almacenamiento incompatible(ruta.string(),256); bool error=false; try{(void)incompatible.abrir();}catch(const runtime_error&){error=true;} comprobar(error,"Debe rechazar tamaño incompatible.");
    {
        ifstream bytes(ruta, ios::binary);
        string cabecera(8, '\0');
        comprobar(static_cast<bool>(bytes.read(cabecera.data(), 8)) &&
                  cabecera == string("SDB1\x00\x02\x00\x00", 8), "Cambió el formato SDB1.");
    }
    filesystem::resize_file(ruta, 8 + 511);
    bool truncado = false;
    try { (void)reabierto.abrir(); }
    catch (const runtime_error&) { truncado = true; }
    comprobar(truncado && !reabierto.estaAbierto(), "Debe rechazar un archivo con una página parcial.");

    { ofstream archivo(ruta, ios::binary | ios::trunc); archivo << "SDB"; }
    bool firmaInvalida = false;
    try { (void)reabierto.abrir(); }
    catch (const runtime_error&) { firmaInvalida = true; }
    comprobar(firmaInvalida, "Debe rechazar una cabecera sin firma completa.");
}
}
int main(){try{Temporales t; probarCSV(t.dir); probarPaginaYArchivo(t.dir); cout<<"Pasaron las pruebas de Storage.\n"; return 0;}catch(const exception& e){cerr<<"Falló Storage: "<<e.what()<<'\n'; return 1;}}
