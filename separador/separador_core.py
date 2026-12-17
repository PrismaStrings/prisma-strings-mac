"""Motor do Separador de Musicas (Demucs htdemucs_6s, roda no processador)."""
import os, subprocess, tempfile, uuid
# Instalado junto com o Prisma: a IA (modelo do Demucs) ja vem na pasta "ia" ao lado deste arquivo (funciona sem internet)
_IA_LOCAL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ia")
if os.path.isdir(_IA_LOCAL):
    os.environ.setdefault("HF_HOME", _IA_LOCAL)
    os.environ.setdefault("TORCH_HOME", os.path.join(_IA_LOCAL, "torch"))
    os.environ.setdefault("HF_HUB_OFFLINE", "1")
    os.environ.setdefault("HF_HUB_DISABLE_TELEMETRY", "1")
import numpy as np
import soundfile as sf

def _area_de_trabalho():
    try:
        import ctypes
        buf = ctypes.create_unicode_buffer(260)
        ctypes.windll.shell32.SHGetFolderPathW(None, 0x0010, None, 0, buf)  # Area de Trabalho (inclui OneDrive)
        if buf.value:
            return buf.value
    except Exception:
        pass
    return os.path.join(os.path.expanduser("~"), "Desktop")


# Onde salvar: se existir "pasta_saida.txt" ao lado do programa, usa o caminho escrito nele;
# senao, "Musicas Separadas" na Area de Trabalho.
_cfg = os.path.join(os.path.dirname(os.path.abspath(__file__)), "pasta_saida.txt")
if os.path.exists(_cfg) and open(_cfg, encoding="utf-8").read().strip():
    BASE_OUT = open(_cfg, encoding="utf-8").read().strip()
else:
    BASE_OUT = os.path.join(_area_de_trabalho(), "Musicas Separadas")
PT = {"drums": "Bateria", "bass": "Baixo", "guitar": "Guitarra", "vocals": "Voz",
      "piano": "Piano-Teclado", "other": "Outros"}
ORDEM = ["drums", "bass", "guitar", "vocals", "piano", "other"]
_model = None


def nome_curto(src):
    n = os.path.splitext(os.path.basename(src))[0]
    n = n.split(" [")[0].split(" (")[0].strip()
    return "".join(c for c in n if c not in '<>:"/\\|?*').strip() or "musica"


def pasta(src):
    return os.path.join(BASE_OUT, nome_curto(src))


def arquivos_stems(src):
    d = os.path.join(pasta(src), "faixas separadas")
    return {s: os.path.join(d, f"{ORDEM.index(s)+1:02d} {PT[s]}.wav") for s in ORDEM}


def ja_separada(src):
    return all(os.path.exists(p) for p in arquivos_stems(src).values())


def ler_audio(src, log):
    try:
        return sf.read(src, always_2d=True, dtype="float32")
    except Exception:
        import imageio_ffmpeg
        log("Convertendo o formato do arquivo...")
        tmp = os.path.join(tempfile.gettempdir(), f"sep_{uuid.uuid4().hex}.wav")
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(), "-y", "-i", src, "-ac", "2", "-ar", "44100", tmp],
                       capture_output=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0), check=True)
        try:
            return sf.read(tmp, always_2d=True, dtype="float32")
        finally:
            os.remove(tmp)


PASTA_YT = os.path.join(os.path.expanduser("~"), "Downloads", "Musicas do YouTube")


