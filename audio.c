#include "audio.h"

/* Preferencias do jogador. Ficam fora do #ifdef para o menu funcionar igual
 * em todas as plataformas. */
static bool music_enabled = true;
static bool sfx_enabled = true;
static bool music_active = true;
static bool music_playing = false;   /* ultimo estado enviado ao sintetizador */

static bool device_open = false;

static void post_effect(SoundEffect effect);
static void post_music(bool play);

#ifdef _WIN32

#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>

/* ------------------------------------------------------------ Formato --- */

#define SAMPLE_RATE       22050
#define BUFFER_SAMPLES    512      /* ~23 ms por buffer */
#define BUFFER_COUNT      3        /* ~70 ms de audio na fila: pouca latencia */
#define FADE_IN_SAMPLES   22       /* ~1 ms: evita estalo no inicio da nota */
#define FADE_OUT_SAMPLES  88       /* ~4 ms: evita estalo no fim da nota */

/* ------------------------------------------------------------- Musica --- */

typedef enum { WAVE_SQUARE, WAVE_PULSE, WAVE_TRIANGLE } Waveform;

/* Uma nota: numero MIDI (0 = pausa) e duracao em unidades da faixa. */
typedef struct {
    uint8_t note;
    uint8_t length;
} Note;

typedef struct {
    const Note *notes;
    int count;
    int unit_ms;       /* duracao de uma unidade de `length` */
    Waveform wave;
    int volume;        /* amplitude de pico (0..32767) */
    bool loop;
} Track;

/* Numeros MIDI das notas usadas (69 = La 440 Hz). */
enum {
    N_REST = 0,
    N_E2 = 40, N_F2 = 41, N_G2 = 43, N_A2 = 45, N_B2 = 47,
    N_C3 = 48, N_D3 = 50, N_E3 = 52,
    N_G4 = 67, N_A4 = 69, N_B4 = 71,
    N_C5 = 72, N_CS5 = 73, N_D5 = 74, N_DS5 = 75, N_E5 = 76, N_F5 = 77, N_G5 = 79, N_A5 = 81,
    N_C6 = 84, N_E6 = 88, N_G6 = 91, N_A6 = 93,
    N_C7 = 96
};

#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* Musica de fundo original: 4 compassos em La menor, em loop.
 * Unidade = 125 ms (semicolcheia a 120 bpm); cada compasso soma 16. */
static const Note MELODY_NOTES[] = {
    { N_A4, 2 }, { N_C5, 2 }, { N_E5, 2 }, { N_A5, 2 }, { N_G5, 2 }, { N_E5, 2 }, { N_D5, 2 }, { N_E5, 2 },
    { N_C5, 2 }, { N_D5, 2 }, { N_E5, 4 }, { N_D5, 2 }, { N_C5, 2 }, { N_B4, 4 },
    { N_A4, 2 }, { N_C5, 2 }, { N_E5, 2 }, { N_G5, 2 }, { N_F5, 2 }, { N_E5, 2 }, { N_D5, 2 }, { N_C5, 2 },
    { N_B4, 2 }, { N_C5, 2 }, { N_D5, 2 }, { N_B4, 2 }, { N_A4, 6 }, { N_REST, 2 },
};

static const Note BASS_NOTES[] = {
    { N_A2, 4 }, { N_E3, 4 }, { N_A2, 4 }, { N_E3, 4 },
    { N_F2, 4 }, { N_C3, 4 }, { N_G2, 4 }, { N_D3, 4 },
    { N_F2, 4 }, { N_C3, 4 }, { N_D3, 4 }, { N_A2, 4 },
    { N_E2, 4 }, { N_B2, 4 }, { N_A2, 8 },
};

static const Track MELODY = { MELODY_NOTES, COUNT_OF(MELODY_NOTES), 125, WAVE_PULSE, 1800, true };
static const Track BASS   = { BASS_NOTES, COUNT_OF(BASS_NOTES), 125, WAVE_TRIANGLE, 3500, true };

/* --------------------------------------------------------- Efeitos --- */
/* Unidade = 10 ms. */

static const Note EAT_NOTES[]         = { { N_E6, 3 }, { N_A6, 5 } };
static const Note LIFE_UP_NOTES[]     = { { N_C6, 5 }, { N_E6, 5 }, { N_G6, 5 }, { N_C7, 10 } };
static const Note LIFE_LOST_NOTES[]   = { { N_G5, 7 }, { N_E5, 7 }, { N_C5, 7 }, { N_G4, 14 } };
static const Note GAME_OVER_NOTES[]   = { { N_E5, 15 }, { N_DS5, 15 }, { N_D5, 15 }, { N_CS5, 40 } };
static const Note VICTORY_NOTES[]     = { { N_C5, 10 }, { N_E5, 10 }, { N_G5, 10 }, { N_C6, 10 },
                                          { N_REST, 5 }, { N_G5, 10 }, { N_C6, 40 } };
static const Note MENU_MOVE_NOTES[]   = { { N_A5, 3 } };
static const Note MENU_SELECT_NOTES[] = { { N_E5, 4 }, { N_A5, 7 } };

