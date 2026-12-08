#include "pch.h"
#include "autoguardado_sa.h"
#include "cheatmenu.h"
#include "utils/util.h"
#include "pages/player.h"
#include "pages/ped.h"
#include "pages/vehicle.h"
#include "pages/weapon.h"
#include "pages/game.h"
#include "pages/visual.h"
#include "custom/vehcustmzr.h"
#include <CWeaponInfo.h>

extern bool gSkinRecargada;

namespace
{
    struct Opcion
    {
        const char* clave;
        std::function<bool()> leer;
        std::function<void(bool)> poner;
    };

    bool aplicado = false;
    bool menuAntes = false;
    bool sucio = false;
    unsigned int inicio = 0;
    int modeloAnterior = 0;
    std::vector<Opcion> lista;
    std::vector<bool> anterior;

    DataStore& Archivo()
    {
        static DataStore archivo(PLUGIN_PATH((char*)FILE_NAME "/perfil"), true);
        return archivo;
    }

    bool Existe(const char* clave)
    {
        return Archivo().Get<bool>(clave, false) == Archivo().Get<bool>(clave, true);
    }

    void Guardar(const char* clave, bool valor)
    {
        Archivo().Set(clave, valor);
        sucio = true;
    }

    void GuardarNumero(const char* clave, int valor)
    {
        Archivo().Set(clave, valor);
        sucio = true;
    }

    void GuardarSkin(int modelo, const std::string& nombre)
    {
        GuardarNumero("Skin.Modelo", modelo);
        Archivo().Set("Skin.Nombre", std::string(nombre));
    }

    // Trucos que son un byte 0/1 en la memoria del juego
    void Memoria(const char* clave, int direccion)
    {
        lista.push_back({ clave,
            [direccion]() { return patch::Get<bool>(direccion); },
            [direccion](bool v) { patch::Set<bool>(direccion, v); } });
    }

    // Trucos que cambian un byte por otro valor
    void Cambiable(const char* clave, int direccion, unsigned char si, unsigned char no)
    {
        lista.push_back({ clave,
            [direccion, si]() { return patch::Get<unsigned char>(direccion) == si; },
            [direccion, si, no](bool v) { patch::Set<unsigned char>(direccion, v ? si : no); } });
    }

    // Casillas que el menu guarda en una variable
    void Variable(const char* clave, bool& variable, std::function<void(bool)> extra = nullptr)
    {
        bool* p = &variable;
        lista.push_back({ clave,
            [p]() { return *p; },
            [p, extra](bool v) { *p = v; if (extra) extra(v); } });
    }

    void RecargarArmas(bool v)
    {
        if (!v) CWeaponInfo::LoadWeaponData();
    }

    void PonerSkin()
    {
        std::string nombre = Archivo().Get("Skin.Nombre", "");
        int modelo = Archivo().Get<int>("Skin.Modelo", 0);
        CPlayerPed* player = FindPlayerPed();

        if (!nombre.empty())
        {
            CStreaming::RequestSpecialChar(1, nombre.c_str(), PRIORITY_REQUEST);
            CStreaming::LoadAllRequestedModels(true);
            if (!Command<Commands::HAS_SPECIAL_CHARACTER_LOADED>(1)) return;
            player->SetModelIndex(291);
            CStreaming::SetSpecialCharIsDeletable(1);
        }
        else
        {
            if (modelo <= 0 || !Command<Commands::IS_MODEL_AVAILABLE>(modelo)) return;
            CStreaming::RequestModel(modelo, PRIORITY_REQUEST);
            CStreaming::LoadAllRequestedModels(false);
            if (!Command<Commands::HAS_MODEL_LOADED>(modelo)) return;
            player->SetModelIndex(modelo);
            CStreaming::SetModelIsDeletable(modelo);
        }
        Util::ClearCharTasksCarCheck(player);
    }

    struct Registro
    {
        Registro()
        {
            Events::initGameEvent += []() { Perfil::Reiniciar(); };
            Events::reInitGameEvent += []() { Perfil::Reiniciar(); };
            Events::processScriptsEvent += []() { Perfil::Tick(); };
        }
    } registro;
}

void Perfil::Reiniciar()
{
    aplicado = false;
    menuAntes = false;
    inicio = 0;
}

