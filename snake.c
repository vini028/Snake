#include "snake.h"

#include <stdlib.h>
#include <string.h>

enum {
    CELL_EMPTY = 0,
    CELL_SNAKE,
    CELL_WALL,
    CELL_LIFE
};

/* Distancia minima (em passos) entre um obstaculo novo e a cabeca, e
 * quantas celulas a frente da cabeca ficam livres. */
#define SAFE_RADIUS      4
#define SAFE_AHEAD       12
#define MAX_LIFE_ITEMS   4

static uint32_t lcg_next(uint32_t *state) {
    *state = (*state * 1664525u) + 1013904223u;
    return *state;
}

/* Numero em [0, n). Usa os bits altos, que no LCG sao os mais aleatorios. */
static int rand_below(SnakeGame *game, int n) {
    return (int)((lcg_next(&game->rng_state) >> 8) % (uint32_t)n);
}

static bool is_opposite_dir(Direction a, Direction b) {
    return (a == DIR_UP && b == DIR_DOWN) ||
           (a == DIR_DOWN && b == DIR_UP) ||
           (a == DIR_LEFT && b == DIR_RIGHT) ||
           (a == DIR_RIGHT && b == DIR_LEFT);
}

static Point next_point_for_dir(Point origin, Direction dir) {
    Point next = origin;
    switch (dir) {
        case DIR_UP:    next.y--; break;
        case DIR_DOWN:  next.y++; break;
        case DIR_LEFT:  next.x--; break;
        case DIR_RIGHT: next.x++; break;
    }
    return next;
}

static bool in_bounds(const SnakeGame *game, int x, int y) {
    return x >= 0 && x < game->width && y >= 0 && y < game->height;
}

static int cell_at(const SnakeGame *game, int x, int y) {
    return y * game->width + x;
}

static bool is_food(const SnakeGame *game, int x, int y) {
    return game->food.x == x && game->food.y == y;
}

/* Indice no buffer circular do segmento i (0 = cabeca, length-1 = cauda). */
static int segment_index(const SnakeGame *game, int i) {
    return (game->head_idx - i + game->capacity) % game->capacity;
}

static void clamp_size(int *width, int *height) {
    if (*width < SNAKE_MIN_SIZE) *width = SNAKE_MIN_SIZE;
    if (*height < SNAKE_MIN_SIZE) *height = SNAKE_MIN_SIZE;
    if (*width > SNAKE_MAX_WIDTH) *width = SNAKE_MAX_WIDTH;
    if (*height > SNAKE_MAX_HEIGHT) *height = SNAKE_MAX_HEIGHT;
}

static int target_obstacles(int cells) {
    return cells / SNAKE_CELLS_PER_OBSTACLE;
}

static int max_life_items(int cells) {
    int max = 1 + cells / 800;
    return (max > MAX_LIFE_ITEMS) ? MAX_LIFE_ITEMS : max;
}

static Direction reference_direction(const SnakeGame *game) {
    if (game->dir_queue_count > 0) {
        int last_idx = (game->dir_queue_head + game->dir_queue_count - 1) % SNAKE_DIR_QUEUE_CAP;
        return game->dir_queue[last_idx];
    }
    return game->dir;
}

static void apply_next_queued_direction(SnakeGame *game) {
    if (game->dir_queue_count <= 0) {
        return;
    }

    Direction queued = game->dir_queue[game->dir_queue_head];
    game->dir_queue_head = (game->dir_queue_head + 1) % SNAKE_DIR_QUEUE_CAP;
    game->dir_queue_count -= 1;

    if (!is_opposite_dir(game->dir, queued)) {
        game->dir = queued;
    }
}

/* Sorteia uma celula vazia (sem cobra, obstaculo, vida ou comida). */
static bool find_free_cell(SnakeGame *game, int *out_idx) {
    int total = game->width * game->height;
    int start = rand_below(game, total);
    for (int offset = 0; offset < total; offset++) {
        int idx = (start + offset) % total;
        if (game->grid[idx] == CELL_EMPTY &&
            !is_food(game, idx % game->width, idx / game->width)) {
            *out_idx = idx;
            return true;
        }
    }
    return false;
}

