#include "oled.h"
#include "font6x8.h"

#define OLED_ADDR 0x78

unsigned char xdata oled_fb[1024];

static unsigned char oled_ok = 1;

/* Bounded wait: a missing OLED must not hang the game. */
static void i2c_wait(void)
{
    unsigned int n = 2000;
    while (!(I2CMSST & 0x40)) {
        if (--n == 0) {
            oled_ok = 0;
            break;
        }
    }
    I2CMSST &= ~0x40;
}

static void i2c_start(void)
{
    if (!oled_ok) return;
    I2CMSCR = 0x01;
    i2c_wait();
}

static void i2c_send(unsigned char dat)
{
    if (!oled_ok) return;
    I2CTXD = dat;
    I2CMSCR = 0x02;
    i2c_wait();
    I2CMSCR = 0x03;
    i2c_wait();
}

static void i2c_stop(void)
{
    if (!oled_ok) return;
    I2CMSCR = 0x06;
    i2c_wait();
}

static void oled_cmd(unsigned char cmd)
{
    i2c_start();
    i2c_send(OLED_ADDR);
    i2c_send(0x00);
    i2c_send(cmd);
    i2c_stop();
}

static void oled_page(unsigned char page)
{
    i2c_start();
    i2c_send(OLED_ADDR);
    i2c_send(0x00);
    i2c_send((unsigned char)(0xB0 | page));
    i2c_send(0x10);
    i2c_send(0x00);
    i2c_stop();
}

void oled_init(void)
{
    oled_ok = 1;
    oled_cmd(0xAE);
    oled_cmd(0xD5); oled_cmd(0x80);
    oled_cmd(0xA8); oled_cmd(0x3F);
    oled_cmd(0xD3); oled_cmd(0x00);
    oled_cmd(0x40);
    oled_cmd(0x8D); oled_cmd(0x14);
    oled_cmd(0x20); oled_cmd(0x02);
    oled_cmd(0xA1);
    oled_cmd(0xC8);
    oled_cmd(0xDA); oled_cmd(0x12);
    oled_cmd(0x81); oled_cmd(0xCF);
    oled_cmd(0xD9); oled_cmd(0xF1);
    oled_cmd(0xDB); oled_cmd(0x40);
    oled_cmd(0xA4);
    oled_cmd(0xA6);
    oled_cmd(0xAF);
    oled_clear();
    oled_flush();
}

void oled_clear(void)
{
    unsigned int i;
    for (i = 0; i < 1024; i++) oled_fb[i] = 0;
}

void oled_flush(void)
{
    unsigned char page, i;
    unsigned int idx;

    if (!oled_ok) return;
    for (page = 0; page < 8; page++) {
        if (!oled_ok) return;
        oled_page(page);
        i2c_start();
        i2c_send(OLED_ADDR);
        i2c_send(0x40);
        idx = (unsigned int)page << 7;
        for (i = 0; i < 128; i++) {
            i2c_send(oled_fb[idx + i]);
        }
        i2c_stop();
    }
}

void oled_pixel(unsigned char x, unsigned char y)
{
    if (x >= 128 || y >= 64) return;
    oled_fb[((unsigned int)(y >> 3) << 7) + x] |= (unsigned char)(1 << (y & 7));
}

void oled_clear_rect(unsigned char x, unsigned char y, unsigned char w, unsigned char h)
{
    unsigned char i, j;
    for (i = 0; i < w; i++) {
        if ((unsigned int)x + i >= 128) break;
        for (j = 0; j < h; j++) {
            if ((unsigned int)y + j >= 64) break;
            oled_fb[((unsigned int)((y + j) >> 3) << 7) + x + i] &= (unsigned char)~(1 << ((y + j) & 7));
        }
    }
}

void oled_fill_rect(unsigned char x, unsigned char y, unsigned char w, unsigned char h)
{
    unsigned char i, j;
    for (i = 0; i < w; i++) {
        if ((unsigned int)x + i >= 128) break;
        for (j = 0; j < h; j++) {
            if ((unsigned int)y + j >= 64) break;
            oled_pixel((unsigned char)(x + i), (unsigned char)(y + j));
        }
    }
}

void oled_hline(unsigned char x, unsigned char y, unsigned char w)
{
    unsigned char i;
    for (i = 0; i < w; i++) {
        if ((unsigned int)x + i >= 128) break;
        oled_pixel((unsigned char)(x + i), y);
    }
}

void oled_vline(unsigned char x, unsigned char y, unsigned char h)
{
    unsigned char i;
    for (i = 0; i < h; i++) {
        if ((unsigned int)y + i >= 64) break;
        oled_pixel(x, (unsigned char)(y + i));
    }
}

void oled_rect(unsigned char x, unsigned char y, unsigned char w, unsigned char h)
{
    if (w == 0 || h == 0) return;
    oled_hline(x, y, w);
    oled_hline(x, (unsigned char)(y + h - 1), w);
    oled_vline(x, y, h);
    oled_vline((unsigned char)(x + w - 1), y, h);
}

void oled_char(unsigned char x, unsigned char y, char c)
{
    unsigned char i, j, b, uc;

    uc = (unsigned char)c;
    if (uc < 32 || uc > 127) uc = (unsigned char)'?';
    for (i = 0; i < 6; i++) {
        b = ASCII6x8[(unsigned int)uc * 6 + i];
        for (j = 0; j < 8; j++) {
            if (b & (1 << j)) oled_pixel((unsigned char)(x + i), (unsigned char)(y + j));
        }
    }
}

void oled_str(unsigned char x, unsigned char y, char *s)
{
    while (*s) {
        oled_char(x, y, *s);
        x = (unsigned char)(x + 6);
        s++;
        if (x > 122) break;
    }
}

void oled_num(unsigned char x, unsigned char y, unsigned int n)
{
    char buf[5];
    unsigned char len;

    len = 0;
    if (n == 0) {
        oled_char(x, y, '0');
        return;
    }
    while (n > 0 && len < 5) {
        buf[len++] = (char)('0' + (n % 10));
        n /= 10;
    }
    while (len > 0) {
        oled_char(x, y, buf[--len]);
        x = (unsigned char)(x + 6);
    }
}

void oled_sprite(unsigned char x, unsigned char y, const unsigned char *spr)
{
    unsigned char r, c, b;
    for (r = 0; r < 8; r++) {
        b = spr[r];
        for (c = 0; c < 8; c++) {
            if (b & (1 << c)) oled_pixel((unsigned char)(x + c), (unsigned char)(y + r));
        }
    }
}