void Perfil::SkinEspecial(const std::string& nombre)
{
    gSkinRecargada = true;
    GuardarSkin(291, nombre);
}

void Perfil::Tick()
{
    CPlayerPed* player = FindPlayerPed();
    if (!player) return;
    unsigned int ahora = CTimer::m_snTimeInMilliseconds;

    if (lista.empty())
    {
        // ---------- PLAYER ----------
        // GodMode tiene que ser el primero (indice 0)
        Variable("Player.GodMode", playerPage.m_bGodMode, [](bool v)
        {
            patch::Set<bool>(0x96916D, v, false);
            CPlayerPed* p = FindPlayerPed();
            p->m_nPhysicalFlags.bBulletProof = v;
            p->m_nPhysicalFlags.bCollisionProof = v;
            p->m_nPhysicalFlags.bExplosionProof = v;
            p->m_nPhysicalFlags.bFireProof = v;
            p->m_nPhysicalFlags.bMeleeProof = v;
        });

        // Las 5 protecciones van justo despues (indices 1 a 5)
#define PROTECCION(clave, bit) lista.push_back({ clave, \
        []() { return static_cast<bool>(FindPlayerPed()->m_nPhysicalFlags.bit); }, \
        [](bool v) { FindPlayerPed()->m_nPhysicalFlags.bit = v; } })
        PROTECCION("Player.BulletProof", bBulletProof);
        PROTECCION("Player.CollisionProof", bCollisionProof);
        PROTECCION("Player.ExplosionProof", bExplosionProof);
        PROTECCION("Player.FireProof", bFireProof);
        PROTECCION("Player.MeleeProof", bMeleeProof);
