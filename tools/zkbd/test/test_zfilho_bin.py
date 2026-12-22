# Prova do binario zterm --filho no host (sem aparelho): protocolo nos pipes, fb (em memoria), pty com oculto,
# EOF com tela visivel, fds herdados e argumentos invalidos.
# Uso: python3 -I test/test_zfilho_bin.py <binario de teste> <diretorio temporario>
# Costuras (so ZTERM_TEST): ZTERM_TESTE_FB_MEM (fb em memoria), ZTERM_TESTE_FB_OUT (despejo do fb por SIGUSR1 e
# no fim), ZTERM_TESTE_SEM_TOQUE (finge o toque), ZTERM_TESTE_DESENHA_OCULTO (desenha uma marca vermelha ao ocultar).
import os, select, signal, struct, subprocess, sys, time

BIN, TMP = sys.argv[1], sys.argv[2]
os.makedirs(TMP, exist_ok=True)
FALHAS = []
W, H = 1024, 600
FUNDO = 0x070a08                      # C_BG do zterm


def checa(cond, msg):
    if not cond:
        FALHAS.append(msg)
        print("FALHA:", msg, file=sys.stderr)


def le(fd, n, t=3.0):
    out = b""
    fim = time.time() + t
    while len(out) < n:
        r, _, _ = select.select([fd], [], [], max(0.0, fim - time.time()))
        if not r:
            break
        d = os.read(fd, n - len(out))
        if not d:
            break
        out += d
    return out


def sem_resposta(fd, t=0.6):
    r, _, _ = select.select([fd], [], [], t)
    return not r


def arquivo(nome, corpo):
    p = os.path.join(TMP, nome)
    with open(p, "w") as f:
        f.write(corpo)
    os.chmod(p, 0o755)
    return p


def sem_arquivos(*ps):
    for f in ps:
        if os.path.exists(f):
            os.remove(f)


def vivo(pid):
    try:
        with open("/proc/%d/stat" % pid) as f:
            return f.read().split(") ")[1][0] != "Z"
    except OSError:
        return False


def px(dump, x, y):
    with open(dump, "rb") as f:
        f.seek((y * W + x) * 4)
        return struct.unpack("<I", f.read(4))[0]


def sobe(shell, extra_env=None, extra_args=(), extra_fds=()):
    """zwatcher falso: pipe de comando (zterm le) e de evento (zterm escreve). Devolve (proc, cmd_w, evt_r, fds)."""
    cmd_r, cmd_w = os.pipe()
    evt_r, evt_w = os.pipe()
    env = dict(os.environ, ZTERM_TESTE_FB_MEM="1")
    env.update(extra_env or {})
    args = [BIN, "--filho", str(cmd_r), str(evt_w), "--shell", shell] + list(extra_args)
    p = subprocess.Popen(args, pass_fds=(cmd_r, evt_w) + tuple(extra_fds), env=env,
                         stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    os.close(cmd_r)
    os.close(evt_w)
    time.sleep(0.3)                  # o zterm instala o handler do SIGUSR1 (de teste) logo no inicio
    return p, cmd_w, evt_r, (cmd_r, evt_w)


def encerra(p, cmd_w, evt_r):
    os.close(evt_r)
    try:
        os.close(cmd_w)
    except OSError:
        pass
    try:
        return p.wait(timeout=5)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()
        return None


def despeja(p, dump):
    """pede ao zterm o fb (SIGUSR1) e espera o arquivo novo"""
    sem_arquivos(dump)
    p.send_signal(signal.SIGUSR1)
    for _ in range(100):
        if os.path.exists(dump) and os.path.getsize(dump) == W * H * 4:
            time.sleep(0.05)
            return dump
        time.sleep(0.02)
    return None


SHELL_FDS = arquivo("shell_fds.sh", '#!/bin/sh\nls /proc/$$/fd > "$ZT_MARCA"\necho $$ > "$ZT_MARCA.pid"\nsleep 60\n')
DUMP = os.path.join(TMP, "fb.raw")

# ---- 1. protocolo sem toque: 'O' responde 'o' sempre; 'M' sem toque responde 'x' e segue oculto ----
marca = os.path.join(TMP, "fds1")
sem_arquivos(marca, marca + ".pid", DUMP)
EXTRA, _extra_w = os.pipe()            # fd estranho passado ao zterm: nao pode chegar ao shell
p, cmd_w, evt_r, fds = sobe(SHELL_FDS, {"ZT_MARCA": marca}, extra_fds=(EXTRA,))
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "'O' oculto nao respondeu 'o'")
os.write(cmd_w, b"OO")
checa(le(evt_r, 2) == b"oo", "dois 'O' seguidos nao responderam 'oo'")
os.write(cmd_w, b"XQ")
checa(sem_resposta(evt_r), "byte desconhecido gerou resposta")
os.write(cmd_w, b"M")
checa(le(evt_r, 1) == b"x", "'M' sem toque nao respondeu 'x'")
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "zterm nao segue vivo depois do 'M' que falhou")
checa(p.poll() is None, "zterm saiu sozinho")
# fds: o shell ve 0,1,2; os dois pipes do zterm ficam fora
for _ in range(100):
    if os.path.exists(marca + ".pid"):
        break
    time.sleep(0.05)
