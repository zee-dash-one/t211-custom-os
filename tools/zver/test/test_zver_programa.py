#!/usr/bin/env python3
"""Testes do programa zver inteiro: filtro por pipe e leitor de pagina num pty 80x24.

Uso: python3 -I test/test_zver_programa.py <binario-zver>
So stdlib. O leitor roda num pty real (os.openpty), com o escravo como terminal de controle."""
import fcntl
import os
import select
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time

BIN = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else None
FALHAS = []
TESTES = []


def teste(fn):
    TESTES.append(fn)
    return fn


def checa(cond, msg):
    if not cond:
        raise AssertionError(msg)


def ambiente(**extra):
    env = {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "TERM": "xterm-256color", "LANG": "C.UTF-8"}
    env.update(extra)
    return env


def roda_pipe(args, entrada=b"", env=None):
    p = subprocess.run([BIN] + args, input=entrada, capture_output=True, env=env or ambiente(), timeout=20)
    return p.returncode, p.stdout, p.stderr


class Sessao:
    """Zver rodando num pty 80x24. O escravo fica aberto aqui para ler o termios depois."""

    def __init__(self, args, stdin=None, env=None, linhas=24, colunas=80):
        self.mestre, self.escravo = os.openpty()
        fcntl.ioctl(self.escravo, termios.TIOCSWINSZ, struct.pack("HHHH", linhas, colunas, 0, 0))
        self.original = termios.tcgetattr(self.escravo)
        esc = self.escravo

        def prepara():
            os.setsid()
            fcntl.ioctl(esc, termios.TIOCSCTTY, 0)

        self.p = subprocess.Popen([BIN] + args, stdin=stdin if stdin is not None else esc,
                                  stdout=esc, stderr=esc, env=env or ambiente(),
                                  preexec_fn=prepara, pass_fds=(esc,), close_fds=True)
        self.saida = bytearray()

    def drena(self, tempo=0.05):
        """Le o que o zver escreveu durante tempo segundos."""
        fim = time.monotonic() + tempo
        while True:
            restante = fim - time.monotonic()
            if restante <= 0:
                break
            r, _, _ = select.select([self.mestre], [], [], restante)
            if not r:
                break
            try:
                dado = os.read(self.mestre, 65536)
            except OSError:
                break
            if not dado:
                break
            self.saida += dado

    def espera(self, trecho, limite=5.0):
        """Le ate o trecho aparecer na saida (bytes). Falha se estourar o limite."""
        fim = time.monotonic() + limite
        while trecho not in self.saida:
            if time.monotonic() > fim:
                raise AssertionError("tempo esgotado esperando %r; saida recente: %r" % (trecho, bytes(self.saida[-300:])))
            self.drena(0.05)

    def espera_barra(self, linha, limite=5.0):
        self.espera(("linha %s" % linha).encode(), limite)

    def envia(self, dado):
        os.write(self.mestre, dado)

    def termina(self, limite=5.0):
        """Espera o zver sair (drenando a saida) e devolve o codigo."""
        fim = time.monotonic() + limite
        while self.p.poll() is None:
            if time.monotonic() > fim:
                self.p.kill()
                raise AssertionError("zver nao saiu")
            self.drena(0.05)
        self.drena(0.1)
        return self.p.returncode

    def fecha(self):
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()
        os.close(self.mestre)
        os.close(self.escravo)


def arquivo(pasta, nome, conteudo):
    caminho = os.path.join(pasta, nome)
    with open(caminho, "wb") as f:
        f.write(conteudo)
    return caminho


def py_longo(n=200):
    return "".join("def f%d(): pass\n" % i for i in range(1, n + 1)).encode()


def com_pasta(fn):
    def roda():
        pasta = tempfile.mkdtemp(prefix="zver-teste-")
        try:
            fn(pasta)
        finally:
            shutil.rmtree(pasta, ignore_errors=True)
    roda.__name__ = fn.__name__
    return roda


# ---------- filtro por pipe ----------

@teste
@com_pasta
def filtro_sem_cor_no_pipe(pasta):
    rc, out, err = roda_pipe(["-l", "py"], b"def f(x):\n    return 1\n")
    checa(rc == 0, "rc %d" % rc)
    checa(b"\x1b" not in out, "pipe sem -c nao pode ter ESC")
    checa(b"def f(x):" in out, "texto original no pipe")


@teste
@com_pasta
def filtro_com_c_tem_cor(pasta):
    rc, out, _ = roda_pipe(["-c", "-l", "py"], b"def f(x):\n")
    checa(rc == 0, "rc %d" % rc)
    checa(b"\x1b[38;5;141mdef\x1b[0m" in out, "palavra def em lilas com -c")
    checa(b"\x1b[38;5;117mf\x1b[0m" in out, "nome de definicao em azul com -c")


