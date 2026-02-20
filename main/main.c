#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "matrix_display_service.h"

#define ONBOARD_LED_GPIO  8
#define ONBOARD_LED_OFF_LEVEL 0
#define MAX7219_MOSI_GPIO 7
#define MAX7219_CS_GPIO   10
#define MAX7219_CLK_GPIO  11
#define MAX7219_MODULES    4
#define M32A_FILE_PATH "/spiffs/animation_32x8.m32a"
#define M32A_MAX_FRAMES 256
#define M32A_HEADER_SIZE 10

static const char *TAG = "MAIN";

static uint16_t loaded_animation_durations_ms[M32A_MAX_FRAMES];
static uint8_t loaded_animation_frames[M32A_MAX_FRAMES][8][4];
static size_t loaded_animation_frame_count = 0;

typedef struct {
	esp_err_t error;
	max7219_animation_t animation;
} animation_load_result_t;

static const uint16_t demo_animation_durations_ms[] = {200, 200, 200, 200};

static const uint8_t demo_animation_frames[][8][4] = {
	{
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x80, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
	},
	{
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x40, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
	},
	{
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x20, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
	},
	{
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x10, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00, 0x00},
	},
};

static const size_t demo_animation_frame_count = sizeof(demo_animation_durations_ms) / sizeof(demo_animation_durations_ms[0]);

static const max7219_animation_t demo_animation = {
	.durations_ms = demo_animation_durations_ms,
	.frames = demo_animation_frames,
	.frame_count = demo_animation_frame_count,
};

static esp_err_t mount_spiffs(void)
{
	esp_vfs_spiffs_conf_t conf = {
		.base_path = "/spiffs",
		.partition_label = "spiffs",
		.max_files = 4,
		.format_if_mount_failed = false,
	};

	esp_err_t error = esp_vfs_spiffs_register(&conf);
	if (error != ESP_OK) {
		ESP_LOGW(TAG, "SPIFFS mount failed: %s", esp_err_to_name(error));
		return error;
	}

	size_t total = 0;
	size_t used = 0;
	error = esp_spiffs_info("spiffs", &total, &used);
	if (error != ESP_OK) {
		ESP_LOGW(TAG, "SPIFFS info unavailable: %s", esp_err_to_name(error));
		return error;
	}

	ESP_LOGI(TAG, "SPIFFS mounted: total=%u used=%u", (unsigned)total, (unsigned)used);
	return ESP_OK;
}

static animation_load_result_t load_animation_from_m32a_file(const char *path)
{
	animation_load_result_t result = {
		.error = ESP_FAIL,
		.animation = {
			.durations_ms = NULL,
			.frames = NULL,
			.frame_count = 0,
		},
	};

	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		ESP_LOGW(TAG, "Animation file not found: %s", path);
		result.error = ESP_ERR_NOT_FOUND;
		return result;
	}

	uint8_t header[M32A_HEADER_SIZE];
	if (fread(header, 1, sizeof(header), file) != sizeof(header)) {
		fclose(file);
		result.error = ESP_ERR_INVALID_SIZE;
		return result;
	}

	if (header[0] != 'M' || header[1] != '3' || header[2] != '2' || header[3] != 'A') {
		fclose(file);
		result.error = ESP_ERR_INVALID_RESPONSE;
		return result;
	}
	if (header[4] != 1 || header[5] != 32 || header[6] != 8) {
		fclose(file);
		result.error = ESP_ERR_NOT_SUPPORTED;
		return result;
	}

	uint16_t frame_count = (uint16_t)header[8] | ((uint16_t)header[9] << 8);
	if (frame_count == 0 || frame_count > M32A_MAX_FRAMES) {
		fclose(file);
		result.error = ESP_ERR_INVALID_SIZE;
		return result;
	}

	for (size_t frame_index = 0; frame_index < frame_count; frame_index++) {
		uint8_t duration_bytes[2];
		if (fread(duration_bytes, 1, sizeof(duration_bytes), file) != sizeof(duration_bytes)) {
			fclose(file);
			result.error = ESP_ERR_INVALID_SIZE;
			return result;
		}
		uint16_t duration_ms = (uint16_t)duration_bytes[0] | ((uint16_t)duration_bytes[1] << 8);
		loaded_animation_durations_ms[frame_index] = (duration_ms == 0) ? 1 : duration_ms;
	}

	for (size_t frame_index = 0; frame_index < frame_count; frame_index++) {
		if (fread(loaded_animation_frames[frame_index], 1, 8 * 4, file) != 8 * 4) {
			fclose(file);
			result.error = ESP_ERR_INVALID_SIZE;
			return result;
		}
	}

	fclose(file);
	loaded_animation_frame_count = frame_count;
	result.animation.durations_ms = loaded_animation_durations_ms;
	result.animation.frames = loaded_animation_frames;
	result.animation.frame_count = loaded_animation_frame_count;
	result.error = ESP_OK;
	ESP_LOGI(TAG, "Loaded animation from %s (%u frames)", path, (unsigned)frame_count);
	return result;
}

void app_main(void)
{
	max7219_animation_t active_animation = demo_animation;

	ESP_ERROR_CHECK(init_matrix_display_service(MAX7219_MOSI_GPIO, MAX7219_CS_GPIO, MAX7219_CLK_GPIO, MAX7219_MODULES));
	ESP_LOGI(TAG, "MAX7219 ready: modules=%d DIN=GPIO%d CS=GPIO%d CLK=GPIO%d (onboard LED forced off on GPIO%d)", MAX7219_MODULES, MAX7219_MOSI_GPIO, MAX7219_CS_GPIO, MAX7219_CLK_GPIO, ONBOARD_LED_GPIO);

	if (mount_spiffs() == ESP_OK) {
		animation_load_result_t load_result = load_animation_from_m32a_file(M32A_FILE_PATH);
		if (load_result.error == ESP_OK && load_result.animation.frame_count > 0) {
			active_animation = load_result.animation;
		} else {
			ESP_LOGW(TAG, "Using built-in animation (failed to load %s: %s)", M32A_FILE_PATH, esp_err_to_name(load_result.error));
		}
	} else {
		ESP_LOGW(TAG, "Using built-in animation because SPIFFS is unavailable");
	}

	if (active_animation.frame_count == 0) {
		ESP_LOGW(TAG, "No animation frames configured");
		while (1) {
			vTaskDelay(pdMS_TO_TICKS(1000));
		}
	}

	ESP_ERROR_CHECK(max7219_play_animation_loop(&active_animation));
}
