# Prova do binario zterm --filho no host (sem aparelho): protocolo nos pipes, EOF, fds herdados e argumentos.
# Uso: python3 -I test/test_zfilho_bin.py <binario de teste> <diretorio temporario>
# No host nao ha toque: 'M' falha sem resposta e o zterm segue oculto. O fb e em memoria (ZTERM_TESTE_FB_MEM).
import os, select, subprocess, sys, time

BIN, TMP = sys.argv[1], sys.argv[2]
os.makedirs(TMP, exist_ok=True)
FALHAS = []
ENV = dict(os.environ, ZTERM_TESTE_FB_MEM="1")


def checa(cond, msg):
    if not cond:
        FALHAS.append(msg)
        print("FALHA:", msg, file=sys.stderr)


def le(fd, n, t=3.0):
    """le ate n bytes ou o prazo; devolve o que chegou"""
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


def shell_falso(marca):
    """shell de teste: grava os fds abertos e o pid, e dorme"""
    p = os.path.join(TMP, "shell_%d.sh" % os.getpid())
    with open(p, "w") as f:
        f.write('#!/bin/sh\nls /proc/$$/fd > "%s"\necho $$ > "%s.pid"\nsleep 60\n' % (marca, marca))
    os.chmod(p, 0o755)
    return p


def sem_marca(marca):
    for f in (marca, marca + ".pid"):
        if os.path.exists(f):
            os.remove(f)


def vivo(pid):
    try:
        with open("/proc/%d/stat" % pid) as f:
            return f.read().split(") ")[1][0] != "Z"
    except OSError:
        return False


def sobe(marca):
    """zwatcher falso: pipe de comando (zterm le) e pipe de evento (zterm escreve). Devolve (proc, cmd_w, evt_r, fds)."""
    cmd_r, cmd_w = os.pipe()
    evt_r, evt_w = os.pipe()
    args = [BIN, "--filho", str(cmd_r), str(evt_w), "--shell", shell_falso(marca)]
    p = subprocess.Popen(args, pass_fds=(cmd_r, evt_w), env=ENV,
                         stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    os.close(cmd_r)
    os.close(evt_w)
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


# ---- 1. protocolo: 'O' sempre responde 'o' (um por 'O'), mesmo oculto; byte desconhecido e 'M' sem toque, nao ----
marca = os.path.join(TMP, "fds1")
sem_marca(marca)
p, cmd_w, evt_r, fds = sobe(marca)
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "'O' oculto nao respondeu 'o'")
os.write(cmd_w, b"OO")
checa(le(evt_r, 2) == b"oo", "dois 'O' seguidos nao responderam 'oo'")
os.write(cmd_w, b"XQ")
checa(sem_resposta(evt_r), "byte desconhecido gerou resposta")
os.write(cmd_w, b"M")                       # sem toque no host: falha, sem resposta, segue oculto
checa(sem_resposta(evt_r), "'M' sem toque respondeu algo")
os.write(cmd_w, b"O")
checa(le(evt_r, 1) == b"o", "zterm nao segue vivo depois do 'M' que falhou")
checa(p.poll() is None, "zterm saiu sozinho")

# ---- 2. fds herdados: o shell ve 0, 1 e 2; os dois pipes do zterm ficam fora ----
pid_shell = None
for _ in range(100):
    if os.path.exists(marca + ".pid"):
        break
    time.sleep(0.05)
checa(os.path.exists(marca + ".pid"), "shell de teste nao rodou")
if os.path.exists(marca) and os.path.exists(marca + ".pid"):
    nums = {int(x) for x in open(marca).read().split() if x.isdigit()}
    checa({0, 1, 2} <= nums, "shell sem 0/1/2")
    checa(fds[0] not in nums and fds[1] not in nums, "shell herdou o fd de comando ou de evento")
    pid_shell = int(open(marca + ".pid").read().strip())

# ---- 3. EOF no comando: zterm sai com 0 e o shell morre ----
rc = encerra(p, cmd_w, evt_r)
checa(rc == 0, "EOF no fd_cmd: rc=%s (esperado 0)" % rc)
checa(pid_shell is not None and not vivo(pid_shell), "shell sobreviveu ao EOF")


# ---- 4. argumentos invalidos: sai com erro e nunca abre o shell ----
def invalido(nome, args, fds_extra=()):
    m = os.path.join(TMP, "inv_" + nome)
    sem_marca(m)
    cmd = [BIN] + args + ["--shell", shell_falso(m)]
    r = subprocess.run(cmd, env=ENV, pass_fds=fds_extra, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, timeout=10)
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