@teste
@com_pasta
def no_color_desliga_mesmo_com_c(pasta):
    env = ambiente(NO_COLOR="1")
    rc, out, _ = roda_pipe(["-c", "-l", "py"], b"def f(x):\n", env=env)
    checa(rc == 0, "rc %d" % rc)
    checa(b"\x1b" not in out, "NO_COLOR nao pode ter ESC, nem com -c")


@teste
@com_pasta
def numeros_de_linha_e_N(pasta):
    rc, out, _ = roda_pipe(["-l", "py"], b"x = 1\ny = 2\n")
    checa(out.startswith(b"1 x = 1\n2 y = 2\n"), "numeros de linha por padrao: %r" % out[:40])
    rc, out, _ = roda_pipe(["-N", "-l", "py"], b"x = 1\n")
    checa(out == b"x = 1\n", "-N desliga numeros: %r" % out)


@teste
@com_pasta
def linha_longa_quebra_com_margem(pasta):
    rc, out, _ = roda_pipe(["-N", "-l", "py"], b"a" * 100 + b"\n")
    linhas = out.split(b"\n")
    checa(linhas[0] == b"a" * 80, "primeira parte com 80 colunas: %d" % len(linhas[0]))
    checa(linhas[1] == b"a" * 20, "resto na linha seguinte")
    rc, out, _ = roda_pipe(["-l", "py"], b"a" * 100 + b"\n")
    linhas = out.split(b"\n")
    checa(linhas[0] == b"1 " + b"a" * 78, "com numero, a primeira parte leva o numero")
    checa(linhas[1] == b"  " + b"a" * 22, "continuacao leva margem em branco")


@teste
@com_pasta
def tab_vira_quatro_colunas(pasta):
    rc, out, _ = roda_pipe(["-N", "-l", "py"], b"a\tb\n")
    checa(out == b"a    b\n", "tab em 4 colunas: %r" % out)


@teste
@com_pasta
def binario_recusado(pasta):
    f = arquivo(pasta, "bin.dat", b"abc\x00def\n")
    rc, out, err = roda_pipe([f])
    checa(rc == 1, "binario: rc %d" % rc)
    checa("binário".encode() in err, "mensagem em portugues: %r" % err)
    checa(b"abc" not in out, "binario nao sai no stdout")


@teste
@com_pasta
def inexistente_nao_para_os_outros(pasta):
    bom = arquivo(pasta, "ok.py", b"x = 1\n")
    rc, out, err = roda_pipe([os.path.join(pasta, "nao-existe.py"), bom])
    checa(rc == 1, "inexistente: rc %d" % rc)
    checa("inexistente".encode() in err, "mensagem em portugues: %r" % err)
    checa(b"x = 1" in out, "o arquivo bom continua")
    checa(b"==> " in out, "cabecalho com o nome quando sao varios arquivos")


@teste
@com_pasta
def arquivo_grande_recusado(pasta):
    f = arquivo(pasta, "grande.txt", b"a" * (8 * 1024 * 1024 + 1))
    rc, out, err = roda_pipe([f])
    checa(rc == 1, "grande: rc %d" % rc)
    checa("grande".encode() in err, "mensagem de limite: %r" % err)


@teste
@com_pasta
def utf8_invalido_nao_quebra(pasta):
    rc, out, _ = roda_pipe(["-l", "py"], b"x = '\xff\xfe\xc3'\n# \xe4\xb8\n")
    checa(rc == 0, "utf-8 invalido: rc %d" % rc)
    checa(b"x = '" in out, "texto antes do byte invalido")


@teste
def ajuda_e_opcao_invalida():
    rc, out, _ = roda_pipe(["-h"])
    checa(rc == 0 and "uso".encode() in out, "-h: uso em portugues")
    rc, out, _ = roda_pipe(["--ajuda"])
    checa(rc == 0 and "uso".encode() in out, "--ajuda")
    rc, out, err = roda_pipe(["-x"])
    checa(rc == 2, "opcao invalida: rc %d" % rc)
    rc, out, err = roda_pipe(["-l", "cobol"], b"x\n")
    checa(rc == 2, "linguagem desconhecida: rc %d" % rc)


# ---------- leitor de pagina num pty ----------

def sessao_leitor(pasta, nome="longo.py", conteudo=None, args_extra=(), stdin=None):
    f = arquivo(pasta, nome, conteudo if conteudo is not None else py_longo())
    return Sessao([f] + list(args_extra), stdin=stdin)


