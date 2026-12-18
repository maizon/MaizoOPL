#ifndef __PS1SUPPORT_H
#define __PS1SUPPORT_H

#include "iosupport.h"

/* PS1 VCD library built on OPL Daily Builds' ELM/POPStarter launch contract. */
item_list_t *ps1GetObject(int initOnly);
int ps1RuntimeStatus(char *output, int capacity);

#endif