static void spawn_food(SnakeGame *game) {
    int idx;
    game->food.x = -1;
    game->food.y = -1;
    if (!find_free_cell(game, &idx)) {
        game->victory = true;
        game->game_over = true;
        return;
    }
    game->food.x = (int16_t)(idx % game->width);
    game->food.y = (int16_t)(idx / game->width);
}

static void spawn_life_item(SnakeGame *game) {
    int idx;
    if (game->life_item_count >= max_life_items(game->width * game->height)) {
        return;
    }
    if (find_free_cell(game, &idx)) {
        game->grid[idx] = CELL_LIFE;
        game->life_item_count++;
    }
}

/* Uma celula pode virar obstaculo se esta livre, longe da cabeca, fora do
 * caminho imediato da cobra e sem encostar (nem na diagonal) em outro
 * obstaculo. Esta ultima regra impede que obstaculos formem areas fechadas
 * onde a comida ficaria inalcancavel. */
static bool obstacle_cell_ok(const SnakeGame *game, int x, int y) {
    if (!in_bounds(game, x, y) ||
        game->grid[cell_at(game, x, y)] != CELL_EMPTY ||
        is_food(game, x, y)) {
        return false;
    }

    Point head = game->body[game->head_idx];
    int dx = x - head.x;
    int dy = y - head.y;
    if (abs(dx) + abs(dy) <= SAFE_RADIUS) {
        return false;
    }
    switch (game->dir) {
        case DIR_RIGHT: if (dy == 0 && dx > 0 && dx <= SAFE_AHEAD) return false; break;
        case DIR_LEFT:  if (dy == 0 && dx < 0 && -dx <= SAFE_AHEAD) return false; break;
        case DIR_DOWN:  if (dx == 0 && dy > 0 && dy <= SAFE_AHEAD) return false; break;
        case DIR_UP:    if (dx == 0 && dy < 0 && -dy <= SAFE_AHEAD) return false; break;
    }

    for (int ny = y - 1; ny <= y + 1; ny++) {
        for (int nx = x - 1; nx <= x + 1; nx++) {
            if (in_bounds(game, nx, ny) && game->grid[cell_at(game, nx, ny)] == CELL_WALL) {
                return false;
            }
        }
    }
    return true;
}

/* Espalha `count` celulas de obstaculo em segmentos retos de 1 a 4 celulas. */
static void add_obstacles(SnakeGame *game, int count) {
    int attempts = count * 20;
    while (count > 0 && attempts-- > 0) {
        int len = 1 + rand_below(game, 4);
        if (len > count) {
            len = count;
        }
        bool horizontal = rand_below(game, 2) == 0;
        int x = rand_below(game, game->width);
        int y = rand_below(game, game->height);

        bool ok = true;
        for (int i = 0; i < len && ok; i++) {
            ok = obstacle_cell_ok(game, horizontal ? x + i : x, horizontal ? y : y + i);
        }
        if (!ok) {
            continue;
        }
        for (int i = 0; i < len; i++) {
            game->grid[cell_at(game, horizontal ? x + i : x, horizontal ? y : y + i)] = CELL_WALL;
        }
        game->obstacle_count += len;
        count -= len;
    }
}

/* Coloca uma cobra de 3 segmentos com a cabeca em (x, y), indo para a direita. */
static void place_snake_at(SnakeGame *game, int x, int y) {
    game->length = 3;
    game->head_idx = 2;
    game->dir = DIR_RIGHT;
    game->dir_queue_count = 0;
    game->dir_queue_head = 0;
    for (int i = 0; i < 3; i++) {
        Point p = { (int16_t)(x - i), (int16_t)y };
        game->body[segment_index(game, i)] = p;
        game->grid[cell_at(game, p.x, p.y)] = CELL_SNAKE;
    }
}

/* Procura um trecho horizontal livre para a cobra (3 celulas) mais `ahead`
 * celulas livres a frente da cabeca. */
static bool find_spawn(SnakeGame *game, int ahead, int *out_x, int *out_y) {
    int total = game->width * game->height;
    int start = rand_below(game, total);
    for (int offset = 0; offset < total; offset++) {
        int idx = (start + offset) % total;
        int hx = idx % game->width;
        int hy = idx / game->width;
        if (hx - 2 < 0 || hx + ahead >= game->width) {
            continue;
        }
        bool ok = true;
        for (int x = hx - 2; x <= hx + ahead && ok; x++) {
            ok = game->grid[cell_at(game, x, hy)] == CELL_EMPTY && !is_food(game, x, hy);
        }
        if (ok) {
            *out_x = hx;
            *out_y = hy;
            return true;
        }
    }
    return false;
}

