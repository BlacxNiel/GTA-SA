#!/usr/bin/env python3
"""Genera los recursos que se embeben dentro del .asi."""
import hashlib
import os
import sys

root = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else ".")
res_dir = os.path.join(root, "resource")
out_dir = os.path.join(root, "src", "embedded")
premake = os.path.join(root, "tools", "premake5.lua")

KEEP_LOCALE = "Spanish"  # unico idioma que se embebe

# Carpetas que van dentro del .asi (la segunda pisa a la primera si se repite un nombre)
SOURCES = [os.path.join(res_dir, "common"), os.path.join(res_dir, "CheatMenuSA")]


def skip(rel):
    low = rel.lower()
    name = os.path.basename(low)
    if name.startswith("discord"):  # discord-rpc.dll
        return True
    if low.startswith("locale/") and low.endswith(".toml"):
        return os.path.splitext(os.path.basename(rel))[0] != KEEP_LOCALE
    return False


files = {}
for base in SOURCES:
    for dirpath, _, names in os.walk(base):
        for name in names:
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, base).replace("\\", "/")
            if skip(rel):
                continue
            files[rel] = full

if not files:
    sys.exit("No encontre archivos en resource/common ni resource/CheatMenuSA")

rels = sorted(files)

# Huella del contenido: si cambia, el .asi vuelve a desempaquetar todo
sha = hashlib.sha1()
total = 0
for rel in rels:
    sha.update(rel.encode("utf-8"))
    with open(files[rel], "rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            sha.update(chunk)
            total += len(chunk)
stamp = sha.hexdigest()

os.makedirs(out_dir, exist_ok=True)

with open(os.path.join(out_dir, "embedded.rc"), "w", newline="\n") as rc:
    for i, rel in enumerate(rels):
        path = files[rel].replace("\\", "/")
        rc.write('%d RCDATA "%s"\n' % (101 + i, path))

with open(os.path.join(out_dir, "embedded_table.h"), "w", newline="\n") as h:
    h.write("#pragma once\n")
    h.write('#define EMBEDDED_STAMP "%s"\n' % stamp)
    h.write("struct EmbeddedEntry { int id; const char* path; };\n")
    h.write("static const EmbeddedEntry kEmbeddedEntries[] = {\n")
    for i, rel in enumerate(rels):
        h.write('    { %d, "%s" },\n' % (101 + i, rel))
    h.write("};\n")

# Agrega el .rc al proyecto SA en premake5.lua (solo la primera vez)
with open(premake, "r", encoding="utf-8", newline="") as f:
    lua = f.read()
if "embedded/*.rc" not in lua:
    marker = 'pchheader "pch.h"'
    if marker not in lua:
        sys.exit("No encontre pchheader en premake5.lua")
    lua = lua.replace(
        marker,
        'if upperID == "SA" then files { "../src/embedded/*.rc" } end\n        ' + marker,
        1,
    )
    with open(premake, "w", encoding="utf-8", newline="") as f:
        f.write(lua)

print("Embebidos %d archivos (%.1f MB)" % (len(rels), total / 1048576.0))
for rel in rels:
    if rel.startswith("locale/"):
        print("  idioma: " + rel)
