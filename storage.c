#include "storage.h"
#include <stdio.h>

int storage_load_high_score(const char *path) {
    if (!path) {
        return 0;
    }

    FILE *fp = fopen(path, "r");
    if (!fp) {
        return 0;
    }

    int value = 0;
    if (fscanf(fp, "%d", &value) != 1 || value < 0) {
        value = 0;
    }

    fclose(fp);
    return value;
}

bool storage_save_high_score(const char *path, int high_score) {
    if (!path || high_score < 0) {
        return false;
    }

    char tmp_path[512];
    int written = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    if (written <= 0 || (size_t)written >= sizeof(tmp_path)) {
        return false;
    }

    FILE *fp = fopen(tmp_path, "w");
    if (!fp) {
        return false;
    }

    if (fprintf(fp, "%d\n", high_score) < 0) {
        fclose(fp);
        remove(tmp_path);
        return false;
    }

    if (fclose(fp) != 0) {
        remove(tmp_path);
        return false;
    }

#ifdef _WIN32
    remove(path);
#endif
    if (rename(tmp_path, path) != 0) {
        remove(tmp_path);
        return false;
    }

    return true;
}