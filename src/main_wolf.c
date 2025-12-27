#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <SDL.h>

#define ASSERT(_e, ...) if (!(_e)) { fprintf(stderr, __VA_ARGS__); exit(1); }

typedef float    f32;
typedef double   f64;
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   i8;
typedef int16_t  i16;
typedef int32_t  i32;
typedef int64_t  i64;
typedef size_t   usize;
typedef ssize_t  isize;

#define SCREEN_WIDTH 384
#define SCREEN_HEIGHT 216

#define PI 3.14159265359f
#define TAU (2.0f * PI)

typedef struct v2_s { f32 x, y; } v2;
typedef struct v2i_s { i32 x, y; } v2i;

#define dot(v0, v1)                  \
    ({ const v2 _v0 = (v0), _v1 = (v1); (_v0.x * _v1.x) + (_v0.y * _v1.y); })
#define length(v) ({ const v2 _v = (v); sqrtf(dot(_v, _v)); })
#define normalize(u) ({              \
        const v2 _u = (u);           \
        const f32 l = length(_u);    \
        (v2) { _u.x / l, _u.y / l }; \
    })
#define min(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a < _b ? _a : _b; })
#define max(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a > _b ? _a : _b; })
#define sign(a) ({                                       \
        __typeof__(a) _a = (a);                          \
        (__typeof__(a))(_a < 0 ? -1 : (_a > 0 ? 1 : 0)); \
    })

#define MAP_SIZE 8
static u8 MAPDATA[MAP_SIZE * MAP_SIZE] = {
    1, 1, 1, 1, 1, 1, 1, 1,
    1, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 3, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 2, 0, 4, 4, 0, 1,
    1, 0, 0, 0, 4, 0, 0, 1,
    1, 0, 3, 0, 0, 0, 0, 1,
    1, 1, 1, 1, 1, 1, 1, 1,
};

struct {
    SDL_Window *window;
    SDL_Texture *texture;
    SDL_Renderer *renderer;
    u32 pixels[SCREEN_WIDTH * SCREEN_HEIGHT];
    bool quit;

    v2 pos, dir, plane;
} state;

static inline u32 blend_colors(u32 c1, u32 c2, f32 t) {
    const u32
        r1 = (c1 >> 0) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = (c1 >> 16) & 0xFF,
        r2 = (c2 >> 0) & 0xFF, g2 = (c2 >> 8) & 0xFF, b2 = (c2 >> 16) & 0xFF;
    const u32
        r = (u32)(r1 * (1.0f - t) + r2 * t),
        g = (u32)(g1 * (1.0f - t) + g2 * t),
        b = (u32)(b1 * (1.0f - t) + b2 * t);
    return 0xFF000000 | (b << 16) | (g << 8) | r;
}

static inline f32 fractf(f32 x) {
    return x - floorf(x);
}

static inline f32 clamp01(f32 x) {
    return min(max(x, 0.0f), 1.0f);
}