@teste
@com_pasta
def leitor_teclas_e_restauracao(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        checa(b"\x1b[?1049h" in s.saida, "tela alternativa ligada")
        modo = termios.tcgetattr(s.escravo)
        checa(not (modo[3] & termios.ICANON) and not (modo[3] & termios.ECHO), "modo cru enquanto le")
        checa(modo != s.original, "termios mudou durante a leitura")
        s.envia(b" ")
        s.espera_barra("24/200")
        s.envia(b"b")
        s.espera_barra("1/200")
        s.envia(b"j")
        s.espera_barra("2/200")
        s.envia(b"k")
        s.espera_barra("1/200")
        s.envia(b"G")
        s.espera_barra("178/200")
        s.envia(b"g")
        s.espera_barra("1/200")
        s.envia(b"/f150(\r")
        s.espera_barra("150/200")
        s.envia(b"n")
        s.espera("não encontrado".encode())
        s.envia(b"q")
        rc = s.termina()
        checa(rc == 0, "q sai com 0: %s" % rc)
        checa(s.saida.rfind(b"\x1b[?1049l") > s.saida.rfind(b"\x1b[?1049h"), "tela normal restaurada")
        checa(termios.tcgetattr(s.escravo) == s.original, "termios voltou ao original")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_setas_pgdn_esc(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        s.envia(b"\x1b[B")
        s.espera_barra("2/200")
        s.envia(b"\x1bOB")
        s.espera_barra("3/200")
        s.envia(b"\x1b[6~")
        s.espera_barra("26/200")
        s.envia(b"\x1b[5~")
        s.espera_barra("3/200")
        s.envia(b"\x1b[A")
        s.espera_barra("2/200")
        s.envia(b"\x1b[F")
        s.espera_barra("178/200")
        s.envia(b"\x1b[H")
        s.espera_barra("1/200")
        s.envia(b"\r")
        s.espera_barra("2/200")
        s.envia(b"\x1b")
        rc = s.termina()
        checa(rc == 0, "ESC sozinho sai com 0: %s" % rc)
        checa(termios.tcgetattr(s.escravo) == s.original, "termios voltou apos ESC")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_sigterm_restaura(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        checa(termios.tcgetattr(s.escravo) != s.original, "modo cru antes do sinal")
        s.p.send_signal(signal.SIGTERM)
        rc = s.termina()
        checa(rc == -signal.SIGTERM, "SIGTERM: sai pelo sinal (%s)" % rc)
        checa(b"\x1b[?1049l" in s.saida, "SIGTERM restaura tela normal")
        checa(termios.tcgetattr(s.escravo) == s.original, "SIGTERM restaura termios")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_sigint_restaura(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        s.p.send_signal(signal.SIGINT)
        rc = s.termina()
        checa(rc == -signal.SIGINT, "SIGINT: sai pelo sinal (%s)" % rc)
        checa(b"\x1b[?1049l" in s.saida, "SIGINT restaura tela normal")
        checa(termios.tcgetattr(s.escravo) == s.original, "SIGINT restaura termios")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_redesenha_no_sigwinch(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        fcntl.ioctl(s.escravo, termios.TIOCSWINSZ, struct.pack("HHHH", 12, 80, 0, 0))
        s.saida = bytearray()
        s.p.send_signal(signal.SIGWINCH)
        s.espera(b"\x1b[12;1H", 5)
        s.envia(b"q")
        checa(s.termina() == 0, "sai depois do redesenho")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_busca_nao_repete_topo(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        s.envia(b"G")
        s.espera_barra("178/200")
        s.envia(b"/f1(")
        s.envia(b"\r")
        s.espera("não encontrado".encode())
        s.envia(b"g")
        s.espera_barra("1/200")
        s.envia(b"/f20(\r")
        s.espera_barra("20/200")
        s.envia(b"n")
        s.espera("não encontrado".encode())
        s.envia(b"q")
        checa(s.termina() == 0, "sai")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_dois_arquivos_com_inexistente(pasta):
    bom = arquivo(pasta, "bom.py", py_longo(30))
    s = Sessao([os.path.join(pasta, "nao-existe.py"), bom])
    try:
        s.espera_barra("1/", 5)
        checa(b"inexistente" in s.saida, "erro em portugues antes da tela")
        checa(s.saida.find(b"inexistente") < s.saida.find(b"\x1b[?1049h"),
              "erro sai antes de abrir a tela alternativa")
        s.envia(b"q")
        checa(s.termina() == 1, "rc 1 por causa do arquivo inexistente")
        checa(termios.tcgetattr(s.escravo) == s.original, "termios voltou com erro")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_linha_de_100k(pasta):
    conteudo = b"# " + b"x" * (100 * 1024) + b"\nfim = 1\n"
    s = sessao_leitor(pasta, "longa.py", conteudo)
    try:
        s.espera_barra("1/2")
        s.envia(b"G")
        s.espera_barra("1/2")
        s.envia(b"q")
        checa(s.termina() == 0, "linha de 100 KB: sai normal")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_entrada_por_pipe(pasta):
    f = os.path.join(pasta, "pipe.py")
    tuberia_r, tuberia_w = os.pipe()
    os.write(tuberia_w, py_longo(60))
    os.close(tuberia_w)
    s = Sessao(["-l", "py"], stdin=tuberia_r)
    try:
        s.espera_barra("1/60")
        s.envia(b"q")
        checa(s.termina() == 0, "pipe + leitor: sai normal")
    finally:
        os.close(tuberia_r)
        s.fecha()


@teste
@com_pasta
def tela_cheia_nao_abre_leitor(pasta):
    f = arquivo(pasta, "pouco.py", b"def f():\n    return 1\n")
    s = Sessao([f])
    try:
        rc = s.termina()
        checa(rc == 0, "cabe na tela: rc %s" % rc)
        checa(b"\x1b[?1049h" not in s.saida, "sem leitor quando cabe na tela")
        checa(b"\x1b[38;5;141m" in s.saida, "com tty, cores ligadas")
    finally:
        s.fecha()


@teste
@com_pasta
def arquivo_so_de_quebras_abre_rapido(pasta):
    f = arquivo(pasta, "quebras.txt", b"\n" * (8 * 1024 * 1024 - 1))
    s = Sessao([f])
    try:
        t0 = time.monotonic()
        s.espera(b"\x1b[?1049h", 3.0)
        checa(time.monotonic() - t0 < 3.0, "8 MB de quebras: tela alternativa em menos de 3 s")
        s.espera_barra("1/", 3.0)
        s.envia(b"q")
        checa(s.termina() == 0, "sai normal")
    finally:
        s.fecha()


@teste
@com_pasta
def linha_gigante_responde_rapido(pasta):
    conteudo = b"x = '" + b"a" * (8 * 1024 * 1024 - 100) + b"ZZZ'\nfim = 1\n"
    s = Sessao([arquivo(pasta, "longa.js", conteudo)])
    try:
        s.espera_barra("1/2", 5.0)
        t0 = time.monotonic()
        for _ in range(10):
            s.envia(b"j")
            s.drena(0.01)
        s.envia(b"G")
        s.espera(b"bytes]", 3.0)  # marcador no fim da linha cortada, logo acima da ultima
        checa(b"\x1b[38;5;244m" in s.saida, "marcador em cinza (244)")
        for _ in range(10):
            s.envia(b"k")
            s.drena(0.01)
        total = time.monotonic() - t0
        checa(total < 2.0, "j x10 e G+k x10 em %.2f s (limite 2 s)" % total)
        s.envia(b"g/ZZZ\r")
        s.espera("não encontrado".encode(), 3.0)
        s.envia(b"q")
        checa(s.termina() == 0, "sai normal")
    finally:
        s.fecha()


@teste
@com_pasta
def arquivo_e_entrada_vazios(pasta):
    vazio = arquivo(pasta, "vazio.py", b"")
    rc, out, err = roda_pipe([vazio])
    checa(rc == 0 and out == b"" and err == b"", "arquivo vazio: rc %d, err %r" % (rc, err))
    rc, out, err = roda_pipe([], b"")
    checa(rc == 0 and out == b"" and err == b"", "entrada vazia por pipe: rc %d, err %r" % (rc, err))
    rc, out, err = roda_pipe(["-"], b"")
    checa(rc == 0 and out == b"", "entrada vazia com -: rc %d" % rc)
    nulo = os.open(os.devnull, os.O_RDONLY)
    try:
        s = Sessao([vazio], stdin=nulo)
        checa(s.termina() == 0, "arquivo vazio num terminal: sai com 0")
        s.fecha()
        s = Sessao([], stdin=nulo)
        checa(s.termina() == 0, "entrada vazia num terminal: sai com 0")
        s.fecha()
    finally:
        os.close(nulo)


@teste
@com_pasta
def xoff_nao_congela_o_leitor(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        s.envia(b"j")
        s.espera_barra("2/200")
        s.envia(b"\x13")  # XOFF: com IXON ligado, o tty pararia a saida ate um XON
        s.drena(0.1)
        s.envia(b"j")
        s.espera_barra("3/200", 2.0)
        s.envia(b"q")
        checa(s.termina() == 0, "sai normal")
    finally:
        s.fecha()


@teste
@com_pasta
def busca_parte_do_topo_depois_de_rolar(pasta):
    linhas = ["x = %d" % i for i in range(1, 101)]
    linhas[60] = "foo = 1"   # linha 61
    linhas[10] = "bar = 1"   # linha 11, para tras da ultima busca
    s = Sessao([arquivo(pasta, "busca.py", ("\n".join(linhas) + "\n").encode())])
    try:
        s.espera_barra("1/100")
        s.envia(b"/foo\r")
        s.espera_barra("61/100")
        s.envia(b"k" * 55)
        s.espera_barra("6/100")
        s.saida = bytearray()  # so o que vem depois de /bar: a rolagem tambem passou pela linha 11
        s.envia(b"/bar\r")
        s.espera_barra("11/100", 3.0)
        s.envia(b"q")
        checa(s.termina() == 0, "sai normal")
    finally:
        s.fecha()


@teste
@com_pasta
def esc_seguido_de_letra_sai_e_reprocessa(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        s.envia(b"\x1bj")  # ESC + j sem sequencia: ESC sai, e o j nao e engolido
        checa(s.termina() == 0, "ESC sai mesmo com byte seguinte")
        checa(termios.tcgetattr(s.escravo) == s.original, "termios voltou")
    finally:
        s.fecha()


@teste
@com_pasta
def seta_partida_em_duas_leituras(pasta):
    s = sessao_leitor(pasta)
    try:
        s.espera_barra("1/200")
        s.envia(b"j")
        s.espera_barra("2/200")
        s.envia(b"\x1b[")
        s.drena(0.1)  # 100 ms: mais que os 50 ms de ESC sozinho, menos que o limite de sequencia
        s.envia(b"B")
        s.espera_barra("3/200", 2.0)
        s.envia(b"q")
        checa(s.termina() == 0, "sai normal")
    finally:
        s.fecha()


@teste
@com_pasta
def sinais_de_falha_restauram_e_repropagam(pasta):
    for sig in (signal.SIGSEGV, signal.SIGABRT, signal.SIGBUS):
        s = sessao_leitor(pasta)
        try:
            s.espera_barra("1/200")
            s.p.send_signal(sig)
            rc = s.termina()
            checa(rc == -sig, "%s: sai pelo mesmo sinal (%s)" % (signal.Signals(sig).name, rc))
            checa(b"\x1b[?1049l" in s.saida, "%s restaura tela normal" % signal.Signals(sig).name)
            checa(termios.tcgetattr(s.escravo) == s.original, "%s restaura termios" % signal.Signals(sig).name)
        finally:
            s.fecha()


@teste
@com_pasta
def coluna_estreita_esconde_numeros(pasta):
    f = arquivo(pasta, "curto.txt", b"x = 1\n")
    s = Sessao([f], colunas=2)  # o numero de linha (2 colunas) nao cabe: some
    try:
        checa(s.termina() == 0, "sai com 0 numa coluna estreita")
        checa(b"38;5;240" not in s.saida, "numeros escondidos quando nao cabem")
    finally:
        s.fecha()


@teste
@com_pasta
def leitor_em_uma_coluna_nao_quebra(pasta):
    s = Sessao([arquivo(pasta, "muitas.py", py_longo(60))], colunas=1)
    try:
        s.espera(b"\x1b[?1049h", 3.0)
        s.envia(b"/ab\r")
        s.drena(0.2)
        s.envia(b"q")
        checa(s.termina() == 0, "leitor em 1 coluna sai normal")
    finally:
        s.fecha()


def main():
    if not BIN or not os.access(BIN, os.X_OK):
        print("uso: test_zver_programa.py <binario-zver>", file=sys.stderr)
        return 2
    for fn in TESTES:
        try:
            fn()
            print("ok   %s" % fn.__name__)
        except AssertionError as e:
            FALHAS.append(fn.__name__)
            print("FALHA %s: %s" % (fn.__name__, e), file=sys.stderr)
        except Exception as e:  # erro inesperado tambem conta como falha
            FALHAS.append(fn.__name__)
            print("ERRO %s: %r" % (fn.__name__, e), file=sys.stderr)
    if FALHAS:
        print("test_zver_programa: %d falha(s): %s" % (len(FALHAS), ", ".join(FALHAS)), file=sys.stderr)
        return 1
    print("test_zver_programa: %d casos passaram" % len(TESTES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
