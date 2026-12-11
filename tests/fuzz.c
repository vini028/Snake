/*
 * Teste automatico (fuzz) da logica do jogo em snake.c.
 *
 * Joga centenas de partidas com quatro estrategias de jogador:
 *   - aleatoria: vira para direcoes aleatorias (morre cedo, testa colisoes);
 *   - gulosa 80% / 98%: na maior parte dos passos segue a comida, evitando
 *     bater e entrar em regioes menores que a cobra (testa cobras longas);
 *   - gulosa mini: 100% gulosa em tabuleiros pequenos (testa a vitoria).
 * Os tabuleiros tambem sao redimensionados aleatoriamente. Apos cada evento
 * (comer, morrer, pegar vida, redimensionar) e a cada 16 passos, confere que
 * o estado interno continua consistente:
 *   - o grid tem exatamente `length` celulas de cobra, `obstacle_count`
 *     obstaculos e `life_item_count` itens de vida;
 *   - todo segmento da cobra esta dentro do tabuleiro e marcado no grid;
 *   - a comida esta dentro do tabuleiro e numa celula livre;
 *   - as vidas ficam entre 0 e SNAKE_MAX_LIVES;
 *   - os obstaculos nunca fecham areas inalcancaveis;
 *   - snake_cell_at (usada para desenhar) concorda com o grid.
 *
 * Ao final, exige uma cobertura minima: cobra de pelo menos 60 segmentos,
 * 2000 comidas na estrategia gulosa 98% e ao menos uma vitoria.
 *
 * O gerador aleatorio e proprio e de semente fixa, entao o resultado e
 * identico em qualquer plataforma. Retorna 0 se tudo passou e 1 se alguma
 * verificacao falhou. Veja o README para compilar.
 */
#include "snake.h"
#include <stdio.h>
#include <stdlib.h>

/* Valores das celulas do grid (espelham o enum interno de snake.c). */
#define CELL_SNAKE 1
#define CELL_WALL  2
#define CELL_LIFE  3

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; if (fails < 20) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static void verify(const SnakeGame *g, const char *ctx) {
    int snake = 0, walls = 0, lives = 0;
    for (int i = 0; i < g->width * g->height; i++) {
        if (g->grid[i] == CELL_SNAKE) snake++;
        else if (g->grid[i] == CELL_WALL) walls++;
        else if (g->grid[i] == CELL_LIFE) lives++;
    }
    CHECK(snake == g->length, "%s: snake cells %d != length %d", ctx, snake, g->length);
    CHECK(walls == g->obstacle_count, "%s: walls %d != %d", ctx, walls, g->obstacle_count);
    CHECK(lives == g->life_item_count, "%s: lives %d != %d", ctx, lives, g->life_item_count);
    for (int i = 0; i < g->length; i++) {
        Point p = g->body[(g->head_idx - i + g->capacity) % g->capacity];
        CHECK(p.x >= 0 && p.x < g->width && p.y >= 0 && p.y < g->height, "%s: seg out", ctx);
        CHECK(g->grid[p.y * g->width + p.x] == CELL_SNAKE, "%s: seg %d not in grid", ctx, i);
    }
    if (!g->game_over) {
        CHECK(g->food.x >= 0 && g->food.x < g->width && g->food.y >= 0 && g->food.y < g->height, "%s: food out", ctx);
        CHECK(g->grid[g->food.y * g->width + g->food.x] == 0, "%s: food on occupied cell", ctx);
    }
    CHECK(g->lives >= 0 && g->lives <= SNAKE_MAX_LIVES, "%s: lives %d", ctx, g->lives);

    /* snake_cell_at (usada na renderizacao) precisa concordar com o grid. */
    Point head = g->body[g->head_idx];
    for (int y = 0; y < g->height; y++) {
        for (int x = 0; x < g->width; x++) {
            uint8_t raw = g->grid[y * g->width + x];
            SnakeCell expected =
                (x == head.x && y == head.y)       ? SNAKE_CELL_HEAD :
                (x == g->food.x && y == g->food.y) ? SNAKE_CELL_FOOD :
                raw == CELL_SNAKE                  ? SNAKE_CELL_BODY :
                raw == CELL_WALL                   ? SNAKE_CELL_WALL :
                raw == CELL_LIFE                   ? SNAKE_CELL_LIFE : SNAKE_CELL_EMPTY;
            CHECK(snake_cell_at(g, x, y) == expected, "%s: cell_at(%d,%d)", ctx, x, y);
        }
    }
    CHECK(snake_cell_at(g, -1, 0) == SNAKE_CELL_EMPTY, "%s: cell_at fora do tabuleiro", ctx);
    CHECK(snake_cell_at(g, g->width, g->height) == SNAKE_CELL_EMPTY, "%s: cell_at fora do tabuleiro", ctx);
}

