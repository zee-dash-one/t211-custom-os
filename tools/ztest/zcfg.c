/* zcfg — tela de Configuracoes > Diagnostico do Z-Watcher.
 * Grade de 10 testes com estado (ok / falhou / nao testado / requer Android).
 * Toque abre o teste; testes subjetivos perguntam "Funcionou?" e guardam a
 * resposta com a data em /var/lib/ztest/<teste>. Bateria, Wi-Fi e Bluetooth
 * abrem telas de valores ao vivo. Sai por SAIR, Voltar, Home ou 2 min parado.
 * Bloco TECLADO (embaixo): vibrar= e numfmt= de /etc/zterm/zterm.conf, e PIN (troca):
 * sai com codigo 3. Quem chama e o zwatcher (Tela Dispositivo): ele mostra a tela de PIN em modo troca e volta
 * a tela inicial. No conjunto antigo (plano B), o zcfg-run roda zterm-run trocar-pin e reabre a tela.
 * Botao TELA (ao lado do titulo): "apaga em N min" ou "sempre ligada" (tela_ligada= em /etc/zwatcher.conf, mesma
 * regra de leitura do zwatcher, zwconf). O zwatcher rele o arquivo quando a Config sai. Teste: ZCFG_ZWCONF troca
 * o caminho (o zwatcher-test passa o conf de teste). */
#include "zfb.h"
#include "zconf.h"
#include "znumst.h"
#include "zvib.h"
#include "zwconf.h"
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>

#define ST "/var/lib/ztest/"
#define LOGF "/var/log/ztest.log"
#define IDLE 120
#define IN_MASK 0x9            /* event0 (toque, Menu, Voltar) + event8 (Home, volume). Power fica livre. */

static const char *NAME[10]={"touch","tela","botoes","vibracao","sensores","bateria","wifi","bluetooth","som","microfone"};
static const char *LABEL[10]={"Touch","Tela","Botões","Vibração","Sensores","Bateria","Wi-Fi","Bluetooth","Som","Microfone"};
static const char *CMD[10]={"/usr/bin/ztouch draw","/usr/bin/zhw tela","/usr/bin/zhw botoes","/usr/bin/zhw vibra","/usr/bin/zhw sensores",0,0,0,0,0};
static unsigned char *badges;                 /* 5 faixas 156x26 BGRX: ok, falhou, nao testado, requer Android, rodando */
enum { B_OK, B_FAIL, B_NONE, B_ANDROID, B_RUN };

static int tx(int i){ return 24+(i%5)*196; }
static int ty(int i){ return 136+(i/5)*184; }

/* ---- utilidades ---- */
static void sh1(const char*cmd,char*out,int n){ out[0]=0; FILE*p=popen(cmd,"r"); if(!p)return;
  if(!fgets(out,n,p)) out[0]=0; pclose(p); size_t k=strlen(out); while(k&&(out[k-1]=='\n'||out[k-1]=='\r')) out[--k]=0; }
static void today(char*b){ time_t t=time(0); strftime(b,8,"%d/%m",localtime(&t)); }
static void save_state(int i,const char*st){ mkdir("/var/lib",0755); mkdir(ST,0755); char p[96],d[8]; snprintf(p,sizeof p,ST "%s",NAME[i]);
  today(d); FILE*f=fopen(p,"w"); if(f){ fprintf(f,"%s %s\n",st,d); fclose(f);} }
static int read_state(int i,char*date){ char p[96],st[16]=""; date[0]=0; snprintf(p,sizeof p,ST "%s",NAME[i]);
  FILE*f=fopen(p,"r"); if(!f) return B_NONE; if(fscanf(f,"%15s %7s",st,date)<1){fclose(f);return B_NONE;} fclose(f);
  return !strcmp(st,"ok")?B_OK:!strcmp(st,"falhou")?B_FAIL:B_NONE; }
static int pid_alive(const char*pidfile){ long p=rdint(pidfile); return p>0 && kill((pid_t)p,0)==0; }
static int wifi_ok(void){ char b[64]; sh1("wpa_cli -i wlan0 status 2>/dev/null | sed -n 's/^wpa_state=//p'",b,sizeof b); return !strcmp(b,"COMPLETED"); }
static int bat_ok(void){ return rdint("/sys/class/power_supply/battery/capacity")>=0 && pid_alive("/var/run/chargectl.pid"); }

