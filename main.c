#pragma maxargs (200)
#include "AI8051U.H"
#include "intrins.h"
#include "set_io.h"
#include "set_i2c.h"
#include "set_timer.h"
#include "oled.h"

#define GRAVITY      800.0f
#define JUMP_VEL    (-280.0f)
#define SPRING_VEL  (-340.0f)
#define MOVE_SPEED   120.0f
#define MAX_FALL     260.0f
#define PLAT_N       10
#define ENEMY_N      1
#define PART_N       8
#define ST_READY     0
#define ST_PLAY      1
#define ST_OVER      2
#define PT_NORMAL    0
#define PT_MOVING    1
#define PT_BREAK     2
#define PT_SPRING    3

typedef struct
{
    float x;
    float y;
    float vx;
    unsigned char type;
    unsigned char alive;
} platform_t;

typedef struct
{
    float x;
    float y;
    float vx;
    unsigned char alive;
    float respawn;
} enemy_t;

typedef struct
{
    float x;
    float y;
    float vx;
    float vy;
    unsigned char life;
} particle_t;

static volatile unsigned int edata ticks = 0;
static unsigned char edata state = ST_READY;
static unsigned char edata release_wait = 0;
static unsigned char edata control_lock = 0;
static unsigned char edata camera_on = 0;
static float edata px, py, vx, vy, cam_y, top_y;
static unsigned int edata score = 0;
static unsigned int edata best = 0;
static unsigned int edata bonus = 0;
static platform_t edata plats[PLAT_N];
static enemy_t edata enemies[ENEMY_N];
static particle_t edata parts[PART_N];
static unsigned long edata rng_seed = 12345UL;

static const unsigned char player_frames[2][8] =
{
    {0x3C, 0x7E, 0xDB, 0xFF, 0xFF, 0x7E, 0x3C, 0x18},
    {0x3C, 0x7E, 0xDB, 0xFF, 0xFF, 0x7E, 0x66, 0x42}
};

static const unsigned char enemy_sprite[8] =
{
    0x3C, 0x7E, 0xE7, 0xDB, 0xDB, 0xE7, 0x7E, 0x3C
};

static const unsigned char star_x[12] =
{
    5, 18, 31, 44, 57, 70, 83, 96, 109, 122, 15, 90
};

static const unsigned char star_y[12] =
{
    12, 28, 45, 8, 33, 55, 20, 40, 15, 50, 60, 3
};

static void delay_50us(void)
{
    unsigned int i;
    for (i = 0; i < 2000; i++) _nop_();
}

static void clock_init(void)
{
    CLKDIV = 0;
    HSCLKDIV = 1;
    TFPU_CLKDIV = 1;
    CLKSEL = 0x00;
    CLKSEL |= 0x80;
    USBCLK = (USBCLK & ~0x60) | 0x40;
    USBCLK |= 0x80;
    delay_50us();
}

#pragma OPTIMIZE (3)
static void tfpu_init(void)
{
    DMAIR = 0x3F;
    DMAIR = 0x31;
    DMAIR = 0x32;
}
#pragma OPTIMIZE (7)

static void timer_tick(void)
{
    ticks++;
}

static unsigned int rnd(void)
{
    rng_seed = rng_seed * 1103515245UL + 12345UL;
    return (unsigned int)((rng_seed >> 16) & 0x7FFF);
}

static unsigned char pick_platform_type(void)
{
    unsigned int r;

    r = rnd() % 100;
    if (r < 65) return PT_NORMAL;
    if (r < 80) return PT_MOVING;
    if (r < 88) return PT_BREAK;
    return PT_SPRING;
}

static void spawn_particle(float x, float y, float pvx, float pvy, unsigned char life)
{
    unsigned char i;

    for (i = 0; i < PART_N; i++) {
        if (parts[i].life == 0) {
            parts[i].x = x;
            parts[i].y = y;
            parts[i].vx = pvx;
            parts[i].vy = pvy;
            parts[i].life = life;
            return;
        }
    }
}