/* Toda celula livre precisa ser alcancavel a partir das outras (sem bolsoes fechados por obstaculos). */
static void verify_no_pockets(const SnakeGame *g) {
    int n = g->width * g->height;
    char *seen = calloc((size_t)n, 1);
    int *stack = malloc(sizeof(int) * (size_t)n);
    int start = -1, free_cells = 0;
    for (int i = 0; i < n; i++) if (g->grid[i] != CELL_WALL) { free_cells++; if (start < 0) start = i; }
    int top = 0, reached = 0;
    stack[top++] = start; seen[start] = 1;
    while (top) {
        int c = stack[--top]; reached++;
        int x = c % g->width, y = c / g->width;
        int nx[4] = {x+1, x-1, x, x}, ny[4] = {y, y, y+1, y-1};
        for (int k = 0; k < 4; k++) {
            if (nx[k] < 0 || ny[k] < 0 || nx[k] >= g->width || ny[k] >= g->height) continue;
            int j = ny[k] * g->width + nx[k];
            if (!seen[j] && g->grid[j] != CELL_WALL) { seen[j] = 1; stack[top++] = j; }
        }
    }
    CHECK(reached == free_cells, "pocket: reached %d of %d", reached, free_cells);
    free(seen); free(stack);
}

/* Gerador proprio (em vez de rand()) para o resultado ser identico em
 * qualquer plataforma: o rand() do Windows e o do Linux sao diferentes. */
static uint32_t test_rng_state = 42u;

static int test_rand(int n) {
    test_rng_state = test_rng_state * 1103515245u + 12345u;
    return (int)((test_rng_state >> 16) % (uint32_t)n);
}

static bool cell_is_safe(const SnakeGame *g, int x, int y) {
    if (x < 0 || y < 0 || x >= g->width || y >= g->height) {
        return false;
    }
    uint8_t c = g->grid[y * g->width + x];
    return c != CELL_SNAKE && c != CELL_WALL;
}

static Direction opposite_dir(Direction d) {
    switch (d) {
        case DIR_UP:    return DIR_DOWN;
        case DIR_DOWN:  return DIR_UP;
        case DIR_LEFT:  return DIR_RIGHT;
        case DIR_RIGHT: return DIR_LEFT;
    }
    return DIR_RIGHT;
}

static const int DX[4] = { 0, 0, -1, 1 };   /* UP, DOWN, LEFT, RIGHT */
static const int DY[4] = { -1, 1, 0, 0 };

/* Buffers do flood fill, reaproveitados entre chamadas. `seen` guarda o
 * numero da busca que visitou a celula, entao nao precisa ser zerado. */
static unsigned *fill_seen = NULL;
static int *fill_stack = NULL;
static int fill_capacity = 0;
static unsigned fill_generation = 0;

static void free_fill_buffers(void) {
    free(fill_seen);
    free(fill_stack);
}

/* Quantas celulas seguras sao alcancaveis a partir de (x, y), parando assim
 * que chega a `limit` (so importa saber se cabe a cobra inteira). */
