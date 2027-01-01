/*
 * zpowerd — Servidor HTTP mínimo para ligar (WoL) e desligar (power-gate SSH)
 * um servidor na LAN a partir do tablet T211 pela Tailnet.
 *
 * Sem dependências externas, compilado estaticamente para ARMv7 musl.
 * Toda configuração sensível (token, MAC, IP, chave SSH) fica em /etc/zpowerd.conf.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_REQ_BYTES 8192
#define MAX_OUT_BYTES 1024
#define AUTH_MAX_FAILS 5
#define AUTH_LOCK_SECS 30

typedef struct {
    char listen_host[64];
    int  listen_port;
    char token[128];
    char target_name[64];
    char target_ip[64];
    int  target_port;
    char target_mac[32];
    uint8_t mac_bytes[6];
    char wol_iface[32];
    char wol_bcast[64];
    char ssh_user[64];
    char ssh_key[256];
    char ssh_bin[128];
    char ether_wake_bin[128];
} Config;

static volatile sig_atomic_t g_stop = 0;
static int g_auth_fails = 0;
static time_t g_lock_until = 0;

static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
}

static void trim_eol(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static int parse_mac(const char *str, uint8_t out[6]) {
    unsigned int b[6];
    if (sscanf(str, "%2x:%2x:%2x:%2x:%2x:%2x",
               &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
        return -1;
    }
    for (int i = 0; i < 6; i++) {
        if (b[i] > 0xFF) return -1;
        out[i] = (uint8_t)b[i];
    }
    return 0;
}

static int load_config(const char *path, Config *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->listen_host, sizeof(cfg->listen_host), "0.0.0.0");
    cfg->listen_port = 8765;
    snprintf(cfg->target_name, sizeof(cfg->target_name), "servidor");
    cfg->target_port = 22;
    snprintf(cfg->wol_iface, sizeof(cfg->wol_iface), "wlan0");
    snprintf(cfg->wol_bcast, sizeof(cfg->wol_bcast), "192.168.2.255");
    snprintf(cfg->ssh_bin, sizeof(cfg->ssh_bin), "/usr/bin/dbclient");
    snprintf(cfg->ether_wake_bin, sizeof(cfg->ether_wake_bin), "/usr/sbin/ether-wake");

    FILE *fp = fopen(path, "r");
    if (!fp) {
        fprintf(stderr, "zpowerd: nao consegui abrir %s: %s\n", path, strerror(errno));
        return -1;
    }
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        trim_eol(line);
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0' || *p == '#') continue;
        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = p;
        char *v = eq + 1;
        trim_eol(k);
        while (*v == ' ' || *v == '\t') v++;

        if (strcmp(k, "LISTEN_HOST") == 0) snprintf(cfg->listen_host, sizeof(cfg->listen_host), "%s", v);
        else if (strcmp(k, "LISTEN_PORT") == 0) cfg->listen_port = atoi(v);
        else if (strcmp(k, "TOKEN") == 0) snprintf(cfg->token, sizeof(cfg->token), "%s", v);
        else if (strcmp(k, "TARGET_NAME") == 0) snprintf(cfg->target_name, sizeof(cfg->target_name), "%s", v);
        else if (strcmp(k, "TARGET_IP") == 0) snprintf(cfg->target_ip, sizeof(cfg->target_ip), "%s", v);
        else if (strcmp(k, "TARGET_PORT") == 0) cfg->target_port = atoi(v);
        else if (strcmp(k, "TARGET_MAC") == 0) snprintf(cfg->target_mac, sizeof(cfg->target_mac), "%s", v);
        else if (strcmp(k, "WOL_IFACE") == 0) snprintf(cfg->wol_iface, sizeof(cfg->wol_iface), "%s", v);
        else if (strcmp(k, "WOL_BCAST") == 0) snprintf(cfg->wol_bcast, sizeof(cfg->wol_bcast), "%s", v);
        else if (strcmp(k, "SSH_USER") == 0) snprintf(cfg->ssh_user, sizeof(cfg->ssh_user), "%s", v);
        else if (strcmp(k, "SSH_KEY") == 0) snprintf(cfg->ssh_key, sizeof(cfg->ssh_key), "%s", v);
        else if (strcmp(k, "SSH_BIN") == 0) snprintf(cfg->ssh_bin, sizeof(cfg->ssh_bin), "%s", v);
        else if (strcmp(k, "ETHER_WAKE_BIN") == 0) snprintf(cfg->ether_wake_bin, sizeof(cfg->ether_wake_bin), "%s", v);
    }
    fclose(fp);

    if (strlen(cfg->token) < 8) {
        fprintf(stderr, "zpowerd: TOKEN ausente ou curto (<8 chars)\n");
        return -1;
    }
    if (cfg->target_ip[0] == '\0') {
        fprintf(stderr, "zpowerd: TARGET_IP ausente\n");
        return -1;
    }
    if (parse_mac(cfg->target_mac, cfg->mac_bytes) != 0) {
        fprintf(stderr, "zpowerd: TARGET_MAC invalido\n");
        return -1;
    }
    if (cfg->listen_port < 1 || cfg->listen_port > 65535) {
        fprintf(stderr, "zpowerd: LISTEN_PORT invalido\n");
        return -1;
    }
    return 0;
}

static bool ct_equal(const char *a, const char *b) {
    size_t la = strlen(a);
    size_t lb = strlen(b);
    size_t maxl = la > lb ? la : lb;
    unsigned char diff = (unsigned char)(la ^ lb);
    for (size_t i = 0; i < maxl; i++) {
        unsigned char ca = (i < la) ? (unsigned char)a[i] : 0;
        unsigned char cb = (i < lb) ? (unsigned char)b[i] : 0;
        diff |= (unsigned char)(ca ^ cb);
    }
    return diff == 0;
}

static int run_cmd_capture(char *const argv[], int timeout_ms, char *out, size_t out_sz) {
    if (out_sz > 0) out[0] = '\0';
    int pfd[2];
    if (pipe(pfd) != 0) return -1;

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            close(devnull);
        }
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execv(argv[0], argv);
        _exit(127);
    }

    close(pfd[1]);
    int fl = fcntl(pfd[0], F_GETFL, 0);
    if (fl >= 0) fcntl(pfd[0], F_SETFL, fl | O_NONBLOCK);

    size_t total = 0;
    struct timespec t0, now;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    bool timed_out = false;

    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &now);
        long elapsed_ms = (now.tv_sec - t0.tv_sec) * 1000L + (now.tv_nsec - t0.tv_nsec) / 1000000L;
        int remain = timeout_ms - (int)elapsed_ms;
        if (remain <= 0) {
            timed_out = true;
            break;
        }
        struct pollfd fds[1];
        fds[0].fd = pfd[0];
        fds[0].events = POLLIN;
        int pr = poll(fds, 1, remain > 250 ? 250 : remain);
        if (pr > 0) {
            char buf[256];
            ssize_t r = read(pfd[0], buf, sizeof(buf));
            if (r > 0) {
                if (out_sz > 1 && total < out_sz - 1) {
                    size_t copy = (size_t)r;
                    if (copy > (out_sz - 1 - total)) copy = out_sz - 1 - total;
                    memcpy(out + total, buf, copy);
                    total += copy;
                    out[total] = '\0';
                }
            } else if (r == 0) {
                break;
            }
        } else if (pr == 0) {
            int st = 0;
            if (waitpid(pid, &st, WNOHANG) == pid) {
                char buf[256];
                ssize_t r;
                while ((r = read(pfd[0], buf, sizeof(buf))) > 0) {
                    if (out_sz > 1 && total < out_sz - 1) {
                        size_t copy = (size_t)r;
                        if (copy > (out_sz - 1 - total)) copy = out_sz - 1 - total;
                        memcpy(out + total, buf, copy);
                        total += copy;
                        out[total] = '\0';
                    }
                }
                close(pfd[0]);
                if (WIFEXITED(st)) return WEXITSTATUS(st);
                return -1;
            }
        }
    }

    close(pfd[0]);
    if (timed_out) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return -2;
    }
    int st = 0;
    if (waitpid(pid, &st, 0) < 0) return -1;
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    return -1;
}

static bool tcp_probe(const char *ip, int port, int timeout_ms) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;

    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, ip, &sa.sin_addr) != 1) {
        close(fd);
        return false;
    }

    int rc = connect(fd, (struct sockaddr *)&sa, sizeof(sa));
    if (rc == 0) {
        close(fd);
        return true;
    }
    if (errno != EINPROGRESS) {
        close(fd);
        return false;
    }

    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLOUT;
    int pr = poll(&pfd, 1, timeout_ms);
    bool ok = false;
    if (pr > 0) {
        int err = 0;
        socklen_t len = sizeof(err);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) {
            ok = true;
        }
    }
    close(fd);
    return ok;
}

static int send_wol_udp(const Config *cfg) {
    uint8_t pkt[102];
    memset(pkt, 0xFF, 6);
    for (int i = 0; i < 16; i++) {
        memcpy(pkt + 6 + i * 6, cfg->mac_bytes, 6);
    }

    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return -1;
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(9);
    if (inet_pton(AF_INET, cfg->wol_bcast, &sa.sin_addr) != 1) {
        sa.sin_addr.s_addr = INADDR_BROADCAST;
    }

    int ok = 0;
    for (int i = 0; i < 3; i++) {
        if (sendto(fd, pkt, sizeof(pkt), 0, (struct sockaddr *)&sa, sizeof(sa)) == (ssize_t)sizeof(pkt)) {
            ok++;
        }
        struct timespec ts = {0, 40000000L};
        nanosleep(&ts, NULL);
    }
    close(fd);
    return ok > 0 ? 0 : -1;
}

static int do_wake(const Config *cfg, char *msg, size_t msg_sz) {
    int r1 = send_wol_udp(cfg);
    int r2 = -1;
    char ew_out[256] = {0};
    if (access(cfg->ether_wake_bin, X_OK) == 0) {
        char *argv[] = {
            (char *)cfg->ether_wake_bin,
            "-i", (char *)cfg->wol_iface,
            (char *)cfg->target_mac,
            NULL
        };
        r2 = run_cmd_capture(argv, 3000, ew_out, sizeof(ew_out));
    }
    if (r1 == 0 || r2 == 0) {
        snprintf(msg, msg_sz, "Pacote magico Wake-on-LAN enviado para %s (UDP=%s, ether-wake=%s)",
                 cfg->target_name, r1 == 0 ? "ok" : "erro", r2 == 0 ? "ok" : "n/a");
        return 0;
    }
    snprintf(msg, msg_sz, "Falha ao enviar Wake-on-LAN");
    return -1;
}

static int run_power_gate(const Config *cfg, const char *cmd, char *out, size_t out_sz) {
    if (cfg->ssh_user[0] == '\0' || cfg->ssh_key[0] == '\0') {
        snprintf(out, out_sz, "SSH_USER/SSH_KEY nao configurados");
        return -1;
    }
    char target[160];
    snprintf(target, sizeof(target), "%s@%s", cfg->ssh_user, cfg->target_ip);
    char *argv[] = {
        (char *)cfg->ssh_bin,
        "-i", (char *)cfg->ssh_key,
        "-I", "8",
        target,
        (char *)cmd,
        NULL
    };
    int rc = run_cmd_capture(argv, 6000, out, out_sz);
    trim_eol(out);
    return rc;
}

static int read_small_file(const char *path, char *buf, size_t sz) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    if (!fgets(buf, (int)sz, f)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    trim_eol(buf);
    return 0;
}

static void json_escape(const char *src, char *dst, size_t dst_sz) {
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 2 < dst_sz; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\') {
            if (j + 2 >= dst_sz) break;
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c == '\n') {
            if (j + 2 >= dst_sz) break;
            dst[j++] = '\\';
            dst[j++] = 'n';
        } else if (c == '\r' || c == '\t') {
            dst[j++] = ' ';
        } else if (c >= 0x20) {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

static void send_all(int fd, const char *data, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t w = send(fd, data + off, len - off, 0);
        if (w <= 0) break;
        off += (size_t)w;
    }
}

static void send_response(int fd, int status, const char *reason, const char *ctype, const char *body) {
    size_t blen = strlen(body);
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\n"
        "Referrer-Policy: no-referrer\r\n"
        "Connection: close\r\n"
        "\r\n",
        status, reason, ctype, blen);
    if (hlen > 0) send_all(fd, hdr, (size_t)hlen);
    if (blen > 0) send_all(fd, body, blen);
}

static const char INDEX_HTML[] =
"<!doctype html><html lang='pt-BR'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Controle de Energia — Homelab</title>"
"<style>"
":root{--bg:#0b1017;--card:#141c27;--bd:#233042;--txt:#e8eef6;--mut:#8fa3b8;--ok:#22c55e;--err:#ef4444;--warn:#f59e0b}"
"*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--txt);padding:16px;display:flex;justify-content:center}"
".wrap{width:100%;max-width:440px}.card{background:var(--card);border:1px solid var(--bd);border-radius:16px;padding:18px;margin-bottom:14px}"
"h1{margin:0 0 6px;font-size:1.25rem}p.sub{margin:0;color:var(--mut);font-size:.9rem}"
".row{display:flex;align-items:center;justify-content:space-between;gap:10px}"
".badge{padding:6px 12px;border-radius:999px;font-weight:700;font-size:.85rem;background:#1e293b;color:var(--mut)}"
".badge.on{background:rgba(34,197,94,.16);color:#4ade80;border:1px solid rgba(34,197,94,.4)}"
".badge.off{background:rgba(239,68,68,.16);color:#f87171;border:1px solid rgba(239,68,68,.4)}"
".meta{margin-top:12px;font-size:.85rem;color:var(--mut);display:flex;flex-direction:column;gap:4px}"
".sched{margin-top:10px;padding:10px 12px;border-radius:10px;background:rgba(245,158,11,.15);border:1px solid rgba(245,158,11,.4);color:#fcd34d;font-size:.9rem;display:none}"
"button{width:100%;border:0;border-radius:12px;padding:14px 16px;font-size:1rem;font-weight:600;cursor:pointer;color:#fff;transition:opacity .15s}"
"button:disabled{opacity:.45;cursor:not-allowed}"
".btn-wake{background:#16a34a;margin-bottom:10px}"
".btn-off{background:#dc2626}"
".btn-sec{background:#253245;color:var(--txt)}"
".btn-warn{background:#b45309;margin-top:8px}"
".grid{display:grid;grid-template-columns:repeat(4,1fr);gap:8px;margin-top:10px}"
".grid button{padding:10px 6px;font-size:.85rem;background:#1e293b}"
"input{width:100%;padding:12px;border-radius:10px;border:1px solid var(--bd);background:#0d141e;color:var(--txt);font-size:1rem;margin:10px 0}"
".log{font-family:ui-monospace,monospace;font-size:.82rem;background:#090e14;border:1px solid var(--bd);border-radius:10px;padding:10px;min-height:46px;color:#cbd5e1;white-space:pre-wrap;word-break:break-word}"
".confirm{margin-top:10px;padding:12px;border-radius:12px;background:rgba(239,68,68,.12);border:1px solid rgba(239,68,68,.45);display:none}"
".confirm .btns{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:10px}"
".foot{text-align:center;font-size:.8rem;color:var(--mut)}.foot a{color:var(--mut)}"
"</style></head><body><div class='wrap'>"
"<div class='card'><div class='row'><div><h1 id='tname'>Homelab</h1><p class='sub'>Ponte de energia via T211</p></div>"
"<span id='badge' class='badge'>...</span></div>"
"<div class='meta'><span id='bat'>Tablet: --</span><span id='ts'>Atualizado: --</span></div>"
"<div id='sched' class='sched'></div></div>"
"<div id='authCard' class='card' style='display:none'><h1>Acesso protegido</h1>"
"<p class='sub'>Digite ou cole a chave de acesso para liberar os comandos.</p>"
"<input id='tokIn' type='password' placeholder='Chave de acesso' autocomplete='current-password'>"
"<button class='btn-wake' id='btnLogin'>Entrar</button></div>"
"<div id='ctrlCard' class='card' style='display:none'>"
"<button class='btn-wake' id='btnWake'>Ligar servidor (Wake-on-LAN)</button>"
"<button class='btn-off' id='btnOffAsk'>Desligar servidor agora</button>"
"<div id='confirmBox' class='confirm'><strong>Confirmar desligamento imediato?</strong>"
"<div class='btns'><button class='btn-sec' id='btnNo'>Voltar</button><button class='btn-off' id='btnOffGo'>Sim, desligar</button></div></div>"
"<p class='sub' style='margin-top:14px'>Ou agendar desligamento:</p>"
"<div class='grid'><button data-min='5'>5 min</button><button data-min='15'>15 min</button><button data-min='30'>30 min</button><button data-min='60'>60 min</button></div>"
"<button class='btn-warn' id='btnCancel' style='display:none'>Cancelar desligamento agendado</button>"
"<button class='btn-sec' id='btnRef' style='margin-top:10px'>Atualizar status</button>"
"</div>"
"<div class='card'><div class='log' id='log'>Pronto.</div></div>"
"<div class='foot'><a href='#' id='logout'>Esquecer chave neste navegador</a></div>"
"</div><script>"
"const K='zpower_token';const $=id=>document.getElementById(id);"
"if(location.hash.startsWith('#token=')){localStorage.setItem(K,decodeURIComponent(location.hash.slice(7)));history.replaceState(null,'',location.pathname);}"
"const tok=()=>localStorage.getItem(K)||'';"
"const log=m=>{$('log').textContent=new Date().toLocaleTimeString('pt-BR')+' — '+m;};"
"async function api(path,method='GET'){"
"const r=await fetch(path,{method,headers:{'X-Power-Token':tok()}});"
"if(r.status===401){showAuth();throw new Error('Chave invalida ou ausente');}"
"if(r.status===429){throw new Error('Muitas tentativas. Aguarde 30s.');}"
"const j=await r.json();if(!r.ok)throw new Error(j.message||('HTTP '+r.status));return j;}"
"function showAuth(){$('authCard').style.display='block';$('ctrlCard').style.display='none';$('badge').className='badge';$('badge').textContent='BLOQUEADO';}"
"function showCtrl(){$('authCard').style.display='none';$('ctrlCard').style.display='block';}"
"async function refresh(){if(!tok()){showAuth();return;}try{const s=await api('/api/status');showCtrl();"
"$('tname').textContent=s.target||'Homelab';"
"$('badge').className='badge '+(s.online?'on':'off');$('badge').textContent=s.online?'ONLINE':'OFFLINE';"
"$('bat').textContent='Tablet T211: bateria '+(s.tablet_battery>=0?s.tablet_battery+'% ('+s.tablet_power+')':'--');"
"$('ts').textContent='Atualizado: '+new Date().toLocaleTimeString('pt-BR');"
"if(s.scheduled){$('sched').style.display='block';$('sched').textContent='Agendado: '+s.scheduled;$('btnCancel').style.display='block';}"
"else{$('sched').style.display='none';$('btnCancel').style.display='none';}"
"}catch(e){log('Erro: '+e.message);}}"
"$('btnLogin').onclick=()=>{const v=$('tokIn').value.trim();if(!v)return;localStorage.setItem(K,v);$('tokIn').value='';refresh();};"
"$('logout').onclick=e=>{e.preventDefault();localStorage.removeItem(K);showAuth();log('Chave removida deste navegador.');};"
"$('btnRef').onclick=()=>{log('Consultando...');refresh();};"
"$('btnWake').onclick=async()=>{try{log('Enviando Wake-on-LAN...');const r=await api('/api/wake','POST');log(r.message);setTimeout(refresh,4000);setTimeout(refresh,12000);}catch(e){log('Erro: '+e.message);}};"
"$('btnOffAsk').onclick=()=>{$('confirmBox').style.display='block';};"
"$('btnNo').onclick=()=>{$('confirmBox').style.display='none';};"
"$('btnOffGo').onclick=async()=>{$('confirmBox').style.display='none';try{log('Enviando desligamento...');const r=await api('/api/shutdown?minutes=0','POST');log(r.message);setTimeout(refresh,5000);}catch(e){log('Erro: '+e.message);}};"
"document.querySelectorAll('.grid button').forEach(b=>b.onclick=async()=>{const m=b.dataset.min;try{log('Agendando desligamento em '+m+' min...');const r=await api('/api/shutdown?minutes='+m,'POST');log(r.message);refresh();}catch(e){log('Erro: '+e.message);}});"
"$('btnCancel').onclick=async()=>{try{log('Cancelando agendamento...');const r=await api('/api/cancel','POST');log(r.message);refresh();}catch(e){log('Erro: '+e.message);}};"
"refresh();setInterval(()=>{if(tok()&&!document.hidden)refresh();},15000);"
"</script></body></html>";

static int extract_header(const char *req, const char *name, char *val, size_t val_sz) {
    size_t nlen = strlen(name);
    const char *p = strstr(req, "\r\n");
    if (!p) return -1;
    p += 2;
    while (*p && !(p[0] == '\r' && p[1] == '\n')) {
        const char *eol = strstr(p, "\r\n");
        if (!eol) break;
        if ((size_t)(eol - p) > nlen && p[nlen] == ':') {
            bool match = true;
            for (size_t i = 0; i < nlen; i++) {
                if (tolower((unsigned char)p[i]) != tolower((unsigned char)name[i])) {
                    match = false;
                    break;
                }
            }
            if (match) {
                const char *v = p + nlen + 1;
                while (v < eol && (*v == ' ' || *v == '\t')) v++;
                size_t vlen = (size_t)(eol - v);
                if (vlen >= val_sz) vlen = val_sz - 1;
                memcpy(val, v, vlen);
                val[vlen] = '\0';
                return 0;
            }
        }
        p = eol + 2;
    }
    return -1;
}

static int parse_minutes_query(const char *path) {
    const char *q = strchr(path, '?');
    if (!q) return 0;
    const char *m = strstr(q + 1, "minutes=");
    if (!m) return 0;
    m += 8;
    if (!isdigit((unsigned char)*m)) return -1;
    char *end = NULL;
    long v = strtol(m, &end, 10);
    if (end == m || (*end != '\0' && *end != '&')) return -1;
    if (v < 0 || v > 1440) return -1;
    return (int)v;
}

static void handle_client(int cfd, const Config *cfg) {
    struct timeval tv = {3, 0};
    setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    tv.tv_sec = 5;
    setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    char req[MAX_REQ_BYTES];
    size_t got = 0;
    while (got < sizeof(req) - 1) {
        ssize_t r = recv(cfd, req + got, sizeof(req) - 1 - got, 0);
        if (r <= 0) break;
        got += (size_t)r;
        req[got] = '\0';
        if (strstr(req, "\r\n\r\n")) break;
    }
    if (got == 0) return;

    char method[16] = {0}, path[256] = {0};
    if (sscanf(req, "%15s %255s", method, path) != 2) {
        send_response(cfd, 400, "Bad Request", "application/json", "{\"ok\":false,\"message\":\"requisicao invalida\"}");
        return;
    }

    if (strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
        send_response(cfd, 200, "OK", "text/html; charset=utf-8", INDEX_HTML);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/healthz") == 0) {
        send_response(cfd, 200, "OK", "text/plain; charset=utf-8", "ok\n");
        return;
    }

    if (strncmp(path, "/api/", 5) == 0) {
        time_t now = time(NULL);
        if (g_lock_until > now) {
            send_response(cfd, 429, "Too Many Requests", "application/json",
                          "{\"ok\":false,\"message\":\"bloqueado temporariamente por tentativas invalidas\"}");
            return;
        }
        char tok[160] = {0};
        if (extract_header(req, "X-Power-Token", tok, sizeof(tok)) != 0 || !ct_equal(tok, cfg->token)) {
            g_auth_fails++;
            if (g_auth_fails >= AUTH_MAX_FAILS) {
                g_lock_until = now + AUTH_LOCK_SECS;
                g_auth_fails = 0;
            }
            send_response(cfd, 401, "Unauthorized", "application/json",
                          "{\"ok\":false,\"message\":\"nao autorizado\"}");
            return;
        }
        g_auth_fails = 0;
    }

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/status") == 0) {
        bool online = tcp_probe(cfg->target_ip, cfg->target_port, 1200);
        char sched_raw[256] = {0}, sched_esc[512] = {0}, name_esc[128] = {0};
        if (online) {
            run_power_gate(cfg, "show", sched_raw, sizeof(sched_raw));
        }
        int bat = -1;
        char bbuf[64] = {0}, pbuf[64] = "desconhecido", p_esc[128] = {0};
        if (read_small_file("/sys/class/power_supply/battery/capacity", bbuf, sizeof(bbuf)) == 0) {
            bat = atoi(bbuf);
        }
        read_small_file("/sys/class/power_supply/battery/status", pbuf, sizeof(pbuf));
        long uptime_s = 0;
        char ubuf[64] = {0};
        if (read_small_file("/proc/uptime", ubuf, sizeof(ubuf)) == 0) {
            uptime_s = atol(ubuf);
        }
        json_escape(cfg->target_name, name_esc, sizeof(name_esc));
        json_escape(sched_raw, sched_esc, sizeof(sched_esc));
        json_escape(pbuf, p_esc, sizeof(p_esc));

        char body[1024];
        snprintf(body, sizeof(body),
                 "{\"ok\":true,\"target\":\"%s\",\"online\":%s,\"scheduled\":\"%s\","
                 "\"tablet_battery\":%d,\"tablet_power\":\"%s\",\"tablet_uptime_s\":%ld}",
                 name_esc, online ? "true" : "false", sched_esc, bat, p_esc, uptime_s);
        send_response(cfd, 200, "OK", "application/json; charset=utf-8", body);
        return;
    }

    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/wake") == 0) {
        char msg[256] = {0}, msg_esc[512] = {0}, body[640];
        int rc = do_wake(cfg, msg, sizeof(msg));
        json_escape(msg, msg_esc, sizeof(msg_esc));
        snprintf(body, sizeof(body), "{\"ok\":%s,\"message\":\"%s\"}", rc == 0 ? "true" : "false", msg_esc);
        send_response(cfd, rc == 0 ? 200 : 500, rc == 0 ? "OK" : "Internal Server Error",
                      "application/json; charset=utf-8", body);
        return;
    }

    if (strcmp(method, "POST") == 0 &&
        (strcmp(path, "/api/shutdown") == 0 || strncmp(path, "/api/shutdown?", 14) == 0)) {
        int mins = parse_minutes_query(path);
        if (mins < 0) {
            send_response(cfd, 400, "Bad Request", "application/json; charset=utf-8",
                          "{\"ok\":false,\"message\":\"minutos invalidos (use 0..1440)\"}");
            return;
        }
        char cmd[32];
        if (mins == 0) snprintf(cmd, sizeof(cmd), "off");
        else snprintf(cmd, sizeof(cmd), "off %d", mins);

        char out[MAX_OUT_BYTES] = {0}, out_esc[MAX_OUT_BYTES * 2] = {0}, body[MAX_OUT_BYTES * 2 + 128];
        int rc = run_power_gate(cfg, cmd, out, sizeof(out));
        if (out[0] == '\0') snprintf(out, sizeof(out), rc == 0 ? "comando enviado" : "falha ao contatar servidor");
        json_escape(out, out_esc, sizeof(out_esc));
        snprintf(body, sizeof(body), "{\"ok\":%s,\"message\":\"%s\"}", rc == 0 ? "true" : "false", out_esc);
        send_response(cfd, rc == 0 ? 200 : 502, rc == 0 ? "OK" : "Bad Gateway",
                      "application/json; charset=utf-8", body);
        return;
    }

    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/cancel") == 0) {
        char out[MAX_OUT_BYTES] = {0}, out_esc[MAX_OUT_BYTES * 2] = {0}, body[MAX_OUT_BYTES * 2 + 128];
        int rc = run_power_gate(cfg, "cancel", out, sizeof(out));
        if (out[0] == '\0') snprintf(out, sizeof(out), rc == 0 ? "agendamento cancelado" : "falha ao contatar servidor");
        json_escape(out, out_esc, sizeof(out_esc));
        snprintf(body, sizeof(body), "{\"ok\":%s,\"message\":\"%s\"}", rc == 0 ? "true" : "false", out_esc);
        send_response(cfd, rc == 0 ? 200 : 502, rc == 0 ? "OK" : "Bad Gateway",
                      "application/json; charset=utf-8", body);
        return;
    }

    send_response(cfd, 404, "Not Found", "application/json; charset=utf-8",
                  "{\"ok\":false,\"message\":\"rota nao encontrada\"}");
}

int main(int argc, char **argv) {
    const char *cfg_path = "/etc/zpowerd.conf";
    if (argc >= 3 && strcmp(argv[1], "--config") == 0) {
        cfg_path = argv[2];
    }

    Config cfg;
    if (load_config(cfg_path, &cfg) != 0) return 1;

    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    int sfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sfd < 0) {
        perror("socket");
        return 1;
    }
    int yes = 1;
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)cfg.listen_port);
    if (inet_pton(AF_INET, cfg.listen_host, &sa.sin_addr) != 1) {
        fprintf(stderr, "zpowerd: LISTEN_HOST invalido: %s\n", cfg.listen_host);
        close(sfd);
        return 1;
    }
    if (bind(sfd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        perror("bind");
        close(sfd);
        return 1;
    }
    if (listen(sfd, 16) != 0) {
        perror("listen");
        close(sfd);
        return 1;
    }

    fprintf(stderr, "zpowerd: escutando em %s:%d (alvo=%s)\n",
            cfg.listen_host, cfg.listen_port, cfg.target_name);
    fflush(stderr);

    while (!g_stop) {
        struct pollfd pfd;
        pfd.fd = sfd;
        pfd.events = POLLIN;
        int pr = poll(&pfd, 1, 1000);
        if (pr <= 0) continue;
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) continue;
        handle_client(cfd, &cfg);
        close(cfd);
    }

    close(sfd);
    return 0;
}
