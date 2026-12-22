/*
 * oled_ui.c
 *
 *  Created on: 17 gru 2026
 *      Author: Admin
 */

#include "oled_ui.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart2;

static void uart_print(const char *str)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)str, (uint16_t)strlen(str), 500);
}

static void oled_clear(void)
{
    ssd1306_Fill(Black);
}

static void oled_line(uint8_t x, uint8_t y, const char *text)
{
    ssd1306_SetCursor(x, y);
    ssd1306_WriteString((char *)text, Font_7x10, White);
}

static void oled_flush(void)
{
    ssd1306_UpdateScreen();
}

void OLED_UI_Init(void)
{
    ssd1306_Init();
    ssd1306_Fill(Black);
    ssd1306_UpdateScreen();
}

void OLED_UI_DrawMenu(uint8_t selected_idx)
{
    const char *items[4] = {
        "1. Start",
        "2. Autorzy",
        "3. O grze",
        "4. Wyniki"
    };

    oled_clear();
    oled_line(4, 2, "EKSPLODUJACY KOTEK");

    char buf[160];
    uart_print("\r\n=== EKSPLODUJACY KOTEK ===\r\n");

    for (uint8_t i = 0; i < 4; i++)
    {
        char line[32];
        snprintf(line, sizeof(line), "%c %s", (i == selected_idx) ? '>' : ' ', items[i]);
        oled_line(4, (uint8_t)(16 + i * 11), line);

        snprintf(buf, sizeof(buf), "%s\r\n", line);
        uart_print(buf);
    }

    oled_flush();
}

void OLED_UI_DrawPlaying(uint32_t score,
                         uint32_t target_min_ms,
                         uint32_t target_max_ms,
                         uint32_t last_dt_ms,
                         const char *status_hint)
{
    char b1[32], b2[32], b3[32], b4[32];

    snprintf(b1, sizeof(b1), "PUNKTY: %lu", (unsigned long)score);
    snprintf(b2, sizeof(b2), "OKNO: %lu-%lums", (unsigned long)target_min_ms, (unsigned long)target_max_ms);
    snprintf(b3, sizeof(b3), "OSTATNIE dt: %lums", (unsigned long)last_dt_ms);
    snprintf(b4, sizeof(b4), "%s", status_hint);

    oled_clear();
    oled_line(2, 2,  b1);
    oled_line(2, 16, "  /\\_/\\  ( o.o )");
    oled_line(2, 28, b2);
    oled_line(2, 40, b3);
    oled_line(2, 52, b4);
    oled_flush();

    char ubuf[160];
    snprintf(ubuf, sizeof(ubuf), "[GRA] %s | %s | %s | %s\r\n", b1, b2, b3, b4);
    uart_print(ubuf);
}

void OLED_UI_DrawExploded(uint32_t score, const char *reason, uint8_t is_new_record)
{
    char b1[32], b2[32], b3[32];

    snprintf(b1, sizeof(b1), "BUM! KOTEK WYBUCHL!");
    snprintf(b2, sizeof(b2), "Powod: %s", reason);
    snprintf(b3, sizeof(b3), "Wynik: %lu%s", (unsigned long)score, is_new_record ? " (REKORD!)" : "");

    oled_clear();
    oled_line(2, 4,  b1);
    oled_line(2, 20, b2);
    oled_line(2, 34, b3);
    oled_line(2, 52, "Kliknij -> menu");
    oled_flush();

    char ubuf[160];
    snprintf(ubuf, sizeof(ubuf), "\r\n*** %s | %s | %s ***\r\n", b1, b2, b3);
    uart_print(ubuf);
}

void OLED_UI_DrawScores(const Scoreboard_t *board)
{
    oled_clear();
    oled_line(2, 2, "NAJLEPSZE WYNIKI");
    uart_print("\r\n--- TOP 5 WYNIKOW ---\r\n");

    for (uint8_t i = 0; i < SCOREBOARD_SIZE; i++)
    {
        char line[32];
        snprintf(line, sizeof(line), "%u. %lu pkt", (unsigned)(i + 1), (unsigned long)board->scores[i]);
        oled_line(4, (uint8_t)(15 + i * 10), line);

        char ubuf[48];
        snprintf(ubuf, sizeof(ubuf), "%s\r\n", line);
        uart_print(ubuf);
    }

    oled_flush();
}

void OLED_UI_DrawAuthors(void)
{
    oled_clear();
    oled_line(2, 2,  "AUTORZY PROJEKTU");
    oled_line(2, 13, "- Oliwia Lankiewicz");
    oled_line(2, 23, "- Helena Kisluk");
    oled_line(2, 33, "- Hubert Parzych");
    oled_line(2, 43, "- Lukasz Kazimierczuk");
    oled_line(2, 53, "Kliknij -> powrot");
    oled_flush();

    uart_print("\r\n--- AUTORZY ---\r\n- Oliwia Lankiewicz\r\n- Helena Kisluk\r\n- Hubert Parzych\r\n- Lukasz Kazimierczuk\r\n");
}

void OLED_UI_DrawAbout(void)
{
    oled_clear();
    oled_line(2, 2,  "O GRZE");
    oled_line(2, 16, "Glaszcz kotka w");
    oled_line(2, 28, "zmieniajacym sie");
    oled_line(2, 40, "tempie. Za szybko");
    oled_line(2, 52, "lub za wolno = BUM!");
    oled_flush();

    uart_print("\r\n--- O GRZE ---\r\nGlaszcz kotka w zmieniajacym sie tempie. Za szybko lub za wolno = BUM!\r\n");
}