static void put_badge(int x,int y,int k){ if(!badges)return; for(int r=0;r<26;r++) memcpy(fb+(y+r)*stride+x*4,badges+(k*26+r)*156*4,156*4); }
static void tile_state(int i){
  int k; char date[16]="";
  if(i>=8) k=B_ANDROID;
  else if(i==5){ k=bat_ok()?B_OK:B_FAIL; strcpy(date,"ao vivo"); }
  else if(i==6){ k=wifi_ok()?B_OK:B_FAIL; strcpy(date,"ao vivo"); }
  else k=read_state(i,date);
  restore(tx(i)+16,ty(i)+104,156,58);
  put_badge(tx(i)+16,ty(i)+104,k);
  if(date[0]) drawmono(tx(i)+16,ty(i)+132,date,119,115,141);
}
static void kb_block(void);
static void tela_btn(void);
static void draw_main(void){ loadbg("cfg_main.raw"); for(int i=0;i<10;i++) tile_state(i); tela_btn(); kb_block(); }

/* roda um teste em tela cheia: solta a entrada (o filho faz o proprio grab) e retoma depois */
static int run_child(const char*cmd){
  input_close();
  char c[256]; snprintf(c,sizeof c,"echo \"== zcfg: %s ==\" >>" LOGF "; %s >>" LOGF " 2>&1",cmd,cmd);
  int rc=system(c);
  input_open(IN_MASK,getenv("ZCFG_NOGRAB")?0:1);
  return rc;
}

/* "Funcionou?" -> 1 sim, 0 nao, -1 pulou */
static int ask(int i){
  loadbg("cfg_confirm.raw");
  int w=monow(LABEL[i]); drawmono((SW-w)/2,196,LABEL[i],182,164,236);
  double x,y; int code;
  for(;;){ int e=wait_ev(60,&x,&y,&code); if(!e) return -1;
    if(e==2){ if(code==KEY_HOMEPAGE||code==KEY_HOME||code==KEY_BACK) return -1; continue; }
    if(in(x,y,196,250,300,160)){ vib(40); return 1; }
    if(in(x,y,528,250,300,160)){ vib(40); return 0; }
    if(is_sair(x,y)) return -1; }
}

/* ---- bloco TECLADO (rodape): 4 controles; Som travado ("requer áudio") ---- */
#define ZTERM_CONF "/etc/zterm/zterm.conf"
#define KB_X 24
#define KB_Y 500
#define KB_W 776                 /* ate 800: o SAIR comeca em 808 */
#define KB_H 96
#define KB_BTN_Y 536
#define KB_BTN_W 186
#define KB_BTN_H 56
enum { KB_VIB, KB_FMT, KB_PIN, KB_SOM, KB_N };
static int kvib = 1, kfmt;       /* kfmt: 1 = PT-BR */
static char kmsg[64];            /* erro de gravacao (vermelho); vazio = nada */
static int want_pin;             /* 1 = saiu para a troca de PIN (codigo 3) */
static int kmsg_ok;              /* aviso verde (PIN trocado) em vez de vermelho */
static int kmsg_on;              /* aviso do resultado da troca: some em 3 s ou no proximo toque */

static int kb_at(double x,double y){
  for(int k=0;k<KB_N;k++) if(in(x,y,KB_X+k*(KB_BTN_W+10),KB_BTN_Y,KB_BTN_W,KB_BTN_H)) return k;
  return -1; }