def baixar_youtube(url, log, prog):
    """Baixa o melhor audio do link (sem reconverter). Retorna o caminho do arquivo."""
    import yt_dlp, imageio_ffmpeg
    os.makedirs(PASTA_YT, exist_ok=True)

    def gancho(d):
        if d.get("status") == "downloading":
            tot = d.get("total_bytes") or d.get("total_bytes_estimate")
            if tot:
                prog(int(100 * d.get("downloaded_bytes", 0) / tot))

    opts = {
        "format": "bestaudio/best",
        "outtmpl": os.path.join(PASTA_YT, "%(title)s.%(ext)s"),
        "noplaylist": True,
        "restrictfilenames": False,
        "windowsfilenames": True,
        "quiet": True, "no_warnings": True, "noprogress": True,
        "progress_hooks": [gancho],
        "ffmpeg_location": imageio_ffmpeg.get_ffmpeg_exe(),
    }
    log("Buscando o video...")
    # O YouTube as vezes recusa (HTTP 403) um caminho de download. Entao tenta de novo, sozinho,
    # limpando o cache e pedindo o audio como outros "aparelhos" (clientes do YouTube).
    tentativas = [None, ["tv_embedded"], ["android_vr"], None]
    primeiro_erro = None
    for n, clientes in enumerate(tentativas):
        o = dict(opts)
        if clientes:
            o["extractor_args"] = {"youtube": {"player_client": clientes}}
        try:
            with yt_dlp.YoutubeDL(o) as y:
                if n:
                    y.cache.remove()
                info = y.extract_info(url, download=False)
                log(f"Baixando: {info.get('title', '')}")
                info = y.extract_info(url, download=True)
                p = y.prepare_filename(info)
            break
        except yt_dlp.utils.DownloadError as e:
            texto = str(e)
            recusou = "403" in texto or "Forbidden" in texto or "fragment" in texto.lower()
            if n == 0 and not recusou:
                raise                      # link errado, video privado... nao adianta tentar de novo
            primeiro_erro = primeiro_erro or e
            if n == len(tentativas) - 1:
                raise primeiro_erro
            log(f"O YouTube recusou, tentando de outro jeito ({n + 1}/{len(tentativas) - 1})...")
    abr = info.get("abr")
    log(f"Baixado ({info.get('acodec', '?')}, {abr:.0f} kbps)" if abr else "Baixado.")
    return p