static void burst(float x, float y, unsigned char n)
{
    unsigned char i;
    float pvx, pvy;

    for (i = 0; i < n; i++) {
        pvx = (float)((int)(rnd() % 61) - 30);
        pvy = (float)((int)(rnd() % 61) - 30);
        spawn_particle(x, y, pvx, pvy, (unsigned char)(8 + (rnd() % 8)));
    }
}

static void reset_enemy(unsigned char i)
{
    enemies[i].x = (float)(rnd() % 112);
    enemies[i].y = top_y - 24.0f;
    enemies[i].vx = (rnd() & 1) ? 15.0f : -15.0f;
    enemies[i].alive = 1;
    enemies[i].respawn = 0.0f;
}

static void game_reset(void)
{
    unsigned char i;

    px = 60.0f;
    py = 52.0f;
    vx = 0.0f;
    vy = 0.0f;
    cam_y = 0.0f;
    top_y = 60.0f;
    score = 0;
    bonus = 0;
    release_wait = 0;
    control_lock = 1;
    camera_on = 0;

    plats[0].x = 56.0f;
    plats[0].y = 60.0f;
    plats[0].vx = 0.0f;
    plats[0].type = PT_NORMAL;
    plats[0].alive = 1;

    for (i = 1; i < PLAT_N; i++) {
        top_y -= (float)(14 + (rnd() % 8));
        plats[i].x = (float)(rnd() % 112);
        plats[i].y = top_y;
        plats[i].vx = 0.0f;
        if (i < 4) {
            plats[i].type = PT_NORMAL;
        } else {
            plats[i].type = pick_platform_type();
            if (plats[i].type == PT_MOVING) {
                plats[i].vx = (rnd() & 1) ? 18.0f : -18.0f;
            }
        }
        plats[i].alive = 1;
    }

    for (i = 0; i < PART_N; i++) parts[i].life = 0;

    for (i = 0; i < ENEMY_N; i++) {
        enemies[i].alive = 0;
        enemies[i].respawn = 0.0f;
    }

    state = ST_PLAY;
}

static void game_over(void)
{
    state = ST_OVER;
    release_wait = 1;
    if (score > best) best = score;
    if (best > 9999) best = 9999;
}

