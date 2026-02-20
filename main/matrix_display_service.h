#ifndef MATRIX_DISPLAY_SERVICE_H
#define MATRIX_DISPLAY_SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
	const uint16_t *durations_ms;
	const uint8_t (*frames)[8][4];
	size_t frame_count;
} max7219_animation_t;

esp_err_t init_matrix_display_service(int mosi_gpio, int cs_gpio, int clk_gpio, int nr_of_modules);
esp_err_t max7219_send_row(uint8_t row, const uint8_t *values);
esp_err_t max7219_send_bitmap_32x8(const uint8_t bitmap[8][4]);
esp_err_t max7219_play_animation_once(const max7219_animation_t *animation);
esp_err_t max7219_play_animation_loop(const max7219_animation_t *animation);

#endif // MATRIX_DISPLAY_SERVICE_H