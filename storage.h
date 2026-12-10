#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>

int  storage_load_high_score(const char *path);
bool storage_save_high_score(const char *path, int high_score);

#endif