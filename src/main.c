#include "spectrum.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

#include "game_data.h"
#include "icon_data.h"

static void config_path(char *out, size_t outsz) {
    const char *base = SDL_GetBasePath();
    if (base && base[0]) {
        snprintf(out, outsz, "%sstar_raiders2.cfg", base);
        /* SDL_GetBasePath returns allocated string */
        SDL_free((void*)base);
    } else {
        snprintf(out, outsz, "star_raiders2.cfg");
    }
}

static void load_config(const char *path, SpecRenderOpts *ro, int *win_w, int *win_h, int *win_x, int *win_y) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char key[64]; int val;
        if (sscanf(line, "%63[^=]=%d", key, &val) != 2) continue;
        if (strcmp(key, "smooth") == 0) ro->smooth = val != 0;
        else if (strcmp(key, "declash") == 0) ro->declash = val != 0;
        else if (strcmp(key, "crt") == 0) ro->crt = val != 0;
        else if (strcmp(key, "bloom") == 0) ro->bloom = val != 0;
        else if (strcmp(key, "win_w") == 0 && win_w) *win_w = val;
        else if (strcmp(key, "win_h") == 0 && win_h) *win_h = val;
        else if (strcmp(key, "win_x") == 0 && win_x) *win_x = val;
        else if (strcmp(key, "win_y") == 0 && win_y) *win_y = val;
    }
    fclose(f);
}

static void save_config(const char *path, const SpecRenderOpts *ro, SDL_Window *win) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    int w=0,h=0,x=0,y=0;
    SDL_GetWindowSize(win, &w, &h);
    SDL_GetWindowPosition(win, &x, &y);
    fprintf(f, "smooth=%d\n", ro->smooth?1:0);
    fprintf(f, "declash=%d\n", ro->declash?1:0);
    fprintf(f, "crt=%d\n", ro->crt?1:0);
    fprintf(f, "bloom=%d\n", ro->bloom?1:0);
    fprintf(f, "win_w=%d\n", w);
    fprintf(f, "win_h=%d\n", h);
    fprintf(f, "win_x=%d\n", x);
    fprintf(f, "win_y=%d\n", y);
    fclose(f);
}

typedef struct { SDL_Scancode sc; int row; int bit; } KeyMap;

/* ZX Spectrum 48K keyboard matrix:
   row 0 (FEFE): SHIFT,Z,X,C,V  bits 0..4
   row 1 (FDFE): A,S,D,F,G
   row 2 (FBFE): Q,W,E,R,T
   row 3 (F7FE): 1,2,3,4,5
   row 4 (EFFE): 0,9,8,7,6
   row 5 (DFFE): P,O,I,U,Y
   row 6 (BFFE): ENTER,L,K,J,H
   row 7 (7FFE): SPACE,SYM,M,N,B
*/
static const KeyMap keymap[] = {
    {SDL_SCANCODE_LSHIFT, 0,0}, {SDL_SCANCODE_RSHIFT,0,0}, /* Caps Shift on Shift */
    {SDL_SCANCODE_Z,0,1},{SDL_SCANCODE_X,0,2},{SDL_SCANCODE_C,0,3},{SDL_SCANCODE_V,0,4},
    {SDL_SCANCODE_A,1,0},{SDL_SCANCODE_S,1,1},{SDL_SCANCODE_D,1,2},{SDL_SCANCODE_F,1,3},{SDL_SCANCODE_G,1,4},
    {SDL_SCANCODE_Q,2,0},{SDL_SCANCODE_W,2,1},{SDL_SCANCODE_E,2,2},{SDL_SCANCODE_R,2,3},{SDL_SCANCODE_T,2,4},
    {SDL_SCANCODE_1,3,0},{SDL_SCANCODE_2,3,1},{SDL_SCANCODE_3,3,2},{SDL_SCANCODE_4,3,3},{SDL_SCANCODE_5,3,4},
    {SDL_SCANCODE_0,4,0},{SDL_SCANCODE_9,4,1},{SDL_SCANCODE_8,4,2},{SDL_SCANCODE_7,4,3},{SDL_SCANCODE_6,4,4},
    {SDL_SCANCODE_P,5,0},{SDL_SCANCODE_O,5,1},{SDL_SCANCODE_I,5,2},{SDL_SCANCODE_U,5,3},{SDL_SCANCODE_Y,5,4},
    {SDL_SCANCODE_RETURN,6,0},{SDL_SCANCODE_L,6,1},{SDL_SCANCODE_K,6,2},{SDL_SCANCODE_J,6,3},{SDL_SCANCODE_H,6,4},
    {SDL_SCANCODE_SPACE,7,0},{SDL_SCANCODE_LALT,7,1},{SDL_SCANCODE_RALT,7,1},{SDL_SCANCODE_M,7,2},{SDL_SCANCODE_N,7,3},{SDL_SCANCODE_B,7,4},
};
static const int keymap_count = (int)(sizeof(keymap)/sizeof(keymap[0]));

