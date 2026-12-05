#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <esp_console.h>
#include <esp_err.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <calibration.h>
#include <hx711.h>

static const char *TAG = "hx711-scale";

static hx711_t dev =
{
    .dout = CONFIG_EXAMPLE_DOUT_GPIO,
    .pd_sck = CONFIG_EXAMPLE_PD_SCK_GPIO,
    .gain = HX711_GAIN_A_128
};

static calibration_handle_t cal;
static SemaphoreHandle_t lock;
static float zero_counts;
static bool have_zero;
static bool ready;

static esp_err_t read_counts(float *counts)
{
    int32_t raw = 0;

    esp_err_t err = hx711_read_average(&dev, CONFIG_EXAMPLE_SAMPLES, &raw);
    if (err != ESP_OK)
        return err;

    *counts = (float)raw;
    return ESP_OK;
}

static int cmd_tare(int argc, char **argv)
{
    float counts = 0;
    esp_err_t err;

    xSemaphoreTake(lock, portMAX_DELAY);
    err = read_counts(&counts);
    if (err != ESP_OK)
    {
        xSemaphoreGive(lock);
        printf("Could not read the chip: %s\n", esp_err_to_name(err));
        return 1;
    }

    zero_counts = counts;
    have_zero = true;
    ready = false;
    calibration_free(&cal);
    ESP_ERROR_CHECK(calibration_init(&cal, 2, CALIBRATION_LINEAR));
    ESP_ERROR_CHECK(calibration_add_point(&cal, counts, 0));
    xSemaphoreGive(lock);

    printf("Zero at %.0f counts. Put the calibration weight on the platform and run `cal <grams>`\n", counts);
    return 0;
}

static int cmd_cal(int argc, char **argv)
{
    if (argc != 2)
    {
        printf("Usage: cal <grams>\n");
        return 1;
    }

    float grams = strtof(argv[1], NULL);
    if (!isfinite(grams) || grams <= 0)
    {
        printf("The mass must be a positive number, got '%s'\n", argv[1]);
        return 1;
    }

    if (!have_zero)
    {
        printf("Run `tare` first, with nothing on the platform\n");
        return 1;
    }

    float counts = 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = read_counts(&counts);
    if (err != ESP_OK)
    {
        xSemaphoreGive(lock);
        printf("Could not read the chip: %s\n", esp_err_to_name(err));
        return 1;
    }

    if (fabsf(counts - zero_counts) < 1)
    {
        xSemaphoreGive(lock);
        printf("The reading is the same as at zero, the weight is not on the platform\n");
        return 1;
    }

    err = calibration_add_point(&cal, counts, grams);
    if (err == ESP_OK)
        err = calibration_prepare(&cal);
    ready = (err == ESP_OK);
    xSemaphoreGive(lock);

    if (err != ESP_OK)
    {
        printf("Could not calibrate: %s\n", esp_err_to_name(err));
        return 1;
    }

    printf("Calibrated: %.0f counts at 0 g, %.0f counts at %.1f g\n", zero_counts, counts, grams);
    return 0;
}

static void register_commands(void)
{
    const esp_console_cmd_t tare =
    {
        .command = "tare",
        .help = "Remember the current reading as zero (empty the platform first)",
        .func = &cmd_tare
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&tare));

    const esp_console_cmd_t cal_cmd =
    {
        .command = "cal",
        .help = "Calibrate with a known mass",
        .hint = "<grams>",
        .func = &cmd_cal
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&cal_cmd));
}

void app_main(void)
{
    lock = xSemaphoreCreateMutex();

    ESP_ERROR_CHECK(hx711_init(&dev));
    ESP_ERROR_CHECK(calibration_init(&cal, 2, CALIBRATION_LINEAR));

    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "scale>";
    repl_config.max_cmdline_length = 64;

    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&uart_config, &repl_config, &repl));
    register_commands();
    ESP_ERROR_CHECK(esp_console_start_repl(repl));

    printf("Empty the platform and run `tare`, then put %d g on it and run `cal %d`\n",
           CONFIG_EXAMPLE_KNOWN_WEIGHT_G, CONFIG_EXAMPLE_KNOWN_WEIGHT_G);

    while (true)
    {
        float counts = 0, grams = 0;

        if (xSemaphoreTake(lock, portMAX_DELAY) == pdTRUE)
        {
            bool is_ready = ready;
            esp_err_t err = read_counts(&counts);
            if (err == ESP_OK && is_ready)
                err = calibration_get_value(&cal, counts, &grams);
            xSemaphoreGive(lock);

            if (err != ESP_OK)
                ESP_LOGE(TAG, "Could not read the scale: %s", esp_err_to_name(err));
            else if (is_ready)
                printf("%.1f g (raw %.0f)\n", grams, counts);
            else
                printf("raw %.0f, not calibrated\n", counts);
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
