# Confere um arquivo de traducao: todas as chaves, nenhuma a mais, placeholders e espacos iguais.
# uso: python _confere.py en
import re, sys, pathlib
here = pathlib.Path(__file__).parent
code = sys.argv[1]
keys = [l[1:-1] for l in (here / "_chaves_pt.txt").read_text(encoding="utf-8").splitlines() if l.startswith('"')]
raw = (here / f"lang_{code}.txt").read_bytes()
problems = []
if raw.startswith(b"\xef\xbb\xbf"):
    problems.append("arquivo tem BOM: salve como UTF-8 sem BOM")
text = raw.decode("utf-8-sig")
QS = r'"((?:[^"\\]|\\.)*)"'
found = {}
for n, line in enumerate(text.splitlines(), 1):
    t = line.strip()
    if not t or t.startswith("language:") or t.startswith("countries:"):
        continue
    m = re.fullmatch(QS + r'\s*=\s*' + QS, t)
    if not m:
        problems.append(f"linha {n} fora do formato: {t[:80]}")
        continue
    k, v = m.group(1), m.group(2)
    if k in found:
        problems.append(f"chave repetida: {k[:60]}")
    found[k] = v
for k in keys:
    if k not in found:
        problems.append(f"faltando: {k[:80]}")
        continue
    v = found[k]
    if not v.strip():
        problems.append(f"traducao vazia: {k[:60]}")
    for ph in ("%1", "%2", "%3"):
        if (ph in k) != (ph in v):
            problems.append(f"placeholder {ph} diferente: {k[:60]}")
    lk, lv = len(k) - len(k.lstrip(" ")), len(v) - len(v.lstrip(" "))
    rk, rv = len(k) - len(k.rstrip(" ")), len(v) - len(v.rstrip(" "))
    if lk != lv or rk != rv:
        problems.append(f"espacos nas pontas diferentes: {k[:60]!r}")
    if "\\" in v.replace('\\"', ""):
        problems.append(f"barra invertida na traducao: {k[:60]}")
for k in found:
    if k not in keys:
        problems.append(f"chave que nao existe: {k[:80]}")
print("\n".join(problems) if problems else f"OK ({len(found)} textos)")
sys.exit(1 if problems else 0)
