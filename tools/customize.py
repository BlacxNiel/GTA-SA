#!/usr/bin/env python3
"""Personaliza el menu antes de compilar (se ejecuta en GitHub Actions).

Hace esto:
  - Quita Discord RPC (codigo, checkbox, dll).
  - Quita la pestana Acerca de / creditos, botones de Discord, GitHub y Patreon,
    y el nombre del autor en la pantalla de bienvenida.
  - Desactiva el buscador de actualizaciones (apuntaba al repo original).
  - Deja solo el idioma espanol y lo pone por defecto.
  - Cambia el nombre del menu y de la carpeta de datos.

NO toca LICENSE ni los avisos de copyright dentro de los archivos de codigo.

Uso: python tools/customize.py <raiz del repo>
Nombres: variables de entorno MENU_NAME y FOLDER_NAME (ver build.yml).
"""
import os
import re
import sys

root = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else ".")
MENU_NAME = os.environ.get("MENU_NAME", "Mi Menu")
FOLDER_NAME = os.environ.get("FOLDER_NAME", "MiMenu")
LANGUAGE = "Spanish"

failures = []


def say(ok, label):
    print(("[OK]   " if ok else "[FALLO] ") + label)
    if not ok:
        failures.append(label)


def path(rel):
    return os.path.join(root, *rel.split("/"))


def load(rel):
    with open(path(rel), "r", encoding="utf-8", errors="surrogateescape", newline="") as f:
        raw = f.read()
    return raw.replace("\r\n", "\n"), "\r\n" in raw


def save(rel, text, crlf):
    if crlf:
        text = text.replace("\n", "\r\n")
    with open(path(rel), "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
        f.write(text)


def edit(rel, label, steps, required=True):
    """steps: lista de funciones texto -> texto nuevo (o None si no encontro nada)."""
    if not os.path.exists(path(rel)):
        if required:
            say(False, "%s (no existe %s)" % (label, rel))
        else:
            print("[omitido] %s (no existe %s)" % (label, rel))
        return
    text, crlf = load(rel)
    ok = True
    for step in steps:
        new = step(text)
        if new is None:
            ok = False
        else:
            text = new
    if ok:
        save(rel, text, crlf)
    say(ok, label)


# ---------- ayudas de texto ----------

def match_brace(text, open_idx):
    depth = 0
    i = open_idx
    n = len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            if j < 0:
                return -1
            i = j
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i)
            if j < 0:
                return -1
            i = j + 2
            continue
        if c == '"' or c == "'":
            q = c
            i += 1
            while i < n and text[i] != q:
                if text[i] == "\\":
                    i += 1
                i += 1
        elif c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def remove_block(marker, everywhere=False):
    """Borra la linea del marker y el bloque { ... } que le sigue."""
    def step(text):
        found = False
        while True:
            idx = text.find(marker)
            if idx < 0:
                break
            ob = text.find("{", idx + len(marker))
            cb = match_brace(text, ob) if ob >= 0 else -1
            if cb < 0:
                return None
            line_start = text.rfind("\n", 0, idx) + 1
            end = cb + 1
            if text[end:end + 1] == "\n":
                end += 1
            text = text[:line_start] + text[end:]
            found = True
            if not everywhere:
                break
        return text if found else None
    return step


def sub(pattern, repl, flags=0, count=0):
    def step(text):
        new, n = re.subn(pattern, repl, text, count=count, flags=flags)
        return new if n else None
    return step


def replace_once(old, new):
    def step(text):
        return text.replace(old, new) if old in text else None
    return step


# ---------- 1. Discord RPC ----------

for rel in ("src/utils/rpc.cpp", "src/utils/rpc.h"):
    if os.path.exists(path(rel)):
        os.remove(path(rel))
        say(True, "borrado " + rel)

edit("src/dllmain.cpp", "dllmain.cpp: sin RPC", [
    sub(r'^#include "utils/rpc\.h"[ \t]*\n', "", re.M),
    sub(r'^[ \t]*RPC::Process\(\);[ \t]*\n', "", re.M),
])

