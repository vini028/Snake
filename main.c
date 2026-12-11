#include "audio.h"
#include "platform.h"
#include "snake.h"
#include "storage.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define HIGH_SCORE_PATH   "snake_highscore.dat"
#define SETTINGS_PATH     "snake_settings.dat"

#define BASE_TICK_MS      150
#define MIN_TICK_MS       45
#define STEP_POINTS       20
#define STEP_DROP_MS      6
#define IDLE_SLEEP_MS     100
#define MENU_SLEEP_MS     30

#define FALLBACK_COLS     80
#define FALLBACK_ROWS     24
/* Colunas reservadas: 2 bordas + 1 de folga (escrever na ultima coluna faz
 * alguns terminais quebrarem a linha). Linhas reservadas: HUD + 2 bordas +
 * 1 para o cursor ficar depois da borda inferior sem rolar a tela. */
#define H_MARGIN          3
#define V_MARGIN          4

/* Buffer fixo de saida: o quadro e escrito direto nele, celula a celula, em
 * vez de ser montado num buffer do tamanho do tabuleiro. O uso de memoria da
 * tela nao cresce com a janela nem com as cores. */
#define OUTPUT_BUFFER_SIZE (16 * 1024)

#define STYLE_RESET       "\033[0m"
#define STYLE_TITLE       "\033[1;32m"
#define STYLE_SELECTED    "\033[1;7m"
#define STYLE_DIM         "\033[2m"

#define COLOR_HEAD        "\033[1;92m"  /* verde claro, negrito */
#define COLOR_BODY        "\033[32m"    /* verde */
#define COLOR_FOOD        "\033[1;93m"  /* amarelo */
#define COLOR_LIFE        "\033[1;91m"  /* vermelho */
#define COLOR_WALL        "\033[90m"    /* cinza */
#define COLOR_HURT        "\033[1;91m"  /* vermelho: cobra piscando ao perder vida */

/* Quadros do efeito de dano. Depois de perder uma vida o jogo fica parado,
 * com quadros de IDLE_SLEEP_MS: 8 quadros = ~0,8 s, 4 piscadas. */
#define HURT_FLASH_FRAMES 8
/* Sem cores (NO_COLOR), a cobra pisca trocando o simbolo por este. */
#define HURT_SYMBOL       'x'

typedef struct {
    char symbol;
    const char *color;    /* NULL = cor padrao do terminal */
} CellStyle;

static const CellStyle CELL_STYLES[SNAKE_CELL_KIND_COUNT] = {
    [SNAKE_CELL_EMPTY] = { ' ', NULL },
    [SNAKE_CELL_HEAD]  = { '@', COLOR_HEAD },
    [SNAKE_CELL_BODY]  = { 'o', COLOR_BODY },
    [SNAKE_CELL_FOOD]  = { '*', COLOR_FOOD },
    [SNAKE_CELL_LIFE]  = { '+', COLOR_LIFE },
    [SNAKE_CELL_WALL]  = { '#', COLOR_WALL },
};

typedef enum { SCREEN_MENU, SCREEN_GAME } Screen;
typedef enum {
    ACTION_CONTINUE,
    ACTION_NEW_GAME,
    ACTION_TOGGLE_MUSIC,
    ACTION_TOGGLE_SFX,
    ACTION_QUIT,
    ACTION_COUNT
} MenuAction;

typedef struct {
    Screen screen;
    SnakeGame game;
    bool has_game;        /* existe partida em andamento para "Continuar" */
    bool board_fits;      /* o tabuleiro atual cabe na janela */
    bool needs_sync;      /* reajustar tabuleiro/tela no proximo quadro */
    bool use_color;       /* desligado com a variavel de ambiente NO_COLOR */
    int hurt_frames;      /* quadros restantes do efeito de perda de vida */
    int cols;
    int rows;
    int menu_sel;
    bool menu_dirty;
    uint32_t seed;
    int high_score;
    bool quit;
    bool failed;
} App;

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

