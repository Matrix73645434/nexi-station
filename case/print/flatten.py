#!/usr/bin/env python3
"""Плоский профиль Bambu Studio: разворачивает цепочку inherits."""
import json, sys, pathlib
root = pathlib.Path(sys.argv[1]); kind, name, out = sys.argv[2], sys.argv[3], sys.argv[4]
overrides = json.loads(sys.argv[5]) if len(sys.argv) > 5 else {}
index = {}
for f in (root / kind).glob("*.json"):
    try:
        d = json.loads(f.read_text(encoding="utf-8"))
        if "name" in d: index[d["name"]] = d
    except Exception: pass
def resolve(n):
    d = index[n]; base = resolve(d["inherits"]) if d.get("inherits") else {}
    m = dict(base)
    for inc in d.get("include", []) or []:   # шаблоны G-code лежат в отдельных файлах
        t = resolve(inc)
        for k, v in t.items():
            if k not in ("name", "instantiation", "inherits", "include", "type", "from", "setting_id"):
                m[k] = v
    m.update({k: v for k, v in d.items() if k != "include"})
    return m
p = resolve(name); p.pop("inherits", None); p.update(overrides)
p["name"] = name; p["from"] = "system"; p["type"] = kind
pathlib.Path(out).write_text(json.dumps(p, indent=2, ensure_ascii=False), encoding="utf-8")
print(f"{kind}: {name} -> {out}")
