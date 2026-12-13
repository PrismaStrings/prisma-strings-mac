"""Prototipo: transforma a faixa de baixo separada em tablatura (Guitar Pro .gp5 + texto).

Uso:
  python tablatura.py faixa.wav batidas.json|- saida_sem_extensao [cordas_midi_csv] [instrumento]
  ex.: baixo 5 cordas = 23,28,33,38,43   guitarra 6 cordas = 40,45,50,55,59,64

Passos:
  1. ataques (onsets): onde cada nota comeca, inclusive notas repetidas (galope)
  2. altura (pYIN): qual nota soa entre um ataque e o proximo
  3. grade ritmica: encaixa cada nota nas batidas ja calculadas (semicolcheias)
  4. digitacao: escolhe corda/casa minimizando o movimento da mao (programacao dinamica)
  5. grava .gp5 (abre no Guitar Pro / TuxGuitar), .txt com a tablatura e .json para o Prisma
"""
import sys, os, json, math
import numpy as np
import librosa

SR = 22050
HOP = 128
CORDAS_BAIXO4 = [28, 33, 38, 43]       # E1 A1 D2 G2 (MIDI), da mais grave para a mais aguda
MAX_CASA = 20
NOMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']


def nome(m):
    return NOMES[m % 12] + str(m // 12 - 1)


def detectar_notas(path, fmin=38.0, fmax=400.0):
    y, _ = librosa.load(path, sr=SR, mono=True)
    y = y / (np.max(np.abs(y)) + 1e-9)
    # ataques: fluxo espectral nas graves/medias (o "pluck" da corda)
    env = librosa.onset.onset_strength(y=y, sr=SR, hop_length=HOP, fmax=2000, lag=1, max_size=3)
    on = librosa.onset.onset_detect(onset_envelope=env, sr=SR, hop_length=HOP, backtrack=False,
                                    delta=0.015, wait=int(0.055 * SR / HOP), units='frames')
    # altura por quadro
    f0, voiced, prob = librosa.pyin(y, fmin=fmin, fmax=fmax, sr=SR, frame_length=4096 if fmin < 40 else 2048, hop_length=HOP,
                                    fill_na=np.nan)
    rms = librosa.feature.rms(y=y, frame_length=2048, hop_length=HOP)[0]
    midi = librosa.hz_to_midi(f0)
    n = len(midi)
    # baixo tocado "colado" (legato) quase nao tem ataque visivel: tambem corta onde a altura muda
    from scipy.ndimage import median_filter
    r = np.where(np.isnan(midi), -1, np.round(midi)).astype(int)
    r = median_filter(r, size=7)
    estavel = int(0.04 * SR / HOP)
    extra = []
    i = 1
    while i < n - estavel:
        if r[i] != r[i - 1] and r[i] > 0 and np.all(r[i:i + estavel] == r[i]):
            extra.append(i)
            i += estavel
        else:
            i += 1
    todos = np.sort(np.concatenate([on, extra])).astype(int)
    perto = int(0.05 * SR / HOP)
    bounds = [int(todos[0])] if len(todos) else []
    for b in todos[1:]:
        if b - bounds[-1] >= perto:
            bounds.append(int(b))
    bounds = bounds + [n]
    notas = []
    gate = np.percentile(rms, 5) * 0.5
    for a, b in zip(bounds[:-1], bounds[1:]):
        # olha o miolo da nota (pula o ataque, que tem altura instavel)
        s = a + max(2, (b - a) // 6)
        e = min(b, a + int(0.35 * SR / HOP))
        seg = midi[s:e]
        ok = ~np.isnan(seg) & (prob[s:e] > 0.05)
        if ok.sum() < 3 or rms[a:b].max() < gate:
            continue
        m = float(np.median(seg[ok]))
        # duracao: ate o som cair muito ou ate o proximo ataque
        r = rms[a:b]
        pk = r.max()
        fim = a + int(np.argmax(r < pk * 0.15)) if (r < pk * 0.15).any() else b
        notas.append({'t': a * HOP / SR, 'fim': max(fim, a + 3) * HOP / SR, 'midi': int(round(m)),
                      'desvio': m - round(m), 'conf': float(np.mean(prob[s:e][ok]))})
    return notas, len(y) / SR


def corrigir_oitavas(notas):
    # pYIN as vezes pula uma oitava em uma nota isolada; puxa de volta se os vizinhos discordam
    for i in range(1, len(notas) - 1):
        a, b, c = notas[i - 1]['midi'], notas[i]['midi'], notas[i + 1]['midi']
        for k in (12, -12):
            if abs(b - k - a) <= 2 and abs(b - k - c) <= 2 and abs(b - a) >= 10:
                notas[i]['midi'] = b - k
    return notas


def grade(notas, beats, dur):
    """Converte tempo -> posicao em semicolcheias usando as batidas reais (acompanha variacoes)."""
    b = np.asarray(beats)
    if len(b) < 2:
        raise SystemExit('sem batidas')
    passo = np.median(np.diff(b))
    # estende as batidas para cobrir o comeco e o fim da musica
    antes = np.arange(b[0] - passo, -passo, -passo)[::-1]
    depois = np.arange(b[-1] + passo, dur + 2 * passo, passo)
    b = np.concatenate([antes, b, depois])
    def pos(t):
        i = int(np.clip(np.searchsorted(b, t) - 1, 0, len(b) - 2))
        frac = (t - b[i]) / (b[i + 1] - b[i])
        return (i + frac) * 4.0           # em semicolcheias desde a batida 0 estendida
    for n in notas:
        n['q'] = int(round(pos(n['t'])))
        n['qfim'] = max(n['q'] + 1, int(round(pos(n['fim']))))
    # remove duplicadas na mesma semicolcheia (fica a de maior confianca)
    out = {}
    for n in notas:
        if n['q'] not in out or n['conf'] > out[n['q']]['conf']:
            out[n['q']] = n
    notas = [out[k] for k in sorted(out)]
    for a, c in zip(notas, notas[1:]):
        a['qfim'] = min(a['qfim'], c['q'])
    return notas, len(antes)


SO_SOLTA = set()   # cordas que so tocam soltas (ex.: a 5a corda curta do banjo)


def digitar(notas, cordas):
    """Escolhe (corda, casa) para cada nota minimizando o deslocamento da mao."""
    grave = int(np.argmin(cordas))
    def opcoes(m):
        r = [(s, m - base) for s, base in enumerate(cordas)
             if 0 <= m - base <= MAX_CASA and not (s in SO_SOLTA and m != base)]
        return r or [(grave, max(0, m - cordas[grave]))]
    ops = [opcoes(n['midi']) for n in notas]
    custo = [[0.0] * len(o) for o in ops]
    volta = [[0] * len(o) for o in ops]
    def custo_local(s, f):
        return 0.15 * max(0, f - 7) + (0.0 if f == 0 else 0.3) * 0  # leve preferencia por regiao baixa
    for j, (s, f) in enumerate(ops[0]):
        custo[0][j] = custo_local(s, f)
    for i in range(1, len(ops)):
        for j, (s, f) in enumerate(ops[i]):
            best, arg = 1e9, 0
            for k, (s0, f0) in enumerate(ops[i - 1]):
                # corda solta nao move a mao; mudanca de casa custa, pular cordas custa um pouco
                mao0 = f0 if f0 else None
                mao1 = f if f else None
                mov = abs(mao1 - mao0) if (mao0 is not None and mao1 is not None) else 0
                c = custo[i - 1][k] + (0 if mov <= 3 else mov - 3) * 1.0 + 0.08 * mov + 0.2 * abs(s - s0)
                if c < best:
                    best, arg = c, k
            custo[i][j] = best + custo_local(s, f)
            volta[i][j] = arg
    j = int(np.argmin(custo[-1]))
    for i in range(len(ops) - 1, -1, -1):
        notas[i]['corda'], notas[i]['casa'] = ops[i][j]
        j = volta[i][j]
    return notas


def salvar_texto(notas, cordas, path, q0):
    linhas = []
    por_compasso = 16
    ultimo = max(n['q'] for n in notas) + 1
    idx = {n['q']: n for n in notas}
    rotulos = [NOMES[c % 12] for c in cordas][::-1]
    for ini in range(0, ultimo, por_compasso * 4):          # 4 compassos por linha
        bloco = []
        for s_vis, rot in enumerate(rotulos):
            s = len(cordas) - 1 - s_vis
            txt = rot.ljust(2) + '|'
            for q in range(ini, min(ini + por_compasso * 4, ultimo)):
                n = idx.get(q)
                cel = str(n['casa']) if (n and n['corda'] == s) else '-'
                txt += cel.ljust(3, '-')
                if (q + 1) % por_compasso == 0:
                    txt += '|'
            bloco.append(txt)
        comp = ini // por_compasso + 1
        linhas.append(f'compasso {comp}')
        linhas += bloco
        linhas.append('')
    open(path, 'w', encoding='utf-8').write('\n'.join(linhas))


def salvar_gp5(notas, cordas, bpm, path, titulo, instrumento='Baixo', programa=None):
    if len(cordas) > 7:
        return                      # o formato .gp5 vai so ate 7 cordas
    import guitarpro as gp
    song = gp.Song()
    song.title = titulo
    song.artist = 'Transcricao automatica (Prisma Strings)'
    song.tempo = int(round(bpm))
    track = song.tracks[0]
    track.name = instrumento
    track.isPercussionTrack = False
    if programa is None:
        programa = 33 if 'baixo' in instrumento.lower() else 29   # baixo / guitarra com drive
    track.channel.instrument = programa
    track.strings = [gp.GuitarString(i + 1, v) for i, v in enumerate(reversed(cordas))]
    total = max(n['qfim'] for n in notas)
    ncomp = total // 16 + 1
    # cria compassos
    header0 = song.measureHeaders[0]
    for i in range(1, ncomp):
        h = gp.MeasureHeader()
        h.number = i + 1
        h.start = header0.start + i * header0.length
        h.timeSignature = header0.timeSignature
        song.addMeasureHeader(h)
    track.measures = [gp.Measure(track, h) for h in song.measureHeaders]
    idx = {n['q']: n for n in notas}
    valores = [(16, 1), (8, 2), (4, 4), (2, 8), (1, 16)]   # (valor GP, semicolcheias)
    for mi, meas in enumerate(track.measures):
        voice = meas.voices[0]
        q = mi * 16
        fim = q + 16
        while q < fim:
            n = idx.get(q)
            prox = min([k for k in idx if k > q and k < fim] + [fim])
            livre = prox - q
            if n:
                livre = max(1, min(livre, n['qfim'] - q)) if n['qfim'] > q else 1
            # maior figura que cabe e que comeca alinhada
            for val, tam in valores[::-1]:
                if tam <= livre and q % tam == 0:
                    break
            else:
                val, tam = 16, 1
            beat = gp.Beat(voice)
            beat.duration = gp.Duration(value=val)
            if n:
                nota = gp.Note(beat)
                nota.string = len(cordas) - n['corda']
                nota.value = n['casa']
                nota.velocity = gp.Velocities.forte
                beat.notes.append(nota)
                beat.status = gp.BeatStatus.normal
            else:
                beat.status = gp.BeatStatus.rest
            voice.beats.append(beat)
            q += tam
    gp.write(song, path)


def sintetizar_checagem(notas, dur, path):
    """Gera um audio com as notas transcritas (onda simples) para comparar de ouvido."""
    import soundfile as sf
    sr = 22050
    y = np.zeros(int(dur * sr) + sr)
    for n in notas:
        a, b = int(n['t'] * sr), int(n['fim'] * sr)
        t = np.arange(b - a) / sr
        f = librosa.midi_to_hz(n['midi'])
        env = np.exp(-t * 3.0) * np.minimum(1, t * 200)
        y[a:b] += 0.3 * env * (np.sin(2 * np.pi * f * t) + 0.3 * np.sin(4 * np.pi * f * t))
    sf.write(path, y, sr)


def checar(notas, path):
    """Mede o quanto as notas transcritas batem com a altura que se ouve na faixa (chroma)."""
    y, _ = librosa.load(path, sr=SR, mono=True)
    C = librosa.feature.chroma_cqt(y=y, sr=SR, hop_length=512, fmin=librosa.note_to_hz('C1'), n_octaves=5)
    acertos = 0
    for n in notas:
        a = int(n['t'] * SR / 512) + 2
        b = max(a + 1, int(n['fim'] * SR / 512))
        perfil = C[:, a:b].mean(1)
        if int(np.argmax(perfil)) == n['midi'] % 12:
            acertos += 1
    return acertos / max(1, len(notas))


if __name__ == '__main__':
    wav, bj, saida = sys.argv[1], sys.argv[2], sys.argv[3]
    # cordas na ordem fisica (de baixo para cima na tablatura); sufixo "o" = corda que so toca solta
    cordas = CORDAS_BAIXO4
    if len(sys.argv) > 4:
        cordas = []
        for s, v in enumerate(sys.argv[4].split(',')):
            if v.endswith('o'):
                SO_SOLTA.add(s)
            cordas.append(int(v.rstrip('o')))
    instrumento = sys.argv[5] if len(sys.argv) > 5 else 'Baixo'
    if len(sys.argv) > 6:
        MAX_CASA = int(sys.argv[6])
    elif 'baixo' not in instrumento.lower():
        MAX_CASA = 22                                   # guitarra/violao: braco mais longo
    programa = int(sys.argv[7]) if len(sys.argv) > 7 else None
    # faixa de alturas que o instrumento alcanca (da corda mais grave ate a ultima casa da mais aguda)
    lo, hi = min(cordas), max(cordas)
    fmin = float(librosa.midi_to_hz(lo - 1))
    fmax = min(2600.0, float(librosa.midi_to_hz(hi + MAX_CASA)))
    notas, dur = detectar_notas(wav, fmin, fmax)
    if bj != '-' and os.path.exists(bj):
        info = json.load(open(bj, encoding='utf-8'))
    else:   # sem batidas do Separador: calcula aqui mesmo
        y, _ = librosa.load(wav, sr=SR, mono=True)
        tempo, bt = librosa.beat.beat_track(y=y, sr=SR, units='time')
        info = {'bpm': float(np.atleast_1d(tempo)[0]), 'beats': [float(b) for b in bt]}
    notas = corrigir_oitavas(notas)
    notas, _ = grade(notas, info['beats'], dur)
    notas = [n for n in notas if lo - 1 <= n['midi'] <= hi + MAX_CASA]
    for n in notas:                      # nota meio tom abaixo da corda mais grave: afinacao? sobe
        n['midi'] = max(n['midi'], lo)
    if not notas:
        sys.exit('nenhuma nota encontrada na faixa para este instrumento')
    notas = digitar(notas, cordas)
    salvar_texto(notas, cordas, saida + '.txt', 0)
    salvar_gp5(notas, cordas, info['bpm'], saida + '.gp5', os.path.basename(saida), instrumento, programa)
    if os.environ.get('TAB_CHECAGEM'):          # audio de conferencia (so para testes)
        sintetizar_checagem(notas, dur, saida + ' (notas detectadas).wav')
    json.dump({'instrumento': instrumento, 'cordas': cordas, 'bpm': info['bpm'],
               'notas': [{k: n[k] for k in ('t', 'fim', 'midi', 'corda', 'casa', 'q', 'qfim')} for n in notas]},
              open(saida + '.json', 'w'), indent=0)
    hist = {}
    for n in notas:
        hist[nome(n['midi'])] = hist.get(nome(n['midi']), 0) + 1
    desv = np.mean([abs(n['desvio']) for n in notas])
    print(f'notas: {len(notas)} | duracao {dur:.0f}s | desvio medio de afinacao {desv:.2f} semitom')
    print('notas mais usadas:', ', '.join(f'{k}:{v}' for k, v in sorted(hist.items(), key=lambda x: -x[1])[:10]))
    print(f'conferencia com o audio (classe da nota bate): {checar(notas, wav) * 100:.0f}%')
    casas = [n['casa'] for n in notas]
    print(f'casas usadas: {min(casas)} a {max(casas)} | cordas:', {s: sum(1 for n in notas if n["corda"] == s) for s in range(len(cordas))})