static void usage(const char *argv0) {
    fprintf(stderr,
        "Star Raiders II (ZX Spectrum) - SDL2 port (self-contained)\n"
        "Usage: %s [--scale N] [--frames N] [--dump file.ppm] [--nosound]\n"
        "\n"
        "Game data and 48K ROM are embedded into the executable.\n"
        "Controls: Arrows = movement, Left Ctrl = fire, Left/Right Shift = Caps Shift.\n"
        "  W = weapon, SPACE = map/hyperjump, T = radar/status, S = shields, L = level.\n"
        "F9 = smoothing, F10 = de-clash 8x8, F11 = CRT TV, F12 = bloom.\n"
        "Esc = quit, F6 = dump frame to frame.ppm\n", argv0);
}

/* Icon surface for SDL_SetWindowIcon (X11 taskbar / Windows window icon). */
static SDL_Surface *make_icon_surface(void) {
    return SDL_CreateRGBSurfaceWithFormatFrom(
        (void*)srii_icon_pixels, SRII_ICON_W, SRII_ICON_H, 32,
        SRII_ICON_W * (int)sizeof(unsigned int), SDL_PIXELFORMAT_ARGB8888);
}

static void audio_callback(void *userdata, Uint8 *stream, int len) {
    Spectrum *spec = (Spectrum*)userdata;
    spectrum_audio_read(spec, stream, len);
}


static void debug_dump(const char *tag, const Spectrum *s, int frame) {
    const uint8_t *m = s->mem;
    uint8_t cc = m[0xFFCC] & 0x1F;
    fprintf(stderr,
        "[dbg %s frame=%d] FF03=%02X FF0A=%02X FF0B=%02X FF86=%02X FF8A=%02X FF8D=%02X "
        "FF97=%02X FFB4=%02X FFB5=%02X FFCC=%02X FFCD=%02X FFCA=%02X FFCB=%02X FFD5=%02X FFD6=%02X "
        "F200=%02X F201=%02X FF60=%02X FF61=%02X Xcc=%02X Ycc=%02X X0=%02X Y0=%02X\n",
        tag, frame,
        m[0xFF03],m[0xFF0A],m[0xFF0B],m[0xFF86],m[0xFF8A],m[0xFF8D],
        m[0xFF97],m[0xFFB4],m[0xFFB5],m[0xFFCC],m[0xFFCD],m[0xFFCA],m[0xFFCB],m[0xFFD5],m[0xFFD6],
        m[0xF200],m[0xF201],m[0xFF60],m[0xFF61],m[0x6333 + cc],m[0x6357 + cc],m[0x6333],m[0x6357]);
    fflush(stderr);
}
static void dump_ppm(const char *path, const uint32_t *pixels, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i=0;i<w*h;i++) {
        uint32_t p = pixels[i];
        unsigned char rgb[3] = { (unsigned char)((p>>16)&0xFF), (unsigned char)((p>>8)&0xFF), (unsigned char)(p&0xFF) };
        fwrite(rgb,1,3,f);
    }
    fclose(f);
    printf("Dumped %s\n", path);
}

