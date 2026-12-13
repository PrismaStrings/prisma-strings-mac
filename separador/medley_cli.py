"""Medley (pot-pourri): junta trechos de varias musicas ja separadas numa sessao nova do Prisma.

Uso:  python medley_cli.py pedido.json

pedido.json:
  {"nome": "Medley Michael Jackson", "compassos": true, "igualar": true,
   "trechos": [{"prisma": "C:/.../Musica - separada.prisma", "inicio": 31.2, "fim": 62.8}, ...]}

Cada trecho:
  - corta nas batidas da propria musica (batidas.json do Separador); com "compassos", o trecho tem
    um numero inteiro de compassos de 4 tempos, entao a emenda cai no tempo certo;
  - mantem o andamento original (nada de esticar/encolher); o metronomo segue as batidas de cada parte;
  - cada instrumento (bateria, baixo...) e emendado separado: a sessao nova continua com liga/desliga.

Saida (linhas para o Prisma): MSG <texto> | PROG <0-100> | FIM <arquivo .prisma> | ERRO <texto>
"""
import json, os, sys, traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.stdout.reconfigure(encoding="utf-8", line_buffering=True)

import numpy as np
import soundfile as sf

SR = 44100
PRE = 0.010      # corta 10 ms antes da batida: o ataque da nota nao e cortado pela emenda
FADE = 0.008     # emenda suave (sem estalo)
ORDEM = ["Bateria", "Baixo", "Guitarra", "Voz", "Piano-Teclado", "Outros"]


def diz(tipo, v=""):
    sys.stdout.write(f"{tipo} {str(v).replace(chr(10), ' | ')}\n")
    sys.stdout.flush()


def base_saida():
    import separador_core as core
    return core.BASE_OUT


def ler_batidas(pasta):
    for d in (pasta, os.path.dirname(pasta)):
        p = os.path.join(d, "batidas.json")
        if os.path.exists(p):
            j = json.load(open(p, encoding="utf-8-sig"))
            if j.get("beats"):
                return np.asarray(j["beats"], dtype=float), bool(j.get("confiavel", True))
    return np.zeros(0), False


def encaixar(beats, ok, ini, fim, compassos):
    """Devolve (inicio, fim, batidas dentro do trecho) ja encaixados nas batidas."""
    if not ok or len(beats) < 4:
        return ini, fim, []
    i = int(np.argmin(np.abs(beats - ini)))
    j = int(np.argmin(np.abs(beats - fim)))
    if j <= i:
        j = min(len(beats) - 1, i + 4)
    if compassos and j - i >= 4:
        n = int(round((j - i) / 4.0)) * 4
        while i + n > len(beats) - 1 and n > 4:
            n -= 4
        if i + n <= len(beats) - 1:
            j = i + n
    a, b = float(beats[i]) - PRE, float(beats[j]) - PRE
    return max(0.0, a), b, [float(x) for x in beats[i:j]]


def ler_trecho(arq, a, n):
    """n amostras estereo a partir de a segundos, em SR (preenche com silencio se faltar)."""
    info = sf.info(arq)
    sr = info.samplerate
    i0 = int(round(a * sr))
    need = int(np.ceil(n * sr / SR)) + 8
    x, _ = sf.read(arq, start=max(0, i0), frames=need, dtype="float32", always_2d=True)
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    x = x[:, :2]
    if sr != SR:
        import librosa
        x = librosa.resample(x.T, orig_sr=sr, target_sr=SR).T.astype("float32")
    out = np.zeros((n, 2), dtype="float32")
    m = min(n, len(x))
    out[:m] = x[:m]
    return out


