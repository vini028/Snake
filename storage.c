#include "storage.h"
#include <stdio.h>
#include <string.h>

/* Grava `text` em `path` de forma atomica: escreve num arquivo temporario e
 * so entao o renomeia por cima do original. Se algo falhar no meio, o
 * arquivo antigo continua intacto. */
static bool write_file_atomic(const char *path, const char *text) {
    char tmp_path[512];
    int written = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    if (written <= 0 || (size_t)written >= sizeof(tmp_path)) {
        return false;
    }

    FILE *fp = fopen(tmp_path, "w");
    if (!fp) {
        return false;
    }

    if (fputs(text, fp) < 0) {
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

    char text[32];
    snprintf(text, sizeof(text), "%d\n", high_score);
    return write_file_atomic(path, text);
}

Settings storage_default_settings(void) {
    Settings settings = { true, true };
    return settings;
}

/* Aceita "1"/"0" e tambem "true"/"false", "on"/"off" para quem editar a mao. */
static bool parse_bool(const char *value, bool *out) {
    if (strcmp(value, "1") == 0 || strcmp(value, "true") == 0 || strcmp(value, "on") == 0) {
        *out = true;
        return true;
    }
    if (strcmp(value, "0") == 0 || strcmp(value, "false") == 0 || strcmp(value, "off") == 0) {
        *out = false;
        return true;
    }
    return false;
}

Settings storage_load_settings(const char *path) {
    Settings settings = storage_default_settings();
    if (!path) {
        return settings;
    }

    FILE *fp = fopen(path, "r");
    if (!fp) {
        return settings;
    }

    char line[128];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        const char *key = line;
        const char *value = eq + 1;

        bool flag;
        if (!parse_bool(value, &flag)) {
            continue;
        }
        if (strcmp(key, "music") == 0) {
            settings.music = flag;
        } else if (strcmp(key, "sfx") == 0) {
            settings.sfx = flag;
        }
    }

    fclose(fp);
    return settings;
}

bool storage_save_settings(const char *path, const Settings *settings) {
    if (!path || !settings) {
        return false;
    }

    char text[64];
    snprintf(text, sizeof(text), "music=%d\nsfx=%d\n", settings->music ? 1 : 0, settings->sfx ? 1 : 0);
    return write_file_atomic(path, text);
}
