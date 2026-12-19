/* Teste de compilacao: zsys.h convive com zkbd.h no mesmo programa (sem colisao de nomes).
 * Os dois nomes existem e tem valores diferentes de int (ZS_OK do zkbd, ZN_OK do zsys). */
#include "zkbd.h"
#include "zsys.h"

int main(void)
{
    int s = ZS_OK;
    int n = ZN_OK;
    return (s != n) ? 0 : 1;
}