def para_mp3(src, log):
    """Converte o audio baixado em MP3 (abre em qualquer lugar) e apaga o original. Retorna o caminho do MP3."""
    destino = os.path.splitext(src)[0] + ".mp3"
    if os.path.abspath(destino) == os.path.abspath(src):
        return src
    log("Convertendo para MP3...")
    subprocess.run([_ffmpeg(), "-y", "-i", src, "-vn", "-c:a", "libmp3lame", "-q:a", "0", destino],
                   capture_output=True, check=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    try:
        os.remove(src)
    except OSError:
        pass
    return destino


def wav_para_mp3(src, destino):
    """Exportar do Prisma em MP3: converte o WAV exportado (mesma qualidade do So baixar). Nao apaga o WAV."""
    subprocess.run([_ffmpeg(), "-y", "-i", src, "-vn", "-c:a", "libmp3lame", "-q:a", "0", destino],
                   capture_output=True, check=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    return destino


def separar(src, log):
    """Separa em 6 faixas (ou reaproveita se ja foi separada). Retorna {stem: caminho}."""
    files = arquivos_stems(src)
    if ja_separada(src):
        log("Essa musica ja foi separada antes, reaproveitando.")
        return files
    global _model
    import torch
    from demucs.pretrained import get_model
    from demucs.apply import apply_model
    log("Lendo a musica...")
    wav, sr = ler_audio(src, log)
    if _model is None:
        log("Carregando a IA (so na primeira vez)...")
        _model = get_model("htdemucs_6s"); _model.eval()
    x = torch.from_numpy(wav.T.copy())
    if x.shape[0] == 1:
        x = x.repeat(2, 1)
    if sr != _model.samplerate:
        import torchaudio.functional as AF
        x = AF.resample(x, sr, _model.samplerate); sr = _model.samplerate
    ref = x.mean(0); mean, std = ref.mean(), ref.std()
    torch.set_num_threads(os.cpu_count() or 4)
    log(f"Separando {x.shape[1]/sr/60:.1f} min de audio... (cerca de 1 minuto)")
    with torch.no_grad():
        out = apply_model(_model, ((x - mean) / std)[None], device="cpu", shifts=1,
                          split=True, overlap=0.25, progress=True)[0]
    out = out * std + mean
    os.makedirs(os.path.dirname(files["bass"]), exist_ok=True)
    for i, s in enumerate(_model.sources):
        sf.write(files[s], out[i].T.numpy(), sr, subtype="PCM_24")
    log("Faixas separadas e salvas.")
    return files


def _ffmpeg():
    import imageio_ffmpeg
    return imageio_ffmpeg.get_ffmpeg_exe()


# ---------- andamento (BPM) e batidas ----------
def batidas(src, files, log):
    """Detecta as batidas na faixa da bateria. Retorna (bpm, lista de tempos em segundos)."""
    import json
    cache = os.path.join(pasta(src), "batidas.json")
    if os.path.exists(cache):
        d = json.load(open(cache, encoding="utf-8"))
        if "confiavel" in d:
            return d["bpm"], np.array(d["beats"]), d["confiavel"]
    import librosa
    log("Detectando o andamento (BPM)...")
    y = sum(librosa.load(files[s], sr=22050, mono=True)[0] for s in ORDEM)   # musica inteira
    sr = 22050
    oenv = librosa.onset.onset_strength(y=y, sr=sr)
    _, frames = librosa.beat.beat_track(onset_envelope=oenv, sr=sr)
    beats = librosa.frames_to_time(frames, sr=sr)
    bpm = float(60.0 / np.median(np.diff(beats))) if len(beats) > 1 else 120.0
    # BPM preciso (casas decimais): reta que melhor passa por todas as batidas, se nao houver batidas puladas
    if len(beats) > 4:
        dif = np.diff(beats); med = np.median(dif)
        if np.mean(np.abs(dif / med - 1) < 0.25) >= 0.9:
            per = float(np.polyfit(np.arange(len(beats)), beats, 1)[0])
            if 0.2 < per < 2.0:
                bpm = 60.0 / per
    # "encaixe": os cliques caem nos ataques da musica? Calibrado: musicas reais 3,0-3,3;
    # musicas fora de tempo (aceleram/freiam) 2,1-2,4. Abaixo de 2,7 = sem tempo fixo.
    encaixe = float(oenv[frames].mean() / oenv.mean()) if len(frames) else 0.0
    confiavel = bool(len(beats) > 8 and encaixe >= 2.7)
    json.dump({"bpm": round(bpm, 2), "beats": [round(float(b), 4) for b in beats],
               "encaixe": round(encaixe, 2), "confiavel": confiavel}, open(cache, "w", encoding="utf-8"))
    return round(bpm, 2), np.asarray(beats, dtype=float), confiavel


def _bip(sr, freq, amp, dur=0.035):
    t = np.arange(int(sr * dur)) / sr
    return (amp * np.sin(2 * np.pi * freq * t) * np.exp(-t / (dur / 5))).astype("float32")


def faixa_clique(src, beats, dur, sr, metronomo=True, contagem=0):
    """Cria o WAV do clique. 'contagem' = bips antes da musica (som mais agudo).
    Retorna (caminho ou None, deslocamento em segundos que a musica precisa andar pra frente)."""
    if not metronomo and not contagem:
        return None, 0.0
    T = float(np.median(np.diff(beats[:9]))) if len(beats) > 2 else 0.5
    inicio = float(beats[0]) if len(beats) else 0.0
    pre = [inicio - k * T for k in range(contagem, 0, -1)]
    desloc = max(0.0, 0.15 - min(pre)) if pre else 0.0
    n = int((dur + desloc + 1) * sr)
    buf = np.zeros(n, dtype="float32")
    bip_n, bip_c = _bip(sr, 1500, 0.5), _bip(sr, 2500, 0.6)

    def poe(tempo, b):
        i = int(round((tempo + desloc) * sr))
        if 0 <= i < n:
            m = min(len(b), n - i)
            buf[i:i + m] += b[:m]

    for p in pre:
        poe(p, bip_c)
    if metronomo:
        for b in beats:
            poe(float(b), bip_n)
    nome = "Metronomo" + (f" (contagem {contagem})" if contagem else "") + ("" if metronomo else " so contagem")
    p = os.path.join(pasta(src), nome + ".wav")
    sf.write(p, np.stack([buf, buf], 1), sr, subtype="PCM_24")
    return p, desloc


# ---------- mudar o tom ----------
TONS = {0: "Original", -1: "-½ tom", -2: "-1 tom", -3: "-1½ tom", -4: "-2 tons", 1: "+½ tom", 2: "+1 tom"}
TONS_ARQ = {-1: "meio tom abaixo", -2: "1 tom abaixo", -3: "1 tom e meio abaixo", -4: "2 tons abaixo",
            1: "meio tom acima", 2: "1 tom acima"}


def _ffmpeg_tem_rubberband():
    """O ffmpeg do Mac vem sem o filtro rubberband; o do Windows vem com ele."""
    r = subprocess.run([_ffmpeg(), "-hide_banner", "-filters"], capture_output=True, text=True,
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    return "rubberband" in r.stdout


def _mudar_tom_pedalboard(origem, destino, semitons):
    """Mesmo Rubber Band, pela biblioteca pedalboard (usada quando o ffmpeg nao tem o filtro)."""
    from pedalboard import time_stretch
    audio, sr = sf.read(origem, dtype="float32", always_2d=True)
    saida = time_stretch(audio.T, sr, stretch_factor=1.0, pitch_shift_in_semitones=float(semitons), high_quality=True)
    sf.write(destino, saida.T, sr, subtype="PCM_24")


def mudar_tom(src, files, semitons, log):
    """Muda o tom de todas as faixas (sem mudar a velocidade) com o Rubber Band. Guarda o resultado."""
    if not semitons:
        return files
    d = os.path.join(pasta(src), f"faixas separadas (tom {semitons:+d})")
    novos = {s: os.path.join(d, os.path.basename(f)) for s, f in files.items()}
    if all(os.path.exists(f) for f in novos.values()):
        return novos
    os.makedirs(d, exist_ok=True)
    ratio = 2 ** (semitons / 12)
    for i, s in enumerate(ORDEM):
        log(f"Mudando o tom ({TONS.get(semitons, semitons)}): {PT[s]} ({i+1}/6)...")
        if _ffmpeg_tem_rubberband():
            subprocess.run([_ffmpeg(), "-y", "-i", files[s], "-af", f"rubberband=pitch={ratio:.8f}:pitchq=quality",
                            "-c:a", "pcm_s24le", novos[s]], capture_output=True, check=True,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        else:
            _mudar_tom_pedalboard(files[s], novos[s], semitons)
    return novos


def _sufixo(semitons, clique):
    partes = []
    if semitons:
        partes.append(TONS_ARQ.get(semitons, f"{semitons:+d} semitons"))
    if clique:
        partes.append("com contagem" if "so contagem" in os.path.basename(clique) else "com clique")
    return f" ({', '.join(partes)})" if partes else ""


def mixar_sem(src, files, tirar, clique=None, desloc=0.0, semitons=0):
    """Soma todas as faixas menos as de 'tirar' (+ clique). Retorna o caminho do WAV."""
    soma, sr = None, None
    for s in ORDEM:
        if s in tirar:
            continue
        a, sr = sf.read(files[s], always_2d=True, dtype="float32")
        soma = a if soma is None else soma + a
    if desloc:
        soma = np.concatenate([np.zeros((int(round(desloc * sr)), soma.shape[1]), "float32"), soma])
    if clique:
        c, _ = sf.read(clique, always_2d=True, dtype="float32")
        if len(c) > len(soma):
            soma = np.concatenate([soma, np.zeros((len(c) - len(soma), soma.shape[1]), "float32")])
        soma[:len(c)] += c[:len(soma)]
    pk = float(np.abs(soma).max())
    if pk > 0.99:
        soma = soma / pk * 0.99
    nome = " e ".join(PT[t] for t in tirar)
    p = os.path.join(pasta(src), f"{nome_curto(src)} - SEM {nome}{_sufixo(semitons, clique)}.wav")
    sf.write(p, soma, sr, subtype="PCM_24")
    return p


def projeto_reaper(src, files, clique=None, desloc=0.0, bpm=120, semitons=0):
    """Projeto do REAPER: uma faixa por instrumento + metronomo (liga/desliga no M) + faixa vazia pra gravar."""
    info = sf.info(files["bass"])
    dur = info.frames / info.samplerate
    C = lambda r, g, b: (r | (g << 8) | (b << 16)) | 0x1000000

    def trk(name, f=None, mute=0, color=0, pos=desloc, length=dur):
        it = ""
        if f:
            it = (f'    <ITEM\n      POSITION {pos:.6f}\n      LENGTH {length:.6f}\n      NAME "{name}"\n'
                  f'      <SOURCE WAVE\n        FILE "{f}"\n      >\n    >\n')
        return (f'  <TRACK {{{str(uuid.uuid4()).upper()}}}\n    NAME "{name}"\n    PEAKCOL {color}\n'
                f'    VOLPAN 1 0 -1 -1 1\n    MUTESOLO {mute} 0 0\n    REC 0 0 0 0 0 0 0 0\n    NCHAN 2\n{it}  >\n')

    tracks = []
    if clique:
        ci = sf.info(clique)
        tracks.append(trk("Metronomo (M liga/desliga)", clique, color=C(255, 255, 255), pos=0,
                          length=ci.frames / ci.samplerate))
    tracks += [
        trk("Bateria", files["drums"], color=C(200, 80, 80)),
        trk("Baixo ORIGINAL (mudo - clique no M pra ouvir)", files["bass"], mute=1, color=C(240, 160, 40)),
        trk("Guitarra", files["guitar"], color=C(80, 160, 230)),
        trk("Voz", files["vocals"], color=C(170, 110, 220)),
        trk("Piano-Teclado", files["piano"], color=C(90, 200, 140)),
        trk("Outros", files["other"], color=C(150, 150, 150)),
        trk("GRAVE SEU INSTRUMENTO AQUI", None, color=C(255, 200, 0)),
    ]
    p = os.path.join(pasta(src), f"{nome_curto(src)} - separada{_sufixo(semitons, clique)}.rpp")
    open(p, "w", encoding="utf-8").write(
        f'<REAPER_PROJECT 0.1 "7.86/win64" 0\n  TEMPO {bpm:.2f} 4 4\n{"".join(tracks)}>\n')
    return p


# ---------- sessao do Prisma Strings (abrir sem o Reaper) ----------
def prisma_exe():
    """Procura o Prisma Strings instalado. Retorna o caminho do .exe ou None."""
    cands = [os.environ.get("PRISMA_EXE", ""),
             os.path.join(os.environ.get("LOCALAPPDATA", ""), "Prisma Strings", "Prisma Strings.exe"),
             r"C:\Program Files\Prisma Strings\Prisma Strings.exe",
             os.path.expanduser(r"~\Projetos\PrismaStrings\build\PrismaStrings_artefacts\Release\Prisma Strings.exe")]
    for c in cands:
        if c and os.path.isfile(c):
            return c
    return None


def sessao_prisma(src, files, semitons=0):
    """Cria '<musica> - separada.prisma': lista das faixas (caminhos relativos). O Prisma toca todas juntas,
    com liga/desliga e volume por instrumento. Metronomo, contagem e tom ficam no proprio Prisma."""
    import json
    base = pasta(src)
    faixas = [{"nome": PT[s], "arquivo": os.path.relpath(files[s], base), "mudo": s == "bass"} for s in ORDEM]
    p = os.path.join(base, f"{nome_curto(src)} - separada{_sufixo(semitons, None)}.prisma")
    json.dump({"versao": 1, "nome": nome_curto(src), "faixas": faixas}, open(p, "w", encoding="utf-8"),
              ensure_ascii=False, indent=1)
    return p


def abrir_no_prisma(arquivo):
    exe = prisma_exe()
    if not exe:
        return False
    subprocess.Popen([exe, arquivo], creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    return True