static void read_terminal_size(int *cols, int *rows) {
    if (!platform_get_terminal_size(cols, rows) || *cols <= 0 || *rows <= 0) {
        *cols = FALLBACK_COLS;
        *rows = FALLBACK_ROWS;
    }
}

static bool is_confirm_key(int c) {
    return c == '\r' || c == '\n' || c == ' ';
}

/* Escreve `text` centralizado na linha `row` (1 = topo). */
static void print_centered(const App *app, int row, const char *text, const char *style) {
    if (row < 1 || row > app->rows) {
        return;
    }
    int len = (int)strlen(text);
    int max_len = app->cols - 1;
    if (len > max_len) {
        len = (max_len > 0) ? max_len : 0;
    }
    int col = (app->cols - len) / 2 + 1;
    if (style && app->use_color) {
        printf("\033[%d;%dH%s%.*s" STYLE_RESET, row, col, style, len, text);
    } else {
        printf("\033[%d;%dH%.*s", row, col, len, text);
    }
}

/* Legenda do menu com cada simbolo na mesma cor usada no tabuleiro. */
static void print_legend(const App *app, int row) {
    static const struct { SnakeCell cell; const char *label; } items[] = {
        { SNAKE_CELL_HEAD, "cobra" },
        { SNAKE_CELL_FOOD, "comida" },
        { SNAKE_CELL_LIFE, "vida extra" },
        { SNAKE_CELL_WALL, "obstaculo" },
    };
    const int count = (int)(sizeof(items) / sizeof(items[0]));
    const char *gap = "   ";

    int width = 0;
    for (int i = 0; i < count; i++) {
        width += 2 + (int)strlen(items[i].label) + (i > 0 ? (int)strlen(gap) : 0);
    }
    if (row < 1 || row > app->rows || width > app->cols - 1) {
        return;
    }

    printf("\033[%d;%dH", row, (app->cols - width) / 2 + 1);
    for (int i = 0; i < count; i++) {
        const CellStyle *style = &CELL_STYLES[items[i].cell];
        if (i > 0) {
            fputs(gap, stdout);
        }
        if (app->use_color) {
            printf("%s%c" STYLE_RESET " " STYLE_DIM "%s" STYLE_RESET,
                   style->color, style->symbol, items[i].label);
        } else {
            printf("%c %s", style->symbol, items[i].label);
        }
    }
}

/* ---------------------------------------------------------------- Menu --- */

static int menu_actions(const App *app, MenuAction out[ACTION_COUNT]) {
    int n = 0;
    if (app->has_game && !app->game.game_over) {
        out[n++] = ACTION_CONTINUE;
    }
    out[n++] = ACTION_NEW_GAME;
    /* Opcoes de som so aparecem se houver audio (Windows com placa de som). */
    if (audio_available()) {
        out[n++] = ACTION_TOGGLE_MUSIC;
        out[n++] = ACTION_TOGGLE_SFX;
    }
    out[n++] = ACTION_QUIT;
    return n;
}

static const char *menu_label(MenuAction action) {
    switch (action) {
        case ACTION_CONTINUE:     return "Continuar";
        case ACTION_NEW_GAME:     return "Novo jogo";
        case ACTION_TOGGLE_MUSIC: return audio_music_enabled() ? "Musica: ligada" : "Musica: desligada";
        case ACTION_TOGGLE_SFX:   return audio_sfx_enabled() ? "Efeitos: ligados" : "Efeitos: desligados";
        case ACTION_QUIT:         return "Sair";
        case ACTION_COUNT:        break;
    }
    return "";
}

