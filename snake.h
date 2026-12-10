#ifndef SNAKE_H
#define SNAKE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SNAKE_MAX_WIDTH       60
#define SNAKE_MAX_HEIGHT      30
#define SNAKE_MAX_CELLS       (SNAKE_MAX_WIDTH * SNAKE_MAX_HEIGHT)
#define SNAKE_DIR_QUEUE_CAP   2
#define SNAKE_POINTS_PER_FOOD 10

typedef enum {
    DIR_UP = 0,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} Direction;

typedef struct {
    int x;
    int y;
} Point;

typedef struct {
    int width;
    int height;
    Point body[SNAKE_MAX_CELLS];
    int length;
    int head_idx;
    Direction dir;
    Direction dir_queue[SNAKE_DIR_QUEUE_CAP];
    int dir_queue_count;
    int dir_queue_head;
    Point food;
    int score;
    bool paused;
    bool game_over;
    bool victory;
    uint32_t rng_state;
} SnakeGame;

void snake_init(SnakeGame *game, int width, int height, uint32_t seed);
void snake_toggle_pause(SnakeGame *game);
bool snake_queue_direction(SnakeGame *game, Direction next_dir);
bool snake_set_direction(SnakeGame *game, Direction next_dir);
void snake_step(SnakeGame *game);
size_t snake_render(const SnakeGame *game, char *out_buf, size_t buf_size);

#endif // SNAKE_H