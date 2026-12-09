#ifndef __OLED_H__
#define __OLED_H__

#include "AI8051U.H"

void oled_init(void);
void oled_clear(void);
void oled_flush(void);
void oled_pixel(unsigned char x, unsigned char y);
void oled_clear_rect(unsigned char x, unsigned char y, unsigned char w, unsigned char h);
void oled_fill_rect(unsigned char x, unsigned char y, unsigned char w, unsigned char h);
void oled_hline(unsigned char x, unsigned char y, unsigned char w);
void oled_vline(unsigned char x, unsigned char y, unsigned char h);
void oled_rect(unsigned char x, unsigned char y, unsigned char w, unsigned char h);
void oled_char(unsigned char x, unsigned char y, char c);
void oled_str(unsigned char x, unsigned char y, char *s);
void oled_num(unsigned char x, unsigned char y, unsigned int n);
void oled_sprite(unsigned char x, unsigned char y, const unsigned char *spr);

#endif