static void draw_menu(const App *app) {
    MenuAction actions[ACTION_COUNT];
    int count = menu_actions(app, actions);
    bool sound = audio_available();

    /* Titulo, espaco, recorde, espaco, opcoes, espaco, legenda, controles
     * (+ linha das teclas de som, se houver audio) */
    int block_height = 4 + count + 3 + (sound ? 1 : 0);
    int top = (app->rows - block_height) / 2 + 1;
    if (top < 1) {
        top = 1;
    }

    char line[64];
    printf("\033[2J");
    print_centered(app, top, "S  N  A  K  E", STYLE_TITLE);
    snprintf(line, sizeof(line), "Recorde: %d", app->high_score);
    print_centered(app, top + 2, line, NULL);

    for (int i = 0; i < count; i++) {
        bool selected = (i == app->menu_sel);
        /* Mesma largura com ou sem marcador, para o texto nao "pular". */
        snprintf(line, sizeof(line), selected ? ">  %-19s  <" : "   %-19s   ", menu_label(actions[i]));
        print_centered(app, top + 4 + i, line, selected ? STYLE_SELECTED : NULL);
    }

    print_legend(app, top + 5 + count);
    print_centered(app, top + 6 + count, "W/S ou setas: escolher   Enter: confirmar   Q: sair", STYLE_DIM);
    if (sound) {
        print_centered(app, top + 7 + count, "N: liga/desliga musica   B: liga/desliga efeitos", STYLE_DIM);
    }
    fflush(stdout);
}

/* Grava as preferencias de som para valerem na proxima vez que o jogo abrir.
 * Se falhar (pasta sem permissao de escrita, por exemplo), o jogo segue: a
 * escolha so vale ate fechar. */
static void save_sound_settings(void) {
    Settings settings = storage_default_settings();
    settings.music = audio_music_enabled();
    settings.sfx = audio_sfx_enabled();
    storage_save_settings(SETTINGS_PATH, &settings);
}

static void toggle_music(void) {
    audio_set_music_enabled(!audio_music_enabled());
    save_sound_settings();
}

static void toggle_sfx(void) {
    audio_set_sfx_enabled(!audio_sfx_enabled());
    save_sound_settings();
}

/* Teclas de som, aceitas no menu e durante o jogo. Retorna true se tratou. */
static bool handle_sound_key(int c) {
    if (c == 'n') {
        toggle_music();
        return true;
    }
    if (c == 'b') {
        toggle_sfx();
        audio_play(SFX_MENU_SELECT);   /* ao ligar, confirma com um som */
        return true;
    }
    return false;
}

static void start_new_game(App *app) {
    app->seed += 1u;
    if (!snake_init(&app->game, app->cols - H_MARGIN, app->rows - V_MARGIN, app->seed)) {
        app->failed = true;
        app->quit = true;
        return;
    }
    app->has_game = true;
    app->hurt_frames = 0;
}

static void enter_game(App *app) {
    app->screen = SCREEN_GAME;
    app->needs_sync = true;
}

static void enter_menu(App *app) {
    if (app->has_game && !app->game.game_over) {
        app->game.paused = true;
    }
    app->screen = SCREEN_MENU;
    app->menu_sel = 0;
    app->menu_dirty = true;
}

static void handle_menu_input(App *app) {
    MenuAction actions[ACTION_COUNT];
    int count = menu_actions(app, actions);
    int key;

    while ((key = platform_poll_key()) != -1) {
        int c = tolower((unsigned char)key);
        if (c == 'q') {
            app->quit = true;
            return;
        }
        if (handle_sound_key(c)) {
            app->menu_dirty = true;   /* atualiza "Musica: ligada/desligada" */
            continue;
        }
        if (c == 'w') {
            app->menu_sel = (app->menu_sel + count - 1) % count;
            app->menu_dirty = true;
            audio_play(SFX_MENU_MOVE);
        } else if (c == 's') {
            app->menu_sel = (app->menu_sel + 1) % count;
            app->menu_dirty = true;
            audio_play(SFX_MENU_MOVE);
        } else if (is_confirm_key(c)) {
            switch (actions[app->menu_sel]) {
                case ACTION_CONTINUE:
                    audio_play(SFX_MENU_SELECT);
                    enter_game(app);
                    break;
                case ACTION_NEW_GAME:
                    audio_play(SFX_MENU_SELECT);
                    start_new_game(app);
                    enter_game(app);
                    break;
                case ACTION_TOGGLE_MUSIC:
                    toggle_music();
                    audio_play(SFX_MENU_SELECT);
                    app->menu_dirty = true;
                    break;
                case ACTION_TOGGLE_SFX:
                    toggle_sfx();
                    audio_play(SFX_MENU_SELECT);   /* so toca se acabou de ligar */
                    app->menu_dirty = true;
                    break;
                case ACTION_QUIT:
                case ACTION_COUNT:
                    app->quit = true;
                    break;
            }
            return;
        }
    }
}

