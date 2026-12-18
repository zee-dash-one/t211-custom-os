#ifndef ZCELL_H
#define ZCELL_H
#include <stdint.h>
#include <vterm.h>

/* 1 se a celula e a segunda metade de um caractere largo (libvterm marca chars[0] = (uint32_t)-1
   nas celulas que sobram; o width dessas celulas continua 1, por isso width == 0 nunca serve). */
static inline int zcell_cont(const VTermScreenCell *c)
{
    return c->chars[0] == (uint32_t)-1;
}

#endif