#define SFX_TRACK(notes) { notes, COUNT_OF(notes), 10, WAVE_SQUARE, 4500, false }

static const Track EFFECTS[SFX_COUNT] = {
    [SFX_EAT]         = SFX_TRACK(EAT_NOTES),
    [SFX_LIFE_UP]     = SFX_TRACK(LIFE_UP_NOTES),
    [SFX_LIFE_LOST]   = SFX_TRACK(LIFE_LOST_NOTES),
    [SFX_GAME_OVER]   = SFX_TRACK(GAME_OVER_NOTES),
    [SFX_VICTORY]     = SFX_TRACK(VICTORY_NOTES),
    [SFX_MENU_MOVE]   = SFX_TRACK(MENU_MOVE_NOTES),
    [SFX_MENU_SELECT] = SFX_TRACK(MENU_SELECT_NOTES),
};

/* ----------------------------------------------------- Sintetizador --- */

/* Uma voz toca uma faixa nota a nota. A fase e um acumulador de 32 bits:
 * da uma volta completa (2^32) a cada ciclo da onda. */
typedef struct {
    const Track *track;
    int index;          /* nota atual */
    int pos;            /* amostra atual dentro da nota */
    int length;         /* amostras da nota atual */
    uint32_t phase;
    uint32_t step;      /* quanto a fase anda por amostra (0 = pausa) */
    bool active;
} Voice;

static uint32_t note_step[128];   /* incremento de fase por nota MIDI */

static void build_note_table(void) {
    /* Afinacao temperada: cada semitom multiplica a frequencia por 2^(1/12).
     * Calculado por multiplicacoes sucessivas para nao depender de libm. */
    const double semitone = 1.0594630943592953;
    double freq[128];
    freq[69] = 440.0;
    for (int n = 70; n < 128; n++) freq[n] = freq[n - 1] * semitone;
    for (int n = 68; n >= 0; n--) freq[n] = freq[n + 1] / semitone;
    for (int n = 0; n < 128; n++) {
        note_step[n] = (uint32_t)(freq[n] * 4294967296.0 / SAMPLE_RATE);
    }
}

static void voice_load_note(Voice *v) {
    const Note *note = &v->track->notes[v->index];
    v->pos = 0;
    v->length = note->length * v->track->unit_ms * SAMPLE_RATE / 1000;
    v->step = note->note ? note_step[note->note] : 0;
}

static void voice_start(Voice *v, const Track *track) {
    v->track = track;
    v->index = 0;
    v->phase = 0;
    v->active = true;
    voice_load_note(v);
}

static int voice_sample(Voice *v) {
    if (!v->active) {
        return 0;
    }
    while (v->pos >= v->length) {
        v->index++;
        if (v->index >= v->track->count) {
            if (!v->track->loop) {
                v->active = false;
                return 0;
            }
            v->index = 0;
        }
        voice_load_note(v);
    }

    int sample = 0;
    if (v->step) {
        uint32_t ph = v->phase;
        switch (v->track->wave) {
            case WAVE_SQUARE:
                sample = (ph < 0x80000000u) ? 32767 : -32767;
                break;
            case WAVE_PULSE:   /* quadrada com 25% de ciclo: timbre mais "fino" */
                sample = (ph < 0x40000000u) ? 32767 : -32767;
                break;
            case WAVE_TRIANGLE: {
                int t = (int)(ph >> 16);   /* 0..65535 */
                sample = (t < 32768) ? t * 2 - 32768 : (65535 - t) * 2 - 32768;
                break;
            }
        }
        v->phase += v->step;
        sample = sample * v->track->volume / 32767;

        int remaining = v->length - v->pos;
        if (v->pos < FADE_IN_SAMPLES) {
            sample = sample * v->pos / FADE_IN_SAMPLES;
        }
        if (remaining < FADE_OUT_SAMPLES) {
            sample = sample * remaining / FADE_OUT_SAMPLES;
        }
    }
    v->pos++;
    return sample;
}

/* -------------------------------------------------------- waveOut --- */

static HWAVEOUT wave_out;
static HANDLE wave_event;
static HANDLE audio_thread_handle;
static volatile LONG thread_running = 0;
static WAVEHDR headers[BUFFER_COUNT];
static int16_t buffers[BUFFER_COUNT][BUFFER_SAMPLES];   /* ~3 KB no total */

/* Vozes: so a thread de audio mexe nelas. */
static Voice melody_voice, bass_voice, sfx_voice;

/* Comandos do jogo para a thread de audio, protegidos por `lock`. */
static CRITICAL_SECTION lock;
static int pending_effect = -1;   /* -1 = nenhum */
static int pending_music = -1;    /* -1 = nada, 0 = parar, 1 = tocar do inicio */