static void run_menu_frame(App *app, bool resized) {
    if (resized) {
        app->menu_dirty = true;
    }
    handle_menu_input(app);
    if (app->quit || app->screen != SCREEN_MENU) {
        return;
    }
    if (app->menu_dirty) {
        draw_menu(app);
        app->menu_dirty = false;
    }
    platform_sleep_ms(MENU_SLEEP_MS);
}

/* ---------------------------------------------------------------- Jogo --- */

/* Ajusta o tabuleiro ao tamanho atual da janela sem reiniciar a partida. */
static bool sync_board(App *app) {
    int width = app->cols - H_MARGIN;
    int height = app->rows - V_MARGIN;
    if (width < SNAKE_MIN_SIZE || height < SNAKE_MIN_SIZE) {
        return false;
    }
    return snake_resize(&app->game, width, height);
}

static void draw_too_small(const App *app) {
    int mid = app->rows / 2;
    printf("\033[2J");
    print_centered(app, mid, "Janela pequena demais para o tabuleiro.", STYLE_TITLE);
    print_centered(app, mid + 1, "Aumente a janela para continuar.", NULL);
    print_centered(app, mid + 2, "[M] Menu   [Q] Sair", STYLE_DIM);
    fflush(stdout);
}

static Direction key_to_direction(int c, bool *ok) {
    *ok = true;
    switch (c) {
        case 'w': return DIR_UP;
        case 's': return DIR_DOWN;
        case 'a': return DIR_LEFT;
        case 'd': return DIR_RIGHT;
        default:  *ok = false; return DIR_RIGHT;
    }
}

static void handle_game_input(App *app) {
    SnakeGame *game = &app->game;
    int key;

    while ((key = platform_poll_key()) != -1) {
        int c = tolower((unsigned char)key);

        if (c == 'q') {
            app->quit = true;
            return;
        }
        if (c == 'm') {
            enter_menu(app);
            return;
        }
        if (handle_sound_key(c)) {
            continue;
        }
        if (!app->board_fits) {
            continue;
        }

        if (game->game_over) {
            if (c == 'r') {
                start_new_game(app);
                app->needs_sync = true;
                return;
            }
            continue;
        }

        if (c == 'p') {
            snake_toggle_pause(game);
            continue;
        }

        bool is_dir;
        Direction dir = key_to_direction(c, &is_dir);
        if (!is_dir) {
            continue;
        }
        /* Depois de perder uma vida, qualquer direcao retoma o jogo. */
        if (game->life_lost) {
            snake_toggle_pause(game);
        }
        snake_set_direction(game, dir);
    }
}

static void render_border(int width) {
    putchar('+');
    for (int x = 0; x < width; x++) {
        putchar('-');
    }
    fputs("+\n", stdout);
}

/* Desenha o tabuleiro direto na saida. Um codigo de cor so e emitido quando
 * a cor muda em relacao a celula anterior, entao celulas vazias e trechos
 * seguidos da cobra nao custam bytes extras. */