static int reachable_area(const SnakeGame *g, int x, int y, int limit) {
    int n = g->width * g->height;
    if (n > fill_capacity) {
        free_fill_buffers();
        fill_seen = calloc((size_t)n, sizeof(unsigned));
        fill_stack = malloc(sizeof(int) * (size_t)n);
        if (!fill_seen || !fill_stack) { printf("sem memoria\n"); exit(1); }
        fill_capacity = n;
        fill_generation = 0;
    }
    unsigned gen = ++fill_generation;

    int top = 0, count = 0;
    fill_stack[top++] = y * g->width + x;
    fill_seen[y * g->width + x] = gen;
    while (top && count < limit) {
        int c = fill_stack[--top];
        count++;
        int cx = c % g->width, cy = c / g->width;
        for (int d = 0; d < 4; d++) {
            int nx = cx + DX[d], ny = cy + DY[d];
            if (cell_is_safe(g, nx, ny) && fill_seen[ny * g->width + nx] != gen) {
                fill_seen[ny * g->width + nx] = gen;
                fill_stack[top++] = ny * g->width + nx;
            }
        }
    }
    return count;
}

/* Jogador "guloso": prefere as direcoes que aproximam a cabeca da comida
 * (eixo com maior distancia primeiro), descarta as que batem em algo no
 * proximo passo e evita entrar numa regiao menor que a propria cobra (onde
 * ela ficaria presa). Se toda direcao segura leva a uma regiao pequena,
 * escolhe a de maior area. Retorna false se nenhuma direcao e segura. */
static bool choose_toward_food(const SnakeGame *g, Direction *out) {

    Point head = g->body[g->head_idx];
    int dx = g->food.x - head.x;
    int dy = g->food.y - head.y;
    Direction horizontal = (dx > 0) ? DIR_RIGHT : DIR_LEFT;
    Direction vertical = (dy > 0) ? DIR_DOWN : DIR_UP;

    Direction order[4];
    int n = 0;
    if (abs(dx) >= abs(dy)) {
        if (dx) order[n++] = horizontal;
        if (dy) order[n++] = vertical;
    } else {
        if (dy) order[n++] = vertical;
        if (dx) order[n++] = horizontal;
    }
    for (int d = 0; d < 4; d++) {
        bool listed = false;
        for (int i = 0; i < n; i++) listed |= (order[i] == (Direction)d);
        if (!listed) order[n++] = (Direction)d;
    }

    int best_area = -1;
    for (int i = 0; i < n; i++) {
        Direction d = order[i];
        int nx = head.x + DX[d], ny = head.y + DY[d];
        if (d == opposite_dir(g->dir) || !cell_is_safe(g, nx, ny)) {
            continue;
        }
        int area = reachable_area(g, nx, ny, g->length);
        if (area >= g->length) {
            *out = d;   /* primeira (mais perto da comida) com espaco suficiente */
            return true;
        }
        if (area > best_area) {
            best_area = area;
            *out = d;
        }
    }
    return best_area >= 0;
}

typedef struct {
    const char *name;
    int greedy_percent;   /* % dos passos em que segue a comida; o resto e aleatorio */
    int max_width;        /* tabuleiros menores enchem mais rapido */
    int max_height;
} Strategy;

typedef struct {
    int runs, steps, foods, deaths, lives_got, victories, max_length;
} Stats;

