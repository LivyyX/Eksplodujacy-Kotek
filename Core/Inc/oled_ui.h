/*
 * oled_ui.h
 *
 *  Created on: 17 gru 2026
 *      Author: Admin
 */

#ifndef INC_OLED_UI_H_
#define INC_OLED_UI_H_

#include <stdint.h>
#include "main.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"

#define SCOREBOARD_SIZE 5

typedef struct{
	uint32_t magic;
	uint32_t scores[SCOREBOARD_SIZE];
	uint32_t checksum;
}Scoreboard_t;

typedef enum{
	STATE_MENU =0,
	STATE_PLAYING,
	STATE_EXPLODED,
	STATE_SCORES,
	STATE_AUTHORS,
	STATE_ABOUT
}GameState_t;

void OLED_UI_Init(void);
void OLED_UI_DrawMenu(uint8_t selected_idx);
void OLED_UI_DrawPlaying(uint32_t score,
                         uint32_t target_min_ms,
                         uint32_t target_max_ms,
                         uint32_t last_dt_ms,
                         const char *status_hint);
void OLED_UI_DrawExploded(uint32_t score, const char *reason, uint8_t is_new_record);
void OLED_UI_DrawScores(const Scoreboard_t *board);
void OLED_UI_DrawAuthors(void);
void OLED_UI_DrawAbout(void);
#endif /* INC_OLED_UI_H_ */