static void render_board(const App *app) {
    const SnakeGame *game = &app->game;

    /* Efeito de dano: nos quadros pares a cobra fica vermelha (ou vira 'x'
     * sem cores); nos impares, volta ao normal. Isso faz ela piscar. */
    bool hurt_on = app->hurt_frames > 0 && app->hurt_frames % 2 == 0;
    CellStyle hurt_styles[2];
    if (hurt_on) {
        SnakeCell snake_cells[2] = { SNAKE_CELL_HEAD, SNAKE_CELL_BODY };
        for (int i = 0; i < 2; i++) {
            hurt_styles[i].symbol = app->use_color ? CELL_STYLES[snake_cells[i]].symbol : HURT_SYMBOL;
            hurt_styles[i].color = COLOR_HURT;
        }
    }

    render_border(game->width);
    for (int y = 0; y < game->height; y++) {
        const char *current = NULL;
        putchar('|');
        for (int x = 0; x < game->width; x++) {
            SnakeCell cell = snake_cell_at(game, x, y);
            const CellStyle *style = &CELL_STYLES[cell];
            if (hurt_on && cell == SNAKE_CELL_HEAD) {
                style = &hurt_styles[0];
            } else if (hurt_on && cell == SNAKE_CELL_BODY) {
                style = &hurt_styles[1];
            }
            if (app->use_color && style->color != current) {
                fputs(style->color ? style->color : STYLE_RESET, stdout);
                current = style->color;
            }
            putchar(style->symbol);
        }
        if (current) {
            fputs(STYLE_RESET, stdout);
        }
        fputs("|\n", stdout);
    }
    render_border(game->width);
}

/* Memoria alocada pelo proprio jogo: tabuleiro (cobra + grid), buffer fixo
 * de saida do terminal e buffers de audio. Nao inclui o runtime do C nem o
 * console, que nao mudam com o jogo. */
static size_t game_memory_bytes(const App *app) {
    return snake_memory_bytes(&app->game) + OUTPUT_BUFFER_SIZE + audio_memory_bytes();
}

/* "61 KB" ou, acima de 1 MB, "2.4 MB". KB arredondado para cima. */
static void format_memory(size_t bytes, char *out, size_t out_size) {
    const size_t kb = 1024, mb = 1024 * 1024;
    if (bytes >= mb) {
        snprintf(out, out_size, "%.1f MB", (double)bytes / (double)mb);
    } else {
        snprintf(out, out_size, "%u KB", (unsigned)((bytes + kb - 1) / kb));
    }
}

static void render_game(const App *app) {
    const SnakeGame *game = &app->game;
    char hud[192];
    char status[96];
    char memory[16];

    if (game->game_over) {
        snprintf(status, sizeof(status), "%s [R] Reiniciar [M] Menu [Q] Sair",
                 game->victory ? "VITORIA!" : "GAME OVER!");
    } else if (game->life_lost) {
        snprintf(status, sizeof(status), "VIDA PERDIDA! Escolha uma direcao [M] Menu");
    } else if (game->paused) {
        snprintf(status, sizeof(status), "PAUSADO [P] Continuar [M] Menu [Q] Sair");
    } else {
        snprintf(status, sizeof(status), "WASD/Setas [P] Pausar [M] Menu [Q] Sair");
    }

    format_memory(game_memory_bytes(app), memory, sizeof(memory));
    snprintf(hud, sizeof(hud), "Pontos: %d | Recorde: %d | Vidas: %d | Nivel: %d | Mem: %s | %s",
             game->score, app->high_score, game->lives, snake_speed_level(game->score), memory, status);

    int len = (int)strlen(hud);
    if (len > app->cols - 1) {
        len = (app->cols > 1) ? app->cols - 1 : 0;
    }

    printf("\033[H%.*s\033[K\n", len, hud);
    render_board(app);
    fflush(stdout);
}