static bool respawn_snake(SnakeGame *game) {
    for (int i = 0; i < game->length; i++) {
        Point p = game->body[segment_index(game, i)];
        game->grid[cell_at(game, p.x, p.y)] = CELL_EMPTY;
    }

    int x, y;
    if (!find_spawn(game, 4, &x, &y) && !find_spawn(game, 1, &x, &y)) {
        return false;
    }
    place_snake_at(game, x, y);
    return true;
}

static void lose_life(SnakeGame *game) {
    game->lives--;
    if (game->lives <= 0) {
        game->lives = 0;
        game->game_over = true;
        return;
    }
    if (!respawn_snake(game)) {
        game->game_over = true;
        return;
    }
    /* Congela ate o jogador escolher uma direcao (ou apertar P). */
    game->paused = true;
    game->life_lost = true;
}

/* Aloca body/grid novos com exatamente `cells` celulas (grid zerado). */
static bool alloc_buffers(int cells, Point **body, uint8_t **grid) {
    *body = malloc(sizeof(Point) * (size_t)cells);
    *grid = calloc((size_t)cells, 1);
    if (!*body || !*grid) {
        free(*body);
        free(*grid);
        return false;
    }
    return true;
}

bool snake_init(SnakeGame *game, int width, int height, uint32_t seed) {
    if (!game) {
        return false;
    }

    clamp_size(&width, &height);
    int cells = width * height;

    if (cells > game->capacity) {
        Point *body;
        uint8_t *grid;
        if (!alloc_buffers(cells, &body, &grid)) {
            return false;
        }
        free(game->body);
        free(game->grid);
        game->body = body;
        game->grid = grid;
        game->capacity = cells;
    } else {
        memset(game->grid, 0, (size_t)cells);
    }

    game->width = width;
    game->height = height;
    game->score = 0;
    game->lives = SNAKE_START_LIVES;
    game->obstacle_count = 0;
    game->life_item_count = 0;
    game->life_lost = false;
    game->paused = false;
    game->game_over = false;
    game->victory = false;
    game->rng_state = (seed == 0u) ? 123456789u : seed;
    game->food.x = -1;
    game->food.y = -1;

    place_snake_at(game, width / 2, height / 2);
    add_obstacles(game, target_obstacles(cells));
    spawn_food(game);
    spawn_life_item(game);
    return true;
}

bool snake_resize(SnakeGame *game, int width, int height) {
    if (!game || !game->body) {
        return false;
    }

    clamp_size(&width, &height);
    if (width == game->width && height == game->height) {
        return true;
    }

    int cells = width * height;
    /* Precisa caber a cobra inteira e sobrar espaco para a comida. */
    if (game->length >= cells) {
        return false;
    }
    for (int i = 0; i < game->length; i++) {
        Point p = game->body[segment_index(game, i)];
        if (p.x >= width || p.y >= height) {
            return false;
        }
    }

    Point *body;
    uint8_t *grid;
    if (!alloc_buffers(cells, &body, &grid)) {
        return false;
    }

    /* Mantem obstaculos e vidas que continuam dentro do tabuleiro. */
    int copy_w = (width < game->width) ? width : game->width;
    int copy_h = (height < game->height) ? height : game->height;
    int obstacles = 0;
    int lives = 0;
    for (int y = 0; y < copy_h; y++) {
        for (int x = 0; x < copy_w; x++) {
            uint8_t cell = game->grid[cell_at(game, x, y)];
            if (cell == CELL_WALL || cell == CELL_LIFE) {
                grid[y * width + x] = cell;
                if (cell == CELL_WALL) obstacles++; else lives++;
            }
        }
    }

    /* Copia a cobra para o novo buffer: cauda no indice 0, cabeca em length-1. */
    for (int i = 0; i < game->length; i++) {
        Point p = game->body[segment_index(game, i)];
        body[game->length - 1 - i] = p;
        grid[p.y * width + p.x] = CELL_SNAKE;
    }

    free(game->body);
    free(game->grid);
    game->body = body;
    game->grid = grid;
    game->capacity = cells;
    game->head_idx = game->length - 1;
    game->width = width;
    game->height = height;
    game->obstacle_count = obstacles;
    game->life_item_count = lives;

    if (!game->game_over && !in_bounds(game, game->food.x, game->food.y)) {
        spawn_food(game);
    }
    /* Se o mapa cresceu, completa os obstaculos na mesma densidade. */
    int missing = target_obstacles(cells) - game->obstacle_count;
    if (missing > 0 && !game->game_over) {
        add_obstacles(game, missing);
    }
    return true;
}

