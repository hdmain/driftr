"""gpu.py LOG [min_ms]  prints the render passes of the last ProfileGPU dump: total ms, draws, triangles, name"""
import re, sys
t = open(sys.argv[1], encoding="utf-8", errors="replace").read(); m = float(sys.argv[2]) if len(sys.argv) > 2 else .08
i = t.rfind("Graphics pipeline 0"); g = t[i:]; print(re.search(r"Frame Time\s*: (\S+)", g).group(1))
for l in g.splitlines():
    p = l.split("┃")
    if len(p) < 4 or " ms" not in p[2]: continue
    q = re.split("[│┊]", p[2]); ms = float(q[-1].replace("ms", ""))
    if ms >= m: print(f"{ms:7.2f} {q[0].strip():>5} {q[2].strip():>9} {p[3].rstrip()[:110]}")
