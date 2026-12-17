/* zgate — vigia do painel: toque no botao CONFIG (canto superior direito,
 * desenhado pelo fbtext [corner]) ou tecla Home abre a tela de Config.
 * Nao faz grab: se um teste estiver com o toque (EVIOCGRAB), o zgate nao recebe nada. */
#include "zfb.h"
int main(void){
  if(loadcal()){ fprintf(stderr,"zgate: sem /etc/touch.conf\n"); return 4; }
  input_open(0x9,0);
  for(;;){ double x,y; int code; int e=wait_ev(3600,&x,&y,&code);
    int go=(e==1 && x>=824 && y<100) || (e==2 && (code==KEY_HOMEPAGE||code==KEY_HOME));
    if(!go) continue;
    input_close();
    if(system("/usr/bin/zcfg-run")!=0){}
    input_open(0x9,0);           /* reabrir descarta o que se acumulou durante a Config */
  }
}
