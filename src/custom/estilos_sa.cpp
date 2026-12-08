#include "pch.h"
#include "cheatmenu.h"
#include "utils/util.h"
#include "pages/player.h"
#include "pch.h"

// El autoguardado lo activa al cambiar de skin especial
bool gSkinRecargada = false;

// Guarda en CheatMenuSA/estilos.toml (direcciones de GTA SA 1.0 US)
namespace
{
    const int GRUPO = 0x4D4;      // estilo de caminata
    const int MOVIMIENTO = 0x534; // 0 vehiculo, 1 quieto, 4 camina, 6 corre, 7 sprint
    const int PELEA = 0x72D;
    const int GOLPES = 0x72E;

    const char* ESTILOS[] = {
        "man", "shuffle", "oldman", "gang1", "gang2", "oldfatman", "fatman",
        "jogger", "drunkman", "blindman", "swat", "woman", "shopping",
        "busywoman", "sexywoman", "pro", "oldwoman", "fatwoman", "jogwoman",
        "oldfatwoman", "skate" };

    bool listo = false;
    bool menuAntes = false;
    unsigned int inicio = 0;
    unsigned int ultimo = 0;
    std::string estilo, bloque;
    std::string normal = "player", bloqueNormal = "ped";
    int grupoAntes = 0, peleaAntes = 0, golpesAntes = 0, modeloAntes = 0;

    template <typename T> T& Campo(void* objeto, int offset)
    {
        return *reinterpret_cast<T*>(reinterpret_cast<char*>(objeto) + offset);
    }

    std::string TextoDe(int direccion, int grupo)
    {
        const char* t = reinterpret_cast<const char* (__cdecl*)(int)>(direccion)(grupo);
        return t ? std::string(t) : std::string();
    }
    std::string NombreGrupo(int grupo) { return TextoDe(0x4D3A20, grupo); }
    std::string BloqueGrupo(int grupo) { return TextoDe(0x4D3A30, grupo); }

    bool Igual(const std::string& a, const char* b)
    {
        return _stricmp(a.c_str(), b) == 0;
    }

    bool EsEstilo(const std::string& nombre)
    {
        for (const char* e : ESTILOS)
            if (Igual(nombre, e)) return true;
        return false;
    }

    DataStore& Datos()
    {
        static DataStore datos(PLUGIN_PATH((char*)FILE_NAME "/estilos"), true);
        return datos;
    }

    void PonerGrupo(CPlayerPed* player, const std::string& nombre, const std::string& blq)
    {
        if (nombre.empty() || blq.empty()) return;
        if (blq != "ped")
        {
            Command<Commands::REQUEST_ANIMATION>(blq.c_str());
            CStreaming::LoadAllRequestedModels(false);
            if (!Command<Commands::HAS_ANIMATION_LOADED>(blq.c_str())) return;
        }
        Command<Commands::SET_ANIM_GROUP_FOR_CHAR>(CPools::GetPedRef(player), nombre.c_str());
    }

    void PonerPelea(CPlayerPed* player)
    {
        int pelea = Datos().Get<int>("Pelea.Estilo", -1);
        if (pelea < 0) return;
        int golpes = Datos().Get<int>("Pelea.Golpes", 0);
        Campo<unsigned char>(player, PELEA) = static_cast<unsigned char>(pelea);
        Campo<unsigned char>(player, GOLPES) = static_cast<unsigned char>(golpes);
    }

    void Recordar(CPlayerPed* player)
    {
        grupoAntes = Campo<int>(player, GRUPO);
        peleaAntes = Campo<unsigned char>(player, PELEA);
        golpesAntes = Campo<unsigned char>(player, GOLPES);
        modeloAntes = player->m_nModelIndex;
    }

    void Tick()
    {
        CPlayerPed* player = FindPlayerPed();
        if (!player) return;
        unsigned int ahora = CTimer::m_snTimeInMilliseconds;

        // Al cargar: esperar 3 s (la skin guardada se pone a los 2 s)
        if (!listo)
        {
            if (CCutsceneMgr::ms_running || player->m_fHealth <= 0.0f)
            {
                inicio = 0;
                return;
            }
            if (inicio == 0) inicio = ahora;
            if (ahora - inicio < 3000) return;

            int grupo = Campo<int>(player, GRUPO);
            if (!EsEstilo(NombreGrupo(grupo)))
            {
                normal = NombreGrupo(grupo);
                bloqueNormal = BloqueGrupo(grupo);
            }
            estilo = Datos().Get("Caminar.Estilo", "");
            bloque = Datos().Get("Caminar.Bloque", "");
            PonerPelea(player);
            Recordar(player);
            gSkinRecargada = false;
            listo = true;
            return;
        }

        bool menu = CheatMenu.IsVisible();
        bool conMenu = menu || menuAntes;
        bool cerrado = menuAntes && !menu;
        menuAntes = menu;
        bool guardar = false;

        if (cerrado)
        {
            gConfig.Save();
        }

        bool skinNueva = gSkinRecargada || player->m_nModelIndex != modeloAntes;
        gSkinRecargada = false;

        if (skinNueva)
        {
            // Cambiar de skin reinicia estilos: no es una eleccion tuya
            PonerPelea(player);
        }
        else if (conMenu)
        {
            int grupo = Campo<int>(player, GRUPO);
            if (grupo != grupoAntes)
            {
                std::string nombre = NombreGrupo(grupo);
                if (EsEstilo(nombre))
                {
                    estilo = nombre;
                    bloque = BloqueGrupo(grupo);
                    guardar = true;
                }
                else if (Igual(nombre, "player") || Igual(nombre, "fat") || Igual(nombre, "muscular"))
                {
                    estilo = "";
                    bloque = "";
                    normal = nombre;
                    bloqueNormal = BloqueGrupo(grupo);
                    guardar = true;
                }
                if (guardar)
                {
                    Datos().Set("Caminar.Estilo", std::string(estilo));
                    Datos().Set("Caminar.Bloque", std::string(bloque));
                }
            }

            int pelea = Campo<unsigned char>(player, PELEA);
            int golpes = Campo<unsigned char>(player, GOLPES);
            if (pelea != peleaAntes || golpes != golpesAntes)
            {
                Datos().Set("Pelea.Estilo", pelea);
                Datos().Set("Pelea.Golpes", golpes);
                guardar = true;
            }
        }

        // Velocidad normal: estilo al estar quieto o caminando, CJ normal al correr
        int movimiento = Campo<int>(player, MOVIMIENTO);
        if (!menu && !estilo.empty() && movimiento >= 1 && ahora - ultimo > 150)
        {
            bool corre = movimiento >= 5;
            const std::string& quiero = corre ? normal : estilo;
            std::string actual = NombreGrupo(Campo<int>(player, GRUPO));
            if (!Igual(actual, quiero.c_str()))
            {
                PonerGrupo(player, quiero, corre ? bloqueNormal : bloque);
                ultimo = ahora;
            }
        }

        Recordar(player);
        if (guardar) Datos().Save();
    }

    void Reiniciar()
    {
        listo = false;
        menuAntes = false;
        inicio = 0;
        ultimo = 0;
    }

    struct Registro
    {
        Registro()
        {
            Events::initGameEvent += []() { Reiniciar(); };
            Events::reInitGameEvent += []() { Reiniciar(); };
            Events::processScriptsEvent += []() { Tick(); };
        }
    } registro;
}
