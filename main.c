#include "platform.h"
#include "snake.h"
#include "storage.h"
#include <ctype.h>
#include <stdio.h>
#include <time.h>

#define BOARD_WIDTH       20
#define BOARD_HEIGHT      12
#define HIGH_SCORE_PATH   "snake_highscore.dat"

#define BASE_TICK_MS      150
#define MIN_TICK_MS       45
#define STEP_POINTS       20
#define STEP_DROP_MS      6
#define IDLE_SLEEP_MS     100

static int snake_tick_ms(int score) {
    if (score <= 0) {
        return BASE_TICK_MS;
    }
    int steps = score / STEP_POINTS;
    int delay = BASE_TICK_MS - (steps * STEP_DROP_MS);
    return (delay < MIN_TICK_MS) ? MIN_TICK_MS : delay;
}

static int snake_speed_level(int score) {
    if (score <= 0) {
        return 1;
    }
    return 1 + (score / STEP_POINTS);
}

static void handle_input(SnakeGame *game, uint32_t *seed, bool *quit) {
    int key;
    while ((key = platform_poll_key()) != -1) {
        int c = tolower((unsigned char)key);

        if (c == 'q') {
            *quit = true;
            return;
        }

        if (game->game_over) {
            if (c == 'r') {
                *seed += 1u;
                snake_init(game, BOARD_WIDTH, BOARD_HEIGHT, *seed);
                printf("\033[2J");
            }
            continue;
        }

        if (c == 'p') {
            snake_toggle_pause(game);
        } else if (!game->paused) {
            if (c == 'w')      snake_set_direction(game, DIR_UP);
            else if (c == 's') snake_set_direction(game, DIR_DOWN);
            else if (c == 'a') snake_set_direction(game, DIR_LEFT);
            else if (c == 'd') snake_set_direction(game, DIR_RIGHT);
        }
    }
}

static void render_hud_and_board(const SnakeGame *game, int high_score, const char *frame) {
    int level = snake_speed_level(game->score);

    printf("\033[H");
    if (game->game_over) {
        const char *status = game->victory ? "VITORIA!" : "GAME OVER!";
        printf("Pontos: %d | Recorde: %d | Nivel: %d | %s [R] Reiniciar [Q] Sair\n%s",
               game->score, high_score, level, status, frame);
    } else if (game->paused) {
        printf("Pontos: %d | Recorde: %d | Nivel: %d | PAUSADO [P] Continuar [Q] Sair\n%s",
               game->score, high_score, level, frame);
    } else {
        printf("Pontos: %d | Recorde: %d | Nivel: %d | WASD/Setas [P] Pausar [Q] Sair\n%s",
               game->score, high_score, level, frame);
    }
    fflush(stdout);
}

int main(void) {
    if (!platform_init()) {
        fprintf(stderr, "Falha ao configurar o terminal em modo nao bloqueante.\n");
        return 1;
    }

    uint32_t seed = (uint32_t)time(NULL);
    int high_score = storage_load_high_score(HIGH_SCORE_PATH);

    SnakeGame game;
    snake_init(&game, BOARD_WIDTH, BOARD_HEIGHT, seed);

    char frame[(SNAKE_MAX_WIDTH + 3) * (SNAKE_MAX_HEIGHT + 4)];
    bool quit = false;

    printf("\033[2J\033[?25l");
    fflush(stdout);

    while (!quit) {
        handle_input(&game, &seed, &quit);
        if (quit) {
            break;
        }

        if (!game.game_over && !game.paused) {
            snake_step(&game);
            if (game.score > high_score) {
                high_score = game.score;
                storage_save_high_score(HIGH_SCORE_PATH, high_score);
            }
        }

        snake_render(&game, frame, sizeof(frame));
        render_hud_and_board(&game, high_score, frame);

        if (!game.game_over && !game.paused) {
            platform_sleep_ms(snake_tick_ms(game.score));
        } else {
            platform_sleep_ms(IDLE_SLEEP_MS);
        }
    }

    printf("\033[?25h\n");
    platform_shutdown();
    return 0;
}