int main(int argc, char **argv) {
    int scale = 3;
    int max_frames = -1;
    const char *dump = NULL;
    bool sound_enabled = true;
    for (int i=1;i<argc;i++) {
        if (strcmp(argv[i],"--scale")==0 && i+1<argc) scale = atoi(argv[++i]);
        else if (strcmp(argv[i],"--frames")==0 && i+1<argc) max_frames = atoi(argv[++i]);
        else if (strcmp(argv[i],"--dump")==0 && i+1<argc) dump = argv[++i];
        else if (strcmp(argv[i],"--nosound")==0) sound_enabled = false;
        else if (strcmp(argv[i],"--help")==0 || strcmp(argv[i],"-h")==0) { usage(argv[0]); return 0; }
        else { fprintf(stderr,"Unknown arg: %s\n", argv[i]); usage(argv[0]); return 1; }
    }
    if (scale < 1) scale = 1;
    if (scale > 8) scale = 8;

    Spectrum spec;
    spectrum_init(&spec); /* embedded ROM is loaded here */

    /* Embedded game data from StarRaidersII.SCL: STAR3 at 0x7530, STAR2 at 0xF100 */
    spectrum_load(&spec, 0x7530, game_sr03, game_sr03_len);
    spectrum_load(&spec, 0xF100, game_sr02, game_sr02_len);
    spec.mem[0x5C48] = 0x00;

    /* Entry point: BASIC did RANDOMIZE USR 30000 (0x7530) */
    spectrum_reset_to(&spec, 0x7530, 0x752F);
    printf("Start PC=0x7530 SP=0x752F (embedded game data, ROM 48K)\n");

    /* If running headless dump only */
    if (dump && max_frames > 0 && SDL_getenv("SDL_VIDEODRIVER") && strcmp(SDL_getenv("SDL_VIDEODRIVER"), "dummy") == 0) {
        /* still init video for consistency? skip window */
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    /* Crisp ZX pixels, and a stable app id on Wayland/GTK-style desktops where supported. */
//	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
//	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "best");

    SDL_SetHint("SDL_VIDEO_WAYLAND_APP_ID", "srii");
    SDL_SetHint("SDL_HINT_VIDEO_WAYLAND_APP_ID", "srii");
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = 44100;
    want.format = AUDIO_U8;
    want.channels = 1;
    want.samples = 1024;
    want.callback = audio_callback;
    want.userdata = &spec;
    SDL_AudioDeviceID audio_dev = 0;
    if (sound_enabled) {
        audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (!audio_dev) fprintf(stderr, "SDL_OpenAudioDevice: %s (sound disabled)\n", SDL_GetError());
        else SDL_PauseAudioDevice(audio_dev, 0);
    }

    SpecRenderOpts ropts = { true, false, false, false };
    char cfgpath[1024]; config_path(cfgpath, sizeof(cfgpath));
    int cfg_w=0,cfg_h=0,cfg_x=SDL_WINDOWPOS_CENTERED,cfg_y=SDL_WINDOWPOS_CENTERED;
    load_config(cfgpath, &ropts, &cfg_w, &cfg_h, &cfg_x, &cfg_y);

    const int W = 256, H = 192, BORDER = 2;//32;
    int winW = (W + BORDER*2) * scale;
    int winH = (H + BORDER*2) * scale;
    if (cfg_w > 0 && cfg_h > 0) { winW = cfg_w; winH = cfg_h; }
    SDL_Window *win = SDL_CreateWindow("Star Raiders II (ZX Spectrum) - SDL2 port",
        cfg_x, cfg_y, winW, winH,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); SDL_Quit(); return 1; }
    SDL_SetWindowMinimumSize(win, W + BORDER*2, H + BORDER*2);
    SDL_Surface *icon = make_icon_surface();
    if (icon) { SDL_SetWindowIcon(win, icon); SDL_FreeSurface(icon); }

    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError()); SDL_DestroyWindow(win); SDL_Quit(); return 1; }
    /* Logical size keeps the 5:4 (320x256) ZX screen+border aspect when resizing,
       with black letterbox bars instead of stretching. */
    SDL_RenderSetLogicalSize(ren, W + BORDER*2, H + BORDER*2);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    if (!tex) { fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError()); SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit(); return 1; }

    uint32_t *pixels = (uint32_t*)malloc(W * H * sizeof(uint32_t));
    if (!pixels) { fprintf(stderr,"oom\n"); return 1; }

    int frames = 0;
    bool running = true;
    Uint32 next_tick = SDL_GetTicks();
    const Uint32 frame_ms = 20; /* 50 Hz */

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            else if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
                bool pressed = (ev.type == SDL_KEYDOWN);
                SDL_Scancode sc = ev.key.keysym.scancode;
                if (pressed && sc == SDL_SCANCODE_ESCAPE) { running = false; break; }
                if (pressed && sc == SDL_SCANCODE_F6) { dump_ppm("frame.ppm", pixels, W, H); debug_dump("F6", &spec, frames); }
                if (pressed && sc == SDL_SCANCODE_F7) { debug_dump("F7", &spec, frames); printf("[dbg] logged to stderr (run from terminal to capture)\n"); }
                if (pressed && sc == SDL_SCANCODE_F9)  { ropts.smooth = !ropts.smooth; printf("Smoothing: %s\n", ropts.smooth?"on":"off"); }
                if (pressed && sc == SDL_SCANCODE_F10) { ropts.declash = !ropts.declash; printf("De-clash 8x8: %s\n", ropts.declash?"on":"off"); }
                if (pressed && sc == SDL_SCANCODE_F11) { ropts.crt = !ropts.crt; printf("CRT TV: %s\n", ropts.crt?"on":"off"); }
                if (pressed && sc == SDL_SCANCODE_F12) { ropts.bloom = !ropts.bloom; printf("Bloom: %s\n", ropts.bloom?"on":"off"); }
                bool handled = false;
                /* Kempston joystick on arrows + Left Ctrl = FIRE */
                if (sc == SDL_SCANCODE_RIGHT) { spectrum_set_kempston(&spec, 0x01, pressed); handled = true; }
                if (sc == SDL_SCANCODE_LEFT)  { spectrum_set_kempston(&spec, 0x02, pressed); handled = true; }
                if (sc == SDL_SCANCODE_DOWN)  { spectrum_set_kempston(&spec, 0x04, pressed); handled = true; }
                if (sc == SDL_SCANCODE_UP)    { spectrum_set_kempston(&spec, 0x08, pressed); handled = true; }
                if (sc == SDL_SCANCODE_LCTRL) { spectrum_set_kempston(&spec, 0x10, pressed); handled = true; }
                if (!handled) {
                    for (int k=0;k<keymap_count;k++) {
                        if (keymap[k].sc == sc) spectrum_set_key(&spec, keymap[k].row, keymap[k].bit, pressed);
                    }
                }
            }
        }

        spectrum_frame(&spec);
        frames++;

        if (dump && frames == max_frames) {
            spectrum_render_rgba(&spec, pixels, W, &ropts);
            debug_dump("DUMP", &spec, frames);
            dump_ppm(dump, pixels, W, H);
        }

        /* render */
        spectrum_render_rgba(&spec, pixels, W, &ropts);
        SDL_UpdateTexture(tex, NULL, pixels, W * (int)sizeof(uint32_t));
        /* border color */
        uint32_t bcol = 0;
        {
            static const uint32_t pal[8] = {
                0xFF000000,0xFF0000D7,0xFFD70000,0xFFD700D7,0xFF00D700,0xFF00D7D7,0xFFD7D700,0xFFD7D7D7
            };
            bcol = pal[spec.border & 7];
        }
        SDL_SetRenderDrawColor(ren, (bcol>>16)&0xFF, (bcol>>8)&0xFF, bcol&0xFF, 255);
        SDL_RenderClear(ren);
        SDL_Rect dst = { BORDER, BORDER, W, H }; /* logical coords; renderer scales to window */
        SDL_RenderCopy(ren, tex, NULL, &dst);
        SDL_RenderPresent(ren);

        /* pace to ~50fps */
        next_tick += frame_ms;
        Uint32 now = SDL_GetTicks();
        if ((int32_t)(next_tick - now) > 0) SDL_Delay(next_tick - now);
        else next_tick = now;

        if (max_frames > 0 && frames >= max_frames) running = false;
    }

    save_config(cfgpath, &ropts, win);
    if (audio_dev) { SDL_PauseAudioDevice(audio_dev, 1); SDL_CloseAudioDevice(audio_dev); }
    free(pixels);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf("Frames: %d\n", frames);
    return 0;
}