static void game_update(float dt)
{
    unsigned char i;
    float old_bottom, new_bottom;

    if (state != ST_PLAY) return;

    for (i = 0; i < PLAT_N; i++) {
        if (plats[i].type == PT_MOVING) {
            plats[i].x += plats[i].vx * dt;
            if (plats[i].x < 0.0f) {
                plats[i].x = 0.0f;
                plats[i].vx = -plats[i].vx;
            }
            if (plats[i].x > 112.0f) {
                plats[i].x = 112.0f;
                plats[i].vx = -plats[i].vx;
            }
        }
    }

    vx = 0.0f;
    if (control_lock) {
        if (P32 == 1 && P33 == 1) control_lock = 0;
    } else {
        if (P32 == 0) vx -= MOVE_SPEED;
        if (P33 == 0) vx += MOVE_SPEED;
    }
    px += vx * dt;
    if (px < 0.0f) px = 120.0f;
    if (px > 120.0f) px = 0.0f;

    old_bottom = py + 8.0f;
    vy += GRAVITY * dt;
    if (vy > MAX_FALL) vy = MAX_FALL;
    py += vy * dt;
    new_bottom = py + 8.0f;

    if (vy > 0.0f) {
        for (i = 0; i < PLAT_N; i++) {
            if (!plats[i].alive) continue;
            if (px + 9.0f >= plats[i].x && px <= plats[i].x + 17.0f) {
                if (old_bottom <= plats[i].y && new_bottom >= plats[i].y) {
                    py = plats[i].y - 8.0f;
                    if (i != 0) camera_on = 1;
                    if (plats[i].type == PT_SPRING) {
                        vy = SPRING_VEL;
                        burst(px + 4.0f, plats[i].y, 4);
                    } else {
                        vy = JUMP_VEL;
                        if (plats[i].type == PT_BREAK) {
                            plats[i].alive = 0;
                            burst(px + 4.0f, plats[i].y, 6);
                        } else {
                            burst(px + 4.0f, plats[i].y, 2);
                        }
                    }
                    break;
                }
            }
        }
    }

    for (i = 0; i < ENEMY_N; i++) {
        if (!enemies[i].alive) continue;
        if (px + 7.0f >= enemies[i].x && px <= enemies[i].x + 7.0f) {
            if (py + 8.0f >= enemies[i].y && py <= enemies[i].y + 7.0f) {
                if (vy > 0.0f && old_bottom <= enemies[i].y + 3.0f) {
                    py = enemies[i].y - 8.0f;
                    vy = JUMP_VEL;
                    bonus += 50;
                    burst(px + 4.0f, enemies[i].y, 6);
                    enemies[i].alive = 0;
                    enemies[i].respawn = 2.0f;
                } else {
                    game_over();
                    return;
                }
            }
        }
    }

    if (camera_on && py < cam_y + 4.0f) cam_y = py - 4.0f;

    for (i = 0; i < PLAT_N; i++) {
        if (!plats[i].alive || plats[i].y - cam_y > 70.0f) {
            top_y -= (float)(14 + (rnd() % 8));
            plats[i].x = (float)(rnd() % 112);
            plats[i].y = top_y;
            plats[i].type = pick_platform_type();
            plats[i].vx = 0.0f;
            if (plats[i].type == PT_MOVING) {
                plats[i].vx = (rnd() & 1) ? 18.0f : -18.0f;
            }
            plats[i].alive = 1;
        }
    }

    for (i = 0; i < ENEMY_N; i++) {
        if (enemies[i].alive) {
            enemies[i].x += enemies[i].vx * dt;
            if (enemies[i].x < 0.0f) {
                enemies[i].x = 0.0f;
                enemies[i].vx = -enemies[i].vx;
            }
            if (enemies[i].x > 120.0f) {
                enemies[i].x = 120.0f;
                enemies[i].vx = -enemies[i].vx;
            }
            if (enemies[i].y - cam_y > 70.0f) reset_enemy(i);
        } else {
            enemies[i].respawn -= dt;
            if (camera_on && enemies[i].respawn <= 0.0f) reset_enemy(i);
        }
    }

    for (i = 0; i < PART_N; i++) {
        if (parts[i].life) {
            parts[i].x += parts[i].vx * dt;
            parts[i].y += parts[i].vy * dt;
            parts[i].vy += 400.0f * dt;
            parts[i].life--;
        }
    }

    if (cam_y < 0.0f) score = (unsigned int)(-cam_y / 8.0f);
    else score = 0;
    score += bonus;
    if (score > 9999) score = 9999;

    if (py - cam_y > 64.0f) game_over();
}

static void draw_platform(unsigned char i)
{
    float syf;
    unsigned char sx, sy;

    if (!plats[i].alive) return;
    syf = plats[i].y - cam_y;
    if (syf < 0.0f || syf >= 64.0f) return;
    sx = (unsigned char)plats[i].x;
    sy = (unsigned char)syf;

    if (plats[i].type == PT_BREAK) {
        oled_fill_rect(sx, sy, 7, 3);
        oled_fill_rect((unsigned char)(sx + 9), sy, 7, 3);
    } else {
        oled_fill_rect(sx, sy, 16, 3);
        if (plats[i].type == PT_SPRING) {
            if (sy >= 3) {
                oled_vline((unsigned char)(sx + 7), (unsigned char)(sy - 3), 3);
                oled_vline((unsigned char)(sx + 8), (unsigned char)(sy - 3), 3);
            }
        } else if (plats[i].type == PT_MOVING) {
            oled_clear_rect((unsigned char)(sx + 2), (unsigned char)(sy + 1), 1, 1);
            oled_clear_rect((unsigned char)(sx + 13), (unsigned char)(sy + 1), 1, 1);
        }
    }
}

static void draw_enemy(unsigned char i)
{
    float syf;

    if (!enemies[i].alive) return;
    syf = enemies[i].y - cam_y;
    if (syf < 0.0f || syf >= 64.0f) return;
    oled_sprite((unsigned char)enemies[i].x, (unsigned char)syf, enemy_sprite);
}

