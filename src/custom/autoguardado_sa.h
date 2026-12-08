#pragma once
#include <string>

// Autoguardado de casillas y skin en CheatMenuSA/perfil.toml
struct Perfil
{
    static void Reiniciar();
    static void Tick();
    static void SkinEspecial(const std::string& nombre);
};
