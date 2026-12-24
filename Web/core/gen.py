"""Turns materials.txt and the UCLASS declarations into the headers the browser build needs. python gen.py <Source/Driftr> <Web>"""
import os, re, sys
src, web = sys.argv[1:3]; out = os.path.join(web, "core/shim/gen"); os.makedirs(out, exist_ok=True)
mats, cur = [], None
for l in open(os.path.join(web, "core/materials.txt"), encoding="utf8"):
    if l.startswith("#") or not l.strip(): continue
    f = l.split()
    if l[0] != " ": cur = dict(name=f[0], kind=dict(opaque=0, trans=1, sky=2)[f[1]], two="2" in f[2], noshadow="n" in f[2], v=[], s=[]); mats.append(cur)
    else: (cur["v"] if len(f) == 5 else cur["s"]).append((f[0], [float(x) for x in f[1:]]))
size = 0
for m in mats:
    at = 0; m["p"] = []
    for n, v in m["v"]: m["p"].append((n, at, v)); at += 4
    for n, v in m["s"]: m["p"].append((n, at, v)); at += 1
    m["n"] = (at + 3) // 4; size = max(size, m["n"])
def put(path, text):
    if not os.path.exists(path) or open(path, encoding="utf8").read() != text: open(path, "w", encoding="utf8", newline="\n").write(text)
fl = lambda x: repr(x) + "f"
put(os.path.join(out, "mats.h"), "#pragma once\nenum { MatFloats = %d, NumShaders = %d };\n" % (size * 4, len(mats)) + "struct MatParam { const wchar_t* name; int at, n; float def[4]; }; struct MatDef { const wchar_t* name; int kind; bool two, noshadow; int num; MatParam p[16]; };\nenum ShaderId { " + ", ".join("SH_" + m["name"] for m in mats) + " };\nextern const MatDef GMatDefs[NumShaders];\n")
put(os.path.join(out, "mats.inl"), "const MatDef GMatDefs[NumShaders] = {\n" + "".join('\t{ L"%s", %d, %s, %s, %d, { %s } },\n' % (m["name"], m["kind"], str(m["two"]).lower(), str(m["noshadow"]).lower(), len(m["p"]), ", ".join('{ L"%s", %d, %d, { %s } }' % (n, a, len(v), ", ".join(map(fl, v))) for n, a, v in m["p"])) for m in mats) + "};\n")
sw = lambda a, n: ("P[%d]" % (a // 4)) if n == 4 else "P[%d].%s" % (a // 4, "xyzw"[a % 4])
put(os.path.join(web, "src/mats.js"), "// Made by core/gen.py from core/materials.txt\nexport const matVec4s = %d;\nexport const mats = [\n" % size + "".join('  { name: "%s", kind: %d, two: %s, n: %d, defs: `%s` },\n' % (m["name"], m["kind"], str(m["two"]).lower(), m["n"], "".join("#define m%s %s\\n" % (n, sw(a, len(v))) for n, a, v in m["p"])) for m in mats) + "];\n")
known = set()
for d, _, fs in os.walk(src):
    for f in fs:
        if not f.endswith(".h"): continue
        lines = open(os.path.join(d, f), encoding="utf-8-sig").read().split("\n"); o = ["#undef CURRENT_FILE_ID", "#define CURRENT_FILE_ID F_" + f[:-2]]; cls = None; hit = False
        for i, l in enumerate(lines, 1):
            if "USTRUCT" in l: cls = None
            m = re.search(r"class (\w+) : public (\w+)", l)
            if m: cls = m.groups()
            if "GENERATED_BODY()" in l:
                hit = True; b = "SHIM_BODY(%s, %s)" % cls if cls else ""; o.append("#define F_%s_%d_BODY %s" % (f[:-2], i, b))
        if hit: put(os.path.join(out, f[:-2] + ".generated.h"), "\n".join(o) + "\n")
heads = set()
for d, _, fs in os.walk(src):
    for f in fs:
        if f.endswith((".h", ".cpp")): heads |= set(re.findall(r'#include "([^"]+)"', open(os.path.join(d, f), encoding="utf-8-sig").read()))
stub = os.path.join(web, "core/shim/stub")
for h in heads:
    if h.endswith(".generated.h") or os.path.exists(os.path.join(src, h)) or h.startswith("Windows/"): continue
    p = os.path.join(stub, h); os.makedirs(os.path.dirname(p), exist_ok=True); put(p, '#pragma once\n#include "ue.h"\n')
keys = re.findall(r"X\((\w+)\)", re.search(r"#define SHIM_KEYS\(X\) (.*)", open(os.path.join(web, "core/shim/ue_scene.h"), encoding="utf8").read()).group(1))
put(os.path.join(web, "src/keys.js"), "// Made by core/gen.py from SHIM_KEYS\nexport const K = { " + ", ".join("%s: %d" % (n, i + 1) for i, n in enumerate(keys)) + " };\n")