#undef PROTECCION

        Memoria("Player.BountyYourself", 0x96913F);
        Variable("Player.DrunkEffect", playerPage.m_bDrunkEffect, [](bool v)
        {
            if (!v) Command<eScriptCommands::COMMAND_SET_PLAYER_DRUNKENNESS>(0, 0);
        });
        Variable("Player.FastSprint", playerPage.m_bFastSprint, [](bool v)
        {
            patch::Set<float>(0x8D2458, v ? 0.1f : 5.0f);
        });
        lista.push_back({ "Player.FreeHealthcare",
            []() { return static_cast<bool>(CWorld::Players[CWorld::PlayerInFocus].m_bGetOutOfHospitalFree); },
            [](bool v) { CWorld::Players[CWorld::PlayerInFocus].m_bGetOutOfHospitalFree = v; } });
        lista.push_back({ "Player.NoFee",
            []() { return static_cast<bool>(CWorld::Players[CWorld::PlayerInFocus].m_bGetOutOfJailFree); },
            [](bool v) { CWorld::Players[CWorld::PlayerInFocus].m_bGetOutOfJailFree = v; } });
        Variable("Player.FreezeWL", playerPage.m_bFreezeWantedLevel, [](bool v)
        {
            if (v)
            {
                patch::SetUChar(0x561C90, 0x51);
                FindPlayerPed()->CheatWantedLevel(Archivo().Get<int>("Player.WantedLevel", 0));
            }
            patch::SetUChar(0x561C90, v ? 0xC3 : 0x51);
        });
        Memoria("Player.CycleJump", 0x969161);
        Memoria("Player.InfO2", 0x96916E);
        lista.push_back({ "Player.Invisible",
            []() { return static_cast<bool>(FindPlayerPed()->m_nPedFlags.bDontRender); },
            [](bool v) { FindPlayerPed()->m_nPedFlags.bDontRender = v; } });
        Memoria("Player.InfSprint", 0xB7CEE4);
        Variable("Player.KeepStuff", playerPage.m_bKeepStuff, [](bool v)
        {
            Command<Commands::SWITCH_ARREST_PENALTIES>(v);
            Command<Commands::SWITCH_DEATH_PENALTIES>(v);
        });
        Memoria("Player.MaxAppeal", 0x969180);
        Memoria("Player.MegaJump", 0x96916C);
        Memoria("Player.MegaPunch", 0x969173);
        Memoria("Player.NeverGetHungry", 0x969174);
        lista.push_back({ "Player.NeverWanted",
            []() { return patch::Get<bool>(0x969171, false); },
            [](bool v) { if (patch::Get<bool>(0x969171, false) != v) CCheat::NotWantedCheat(); } });
        Variable("Player.RespawnDieLoc", playerPage.m_RespawnDieLoc.m_bEnabled);
        Variable("Player.Regen", playerPage.m_bPlayerRegen);
        lista.push_back({ "Player.SprintEverywhere",
            []() { return patch::Get<unsigned char>(0x688610) == 0x90; },
            [](bool v) { patch::SetRaw(0x688610, (char*)(v ? "\x90\x90" : "\x75\x40"), 2); } });
        Variable("Player.AimSkinChanger", playerPage.m_bAimSkinChanger);

        // ---------- PEDS ----------
        Variable("Ped.BigHead", pedPage.m_bBigHead);
        Variable("Ped.ThinBody", pedPage.m_bThinBody);
        Memoria("Ped.ElvisEverywhere", 0x969157);
        Memoria("Ped.EveryoneArmed", 0x969140);
        Memoria("Ped.GangsControl", 0x96915B);
        Memoria("Ped.GangsEverywhere", 0x96915A);
        Memoria("Ped.PedsMayhem", 0x96913E);
        Memoria("Ped.PedsAtkRocket", 0x969158);
        Memoria("Ped.PedsRiot", 0x969175);
        Memoria("Ped.SlutMagnet", 0x96915D);

        // ---------- VEHICULOS ----------
        Memoria("Vehicle.AimDrive", 0x969179);
        Memoria("Vehicle.AllNitro", 0x969165);
        Variable("Vehicle.AutoUnflip", vehiclePage.m_bAutoUnflip);
        Memoria("Vehicle.AggroDriver", 0x96914F);
        Memoria("Vehicle.AllTaxiNitro", 0x96918B);
        Variable("Vehicle.BikeFly", vehiclePage.m_bBikeFly);
        Memoria("Vehicle.BoatFly", 0x969153);
        Memoria("Vehicle.CarFly", 0x969160);
        Variable("Vehicle.CarHeavy", vehiclePage.m_bVehHeavy);
        Variable("Vehicle.DmgProof", vehiclePage.m_bNoDamage);
        Cambiable("Vehicle.LockTrainCam", 0x52A52F, 0xAB, 0x06);
        Memoria("Vehicle.LessTraffic", 0x96917A);
        Variable("Vehicle.NoDerail", vehiclePage.m_bNoDerail, [](bool v)
        {
            if (v)
            {
                patch::Set<uint32_t>(0x6F8C2A, 0x00441F0F, true);
                patch::Set<uint8_t>(0x6F8C2E, 0x00, true);
                patch::Set<uint16_t>(0x6F8C41, 0xE990, true);
            }
            else
            {
                patch::SetRaw(0x6F8C2A, (void*)"\x8A\x46\x36\xA8\xF8\xD8\x8E", 7);
            }
        });
        Variable("Vehicle.StayOnBike", vehiclePage.m_bDontFallBike, [](bool v)
        {
            FindPlayerPed()->m_nPedFlags.CantBeKnockedOffBike = v ? 1 : 2;
        });
        Memoria("Vehicle.DriveWater", 0x969152);
        Memoria("Vehicle.FloatOnHit", 0x969166);
        Memoria("Vehicle.GreenLights", 0x96914E);
        Memoria("Vehicle.PerfectHandling", 0x96914C);
        Memoria("Vehicle.TankMode", 0x969164);
        Variable("Vehicle.InfNitro", VehCustmzr.m_Nitro.m_bEnabled);
        Variable("Vehicle.FlipNoBurn", vehiclePage.m_bVehFlipNoBurn, [](bool v)
        {
            patch::SetRaw(0x6A776B, (void*)(v ? "\xD8\xDD\x00\x00\x00\x00" : "\xD9\x9E\xC0\x04\x00\x00"), 6);
            patch::SetRaw(0x570E7F, (void*)(v ? "\xD8\xDD\x00\x00\x00\x00" : "\xD9\x99\xC0\x04\x00\x00"), 6);
        });
        Variable("Vehicle.Watertight", vehiclePage.m_bVehWatertight);
        Memoria("Vehicle.OnlyWheels", 0x96914B);

        // ---------- ARMAS ----------
        Variable("Weapon.FastAim", weaponPage.m_bAutoAim);
        Variable("Weapon.DualWeild", weaponPage.m_bDualWeild, RecargarArmas);
        Variable("Weapon.HugeDamage", weaponPage.m_bHugeDamage, RecargarArmas);
        Variable("Weapon.FastReload", weaponPage.m_bFastReload, [](bool v)
        {
            Command<Commands::SET_PLAYER_FAST_RELOAD>(CPools::GetPedRef(FindPlayerPed()), v);
        });
        Memoria("Weapon.InfiniteAmmo", 0x969178);
        Variable("Weapon.LongRange", weaponPage.m_bLongRange, RecargarArmas);
        Variable("Weapon.MoveWhenAiming", weaponPage.m_bMoveAim, RecargarArmas);
        Variable("Weapon.MoveWhenFiring", weaponPage.m_bMoveFire, RecargarArmas);
        Variable("Weapon.NoSpread", weaponPage.m_bNoSpread, RecargarArmas);
        Variable("Weapon.RapidFire", weaponPage.m_bRapidFire, RecargarArmas);

        // ---------- JUEGO ----------
        Variable("Game.DisableCheats", gamePage.m_bDisableCheats, [](bool v)
        {
            if (v)
            {
                patch::Set<BYTE>(0x4384D0, 0xE9, false);
                patch::SetInt(0x4384D1, 0xD0, false);
                patch::Nop(0x4384D5, 4, false);
            }
            else
            {
                patch::Set<BYTE>(0x4384D0, 0x83, false);
                patch::SetInt(0x4384D1, -0x7DF0F908, false);
                patch::SetInt(0x4384D5, 0xCC, false);
            }
        });
        Variable("Game.DisableReplay", gamePage.m_bDisableReplay, [](bool v)
        {
            patch::SetUChar(0x460500, v ? 0xC3 : 0x80);
        });
        Memoria("Game.FasterClock", 0x96913B);
        Variable("Game.ForbiddenWantedLevel", gamePage.m_bForbiddenArea, [](bool v)
        {
            patch::Set<BYTE>(0x441770, v ? 0x83 : 0xC3);
        });
        Memoria("Game.FreePNS", 0x96C009);
        Variable("Game.FreezeGameTime", gamePage.m_bFreezeTime, [](bool v)
        {
            patch::SetRaw(0x52CF10, (char*)(v ? "\xEB\xEF" : "\x56\x8B"), 2);
        });
        Variable("Game.NoWaterPhysics", gamePage.m_bNoWaterPhysics, [](bool v)
        {
            patch::Set<uint8_t>(0x6C2759, v ? 1 : 0, true);
        });
        Variable("Game.Screenshot", gamePage.m_bScreenShot);
        Variable("Game.SolidWater", gamePage.m_bSolidWater);

        // ---------- VISUAL ----------
        Memoria("Visual.ArmourBorder", 0x589123);
        Memoria("Visual.ArmourPercentage", 0x589125);
        Memoria("Visual.BreathBorder", 0x589207);
        Memoria("Visual.BreathPercentage", 0x589209);
        Memoria("Visual.CCTVEffect", 0xC402C5);
        Memoria("Visual.DarknessFilter", 0xC402C4);
        Variable("Visual.DisableHydrant", visualPage.m_bDisableHydrant, [](bool v)
        {
            if (v) patch::Nop(0x4A0D70, 5);
            else patch::SetRaw(0x4A0D70, (char*)"\xE9\x94\x3F\xF6\xFF", 5);
        });
        Memoria("Visual.FogEffect", 0xC402C6);
        Memoria("Visual.GrainEffect", 0xC402B4);
        Memoria("Visual.GrayRadar", 0xA444A4);
        Memoria("Visual.HealthBorder", 0x589353);
        Memoria("Visual.HealthPercentage", 0x589355);
        Memoria("Visual.HeatHazeEffect", 0xC402BA);
        Variable("Visual.HideAreaNames", CHud::bScriptDontDisplayAreaName, [](bool v)
        {
            Command<Commands::DISPLAY_ZONE_NAMES>(!v);
        });
        Variable("Visual.HideVehNames", CHud::bScriptDontDisplayVehicleName, [](bool v)
        {
            Command<Commands::DISPLAY_CAR_NAMES>(!v);
        });
        Cambiable("Visual.HideWantedLevel", 0x58DD1B, 0x90, 0x01);
        Memoria("Visual.InfraredVision", 0xC402B9);
        Variable("Visual.InvisibleWater", visualPage.m_bInvisibleWater, [](bool v)
        {
            if (visualPage.m_bNoWater) return;
            if (v)
            {
                patch::Nop(0x53E004, 5);
                patch::Nop(0x53E142, 5);
            }
            else
            {
                patch::SetRaw(0x53E004, (char*)"\xE8\x47\x16\x1B\x00", 5);
                patch::SetRaw(0x53E142, (char*)"\xE8\x09\x15\x1B\x00", 5);
            }
        });
        Variable("Visual.LockWeather", visualPage.m_bLockWeather);
        Memoria("Visual.NightVision", 0xC402B8);
        Variable("Visual.NoMoneyZeros", visualPage.m_bNoMoneyZeros, [](bool v)
        {
            static const char* pos = "$%d";
            static const char* neg = "-$%d";
            if (v)
            {
                patch::Set<const char*>(0x58F4C8, pos, true);
                patch::Set<const char*>(0x58F50A, neg, true);
            }
            else
            {
                patch::SetRaw(0x58F4C8, (void*)"\x94\x6C\x86\x00", 4);
                patch::SetRaw(0x58F50A, (void*)"\x8C\x6C\x86\x00", 4);
            }
        });
        Variable("Visual.NoParticles", visualPage.m_bNoPartciles, [](bool v)
        {
            patch::Set<uint32_t>(0x4AA440, v ? 0x000020C2 : 0x5608EC83, true);
        });
        Memoria("Visual.NoPostFX", 0xC402CF);
        Variable("Visual.NoWater", visualPage.m_bNoWater, [](bool v)
        {
            if (v)
            {
                patch::Nop(0x53E004, 5);
                patch::Nop(0x53E142, 5);
                patch::SetRaw(0x6E8580, (char*)"\x32\xC0\xC3", 3);
            }
            else
            {
                patch::SetRaw(0x53E004, (char*)"\xE8\x47\x16\x1B\x00", 5);
                patch::SetRaw(0x53E142, (char*)"\xE8\x09\x15\x1B\x00", 5);
                patch::SetRaw(0x6E8580, (char*)"\x51\xD9\x44", 3);
            }
        });
        Memoria("Visual.UnderwaterEffect", 0xC402D3);
        Cambiable("Visual.UnfogMap", 0xBA372C, 0x50, 0x00);
        Variable("Visual.NoRadarRot", visualPage.m_bNoRadarRot, [](bool v)
        {
            if (v)
            {
                patch::Set<float>(0xBA8310, 0.0);
                patch::Set<float>(0xBA830C, 0.0);
                patch::Set<float>(0xBA8308, 1.0);
                patch::Nop(0x5837FB, 6);
                patch::Nop(0x583805, 6);
                patch::Nop(0x58380D, 6);
                patch::Nop(0x5837D6, 6);
                patch::Nop(0x5837D0, 6);
                patch::Nop(0x5837C6, 8);
            }
            else
            {
                patch::SetRaw(0x5837FB, (void*)"\xD9\x15\x10\x83\xBA\x00", 6);
                patch::SetRaw(0x583805, (void*)"\xD9\x1D\x0C\x83\xBA\x00", 6);
                patch::SetRaw(0x58380D, (void*)"\xD9\x1D\x08\x83\xBA\x00", 6);
                patch::SetRaw(0x5837D6, (void*)"\xD9\x1D\x10\x83\xBA\x00", 6);
                patch::SetRaw(0x5837D0, (void*)"\xD9\x1D\x08\x83\xBA\x00", 6);
                patch::SetRaw(0x5837C6, (void*)"\xD9\x1D\x0C\x83\xBA\x00\xD9\xC0", 8);
            }
        });
        Variable("Visual.FullscreenMap", visualPage.m_bFullScreenMap, [](bool v)
        {
            if (v)
            {
                patch::Nop(0x575BF6, 5);
                patch::Nop(0x575C40, 5);
                patch::Nop(0x575C84, 5);
                patch::Nop(0x575CCE, 5);
                patch::Nop(0x575D1F, 5);
                patch::Nop(0x575D6F, 5);
                patch::Nop(0x575DC2, 5);
                patch::Nop(0x575E12, 5);
                patch::Nop(0x5754EC, 6);
                patch::Nop(0x575537, 6);
                patch::Nop(0x575311, 6);
                patch::Nop(0x575361, 6);
            }
            else
            {
                patch::SetRaw(0x575BF6, (char*)"\xE8\x65\x1F\x1B\x00", 5);
                patch::SetRaw(0x575C40, (char*)"\xE8\x1B\x1F\x1B\x00", 5);
                patch::SetRaw(0x575C84, (char*)"\xE8\xD7\x1E\x1B\x00", 5);
                patch::SetRaw(0x575CCE, (char*)"\xE8\x8D\x1E\x1B\x00", 5);
                patch::SetRaw(0x575D1F, (char*)"\xE8\x3C\x1E\x1B\x00", 5);
                patch::SetRaw(0x575D6F, (char*)"\xE8\xEC\x1D\x1B\x00", 5);
                patch::SetRaw(0x575DC2, (char*)"\xE8\x99\x1D\x1B\x00", 5);
                patch::SetRaw(0x575E12, (char*)"\xE8\x49\x1D\x1B\x00", 5);
                patch::SetRaw(0x5754EC, (char*)"\xD8\x0D\x20\x95\x85\x00", 6);
                patch::SetRaw(0x575537, (char*)"\xD8\x0D\x24\x95\x85\x00", 6);
                patch::SetRaw(0x575311, (char*)"\xD8\x0D\x70\x53\x86\x00", 6);
                patch::SetRaw(0x575361, (char*)"\xD8\x0D\x6C\x53\x86\x00", 6);
            }
        });
    }

    // 1) Al cargar partida: esperar 2 segundos de juego y poner lo guardado
    if (!aplicado)
    {
        if (CCutsceneMgr::ms_running || player->m_fHealth <= 0.0f)
        {
            inicio = 0;
            return;
        }
        if (inicio == 0) inicio = ahora;
        if (ahora - inicio < 2000) return;

        for (Opcion& op : lista)
        {
            if (!Existe(op.clave)) continue;
            bool valor = Archivo().Get<bool>(op.clave, false);
            if (valor || op.leer() != valor) op.poner(valor);
        }
        PonerSkin();

        anterior.clear();
        for (Opcion& op : lista) anterior.push_back(op.leer());
        modeloAnterior = FindPlayerPed()->m_nModelIndex;
        aplicado = true;
        return;
    }

    // 2) Mientras juegas: guardar solo lo que TU cambias (menu abierto)
    bool menuAhora = CheatMenu.IsVisible();
    bool conMenu = menuAhora || menuAntes;
    menuAntes = menuAhora;

    bool cambioDios = false;
    for (size_t i = 0; i < lista.size(); ++i)
    {
        bool valor = lista[i].leer();
        if (valor == anterior[i]) continue;
        anterior[i] = valor;

        // GodMode tambien se cambia con su tecla, con el menu cerrado
        if (i == 0)
        {
            cambioDios = true;
            if (!valor) patch::Set<bool>(0x96916D, false, false);
        }
        if (conMenu || i == 0) Guardar(lista[i].clave, valor);
    }
    if (cambioDios)
    {
        for (size_t i = 1; i <= 5; ++i) Guardar(lista[i].clave, lista[i].leer());
    }

    if (conMenu && playerPage.m_bFreezeWantedLevel)
    {
        int nivel = player->m_pPlayerData->m_pWanted->m_nWantedLevel;
        if (nivel != Archivo().Get<int>("Player.WantedLevel", 0)) GuardarNumero("Player.WantedLevel", nivel);
    }

    int modelo = player->m_nModelIndex;
    if (modelo != modeloAnterior)
    {
        CPed* objetivo = player->m_pPlayerTargettedPed;
        bool porApuntar = playerPage.m_bAimSkinChanger && objetivo && objetivo->m_nModelIndex == modelo;
        bool especial = modelo >= 290 && modelo <= 299; // esos se guardan por nombre
        if ((conMenu || porApuntar) && !especial) GuardarSkin(modelo, "");
        modeloAnterior = modelo;
    }

    if (sucio)
    {
        Archivo().Save();
        sucio = false;
    }
}
