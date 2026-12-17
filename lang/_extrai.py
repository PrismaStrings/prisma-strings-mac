# Junta todos os textos traduziveis do Prisma em lang/_chaves_pt.txt (um por linha, entre aspas, formato do JUCE)
import re, pathlib
src = pathlib.Path(__file__).resolve().parent.parent / "src"
keys = []

def add(k):
    if k and k not in keys and re.search(r"[A-Za-z\u00c0-\u00fa]", k):
        keys.append(k)

LIT = r'"((?:[^"\\\n]|\\.)*)"'
for f in sorted(src.glob("*.*")):
    s = f.read_text(encoding="utf-8")
    for m in re.finditer(r'\b(?:TRANS|tr) \(' + LIT, s):
        add(m.group(1))
    for m in re.finditer(r'\btr \([^"\n]*\? ' + LIT + ' : ' + LIT, s):
        add(m.group(1)); add(m.group(2))

extras = ["%1 menor", "%1 maior", "Pentat\u00f4nica de %1 menor", "Pentat\u00f4nica de %1 maior", "marca %1", "casa %1",
          "Bateria", "Baixo", "Guitarra", "Voz", "Piano-Teclado", "Outros", "baixo", "guitarra", "outros", "bateria", "voz"]
fb = (src / "FretboardView.h").read_text(encoding="utf-8")
for m in re.finditer(r'\{ "([^"]+)", "([^"]+)", "([^"]+)", "[^"]+", "[^"]+", "[^"]*", \{', fb):
    extras += [m.group(1), m.group(2), m.group(3)]
mc = (src / "MainComponent.cpp").read_text(encoding="utf-8")
for m in re.finditer(r'\{ "([^"]+)", "https://', mc):
    extras.append(m.group(1))
i = mc.index("const juce::String tips[]")
for m in re.finditer(r'^\s+"([^"]+)",?(?: \};)?$', mc[i:i + 900], re.M):
    extras.append(m.group(1))
# mensagens do Separador (Python)
extras += ["Convertendo o formato do arquivo...", "Buscando o video...", "Baixando: %1", "Baixado (%1, %2 kbps)", "Baixado.",
           "Essa musica ja foi separada antes, reaproveitando.", "Lendo a musica...", "Carregando a IA (so na primeira vez)...",
           "Separando %1 min de audio... (cerca de 1 minuto)", "Faixas separadas e salvas.", "Detectando o andamento (BPM)...",
           "Mudando o tom (%1): %2 (%3)...", "Pronto! Abrindo aqui no Prisma...%1", "Pronto! Projeto do Reaper criado.%1", "Pronto! %1",
           "  |  Andamento nao identificado: sem metronomo", "A lista do medley esta vazia.", "Trecho %1: %2  (%3",
           "Igualando o volume das musicas...", "Montando: %1 (%2)...", "Pronto! %1 trechos, %2 de musica.",
           "O YouTube recusou, tentando de outro jeito (%1)...",
           "Original", "-\u00bd tom", "-1 tom", "-1\u00bd tom", "-2 tons", "+\u00bd tom", "+1 tom"]
for e in extras:
    add(e.replace('"', '\\"'))

out = pathlib.Path(__file__).resolve().parent / "_chaves_pt.txt"
out.parent.mkdir(exist_ok=True)
out.write_text("\n".join('"' + k + '"' for k in keys) + "\n", encoding="utf-8")
print(len(keys), "chaves")
bad = [k for k in keys if "\\n" in k or "\\\\" in k]
print("com \\n ou barra:", bad)