static void kb_reload(void){ kvib=zvib_conf_load(ZTERM_CONF); kfmt=znum_conf_fmt(ZTERM_CONF)==ZF_PTBR; }
static void kb_block(void){
  const unsigned char*c=bg+(590*SW+5)*4;                      /* cor lisa do fundo, a mesma do canto */
  for(int y=KB_Y;y<KB_Y+KB_H;y++) for(int x=KB_X;x<KB_X+KB_W;x++){ unsigned char*p=fb+y*stride+x*4; p[0]=c[0]; p[1]=c[1]; p[2]=c[2]; }
  drawmono(KB_X,KB_Y+6,"TECLADO",119,115,141);
  if(kmsg[0]){ if(kmsg_ok) drawmono(KB_X+monow("TECLADO")+28,KB_Y+6,kmsg,117,196,183);
    else drawmono(KB_X+monow("TECLADO")+28,KB_Y+6,kmsg,255,138,125); }
  const char *n[KB_N]={"Vibrar","Formato","PIN","Som"}, *v[KB_N];
  v[KB_VIB]=kvib?"ligado":"desligado"; v[KB_FMT]=kfmt?"PT-BR":"ISO"; v[KB_PIN]="trocar"; v[KB_SOM]="requer áudio";
  for(int k=0;k<KB_N;k++){
    int x=KB_X+k*(KB_BTN_W+10), som=k==KB_SOM;
    if(som) tile(x,KB_BTN_Y,KB_BTN_W,KB_BTN_H,133,129,150,0);
    else tile(x,KB_BTN_Y,KB_BTN_W,KB_BTN_H,182,164,236,0);
    int tr=som?133:232, tg=som?129:230, tb=som?150:240;
    drawmono(x+9,KB_BTN_Y+4,n[k],tr,tg,tb);     /* 2 linhas: a de baixo termina antes da borda (56 px) */
    drawmono(x+9,KB_BTN_Y+24,v[k],tr,tg,tb);
  }
}
/* grava em zterm.conf e relê do arquivo: a tela mostra o que ficou gravado */
static void kb_set(const char*key,const char*val){
  if(zconf_set(ZTERM_CONF,key,val)!=0){ snprintf(kmsg,sizeof kmsg,"não gravei /etc/zterm/zterm.conf"); kmsg_ok=0; kmsg_on=0; }
  else { kmsg[0]=0; kmsg_on=0; }
  kb_reload();
}
/* resultado da troca de PIN (zcfg-run passa o codigo do zterm): 0 ok; 1 cancelado (nada); outro = falha com motivo */
static void kb_aviso(int code){
  kmsg[0]=0; kmsg_on=0; kmsg_ok=0;
  if(code==1) return;
  if(code==0){ snprintf(kmsg,sizeof kmsg,"PIN trocado"); kmsg_ok=1; }
  else if(code==2) snprintf(kmsg,sizeof kmsg,"PIN não foi trocado: tempo esgotado");
  else if(code==3) snprintf(kmsg,sizeof kmsg,"PIN não foi trocado: não gravei o novo");
  else if(code==4) snprintf(kmsg,sizeof kmsg,"PIN não foi trocado: sem escrita");
  else if(code==5) snprintf(kmsg,sizeof kmsg,"PIN não foi trocado: não consegui ler o PIN");
  else snprintf(kmsg,sizeof kmsg,"PIN não foi trocado (código %d)",code);
  kmsg_on=1;
}
static void kb_tap(int k){
  if(k==KB_VIB){ int nv=!kvib; kb_set("vibrar",nv?"1":"0"); if(nv && kvib) vib(30); }
  else if(k==KB_FMT){ int nf=!kfmt; kb_set("numfmt",nf?"ptbr":"iso"); }
  else if(k==KB_PIN){ vib(30); want_pin=1; }
  kb_block();
}

/* ---- botao TELA (ao lado do titulo Diagnostico): tela_ligada= em /etc/zwatcher.conf ---- */
#define TL_X 652
#define TL_Y 70
#define TL_W 340                 /* termina com a grade (992); "Tela: apaga em 120 min" = 22 x 14 px */
#define TL_H 50
static int tlig, tmin = 5;
static const char *zw_conf(void){ const char *p=getenv("ZCFG_ZWCONF"); return p&&*p?p:"/etc/zwatcher.conf"; }
static void tela_reload(void){ tlig=zw_tela_ligada(zw_conf()); tmin=zw_tela_min(zw_conf()); }
/* texto do botao: o que vale hoje */
static void tela_txt(char*b,size_t n){
  if(tlig) snprintf(b,n,"Tela: sempre ligada");
  else if(tmin==0) snprintf(b,n,"Tela: nunca apaga");
  else snprintf(b,n,"Tela: apaga em %d min",tmin); }
static void tela_btn(void){
  char t[40];
  restore(TL_X,TL_Y,TL_W,TL_H);
  tile(TL_X,TL_Y,TL_W,TL_H,182,164,236,0);
  tela_txt(t,sizeof t);
  drawmono(TL_X+(TL_W-monow(t))/2,TL_Y+(TL_H-MH)/2,t,232,230,240);
}
static int tela_at(double x,double y){ return in(x,y,TL_X,TL_Y,TL_W,TL_H); }
/* alterna e rele do arquivo: o botao mostra o que ficou gravado; falha aparece em vermelho no rodape */
static void tela_tap(void){
  if(zw_grava_tela_ligada(zw_conf(),!tlig)!=0){ snprintf(kmsg,sizeof kmsg,"não gravei %s",zw_conf()); kmsg_ok=0; kmsg_on=0; }
  else { kmsg[0]=0; kmsg_on=0; }
  tela_reload();
  tela_btn();
  kb_block();
}

