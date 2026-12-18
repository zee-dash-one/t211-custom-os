#!/usr/bin/env python3
# Guarda dos roteiros de aparelho: com /etc/zterm/pin PREEXISTENTE, o roteiro para antes de qualquer
# comando remoto de escrita, remocao ou kill (so a propria checagem da guarda pode sair ao aparelho).
# Simula o aparelho com um ssh falso no PATH que registra o comando remoto e responde "PIN existe".
# Uso: test_dev_guard.py [roteiro.sh ...]   (sem argumentos: todos os dev_*.sh do diretorio test/)
import glob, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ZKBD = os.path.dirname(HERE)
GUARD = "test -e /etc/zterm/pin"
FAKE = '''#!/bin/sh
for a; do last="$a"; done
printf '%s\\n' "$last" >> "$DEVGUARD_LOG"
cat >/dev/null 2>&1 || true
case "$last" in *"test -e /etc/zterm/pin"*)
  case "$DEVGUARD_MODE" in
    pin) echo PIN_SIM; exit 0 ;;      # PIN existe
    falha) exit 255 ;;                # ssh falhou (nao e "sem PIN")
    *) exit 0 ;;                      # resposta vazia: nao e SEM_PIN explicito
  esac ;;
esac
exit 0
'''


def run(script, tmp, mode):
    fake_dir = os.path.join(tmp, "bin")
    os.makedirs(fake_dir, exist_ok=True)
    ssh = os.path.join(fake_dir, "ssh")
    with open(ssh, "w") as f:
        f.write(FAKE)
    os.chmod(ssh, 0o755)
    log = os.path.join(tmp, "remoto.log")
    open(log, "w").close()
    env = dict(os.environ, PATH=fake_dir + os.pathsep + os.environ.get("PATH", ""), DEVGUARD_LOG=log, DEVGUARD_MODE=mode)
    p = subprocess.run(["sh", script], cwd=ZKBD, env=env, stdin=subprocess.DEVNULL,
                       capture_output=True, text=True, timeout=600)
    with open(log, encoding="utf-8") as f:
        cmds = [c for c in f.read().split("\n") if c]
    bad = [c for c in cmds if "test -e /etc/zterm/pin" not in c]
    return p.returncode, cmds, bad


MODES = ("pin", "falha", "vazio")


def main(argv):
    scripts = argv or sorted(glob.glob(os.path.join(HERE, "dev_*.sh")))
    falhas = 0
    # o aceite do terminal (Tarefa 12) tem de estar coberto por esta guarda
    if not argv and not any(os.path.basename(s) == "dev_aceite.sh" for s in scripts):
        print("FALHOU: dev_aceite.sh nao esta na lista de roteiros de aparelho")
        falhas += 1
    for s in scripts:
        for mode in MODES:
            with tempfile.TemporaryDirectory() as tmp:
                rc, cmds, bad = run(os.path.abspath(s), tmp, mode)
            nome = os.path.basename(s)
            # fail-closed: so SEM_PIN explicito libera o roteiro; qualquer outra resposta para antes
            if bad or rc == 0:
                falhas += 1
                print("FALHOU %s [%s]: rc=%d, comandos remotos alem da guarda: %s" % (nome, mode, rc, bad[:4]))
            else:
                print("ok %s [%s]: rc=%d, so a guarda (%d comando)" % (nome, mode, rc, len(cmds)))
    if falhas:
        print("test_dev_guard: %d caso(s) mexem no aparelho sem SEM_PIN explicito" % falhas)
        return 1
    print("test_dev_guard: todos os roteiros param sem SEM_PIN explicito (PIN, ssh falho, resposta vazia)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
