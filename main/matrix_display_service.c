#include "matrix_display_service.h"
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"

static spi_device_handle_t max7219_handle;
static size_t max7219_modules = 0;

static esp_err_t max7219_send_all(uint8_t address, uint8_t data)
{
	if (max7219_handle == NULL || max7219_modules == 0) {
		return ESP_ERR_INVALID_STATE;
	}

	uint8_t packet[max7219_modules * 2];
	for (size_t module = 0; module < max7219_modules; module++) {
		packet[module * 2] = address;
		packet[module * 2 + 1] = data;
	}

	spi_transaction_t transaction = {
		.length = max7219_modules * 16,
		.tx_buffer = packet,
	};

	return spi_device_transmit(max7219_handle, &transaction);
}

esp_err_t max7219_send_row(uint8_t row, const uint8_t *values)
{
	if (max7219_handle == NULL || max7219_modules == 0) {
		return ESP_ERR_INVALID_STATE;
	}
	if (values == NULL) {
		return ESP_ERR_INVALID_ARG;
	}

	uint8_t packet[max7219_modules * 2];
	for (size_t module = 0; module < max7219_modules; module++) {
		packet[module * 2] = row;
		packet[module * 2 + 1] = values[module];
	}

	spi_transaction_t transaction = {
		.length = max7219_modules * 16,
		.tx_buffer = packet,
	};

	return spi_device_transmit(max7219_handle, &transaction);
}

esp_err_t max7219_send_bitmap_32x8(const uint8_t bitmap[8][4])
{
	if (bitmap == NULL) {
		return ESP_ERR_INVALID_ARG;
	}
	if (max7219_modules != 4) {
		return ESP_ERR_INVALID_SIZE;
	}

	for (uint8_t row = 0; row < 8; row++) {
		esp_err_t error = max7219_send_row((uint8_t)(row + 1), bitmap[row]);
		if (error != ESP_OK) {
			return error;
		}
	}

	return ESP_OK;
}

static esp_err_t max7219_validate_animation(const max7219_animation_t *animation)
{
	if (animation == NULL) {
		return ESP_ERR_INVALID_ARG;
	}
	if (animation->frame_count == 0) {
		return ESP_ERR_INVALID_SIZE;
	}
	if (animation->durations_ms == NULL || animation->frames == NULL) {
		return ESP_ERR_INVALID_ARG;
	}
	return ESP_OK;
}

esp_err_t max7219_play_animation_once(const max7219_animation_t *animation)
{
	esp_err_t error = max7219_validate_animation(animation);
	if (error != ESP_OK) {
		return error;
	}

	for (size_t frame_index = 0; frame_index < animation->frame_count; frame_index++) {
		error = max7219_send_bitmap_32x8(animation->frames[frame_index]);
		if (error != ESP_OK) {
			return error;
		}

		uint16_t frame_delay_ms = animation->durations_ms[frame_index];
		if (frame_delay_ms == 0) {
			frame_delay_ms = 1;
		}
		vTaskDelay(pdMS_TO_TICKS(frame_delay_ms));
	}

	return ESP_OK;
}

esp_err_t max7219_play_animation_loop(const max7219_animation_t *animation)
{
	while (1) {
		esp_err_t error = max7219_play_animation_once(animation);
		if (error != ESP_OK) {
			return error;
		}
	}
}


esp_err_t init_matrix_display_service(int mosi_gpio, int cs_gpio, int clk_gpio, int nr_of_modules)
{
    esp_err_t error;
	if (nr_of_modules <= 0) {
		return ESP_ERR_INVALID_ARG;
	}

	max7219_modules = (size_t)nr_of_modules;

	spi_bus_config_t bus_config = {
		.mosi_io_num = mosi_gpio,
		.miso_io_num = -1,
		.sclk_io_num = clk_gpio,
		.quadwp_io_num = -1,
		.quadhd_io_num = -1,
		.max_transfer_sz = max7219_modules * 2,
	};

	spi_device_interface_config_t device_config = {
		.clock_speed_hz = 1000000,
		.mode = 0,
		.spics_io_num = cs_gpio,
		.queue_size = 1,
	};

	error = spi_bus_initialize(SPI2_HOST, &bus_config, SPI_DMA_DISABLED);
	if (error != ESP_OK) {
		return error;
	}

	error = spi_bus_add_device(SPI2_HOST, &device_config, &max7219_handle);
	if (error != ESP_OK) {
		return error;
	}

	error = max7219_send_all(0x0F, 0x00);
	if (error != ESP_OK) return error;
	error = max7219_send_all(0x0C, 0x01);
	if (error != ESP_OK) return error;
	error = max7219_send_all(0x09, 0x00);
	if (error != ESP_OK) return error;
	error = max7219_send_all(0x0B, 0x07);
	if (error != ESP_OK) return error;
	error = max7219_send_all(0x0A, 0x04);
	if (error != ESP_OK) return error;

	for (uint8_t row = 1; row <= 8; row++) {
		error = max7219_send_all(row, 0x00);
		if (error != ESP_OK) return error;
	}

	return ESP_OK;
}