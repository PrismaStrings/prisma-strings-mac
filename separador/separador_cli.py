"""Separador de Musicas sem janela: o Prisma Strings chama este script e mostra o progresso na tela dele.

Uso:
  python separador_cli.py baixar <link>
  python separador_cli.py so_baixar <link>      (so a musica, em MP3, sem separar)
  python separador_cli.py mp3 <origem.wav> <destino.mp3>   (Exportar do Prisma em MP3)
  python separador_cli.py ja_separada <arquivo>
  python separador_cli.py separar <arquivo> <acao> <semitons> <metronomo 0|1> <contagem> <prisma|reaper>
     acao: tudo | bass | drums | guitar | vocals

Cada linha que sai e um aviso para o Prisma:
  MSG <texto>   PROG <0-100>   BAIXADO <caminho>   FIM <caminho>   ERRO <texto>
"""
import os, re, sys, traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.stdout.reconfigure(encoding="utf-8", line_buffering=True)
_out = sys.stdout


def diz(tipo, v=""):
    _out.write(f"{tipo} {str(v).replace(chr(10), ' | ')}\n")
    _out.flush()


class Progresso:
    """A barra do Demucs (tqdm) escreve 'NN%|' no stderr: vira PROG."""
    def write(self, s):
        m = re.findall(r"(\d+)%\|", s)
        if m:
            diz("PROG", int(m[-1]))
    def flush(self):
        pass


sys.stderr = Progresso()
import separador_core as core   # noqa: E402  (depois de trocar o stderr)


def main(a):
    log = lambda t: diz("MSG", t)
    if a[0] == "baixar":
        diz("BAIXADO", core.baixar_youtube(a[1], log, lambda v: diz("PROG", v)))
        return
    if a[0] == "mp3":
        core.wav_para_mp3(a[1], a[2])
        diz("FIM", a[2])
        return
    if a[0] == "so_baixar":
        mp3 = core.para_mp3(core.baixar_youtube(a[1], log, lambda v: diz("PROG", v)), log)
        diz("BAIXADO", mp3)
        return
    if a[0] == "ja_separada":
        diz("FIM", "1" if core.ja_separada(a[1]) else "0")
        return
    arq, acao, st, metronomo, contagem, destino = a[1], a[2], int(a[3]), a[4] == "1", int(a[5]), a[6]
    no_prisma = destino == "prisma"
    if no_prisma:
        contagem, metronomo = 0, False   # no Prisma, metronomo e contagem ficam no proprio Prisma
    files = core.separar(arq, log)
    diz("PROG", 100)
    bpm, beats, confiavel = core.batidas(arq, files, log)
    if not confiavel:
        metronomo = False
    files = core.mudar_tom(arq, files, st, log)
    info = core.sf.info(files["bass"])
    clique, desloc = core.faixa_clique(arq, beats, info.duration, info.samplerate, metronomo, contagem)
    extra = f"  |  BPM: {bpm:.2f}".replace(".", ",") if confiavel else "  |  Andamento nao identificado: sem metronomo"
    if acao == "tudo" and no_prisma:
        r = core.sessao_prisma(arq, files, st)
        log("Pronto! Abrindo aqui no Prisma..." + extra)
    elif acao == "tudo":
        r = core.projeto_reaper(arq, files, clique, desloc, bpm, st)
        log("Pronto! Projeto do Reaper criado." + extra)
    else:
        r = core.mixar_sem(arq, files, [acao], clique, desloc, st)
        log("Pronto! " + os.path.basename(r) + extra)
    diz("FIM", r)


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Exception as e:
        diz("ERRO", f"{e}  ||  {traceback.format_exc()[-500:]}")
        sys.exit(1)