static void fill_buffer(int16_t *out) {
    EnterCriticalSection(&lock);
    int effect = pending_effect;
    int music = pending_music;
    pending_effect = -1;
    pending_music = -1;
    LeaveCriticalSection(&lock);

    if (effect >= 0) {
        voice_start(&sfx_voice, &EFFECTS[effect]);
    }
    if (music == 1) {
        voice_start(&melody_voice, &MELODY);
        voice_start(&bass_voice, &BASS);
    } else if (music == 0) {
        melody_voice.active = false;
        bass_voice.active = false;
    }

    for (int i = 0; i < BUFFER_SAMPLES; i++) {
        int mix = voice_sample(&melody_voice) + voice_sample(&bass_voice) + voice_sample(&sfx_voice);
        if (mix > 32767) mix = 32767;
        if (mix < -32768) mix = -32768;
        out[i] = (int16_t)mix;
    }
}

/* Mantem a fila da placa de som cheia: quando um buffer termina de tocar,
 * a waveOut sinaliza o evento e a thread o preenche e reenvia. */
static DWORD WINAPI audio_thread(LPVOID arg) {
    (void)arg;
    while (thread_running) {
        WaitForSingleObject(wave_event, 50);
        for (int i = 0; i < BUFFER_COUNT; i++) {
            if (headers[i].dwFlags & WHDR_DONE) {
                fill_buffer(buffers[i]);
                waveOutWrite(wave_out, &headers[i], sizeof(WAVEHDR));
            }
        }
    }
    return 0;
}

static void close_device(int prepared) {
    waveOutReset(wave_out);
    for (int i = 0; i < prepared; i++) {
        waveOutUnprepareHeader(wave_out, &headers[i], sizeof(WAVEHDR));
    }
    waveOutClose(wave_out);
    CloseHandle(wave_event);
    DeleteCriticalSection(&lock);
}

bool audio_init(void) {
    if (device_open) {
        return true;
    }

    build_note_table();
    InitializeCriticalSection(&lock);

    wave_event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!wave_event) {
        DeleteCriticalSection(&lock);
        return false;
    }

    WAVEFORMATEX format = {0};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = SAMPLE_RATE;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = SAMPLE_RATE * 2;

    if (waveOutOpen(&wave_out, WAVE_MAPPER, &format, (DWORD_PTR)wave_event, 0,
                    CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(wave_event);
        DeleteCriticalSection(&lock);
        return false;
    }

    /* A musica comeca ja no primeiro buffer, se estiver ligada. */
    music_playing = music_enabled && music_active;
    pending_music = music_playing ? 1 : -1;

    for (int i = 0; i < BUFFER_COUNT; i++) {
        headers[i].lpData = (LPSTR)buffers[i];
        headers[i].dwBufferLength = sizeof(buffers[i]);
        headers[i].dwFlags = 0;
        if (waveOutPrepareHeader(wave_out, &headers[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            close_device(i);
            return false;
        }
    }
    for (int i = 0; i < BUFFER_COUNT; i++) {
        fill_buffer(buffers[i]);
        waveOutWrite(wave_out, &headers[i], sizeof(WAVEHDR));
    }

    thread_running = 1;
    audio_thread_handle = CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    if (!audio_thread_handle) {
        thread_running = 0;
        close_device(BUFFER_COUNT);
        return false;
    }

    device_open = true;
    return true;
}

void audio_shutdown(void) {
    if (!device_open) {
        return;
    }
    thread_running = 0;
    SetEvent(wave_event);
    WaitForSingleObject(audio_thread_handle, 1000);
    CloseHandle(audio_thread_handle);
    close_device(BUFFER_COUNT);
    device_open = false;
}

static void post_effect(SoundEffect effect) {
    if (!device_open) {
        return;
    }
    EnterCriticalSection(&lock);
    pending_effect = (int)effect;
    LeaveCriticalSection(&lock);
}

static void post_music(bool play) {
    if (!device_open) {
        return;
    }
    EnterCriticalSection(&lock);
    pending_music = play ? 1 : 0;
    LeaveCriticalSection(&lock);
}

size_t audio_memory_bytes(void) {
    return device_open ? sizeof(buffers) : 0;
}

#else /* Outras plataformas: sem som. */

bool audio_init(void) {
    return false;
}

void audio_shutdown(void) {
}

static void post_effect(SoundEffect effect) {
    (void)effect;
}

static void post_music(bool play) {
    (void)play;
}

size_t audio_memory_bytes(void) {
    return 0;
}

#endif

/* --------------------------------------------- Comum a todas as plataformas --- */

bool audio_available(void) {
    return device_open;
}

static void update_music(void) {
    bool want = music_enabled && music_active;
    if (want != music_playing) {
        music_playing = want;
        post_music(want);
    }
}

void audio_play(SoundEffect effect) {
    if (sfx_enabled && (int)effect >= 0 && (int)effect < SFX_COUNT) {
        post_effect(effect);
    }
}

void audio_set_music_enabled(bool enabled) {
    music_enabled = enabled;
    update_music();
}

void audio_set_sfx_enabled(bool enabled) {
    sfx_enabled = enabled;
}

bool audio_music_enabled(void) {
    return music_enabled;
}

bool audio_sfx_enabled(void) {
    return sfx_enabled;
}

void audio_set_music_active(bool active) {
    music_active = active;
    update_music();
}