int main(void) {
    static const Strategy strategies[] = {
        { "aleatoria",   0, 150, 50 },
        { "gulosa 80%", 80,  80, 30 },
        { "gulosa 98%", 98,  40, 20 },
        { "gulosa mini", 100, 10,  8 },   /* tenta encher o tabuleiro: vitoria */
    };
    enum { STRATEGY_COUNT = sizeof(strategies) / sizeof(strategies[0]) };
    enum { RUNS = 600, MAX_STEPS = 5000, FULL_VERIFY_EVERY = 16 };

    Stats stats[STRATEGY_COUNT] = {{0}};
    int resizes_ok = 0, resizes_refused = 0;

    for (int run = 0; run < RUNS; run++) {
        const Strategy *st = &strategies[run % STRATEGY_COUNT];
        Stats *s = &stats[run % STRATEGY_COUNT];
        s->runs++;

        SnakeGame g = {0};
        int w = 5 + test_rand(st->max_width - 4);
        int h = 5 + test_rand(st->max_height - 4);
        if (!snake_init(&g, w, h, (uint32_t)run + 1)) { printf("init fail\n"); return 1; }
        verify(&g, "init");
        verify_no_pockets(&g);
        CHECK(g.lives == SNAKE_START_LIVES, "start lives");

        for (int step = 0; step < MAX_STEPS && !g.game_over; step++) {
            bool event = false;

            if (test_rand(100) < st->greedy_percent) {
                Direction d;
                if (choose_toward_food(&g, &d)) {
                    snake_set_direction(&g, d);
                }
            } else if (test_rand(100) < 30) {
                snake_set_direction(&g, (Direction)test_rand(4));
            }

            if (test_rand(100) == 0) {
                int nw = 5 + test_rand(st->max_width - 4);
                int nh = 5 + test_rand(st->max_height - 4);
                if (snake_resize(&g, nw, nh)) {
                    resizes_ok++;
                    CHECK(g.width == nw && g.height == nh, "resize dims");
                    verify_no_pockets(&g);
                } else {
                    resizes_refused++;
                }
                event = true;
            }

            int lives_before = g.lives, score_before = g.score, items_before = g.life_item_count;
            snake_step(&g);
            s->steps++;
            if (g.lives < lives_before) { s->deaths++; event = true; }
            if (g.lives > lives_before) { s->lives_got++; event = true; }
            if (g.score > score_before) {
                s->foods++;
                CHECK(g.score == score_before + SNAKE_POINTS_PER_FOOD, "score step");
                event = true;
            }
            if (g.life_item_count != items_before) event = true;
            if (g.length > s->max_length) s->max_length = g.length;
            if (g.life_lost) { CHECK(g.paused, "life_lost not paused"); snake_toggle_pause(&g); }

            /* Verificacao completa custa O(celulas): roda a cada evento e a
             * cada FULL_VERIFY_EVERY passos para partidas longas nao ficarem lentas. */
            if (event || step % FULL_VERIFY_EVERY == 0) {
                verify(&g, "step");
            }
        }
        verify(&g, "end");
        if (g.victory) {
            s->victories++;
            CHECK(g.game_over, "victory without game_over");
        }
        snake_free(&g);
    }

    printf("%-12s %8s %9s %8s %8s %6s %8s %10s\n",
           "estrategia", "partidas", "passos", "comidas", "mortes", "vidas", "vitorias", "maior cobra");
    for (int i = 0; i < STRATEGY_COUNT; i++) {
        const Stats *s = &stats[i];
        printf("%-12s %8d %9d %8d %8d %6d %8d %10d\n", strategies[i].name, s->runs, s->steps,
               s->foods, s->deaths, s->lives_got, s->victories, s->max_length);
    }
    printf("redimensionamentos: %d aceitos, %d recusados\n", resizes_ok, resizes_refused);

    /* Garante que o teste continua cobrindo cobras longas: se uma mudanca no
     * jogo ou no jogador guloso derrubar esses numeros, o teste avisa. */
    const Stats *greedy = &stats[2];
    const Stats *mini = &stats[3];
    CHECK(greedy->max_length >= 60, "cobertura: maior cobra %d < 60", greedy->max_length);
    CHECK(greedy->foods >= 2000, "cobertura: so %d comidas na estrategia gulosa", greedy->foods);
    CHECK(mini->victories >= 1, "cobertura: nenhuma vitoria em tabuleiro pequeno");

    free_fill_buffers();
    printf("falhas: %d\n", fails);
    return fails ? 1 : 0;
}