static void draw_particles(void)
{
    unsigned char i;
    float syf;

    for (i = 0; i < PART_N; i++) {
        if (parts[i].life) {
            syf = parts[i].y - cam_y;
            if (syf >= 0.0f && syf < 64.0f) {
                oled_pixel((unsigned char)parts[i].x, (unsigned char)syf);
            }
        }
    }
}

static void draw_stars(void)
{
    unsigned char i, sy;
    float par;

    par = -cam_y * 0.25f;
    if (par < 0.0f) par = 0.0f;
    for (i = 0; i < 12; i++) {
        sy = (unsigned char)(((int)par + star_y[i]) & 63);
        oled_pixel(star_x[i], sy);
    }
}

static void draw_dotted_hline(unsigned char y)
{
    unsigned char x;

    for (x = 0; x < 128; x += 2) oled_pixel(x, y);
}

static void draw_hud(void)
{
    oled_str(0, 0, "S");
    oled_num(6, 0, score);
    oled_str(36, 0, "B");
    oled_num(42, 0, best);
    draw_dotted_hline(9);
}

static void draw_player(void)
{
    float syf;
    unsigned char frame;

    syf = py - cam_y;
    if (syf < 0.0f || syf >= 64.0f) return;
    frame = (unsigned char)((ticks / 5) & 1);
    oled_sprite((unsigned char)px, (unsigned char)syf, player_frames[frame]);
}

static void draw_title(void)
{
    oled_clear();
    oled_rect(0, 0, 128, 64);
    oled_str(28, 8, "DOODLE");
    oled_str(34, 20, "JUMP");
    oled_sprite(60, (unsigned char)(36 + ((ticks / 10) % 8)),
                player_frames[(ticks / 5) & 1]);
    oled_fill_rect(16, 56, 16, 3);
    oled_fill_rect(56, 56, 16, 3);
    oled_fill_rect(96, 56, 16, 3);
    if ((ticks / 50) & 1) {
        oled_str(16, 46, "P32/P33 START");
    }
}

static void draw_game_over(void)
{
    oled_clear();
    oled_rect(0, 0, 128, 64);
    oled_str(28, 8, "GAME OVER");
    oled_str(16, 24, "SCORE");
    oled_num(52, 24, score);
    oled_str(16, 36, "BEST");
    oled_num(46, 36, best);
    if ((ticks / 50) & 1) {
        oled_str(16, 52, "P32/P33 RETRY");
    }
}

static void game_draw(void)
{
    unsigned char i;

    if (state == ST_READY) {
        draw_title();
        return;
    }
    if (state == ST_OVER) {
        draw_game_over();
        return;
    }

    oled_clear();
    draw_stars();
    for (i = 0; i < PLAT_N; i++) draw_platform(i);
    for (i = 0; i < ENEMY_N; i++) draw_enemy(i);
    draw_player();
    draw_particles();
    draw_hud();
}

void main(void)
{
    unsigned int now, last, elapsed, i;

    EAXFR = 1;
    WTST = 0;
    CKCON = 0;

    clock_init();
    tfpu_init();

    set_timer_fosc(40000000L);
    set_i2c_fosc(40000000L);

    set_io_mode(pu_mode, Pin23, Pin24, Pin32, Pin33, Pin_End);
    set_i2c_mode(I2c0, I2c_P24_3, I2c_End);
    I2CMSCR &= ~0x80;

    oled_init();

    set_timer_isr(Timer0, timer_tick);
    set_timer_mode(Timer0, "10ms", Timer_End);
    EA = 1;

    last = 0;
    while (1) {
        EA = 0;
        now = ticks;
        EA = 1;
        elapsed = now - last;
        if (elapsed == 0) continue;
        last = now;
        if (elapsed > 5) elapsed = 5;

        if (state == ST_OVER) {
            if (release_wait) {
                if (P32 == 1 && P33 == 1) release_wait = 0;
            } else if (P32 == 0 || P33 == 0) {
                game_reset();
            }
        } else if (state == ST_READY) {
            if (P32 == 0 || P33 == 0) game_reset();
        } else {
            for (i = 0; i < elapsed; i++) game_update(0.01f);
        }

        game_draw();
        oled_flush();
    }
}