void snake_free(SnakeGame *game) {
    if (!game) {
        return;
    }
    free(game->body);
    free(game->grid);
    game->body = NULL;
    game->grid = NULL;
    game->capacity = 0;
}

void snake_toggle_pause(SnakeGame *game) {
    if (!game || game->game_over) {
        return;
    }
    game->paused = !game->paused;
    game->life_lost = false;
}

bool snake_set_direction(SnakeGame *game, Direction next_dir) {
    if (!game || game->game_over || game->paused) {
        return false;
    }
    if (game->dir_queue_count >= SNAKE_DIR_QUEUE_CAP) {
        return false;
    }

    Direction ref = reference_direction(game);
    if (next_dir == ref || is_opposite_dir(ref, next_dir)) {
        return false;
    }

    int insert_idx = (game->dir_queue_head + game->dir_queue_count) % SNAKE_DIR_QUEUE_CAP;
    game->dir_queue[insert_idx] = next_dir;
    game->dir_queue_count += 1;
    return true;
}

void snake_step(SnakeGame *game) {
    if (!game || game->game_over || game->paused) {
        return;
    }

    apply_next_queued_direction(game);

    Point head = game->body[game->head_idx];
    Point next = next_point_for_dir(head, game->dir);

    if (!in_bounds(game, next.x, next.y)) {
        lose_life(game);
        return;
    }

    bool will_eat = is_food(game, next.x, next.y);
    int next_cell = cell_at(game, next.x, next.y);

    /* Se nao comer, a cauda sai do lugar neste passo: a cabeca pode entrar nela. */
    int tail_cell = -1;
    if (!will_eat) {
        Point tail = game->body[segment_index(game, game->length - 1)];
        tail_cell = cell_at(game, tail.x, tail.y);
        game->grid[tail_cell] = CELL_EMPTY;
    }

    uint8_t target = game->grid[next_cell];
    if (target == CELL_SNAKE || target == CELL_WALL) {
        if (tail_cell >= 0) {
            game->grid[tail_cell] = CELL_SNAKE;
        }
        lose_life(game);
        return;
    }
    if (target == CELL_LIFE) {
        game->life_item_count--;
        if (game->lives < SNAKE_MAX_LIVES) {
            game->lives++;
        }
    }

    game->head_idx = (game->head_idx + 1) % game->capacity;
    game->body[game->head_idx] = next;
    game->grid[next_cell] = CELL_SNAKE;

    if (will_eat) {
        game->length += 1;
        game->score += SNAKE_POINTS_PER_FOOD;
        spawn_food(game);
        if (!game->game_over && rand_below(game, 100) < SNAKE_LIFE_DROP_CHANCE) {
            spawn_life_item(game);
        }
    }
}

size_t snake_memory_bytes(const SnakeGame *game) {
    if (!game || !game->body) {
        return 0;
    }
    /* body e grid sao alocados com `capacity` celulas cada. */
    return (size_t)game->capacity * (sizeof(Point) + sizeof(uint8_t));
}

SnakeCell snake_cell_at(const SnakeGame *game, int x, int y) {
    if (!game || !game->grid || !in_bounds(game, x, y)) {
        return SNAKE_CELL_EMPTY;
    }

    Point head = game->body[game->head_idx];
    if (x == head.x && y == head.y) {
        return SNAKE_CELL_HEAD;
    }
    if (is_food(game, x, y)) {
        return SNAKE_CELL_FOOD;
    }
    switch (game->grid[cell_at(game, x, y)]) {
        case CELL_SNAKE: return SNAKE_CELL_BODY;
        case CELL_WALL:  return SNAKE_CELL_WALL;
        case CELL_LIFE:  return SNAKE_CELL_LIFE;
        default:         return SNAKE_CELL_EMPTY;
    }
}
