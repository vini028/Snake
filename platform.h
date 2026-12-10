#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>

bool platform_init(void);
void platform_shutdown(void);
int  platform_poll_key(void);   /* retorna -1 se nenhuma tecla foi pressionada */
void platform_sleep_ms(int ms);

#endif