edit("src/pages/menu.cpp", "menu.cpp: sin RPC, sin creditos, sin buscador de updates", [
    sub(r'^#include "utils/rpc\.h"[ \t]*\n', "", re.M),
    remove_block('if (ImGui::Checkbox(TEXT("Menu.DiscordRPC")'),
    remove_block("if (m_bDiscordRPC)", everywhere=True),
    remove_block('if (ImGui::Checkbox(TEXT("Menu.AutoCheckUpdate")'),
    sub(r'm_bAutoCheckUpdate\s*=\s*gConfig\.Get\("Menu\.AutoCheckUpdate",\s*true\);',
        "m_bAutoCheckUpdate = false;"),
    remove_block('if (ImGui::BeginTabItem(TEXT("Menu.About")))'),
    # una sola columna, ya no hacen falta dos
    sub(r'ImGui::Columns\(2, NULL, false\);[ \t]*\n', ""),
    sub(r'[ \t]*ImGui::NextColumn\(\);[ \t]*\n\s*\n(?=[ \t]*if \(gRenderer == eRenderer::DirectX9)', ""),
    # con un solo idioma no hace falta la lista
    replace_once("if (vec.size() > 0)", "if (vec.size() > 1)"),
])

# ---------- 2. Creditos / nombre / enlaces ----------

edit("src/defines.h", "defines.h: nombre, carpeta y enlaces", [
    sub(r'#define MENU_NAME\s+"[^"]*"', '#define MENU_NAME "%s"' % MENU_NAME),
    sub(r'#define DISCORD_INVITE\s+"[^"]*"', '#define DISCORD_INVITE ""'),
    sub(r'#define GITHUB_LINK\s+"[^"]*"', '#define GITHUB_LINK ""'),
    sub(r'#define PATREON_LINK\s+"[^"]*"', '#define PATREON_LINK ""'),
    replace_once('"CheatMenuSA"', '"%s"' % FOLDER_NAME),
])

edit("src/cheatmenu.cpp", "cheatmenu.cpp: log sin autor, idioma por defecto espanol", [
    sub(r'Log::Print<eLogLevel::None>\(\s*"Starting " MENU_TITLE.*?GITHUB_LINK\);',
        'Log::Print<eLogLevel::None>("Starting " MENU_TITLE " (" __DATE__ ")");', re.S),
    replace_once("Failed to find CheatMenu directory!", "Failed to find menu directory!"),
    replace_once('"English"', '"%s"' % LANGUAGE),
])

for rel in ("src/utils/locale.cpp", "src/utils/locale.h"):
    edit(rel, rel + ": espanol por defecto", [replace_once('"English"', '"%s"' % LANGUAGE)])

WELCOME = '''#include "pch.h"
#include "welcome.h"
#include "utils/widget.h"

WelcomePage& welcomePage = WelcomePage::Get();

void WelcomePage::Draw()
{
    ImGui::NewLine();
    Widget::TextCentered(TEXT("Menu.WelcomeMSG"));
}
'''


def welcome_step(text):
    return WELCOME if "WelcomePage::Draw" in text else None


edit("src/pages/welcome.cpp", "welcome.cpp: sin autor ni enlaces", [welcome_step])


def empty_draw(text):
    m = re.search(r'void\s+\w+::Draw\s*\(\s*\)\s*\{', text)
    if not m:
        return None
    ob = m.end() - 1
    cb = match_brace(text, ob)
    if cb < 0:
        return None
    return text[:ob] + "{\n}" + text[cb + 1:]


edit("src/pages/anniversary.cpp", "anniversary.cpp: pagina vaciada (tenia Discord y Patreon)",
     [empty_draw], required=False)

# ---------- 3. Textos en espanol ----------

kv = re.compile(r'^(\s*[A-Za-z0-9_.\-]+\s*=\s*")(.*)("\s*(#.*)?)$')
name_rx = re.compile(r'cheat[\s\-]?menu', re.I)


def rename_toml(text):
    out = []
    for line in text.split("\n"):
        m = kv.match(line)
        if m:
            line = m.group(1) + name_rx.sub(MENU_NAME, m.group(2)) + m.group(3)
        out.append(line)
    return "\n".join(out)


for rel in ("resource/common/locale/Spanish.toml", "resource/CheatMenuSA/locale/Spanish.toml"):
    edit(rel, rel + ": nombre nuevo en los textos", [lambda t: rename_toml(t)], required=False)

# ---------- avisos ----------

print()
print("Revisa estos restos (no son errores, solo para que sepas):")
for dirpath, _, names in os.walk(path("src")):
    for n in names:
        if not n.endswith((".cpp", ".h")):
            continue
        full = os.path.join(dirpath, n)
        with open(full, "r", encoding="utf-8", errors="ignore") as f:
            for i, line in enumerate(f, 1):
                if '"English"' in line or "Grinch" in line:
                    print("  %s:%d: %s" % (os.path.relpath(full, root).replace("\\", "/"), i, line.strip()[:110]))

if failures:
    print("\nFallaron %d cambios:" % len(failures))
    for f in failures:
        print("  - " + f)
    sys.exit(1)
print("\nListo: menu '%s', carpeta '%s', idioma %s." % (MENU_NAME, FOLDER_NAME, LANGUAGE))