pid_shell = None
if os.path.exists(marca) and os.path.exists(marca + ".pid"):
    nums = {int(x) for x in open(marca).read().split() if x.isdigit()}
    checa({0, 1, 2} <= nums, "shell sem 0/1/2")
    checa(fds[0] not in nums and fds[1] not in nums, "shell herdou o fd de comando ou de evento")
    checa(EXTRA not in nums, "shell herdou um fd estranho (3..1023)")
    pid_shell = int(open(marca + ".pid").read().strip())
else:
    checa(False, "shell de teste nao rodou")
rc = encerra(p, cmd_w, evt_r)
checa(rc == 0, "EOF no fd_cmd: rc=%s (esperado 0)" % rc)
checa(pid_shell is not None and not vivo(pid_shell), "shell sobreviveu ao EOF")

# ---- 2. fb: nasce sem tocar; M redesenha a tela inteira; O pinta de preto e emudece (mudez real) ----
sem_arquivos(DUMP)
p, cmd_w, evt_r, fds = sobe(SHELL_FDS, {"ZTERM_TESTE_SEM_TOQUE": "1", "ZTERM_TESTE_FB_OUT": DUMP,
                                        "ZT_MARCA": os.path.join(TMP, "fb_marca")})
d0 = despeja(p, DUMP)
checa(d0 is not None and px(d0, 0, 0) == 0 and px(d0, 512, 580) == 0, "fb mexido antes do 'M' (nasceu oculto)")
os.write(cmd_w, b"M")
time.sleep(0.4)
d1 = despeja(p, DUMP)
checa(d1 is not None and px(d1, 512, 300) == FUNDO, "'M' nao redesenhou o fundo da tela")
checa(d1 is not None and any(px(d1, x, 580) != 0 for x in range(0, W, 64)), "'M' nao redesenhou o teclado")
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "'O' com toque simulado nao respondeu 'o'")
encerra(p, cmd_w, evt_r)
# mudez: com a costura que desenha uma marca vermelha ao ocultar, o fb nao pode mudar depois do 'O'
sem_arquivos(DUMP)
p, cmd_w, evt_r, fds = sobe(SHELL_FDS, {"ZTERM_TESTE_SEM_TOQUE": "1", "ZTERM_TESTE_FB_OUT": DUMP,
                                        "ZTERM_TESTE_DESENHA_OCULTO": "1",
                                        "ZT_MARCA": os.path.join(TMP, "fb_marca2")})
os.write(cmd_w, b"M")
time.sleep(0.4)
antes = despeja(p, DUMP)
checa(antes is not None and px(antes, 512, 300) == FUNDO, "mudez: antes do 'O' a tela nao estava visivel")
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "mudez: 'O' nao respondeu 'o'")
depois = despeja(p, DUMP)
checa(antes is not None and depois is not None and px(depois, 10, 10) != 0xff0000,
      "oculto alterou o fb (a marca vermelha chegou ao fb)")
# ao ocultar, o zterm pinta de preto ANTES do 'o' (o zwatcher so desenha depois do 'o'): o terminal nao fica no fb
checa(depois is not None and px(depois, 512, 300) == 0 and px(depois, 512, 580) == 0 and px(depois, 10, 10) == 0,
      "ao ocultar o fb nao ficou preto (o quadro do terminal ficou)")
encerra(p, cmd_w, evt_r)

# ---- 2b. M, O, M com desenho oculto: o 2o M redesenha a tela inteira (a marca de 'O' ficou no quadro) ----
sem_arquivos(DUMP)
p, cmd_w, evt_r, fds = sobe(SHELL_FDS, {"ZTERM_TESTE_SEM_TOQUE": "1", "ZTERM_TESTE_FB_OUT": DUMP,
                                        "ZTERM_TESTE_DESENHA_OCULTO": "1",
                                        "ZT_MARCA": os.path.join(TMP, "mom_marca")})
os.write(cmd_w, b"M")
time.sleep(0.4)
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "M,O,M: 'O' nao respondeu 'o'")
os.write(cmd_w, b"M")
time.sleep(0.4)
d = despeja(p, DUMP)
checa(d is not None and px(d, 10, 10) != 0xff0000, "2o 'M' nao redesenhou: sobrou a marca do quadro oculto")
checa(d is not None and px(d, 512, 300) == FUNDO, "2o 'M' nao redesenhou o fundo")
encerra(p, cmd_w, evt_r)

# ---- 2c. grab exigido falha (EVIOCGRAB em arquivo comum): 'M' -> 'x', fb intacto, 'O' -> 'o' ----
falso = os.path.join(TMP, "dev_falso")
with open(falso, "w") as f:
    f.write("nao e aparelho\n")
