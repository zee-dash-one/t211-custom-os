#!/bin/sh
# Volta ao conjunto antigo (painel de texto + zgate + powerkey) e tira o S90zwatcher do boot.
# Uso por SSH (um comando so):   ssh root@<tablet> sh /root/boot-antigo/voltar.sh
# O S90zwatcher vai para /root/boot-novo/ (para voltar ao novo: ver docs/04-testes.md). Nada e apagado.
# O PIN (/etc/zterm) nao e tocado.
D=/root/boot-antigo
[ -x /etc/init.d/S90zwatcher ] && /etc/init.d/S90zwatcher stop
mkdir -p /root/boot-novo
[ -f /etc/init.d/S90zwatcher ] && mv -f /etc/init.d/S90zwatcher /root/boot-novo/S90zwatcher
# se o vigia ja tinha subido o plano B, para antes (sem dois leitores do Power nem dois paineis)
for s in S91zgate S90panel S80powerkey; do [ -x "$D/$s" ] && "$D/$s" stop >/dev/null 2>&1; done
for s in S80powerkey S90panel S91zgate; do cp -f "$D/$s" "/etc/init.d/$s" && chmod 755 "/etc/init.d/$s"; done
for s in S80powerkey S90panel S91zgate; do "/etc/init.d/$s" start >/dev/null 2>&1; done
sync
echo "voltar: conjunto antigo no boot e rodando; S90zwatcher em /root/boot-novo/"
