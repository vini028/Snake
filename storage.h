#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>

int  storage_load_high_score(const char *path);
bool storage_save_high_score(const char *path, int high_score);

/* Preferencias do jogador. */
typedef struct {
    bool music;   /* musica de fundo ligada */
    bool sfx;     /* efeitos sonoros ligados */
} Settings;

/* Valores usados quando o arquivo nao existe ou nao tem a opcao. */
Settings storage_default_settings(void);

/* Le o arquivo de configuracoes (texto, uma opcao "chave=valor" por linha).
 * Opcoes ausentes, invalidas ou desconhecidas ficam com o valor padrao, entao
 * um arquivo antigo ou corrompido nunca impede o jogo de abrir. */
Settings storage_load_settings(const char *path);
bool storage_save_settings(const char *path, const Settings *settings);

#endif
