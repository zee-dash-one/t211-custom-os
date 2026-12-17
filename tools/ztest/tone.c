/* tone: gera PCM S16LE estereo 44100 Hz no stdout (padrao: 440 Hz por 3 s) */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdint.h>
int main(int c,char**v){ double f=c>1?atof(v[1]):440, s=c>2?atof(v[2]):3; int n=(int)(44100*s);
  for(int i=0;i<n;i++){ double env = i<2000? i/2000.0 : (n-i<2000? (n-i)/2000.0 : 1);
    int16_t x=(int16_t)(9000*env*sin(2*M_PI*f*i/44100.0)); int16_t fr[2]={x,x}; fwrite(fr,2,2,stdout);} return 0; }