/* ---- telas de valores ao vivo ---- */
enum { WHITE, GREEN, AMBER, RED, GRAY };
static const unsigned char COL[5][3]={{232,230,240},{117,196,183},{210,175,95},{255,138,125},{133,129,150}};
static void row(int r,const char*v,int c){ restore(270,150+r*56,720,40); drawmono(280,155+r*56,v,COL[c][0],COL[c][1],COL[c][2]); }

static void fill_bat(void){
  const char*B="/sys/class/power_supply/battery/"; char p[96],v[96];
  #define RD(f) (snprintf(p,sizeof p,"%s%s",B,f), rdint(p))
  long cap=RD("capacity"), cur=RD("current_now"), temp=RD("temp"), slate=RD("batt_slate_mode");
  long hi=-1,lo=-1; FILE*f=fopen("/etc/chargectl.conf","r"); if(f){ char l[128]; while(fgets(l,sizeof l,f)){ if(!strncmp(l,"HIGH=",5)) hi=atol(l+5); if(!strncmp(l,"LOW=",4)) lo=atol(l+4);} fclose(f); }
  int run=pid_alive("/var/run/chargectl.pid");
  snprintf(v,sizeof v,"%ld %%",cap); row(0,v,cap<=20?RED:WHITE);
  if(slate==1) row(1,"segurando a carga (faixa 80/60)",AMBER);
  else if(cur>0) row(1,"carregando",GREEN); else row(1,"na bateria",WHITE);
  snprintf(v,sizeof v,"%+ld mA",cur); row(2,v,WHITE);
  snprintf(v,sizeof v,"%.1f °C",temp/10.0); row(3,v,temp>450?RED:WHITE);
  if(hi>0) snprintf(v,sizeof v,"para em %ld %%, volta a carregar em %ld %%",hi,lo); else strcpy(v,"sem /etc/chargectl.conf");
  row(4,v,WHITE);
  row(5,run?"ativo":"parado",run?GREEN:RED);
}
static void fill_wifi(void){
  char st[64],ssid[96],rs[32],ip[64],ts[64],v[128];
  sh1("wpa_cli -i wlan0 status 2>/dev/null | sed -n 's/^wpa_state=//p'",st,sizeof st);
  sh1("wpa_cli -i wlan0 status 2>/dev/null | sed -n 's/^ssid=//p'",ssid,sizeof ssid);
  sh1("wpa_cli -i wlan0 signal_poll 2>/dev/null | sed -n 's/^RSSI=//p'",rs,sizeof rs);
  sh1("ip -4 addr show wlan0 2>/dev/null | awk '/inet /{print $2}'",ip,sizeof ip);
  sh1("tailscale --socket=/var/run/tailscale/tailscaled.sock ip -4 2>/dev/null | head -1",ts,sizeof ts);
  int ok=!strcmp(st,"COMPLETED");
  row(0,ok?"conectado":(st[0]?st:"desligado"),ok?GREEN:RED);
  row(1,ssid[0]?ssid:"—",WHITE);
  if(rs[0]){ int r=atoi(rs); const char*q=r>=-55?"ótimo":r>=-67?"bom":r>=-75?"ok":"fraco";
    snprintf(v,sizeof v,"%d dBm (%s)",r,q); row(2,v,r>=-67?GREEN:AMBER); } else row(2,"—",GRAY);
  row(3,ip[0]?ip:"—",WHITE);
  row(4,ts[0]?ts:"fora da tailnet",ts[0]?GREEN:AMBER);
}
static char bt_msg[96]="";
static void fill_bt(void){
  char pw[32],nm[64],pa[160],co[160],v[160];
  int up=pid_alive("/var/run/bluetoothd.pid");
  if(!up){ row(0,"bluetoothd parado",RED); for(int r=1;r<5;r++) row(r,"—",GRAY); return; }
  sh1("bluetoothctl show 2>/dev/null | sed -n 's/^\\tPowered: //p'",pw,sizeof pw);
  sh1("bluetoothctl show 2>/dev/null | sed -n 's/^\\tName: //p'",nm,sizeof nm);
  sh1("bluetoothctl devices Paired 2>/dev/null | cut -d' ' -f3- | tr '\\n' ',' | sed 's/,$//;s/,/, /g'",pa,sizeof pa);
  sh1("bluetoothctl devices Connected 2>/dev/null | cut -d' ' -f3- | tr '\\n' ',' | sed 's/,$//;s/,/, /g'",co,sizeof co);
  row(0,!strcmp(pw,"yes")?"ligado":"desligado",!strcmp(pw,"yes")?GREEN:RED);
  row(1,nm[0]?nm:"—",WHITE);
  row(2,pa[0]?pa:"nenhum",WHITE);
  row(3,co[0]?co:"nenhum",co[0]?GREEN:GRAY);
  if(bt_msg[0]) row(4,bt_msg,WHITE);
  else { snprintf(v,sizeof v,"%s",pid_alive("/var/run/bluealsa.pid")?"pronto pra tocar (bluealsa)":"bluealsa parado"); row(4,v,GRAY); }
}

