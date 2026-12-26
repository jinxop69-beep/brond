#!/usr/bin/env python3
"""Comprueba que cada nativa que llama Vice Audio existe en la tabla verificada de VISE.

Uso: tools/check_natives.py <VISE>/profiles/natives.1.0.2.1.json
Compara espacio, nombre y hash. La tabla no incluye los argumentos: esos los comprueba va_adapter_tests.
"""
import json, pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent
header = (root / "third_party/vise-sdk/vise_natives.hpp").read_text(encoding="utf-8")
known, space = {}, None
for line in header.splitlines():
    if m := re.match(r"\s*(?:inline\s+)?namespace\s+(?:[\w:]+::)?(\w+)\s*\{", line): space = m[1]
    if m := re.search(r"uint64_t\s+(\w+)\s*=\s*0x([0-9A-Fa-f]+)", line): known[f"{space}::{m[1]}"] = int(m[2], 16)
table = {n["name"]: int(n["hash"], 16) for n in json.load(open(sys.argv[1], encoding="utf-8"))["natives"]}
used = sorted(set(re.findall(r"\bn::(\w+::\w+)", (root / "src/plugin/vise_adapter.cpp").read_text(encoding="utf-8"))))
bad = [n for n in used if n not in known or table.get(n) != known[n]]
for n in used: print("FALLO" if n in bad else "ok   ", n)
print(f"{len(used)} nativas, {len(bad)} fallos")
sys.exit(bool(bad) or not used)
