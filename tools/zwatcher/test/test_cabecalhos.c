/* Teste de compilacao: zsys.h convive com zkbd.h no mesmo programa (sem colisao de nomes).
 * Os dois nomes existem e tem valores diferentes de int (ZS_OK do zkbd, ZN_OK do zsys). */
#include "zkbd.h"
#include "zsys.h"
#include "zestado.h"

int main(void)
{
    int s = ZS_OK;
    int n = ZN_OK;
    ze_estado est = ZE_INICIO;   /* zestado.h tambem convive com zkbd.h */
    return (s != n && est == ZE_INICIO) ? 0 : 1;
}
