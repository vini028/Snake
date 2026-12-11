#ifndef SNAKE_H
#define SNAKE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SNAKE_MIN_SIZE           5
/* Limite de seguranca (cabe em int16_t). A memoria real e alocada
 * conforme o tamanho do tabuleiro, nao por este limite. */
#define SNAKE_MAX_WIDTH          1000
#define SNAKE_MAX_HEIGHT         500
#define SNAKE_DIR_QUEUE_CAP      2
#define SNAKE_POINTS_PER_FOOD    10

#define SNAKE_START_LIVES        3
#define SNAKE_MAX_LIVES          9
#define SNAKE_CELLS_PER_OBSTACLE 40   /* ~2,5% do mapa vira obstaculo */
#define SNAKE_LIFE_DROP_CHANCE   25   /* % de chance de surgir vida ao comer */

typedef enum {
    DIR_UP = 0,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} Direction;

typedef struct {
    int16_t x;
    int16_t y;
} Point;

/* O que aparece em uma celula do tabuleiro (usado pela renderizacao). */
typedef enum {
    SNAKE_CELL_EMPTY = 0,
    SNAKE_CELL_HEAD,
    SNAKE_CELL_BODY,
    SNAKE_CELL_FOOD,
    SNAKE_CELL_LIFE,
    SNAKE_CELL_WALL,
    SNAKE_CELL_KIND_COUNT
} SnakeCell;

typedef struct {
    int width;
    int height;
    int capacity;        /* celulas alocadas em body/grid (>= width * height) */
    Point *body;         /* buffer circular com os segmentos da cobra */
    uint8_t *grid;       /* conteudo de cada celula: vazio, cobra, obstaculo, vida */
    int length;
    int head_idx;
    Direction dir;
    Direction dir_queue[SNAKE_DIR_QUEUE_CAP];
    int dir_queue_count;
    int dir_queue_head;
    Point food;
    int score;
    int lives;
    int obstacle_count;
    int life_item_count;
    bool life_lost;      /* acabou de perder uma vida: aguardando o jogador */
    bool paused;
    bool game_over;
    bool victory;
    uint32_t rng_state;
} SnakeGame;

/* O SnakeGame deve ser zerado (= {0}) antes do primeiro snake_init. */
bool snake_init(SnakeGame *game, int width, int height, uint32_t seed);
/* Muda o tamanho do tabuleiro mantendo a partida. Retorna false (sem
 * alterar nada) se a cobra nao couber no novo tamanho ou faltar memoria. */
bool snake_resize(SnakeGame *game, int width, int height);
void snake_free(SnakeGame *game);
void snake_toggle_pause(SnakeGame *game);
/* Enfileira a proxima direcao (fila de 2). Ignora repeticao da direcao atual
 * e inversao de 180 graus; retorna false se o comando foi descartado. */
bool snake_set_direction(SnakeGame *game, Direction next_dir);
void snake_step(SnakeGame *game);
/* Bytes alocados para o tabuleiro (corpo da cobra + grid). */
size_t snake_memory_bytes(const SnakeGame *game);
/* Conteudo da celula (x, y). Fora do tabuleiro retorna SNAKE_CELL_EMPTY. */
SnakeCell snake_cell_at(const SnakeGame *game, int x, int y);

#endif // SNAKE_H