static inline f32 smoothstep(f32 edge0, f32 edge1, f32 x) {
    const f32 t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

static inline u32 pack_abgr(u8 r, u8 g, u8 b) {
    return 0xFF000000 | ((u32)b << 16) | ((u32)g << 8) | r;
}

static inline u32 futuristic_wall_tex(f32 u, f32 v, int variant) {
    u = fractf(u);
    v = fractf(v);

    const f32 panel_u = floorf(u * 4.0f);
    const f32 panel_v = floorf(v * 3.0f);
    const f32 panel_alt = fmodf(panel_u + panel_v + variant, 2.0f);

    const f32 stripe = smoothstep(0.48f, 0.5f, fabsf(fractf(u * 8.0f) - 0.5f));
    const f32 slot = smoothstep(0.46f, 0.5f, fabsf(fractf(v * 6.0f) - 0.5f));
    const f32 grid = max(stripe, slot);

    const f32 pulse = 0.35f + 0.35f * sinf((u + v + variant * 0.2f) * TAU);

    const f32 base_mix = panel_alt ? 0.75f : 0.35f;
    const u8 base_r = (u8)(18 + 50 * base_mix);
    const u8 base_g = (u8)(30 + 90 * base_mix);
    const u8 base_b = (u8)(45 + 120 * base_mix);

    u8 glow_r = (u8)(40 + 80 * pulse);
    u8 glow_g = (u8)(140 + 60 * pulse);
    u8 glow_b = (u8)(180 + 40 * pulse);

    f32 light_mask = clamp01(grid);
    const u8 r = (u8)(base_r * (1.0f - light_mask) + glow_r * light_mask);
    const u8 g = (u8)(base_g * (1.0f - light_mask) + glow_g * light_mask);
    const u8 b = (u8)(base_b * (1.0f - light_mask) + glow_b * light_mask);

    return pack_abgr(r, g, b);
}

static void verline(int x, int y0, int y1, u32 color) {
    for (int y = y0; y <= y1; y++) {
        state.pixels[(y * SCREEN_WIDTH) + x] = color;
    }
}

static void render() {
    for (int x = 0; x < SCREEN_WIDTH; x++) {
        // x coordinate in space from [-1, 1]
        const f32 xcam = (2 * (x / (f32) (SCREEN_WIDTH))) - 1;

        // ray direction through this column
        const v2 dir = {
            state.dir.x + state.plane.x * xcam,
            state.dir.y + state.plane.y * xcam
        };

        v2 pos = state.pos;
        v2i ipos = { (int) pos.x, (int) pos.y };

        // distance ray must travel from one x/y side to the next
        const v2 deltadist = {
            fabsf(dir.x) < 1e-20 ? 1e30 : fabsf(1.0f / dir.x),
            fabsf(dir.y) < 1e-20 ? 1e30 : fabsf(1.0f / dir.y),
        };

        // distance from start position to first x/y side
        v2 sidedist = {
            deltadist.x * (dir.x < 0 ? (pos.x - ipos.x) : (ipos.x + 1 - pos.x)),
            deltadist.y * (dir.y < 0 ? (pos.y - ipos.y) : (ipos.y + 1 - pos.y)),
        };

        // integer step direction for x/y, calculated from overall diff
        const v2i step = { (int) sign(dir.x), (int) sign(dir.y) };

        // DDA hit
        struct { int val, side; v2 pos; } hit = { 0, 0, { 0.0f, 0.0f } };

        while (!hit.val) {
            if (sidedist.x < sidedist.y) {
                sidedist.x += deltadist.x;
                ipos.x += step.x;
                hit.side = 0;
            } else {
                sidedist.y += deltadist.y;
                ipos.y += step.y;
                hit.side = 1;
            }

            ASSERT(
                ipos.x >= 0
                && ipos.x < MAP_SIZE
                && ipos.y >= 0
                && ipos.y < MAP_SIZE,
                "DDA out of bounds");

            hit.val = MAPDATA[ipos.y * MAP_SIZE + ipos.x];
        }

        const int variant = hit.val;

        // darken colors on y-sides
        const f32 side_shade = hit.side == 1 ? 0.75f : 1.0f;

        hit.pos = (v2) { pos.x + sidedist.x, pos.y + sidedist.y };

        const f32 dperp =
            hit.side == 0 ?
                (sidedist.x - deltadist.x)
                : (sidedist.y - deltadist.y);

        const f32 h_exact = SCREEN_HEIGHT / dperp;
        const f32 y0_exact = (SCREEN_HEIGHT / 2.0f) - (h_exact / 2.0f);
        const f32 y1_exact = (SCREEN_HEIGHT / 2.0f) + (h_exact / 2.0f);
        
        const int y0 = max((int)y0_exact, 0);
        const int y1 = min((int)y1_exact, SCREEN_HEIGHT - 1);
        
        const f32 frac_top = y0_exact - floorf(y0_exact);
        const f32 frac_bot = y1_exact - floorf(y1_exact);

        verline(x, 0, max(y0 - 1, 0), 0xFF202020);

        f32 wall_x =
            hit.side == 0
                ? state.pos.y + dperp * dir.y
                : state.pos.x + dperp * dir.x;
        wall_x -= floorf(wall_x);

        if (y0 > 0 && y0 < SCREEN_HEIGHT) {
            const f32 v = 0.0f;
            const u32 tex =
                futuristic_wall_tex(wall_x, v, variant);
            const u32 shaded = blend_colors(0xFF000000, tex, side_shade);
            state.pixels[(y0 * SCREEN_WIDTH) + x] =
                blend_colors(0xFF202020, shaded, 1.0f - frac_top);
        }

        for (int y = y0 + 1; y <= y1 - 1; y++) {
            const f32 v = (y - y0_exact) / h_exact;
            const u32 tex = futuristic_wall_tex(wall_x, v, variant);
            state.pixels[(y * SCREEN_WIDTH) + x] =
                blend_colors(0xFF000000, tex, side_shade);
        }

        if (y1 > 0 && y1 < SCREEN_HEIGHT) {
            const f32 v = 1.0f;
            const u32 tex = futuristic_wall_tex(wall_x, v, variant);
            const u32 shaded = blend_colors(0xFF000000, tex, side_shade);
            state.pixels[(y1 * SCREEN_WIDTH) + x] =
                blend_colors(shaded, 0xFF505050, frac_bot);
        }

        verline(x, min(y1 + 1, SCREEN_HEIGHT - 1), SCREEN_HEIGHT - 1, 0xFF505050);
    }
}

#define PLAYER_RADIUS 0.2f

static bool is_wall(f32 x, f32 y) {
    const int ix = (int) x, iy = (int) y;
    if (ix < 0 || ix >= MAP_SIZE || iy < 0 || iy >= MAP_SIZE) return true;
    return MAPDATA[iy * MAP_SIZE + ix] != 0;
}

static bool can_move(f32 x, f32 y) {
    return !is_wall(x - PLAYER_RADIUS, y - PLAYER_RADIUS)
        && !is_wall(x + PLAYER_RADIUS, y - PLAYER_RADIUS)
        && !is_wall(x - PLAYER_RADIUS, y + PLAYER_RADIUS)
        && !is_wall(x + PLAYER_RADIUS, y + PLAYER_RADIUS);
}

static void rotate(f32 rot) {
    const v2 d = state.dir, p = state.plane;
    state.dir.x = d.x * cos(rot) - d.y * sin(rot);
    state.dir.y = d.x * sin(rot) + d.y * cos(rot);
    state.plane.x = p.x * cos(rot) - p.y * sin(rot);
    state.plane.y = p.x * sin(rot) + p.y * cos(rot);
}

int main(int argc, char *argv[]) {
    ASSERT(
        !SDL_Init(SDL_INIT_VIDEO),
        "SDL failed to initialize: %s\n",
        SDL_GetError());

    state.window =
        SDL_CreateWindow(
            "DEMO",
            SDL_WINDOWPOS_CENTERED_DISPLAY(0),
            SDL_WINDOWPOS_CENTERED_DISPLAY(0),
            1280,
            720,
            SDL_WINDOW_ALLOW_HIGHDPI);
    ASSERT(
        state.window,
        "failed to create SDL window: %s\n", SDL_GetError());

    state.renderer =
        SDL_CreateRenderer(state.window, -1, SDL_RENDERER_PRESENTVSYNC);
    ASSERT(
        state.renderer,
        "failed to create SDL renderer: %s\n", SDL_GetError());

    state.texture =
        SDL_CreateTexture(
            state.renderer,
            SDL_PIXELFORMAT_ABGR8888,
            SDL_TEXTUREACCESS_STREAMING,
            SCREEN_WIDTH,
            SCREEN_HEIGHT);
    ASSERT(
        state.texture,
        "failed to create SDL texture: %s\n", SDL_GetError());

    state.pos = (v2) { 2, 2 };
    state.dir = normalize(((v2) { -1.0f, 0.1f }));
    state.plane = (v2) { 0.0f, 0.66f };

    while (!state.quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT:
                    state.quit = true;
                    break;
            }
        }

        const f32
            rotspeed = 3.0f * 0.016f,
            movespeed = 3.0f * 0.016f;

        const u8 *keystate = SDL_GetKeyboardState(NULL);
        if (keystate[SDL_SCANCODE_LEFT]) {
            rotate(+rotspeed);
        }

        if (keystate[SDL_SCANCODE_RIGHT]) {
            rotate(-rotspeed);
        }

        if (keystate[SDL_SCANCODE_UP]) {
            const f32 nx = state.pos.x + state.dir.x * movespeed;
            const f32 ny = state.pos.y + state.dir.y * movespeed;
            if (can_move(nx, state.pos.y)) state.pos.x = nx;
            if (can_move(state.pos.x, ny)) state.pos.y = ny;
        }

        if (keystate[SDL_SCANCODE_DOWN]) {
            const f32 nx = state.pos.x - state.dir.x * movespeed;
            const f32 ny = state.pos.y - state.dir.y * movespeed;
            if (can_move(nx, state.pos.y)) state.pos.x = nx;
            if (can_move(state.pos.x, ny)) state.pos.y = ny;
        }

        memset(state.pixels, 0, sizeof(state.pixels));
        render();

        SDL_UpdateTexture(state.texture, NULL, state.pixels, SCREEN_WIDTH * 4);
        SDL_RenderCopyEx(
            state.renderer,
            state.texture,
            NULL,
            NULL,
            0.0,
            NULL,
            SDL_FLIP_VERTICAL);
        SDL_RenderPresent(state.renderer);
    }

    SDL_DestroyTexture(state.texture);
    SDL_DestroyRenderer(state.renderer);
    SDL_DestroyWindow(state.window);
    return 0;
}
