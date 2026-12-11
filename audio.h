#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>
#include <stddef.h>

/* Sons gerados por um sintetizador proprio (ondas quadradas e triangulares,
 * estilo chiptune). Nao usa arquivos de audio nem bibliotecas externas.
 *
 * No Windows o som sai pela waveOut (winmm, que vem com o sistema). Nas
 * outras plataformas todas as funcoes existem mas nao fazem nada: o jogo
 * funciona normalmente, so que em silencio. */

typedef enum {
    SFX_EAT = 0,
    SFX_LIFE_UP,
    SFX_LIFE_LOST,
    SFX_GAME_OVER,
    SFX_VICTORY,
    SFX_MENU_MOVE,
    SFX_MENU_SELECT,
    SFX_COUNT
} SoundEffect;

/* Abre o dispositivo de audio. Retorna false se nao houver som (outra
 * plataforma, sem placa de som etc.); nesse caso as demais funcoes viram
 * no-ops e o jogo segue em silencio. */
bool audio_init(void);
void audio_shutdown(void);
bool audio_available(void);
/* Bytes dos buffers de audio (0 se nao houver som). */
size_t audio_memory_bytes(void);

/* Toca um efeito (substitui o efeito anterior, se ainda estiver tocando). */
void audio_play(SoundEffect effect);

/* Preferencias do jogador: musica e efeitos ligados/desligados. */
void audio_set_music_enabled(bool enabled);
void audio_set_sfx_enabled(bool enabled);
bool audio_music_enabled(void);
bool audio_sfx_enabled(void);

/* Se a musica deve tocar agora (por exemplo, false durante o Game Over).
 * Pode ser chamado a cada quadro: so age quando o estado muda, e a musica
 * recomeca do inicio quando volta a tocar. */
void audio_set_music_active(bool active);

#endif