conf = os.path.join(TMP, "touch_falso.conf")
with open(conf, "w") as f:
    f.write("A 1 0 0\nB 0 1 0\n")
sem_arquivos(DUMP)
p, cmd_w, evt_r, fds = sobe(SHELL_FDS, {"ZTERM_TESTE_DEV": falso, "ZTERM_TESTE_TOUCH": conf,
                                        "ZTERM_TESTE_FB_OUT": DUMP,
                                        "ZT_MARCA": os.path.join(TMP, "grab_marca")})
d0 = despeja(p, DUMP)
os.write(cmd_w, b"M")
checa(le(evt_r, 1) == b"x", "grab falho: 'M' nao respondeu 'x'")
d1 = despeja(p, DUMP)
checa(d0 is not None and d1 is not None and open(d0, "rb").read() == open(d1, "rb").read(),
      "grab falho: o fb mudou")
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "grab falho: 'O' nao respondeu 'o'")
encerra(p, cmd_w, evt_r)

# ---- 3. pty com oculto: a saida grande do shell nao bloqueia (o zterm segue lendo) ----
marca3 = os.path.join(TMP, "pty_ok")
sem_arquivos(marca3)
pty_shell = arquivo("shell_pty.sh", '#!/bin/sh\nsleep 1\nhead -c 3000000 /dev/zero | tr "\\0" a\necho ok > "$ZT_MARCA"\nsleep 60\n')
p, cmd_w, evt_r, fds = sobe(pty_shell, {"ZT_MARCA": marca3})
os.write(cmd_w, b"O")                       # oculto desde ja
checa(le(evt_r, 1) == b"o", "pty: 'O' inicial nao respondeu")
t0 = time.time()
while not os.path.exists(marca3) and time.time() - t0 < 20:
    time.sleep(0.1)
checa(os.path.exists(marca3), "saida grande com oculto bloqueou o shell (pty nao lido)")
encerra(p, cmd_w, evt_r)

# ---- 4. EOF com a tela visivel: pinta de preto antes de sair ----
sem_arquivos(DUMP)
p, cmd_w, evt_r, fds = sobe(SHELL_FDS, {"ZTERM_TESTE_SEM_TOQUE": "1", "ZTERM_TESTE_FB_OUT": DUMP,
                                        "ZT_MARCA": os.path.join(TMP, "eof_marca")})
os.write(cmd_w, b"M")
time.sleep(0.4)
v = despeja(p, DUMP)
checa(v is not None and px(v, 512, 300) == FUNDO, "antes do EOF a tela nao estava visivel")
rc = encerra(p, cmd_w, evt_r)
checa(rc == 0, "EOF visivel: rc=%s" % rc)
checa(os.path.exists(DUMP) and px(DUMP, 512, 300) == 0 and px(DUMP, 512, 580) == 0,
      "EOF com a tela visivel deixou o ultimo quadro")

# ---- 5. argumentos invalidos: sai com erro e nunca abre o shell ----
def invalido(nome, args, fds_extra=()):
    m = os.path.join(TMP, "inv_" + nome)
    sem_arquivos(m)
    cmd = [BIN] + args + ["--shell", SHELL_FDS]
    r = subprocess.run(cmd, env=dict(os.environ, ZTERM_TESTE_FB_MEM="1", ZT_MARCA=m), pass_fds=fds_extra,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10)
    checa(r.returncode != 0, "%s: aceitou argumento invalido (rc=0)" % nome)
    checa(not os.path.exists(m), "%s: abriu o shell mesmo com argumento invalido" % nome)


rfd, wfd = os.pipe()
arq = os.path.join(TMP, "arquivo_comum")
with open(arq, "w") as f:
    f.write("x")
fa = os.open(arq, os.O_RDONLY)
invalido("sem_fds", ["--filho"])
invalido("nao_numero", ["--filho", "3x", "4"])
invalido("sinal", ["--filho", "-3", "4"])
invalido("zero", ["--filho", "0", "4"])
invalido("iguais", ["--filho", str(rfd), str(rfd)], (rfd,))
invalido("fechado", ["--filho", "900", str(wfd)], (wfd,))
invalido("arquivo_comum", ["--filho", str(fa), str(wfd)], (fa, wfd))
invalido("sentido_trocado", ["--filho", str(wfd), str(rfd)], (rfd, wfd))
invalido("com_trocar_pin", ["--filho", str(rfd), str(wfd), "--trocar-pin"], (rfd, wfd))
invalido("com_seconds", ["--filho", str(rfd), str(wfd), "--seconds", "5"], (rfd, wfd))
os.close(fa)
os.close(rfd)
os.close(wfd)

if FALHAS:
    print("%d falha(s)" % len(FALHAS), file=sys.stderr)
    sys.exit(1)
print("test_zfilho_bin: ok")
