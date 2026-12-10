#include "snake.h"

bool snake_occupies_body(const SnakeGame *game, int x, int y, int segment_count);

static uint32_t lcg_next(uint32_t *state) {
    *state = (*state * 1664525u) + 1013904223u;
    return *state;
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
        case DIR_UP:    next.y -= 1; break;
        case DIR_DOWN:  next.y += 1; break;
        case DIR_LEFT:  next.x -= 1; break;
        case DIR_RIGHT: next.x += 1; break;
    }
    return next;
}

static bool is_out_of_bounds(const SnakeGame *game, Point p) {
    return p.x < 0 || p.x >= game->width || p.y < 0 || p.y >= game->height;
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

static void spawn_food(SnakeGame *game) {
    int total_cells = game->width * game->height;
    if (game->length >= total_cells) {
        game->victory = true;
        game->game_over = true;
        return;
    }

    int start = (int)(lcg_next(&game->rng_state) % (uint32_t)total_cells);
    for (int offset = 0; offset < total_cells; offset++) {
        int idx = (start + offset) % total_cells;
        int fx = idx % game->width;
        int fy = idx / game->width;

        if (!snake_occupies_body(game, fx, fy, game->length)) {
            game->food.x = fx;
            game->food.y = fy;
            return;
        }
    }

    game->victory = true;
    game->game_over = true;
}

static bool append_char(char *buf, size_t buf_size, size_t *pos, char ch) {
    if (*pos + 1 >= buf_size) {
        return false;
    }
    buf[(*pos)++] = ch;
    return true;
}

static bool append_border_line(char *buf, size_t buf_size, size_t *pos, int width) {
    if (!append_char(buf, buf_size, pos, '+')) {
        return false;
    }
    for (int x = 0; x < width; x++) {
        if (!append_char(buf, buf_size, pos, '-')) {
            return false;
        }
    }
    return append_char(buf, buf_size, pos, '+') &&
           append_char(buf, buf_size, pos, '\n');
}

void snake_init(SnakeGame *game, int width, int height, uint32_t seed) {
    if (!game) {
        return;
    }

    if (width < 5) width = 5;
    if (height < 5) height = 5;
    if (width > SNAKE_MAX_WIDTH) width = SNAKE_MAX_WIDTH;
    if (height > SNAKE_MAX_HEIGHT) height = SNAKE_MAX_HEIGHT;

    game->width = width;
    game->height = height;
    game->dir = DIR_RIGHT;
    game->dir_queue_count = 0;
    game->dir_queue_head = 0;
    game->score = 0;
    game->paused = false;
    game->game_over = false;
    game->victory = false;
    game->rng_state = (seed == 0u) ? 123456789u : seed;

    int cx = width / 2;
    int cy = height / 2;
    game->length = 3;
    game->head_idx = 0;
    game->body[0] = (Point){ cx, cy };
    game->body[1] = (Point){ cx - 1, cy };
    game->body[2] = (Point){ cx - 2, cy };

    spawn_food(game);
}

void snake_toggle_pause(SnakeGame *game) {
    if (!game || game->game_over) {
        return;
    }
    game->paused = !game->paused;
}

bool snake_queue_direction(SnakeGame *game, Direction next_dir) {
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

bool snake_set_direction(SnakeGame *game, Direction next_dir) {
    return snake_queue_direction(game, next_dir);
}

bool snake_occupies_body(const SnakeGame *game, int x, int y, int segment_count) {
    if (!game || segment_count <= 0) {
        return false;
    }
    if (segment_count > game->length) {
        segment_count = game->length;
    }

    for (int i = 0; i < segment_count; i++) {
        int idx = (game->head_idx - i + SNAKE_MAX_CELLS) % SNAKE_MAX_CELLS;
        if (game->body[idx].x == x && game->body[idx].y == y) {
            return true;
        }
    }
    return false;
}

void snake_step(SnakeGame *game) {
    if (!game || game->game_over || game->paused) {
        return;
    }

    apply_next_queued_direction(game);

    Point head = game->body[game->head_idx];
    Point next = next_point_for_dir(head, game->dir);

    if (is_out_of_bounds(game, next)) {
        game->game_over = true;
        return;
    }

    bool will_eat = (next.x == game->food.x && next.y == game->food.y);
    int check_segments = will_eat ? game->length : (game->length - 1);

    if (snake_occupies_body(game, next.x, next.y, check_segments)) {
        game->game_over = true;
        return;
    }

    int next_head = (game->head_idx + 1) % SNAKE_MAX_CELLS;
    game->body[next_head] = next;
    game->head_idx = next_head;

    if (will_eat) {
        if (game->length < SNAKE_MAX_CELLS) {
            game->length += 1;
        }
        game->score += SNAKE_POINTS_PER_FOOD;
        spawn_food(game);
    }
}

size_t snake_render(const SnakeGame *game, char *out_buf, size_t buf_size) {
    if (!game || !out_buf || buf_size == 0) {
        return 0;
    }

    size_t pos = 0;
    Point head = game->body[game->head_idx];

    if (!append_border_line(out_buf, buf_size, &pos, game->width)) {
        out_buf[pos] = '\0';
        return pos;
    }

    for (int y = 0; y < game->height; y++) {
        if (!append_char(out_buf, buf_size, &pos, '|')) {
            break;
        }
        for (int x = 0; x < game->width; x++) {
            char cell = ' ';
            if (x == head.x && y == head.y) {
                cell = '@';
            } else if (x == game->food.x && y == game->food.y) {
                cell = '*';
            } else if (snake_occupies_body(game, x, y, game->length)) {
                cell = 'o';
            }

            if (!append_char(out_buf, buf_size, &pos, cell)) {
                break;
            }
        }
        if (!append_char(out_buf, buf_size, &pos, '|') ||
            !append_char(out_buf, buf_size, &pos, '\n')) {
            break;
        }
    }

    if (pos + 1 < buf_size) {
        append_border_line(out_buf, buf_size, &pos, game->width);
    }

    out_buf[pos] = '\0';
    return pos;
}