static void run_game_frame(App *app, bool resized) {
    SnakeGame *game = &app->game;

    if (resized || app->needs_sync) {
        app->needs_sync = false;
        printf("\033[2J");
        app->board_fits = sync_board(app);
        if (app->quit) {
            return;
        }
        if (!app->board_fits) {
            if (!game->game_over) {
                game->paused = true;
            }
            draw_too_small(app);
        }
    }

    handle_game_input(app);
    if (app->quit || app->screen != SCREEN_GAME) {
        return;
    }
    if (app->needs_sync) {
        return; /* nova partida: ajusta o tabuleiro no proximo quadro */
    }
    if (!app->board_fits) {
        platform_sleep_ms(IDLE_SLEEP_MS);
        return;
    }

    bool running = !game->game_over && !game->paused;
    if (running) {
        int lives_before = game->lives;
        int score_before = game->score;
        snake_step(game);
        if (game->lives < lives_before) {
            app->hurt_frames = HURT_FLASH_FRAMES;
        }

        /* Um som por passo, do evento mais importante para o menos. */
        if (game->victory) {
            audio_play(SFX_VICTORY);
        } else if (game->game_over) {
            audio_play(SFX_GAME_OVER);
        } else if (game->lives < lives_before) {
            audio_play(SFX_LIFE_LOST);
        } else if (game->lives > lives_before) {
            audio_play(SFX_LIFE_UP);
        } else if (game->score > score_before) {
            audio_play(SFX_EAT);
        }
        if (game->score > app->high_score) {
            app->high_score = game->score;
            storage_save_high_score(HIGH_SCORE_PATH, app->high_score);
        }
    }

    render_game(app);
    if (app->hurt_frames > 0) {
        app->hurt_frames--;
    }

    platform_sleep_ms(running ? snake_tick_ms(game->score) : IDLE_SLEEP_MS);
}

/* ---------------------------------------------------------------- main --- */

int main(void) {
    static char output_buffer[OUTPUT_BUFFER_SIZE];
    /* Bufferizacao total: o quadro sai em poucas escritas grandes (sem
     * flicker) e so quando chamamos fflush. */
    setvbuf(stdout, output_buffer, _IOFBF, sizeof(output_buffer));

    if (!platform_init()) {
        fprintf(stderr, "Falha ao configurar o terminal em modo nao bloqueante.\n");
        return 1;
    }

    static App app; /* zerado: SnakeGame precisa comecar com ponteiros nulos */
    app.seed = (uint32_t)time(NULL);
    app.high_score = storage_load_high_score(HIGH_SCORE_PATH);
    app.screen = SCREEN_MENU;
    app.menu_dirty = true;
    app.use_color = getenv("NO_COLOR") == NULL;

    /* Preferencias salvas na ultima vez. Aplicadas antes de abrir o audio,
     * para a musica nem comecar se estiver desligada. */
    Settings settings = storage_load_settings(SETTINGS_PATH);
    audio_set_music_enabled(settings.music);
    audio_set_sfx_enabled(settings.sfx);

    /* Som e opcional: se nao houver audio (ou NO_SOUND estiver definida), o
     * jogo segue em silencio e as opcoes de som somem do menu. */
    if (getenv("NO_SOUND") == NULL) {
        audio_init();
    }

    printf("\033[2J\033[?25l");
    fflush(stdout);

    while (!app.quit) {
        int cols, rows;
        read_terminal_size(&cols, &rows);
        bool resized = (cols != app.cols || rows != app.rows);
        app.cols = cols;
        app.rows = rows;

        /* A musica para no Game Over/Vitoria (para ouvir o tema de fim) e
         * recomeca do inicio na proxima partida. */
        audio_set_music_active(!(app.screen == SCREEN_GAME && app.game.game_over));

        if (app.screen == SCREEN_MENU) {
            run_menu_frame(&app, resized);
        } else {
            run_game_frame(&app, resized);
        }
    }

    printf(STYLE_RESET "\033[2J\033[H\033[?25h");
    fflush(stdout);
    platform_shutdown();
    audio_shutdown();

    snake_free(&app.game);

    if (app.failed) {
        fprintf(stderr, "Memoria insuficiente para o tabuleiro.\n");
        return 1;
    }
    return 0;
}