/* 5=bateria 6=wifi 7=bluetooth. Retorna quando o usuario volta. */
static void info(int i){
  const char*bgf=i==5?"cfg_bat.raw":i==6?"cfg_wifi.raw":"cfg_bt.raw";
  loadbg(bgf); bt_msg[0]=0;
  time_t last=0, t0=time(0); double x,y; int code;
  for(;;){
    if(time(0)-last>=2){ if(i==5) fill_bat(); else if(i==6) fill_wifi(); else fill_bt(); last=time(0); }
    int e=wait_ev(1,&x,&y,&code);
    if(time(0)-t0>IDLE) return;
    if(!e) continue;
    t0=time(0);
    if(e==2){ if(code==KEY_HOMEPAGE||code==KEY_HOME||code==KEY_BACK) return; continue; }
    if(is_sair(x,y)) return;
    if(i==7 && in(x,y,552,524,240,60)){
      vib(40); strcpy(bt_msg,"conectando e tocando..."); row(4,bt_msg,AMBER);
      char out[96]; sh1("/usr/bin/zbt-bip 2>>" LOGF,out,sizeof out);
      snprintf(bt_msg,sizeof bt_msg,"%s",out[0]?out:"falhou (sem resposta)");
      fill_bt();
      int a=ask(7); if(a>=0) save_state(7,a?"ok":"falhou");
      loadbg(bgf); last=0; bt_msg[0]=0;
    }
  }
}

int main(int argc,char**argv){
  int aviso=-1;                                             /* --aviso N: resultado da troca de PIN (zcfg-run) */
  if(argc>=3 && !strcmp(argv[1],"--aviso")) aviso=atoi(argv[2]);
  if(loadcal()){ fprintf(stderr,"sem /etc/touch.conf\n"); return 4; }
  if(fb_open()) return 1;
  gm=loada8("mono22.a8",(95+19)*MW*MH);
  FILE*f=fopen(SHARE "cfg_badges.raw","rb"); if(f){ badges=malloc(5*26*156*4); if(fread(badges,1,5*26*156*4,f)!=5*26*156*4){free(badges);badges=0;} fclose(f); }
  input_open(IN_MASK,getenv("ZCFG_NOGRAB")?0:1);
  kb_reload();
  tela_reload();
  if(aviso>=0) kb_aviso(aviso);
  draw_main();
  double x,y; int code;
  for(;;){
    int e=wait_ev(kmsg_on?3:IDLE,&x,&y,&code);
    if(!e && kmsg_on){ kmsg_on=0; kmsg[0]=0; kb_block(); continue; }   /* aviso da troca: 3 s */
    if(!e) break;                                            /* 2 min parado: volta ao painel */
    if(kmsg_on){ kmsg_on=0; kmsg[0]=0; kb_block(); }         /* qualquer toque apaga o aviso */
    if(e==2){ if(code==KEY_HOMEPAGE||code==KEY_HOME||code==KEY_BACK) break; continue; }   /* Voltar: tela inicial */
    if(is_sair(x,y)) break;
    if(tela_at(x,y)){ vib(30); tela_tap(); continue; }
    int hit=-1; for(int i=0;i<10;i++) if(in(x,y,tx(i),ty(i),184,168)) hit=i;
    if(hit<0){ int k=kb_at(x,y); if(k==KB_SOM) continue; if(k>=0){ kb_tap(k); if(want_pin) break; } continue; }
    vib(30);
    if(hit>=8){ continue; }                                  /* Som/Mic: requer config do Android */
    if(hit>=5){ info(hit); draw_main(); continue; }
    put_badge(tx(hit)+16,ty(hit)+104,B_RUN);
    usleep(150000);
    run_child(CMD[hit]);
    int a=ask(hit); if(a>=0) save_state(hit,a?"ok":"falhou");
    draw_main();
  }
  input_close();
  return want_pin?3:0;
}