def main(pedido):
    req = json.load(open(pedido, encoding="utf-8-sig"))
    nome = (req.get("nome") or "Medley").strip()
    trechos = req["trechos"]
    if len(trechos) < 1:
        raise ValueError("A lista do medley esta vazia.")

    # 1) le cada musica: faixas por nome, corte encaixado nas batidas
    partes = []
    nomes = []
    for k, t in enumerate(trechos):
        prisma = t["prisma"]
        pasta = os.path.dirname(prisma)
        sess = json.load(open(prisma, encoding="utf-8-sig"))
        faixas = {}
        mudo = {}
        for f in sess["faixas"]:
            faixas[f["nome"]] = os.path.join(pasta, f["arquivo"].replace("\\", "/"))
            mudo[f["nome"]] = bool(f.get("mudo", False))
            if f["nome"] not in nomes:
                nomes.append(f["nome"])
        beats, ok = ler_batidas(pasta)
        a, b, bt = encaixar(beats, ok, float(t["inicio"]), float(t["fim"]), req.get("compassos", True))
        partes.append({"faixas": faixas, "mudo": mudo, "a": a, "b": b, "beats": bt, "ok": ok,
                       "n": int(round((b - a) * SR)), "titulo": sess.get("nome", os.path.basename(pasta))})
        diz("MSG", f"Trecho {k + 1}: {partes[-1]['titulo']}  ({a:.1f}s a {b:.1f}s"
                   + (f", {len(bt)} tempos)" if bt else ", sem batidas: corte exato)"))
    nomes.sort(key=lambda s: ORDEM.index(s) if s in ORDEM else 99)

    # 2) volume de cada parte (para igualar musicas gravadas mais altas/baixas)
    ganho = [1.0] * len(partes)
    if req.get("igualar", True) and len(partes) > 1:
        diz("MSG", "Igualando o volume das musicas...")
        rms = []
        for p in partes:
            mix = np.zeros((p["n"], 2), dtype="float32")
            for arq in p["faixas"].values():
                mix += ler_trecho(arq, p["a"], p["n"])
            rms.append(float(np.sqrt(np.mean(mix ** 2)) + 1e-9))
        alvo = float(np.median(rms))
        ganho = [float(np.clip(alvo / r, 0.5, 2.0)) for r in rms]   # no maximo 6 dB para cima ou para baixo

    # 3) emenda instrumento por instrumento
    destino = os.path.join(base_saida(), "Medley - " + "".join(c for c in nome if c not in '<>:"/\\|?*').strip())
    dsep = os.path.join(destino, "faixas separadas")
    os.makedirs(dsep, exist_ok=True)
    nf = int(FADE * SR)
    rampa = np.linspace(0, 1, nf, dtype="float32")[:, None]
    saida = []
    for ti, inst in enumerate(nomes):
        diz("MSG", f"Montando: {inst} ({ti + 1}/{len(nomes)})...")
        pedacos = []
        for p, g in zip(partes, ganho):
            x = ler_trecho(p["faixas"][inst], p["a"], p["n"]) if inst in p["faixas"] else np.zeros((p["n"], 2), "float32")
            x *= g
            if len(x) > 2 * nf:
                x[:nf] *= rampa
                x[-nf:] *= rampa[::-1]
            pedacos.append(x)
        y = np.concatenate(pedacos)
        pk = float(np.abs(y).max())
        if pk > 0.99:
            y *= 0.99 / pk
        arq = os.path.join(dsep, f"{ti + 1:02d} {inst}.wav")
        sf.write(arq, y, SR, subtype="PCM_24")
        mud = partes[0]["mudo"].get(inst, False)
        saida.append({"nome": inst, "arquivo": os.path.relpath(arq, destino), "mudo": mud})
        diz("PROG", int(100 * (ti + 1) / len(nomes)))

    # 4) batidas do medley: as de cada parte, deslocadas para onde a parte comeca
    beats, t0, bpms = [], 0.0, []
    for p in partes:
        beats += [round(t0 + (b - p["a"]), 4) for b in p["beats"]]
        if len(p["beats"]) > 1:
            bpms.append(60.0 / float(np.median(np.diff(p["beats"]))))
        t0 += p["n"] / SR
    confiavel = bool(beats) and all(p["ok"] for p in partes)
    json.dump({"bpm": round(bpms[0], 2) if bpms else 120.0, "beats": beats, "encaixe": 3.0, "confiavel": confiavel},
              open(os.path.join(destino, "batidas.json"), "w", encoding="utf-8-sig"))

    # 5) sessao do Prisma
    marcas, t0 = [], 0.0
    for p in partes:
        marcas.append({"titulo": p["titulo"], "inicio": round(t0, 3)})
        t0 += p["n"] / SR
    sessao = os.path.join(destino, f"Medley - {nome} - separada.prisma")
    json.dump({"versao": 1, "nome": "Medley - " + nome, "faixas": saida, "medley": marcas},
              open(sessao, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    dur = t0
    diz("MSG", f"Pronto! {len(partes)} trechos, {int(dur // 60)}:{int(dur % 60):02d} de musica.")
    diz("FIM", sessao)


if __name__ == "__main__":
    try:
        main(sys.argv[1])
    except Exception as e:
        diz("ERRO", f"{e}  ||  {traceback.format_exc()[-500:]}")
        sys.exit(1)
