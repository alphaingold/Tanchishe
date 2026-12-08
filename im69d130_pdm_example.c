/*
 * ESP32-S3 + Infineon IM69D130 (PDM MEMS microphone) 示例
 *
 * 接线：
 *   IM69D130 pin 1 (DATA)  -> ESP32-S3 GPIO5  (I2S0 DIN)
 *   IM69D130 pin 2 (VDD)   -> 3.3V（就近放 100 nF 去耦）
 *   IM69D130 pin 3 (CLOCK) -> ESP32-S3 GPIO4  (I2S0 PDM CLK)
 *   IM69D130 pin 4 (SELECT)-> GND（单麦克风 / 左声道）
 *   IM69D130 pin 5 (GND)   -> GND
 *
 * 说明：
 *   - ESP32-S3 的 PDM 接收仅支持 I2S0，且 PDM RX 仅支持 16-bit 采样。
 *   - PDM 时钟 = 64 × 采样率；48 kHz 时约 3.072 MHz。
 *   - 若读到的数据全为 0 或明显异常，可把 clk_inv 改为 true，
 *     或将 SELECT 改接 VDD，以匹配数据有效沿。
 *
 * 使用方法：新建 ESP-IDF v5.x 工程（目标 esp32s3），将本文件作为 main/main.c，
 *          执行 idf.py set-target esp32s3 && idf.py build flash monitor。
 */

#include <math.h>
#include <stdint.h>

#include "driver/i2s_pdm.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MIC_CLK_GPIO    GPIO_NUM_4
#define MIC_DATA_GPIO   GPIO_NUM_5
#define SAMPLE_RATE_HZ  48000
#define READ_SAMPLES    512

static const char *TAG = "IM69D130";
static i2s_chan_handle_t s_rx_chan = NULL;

static void pdm_rx_init(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, NULL, &s_rx_chan));

    i2s_pdm_rx_config_t pdm_cfg = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(SAMPLE_RATE_HZ),
        .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                   I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .clk = MIC_CLK_GPIO,
            .din = MIC_DATA_GPIO,
            .invert_flags = {
                .clk_inv = false,   // 数据异常时可尝试改为 true
            },
        },
    };

    ESP_ERROR_CHECK(i2s_channel_init_pdm_rx_mode(s_rx_chan, &pdm_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(s_rx_chan));
}

void app_main(void)
{
    pdm_rx_init();
    ESP_LOGI(TAG, "PDM RX started: %d Hz, 16-bit mono, CLK=GPIO%d, DIN=GPIO%d",
             SAMPLE_RATE_HZ, MIC_CLK_GPIO, MIC_DATA_GPIO);

    static int16_t samples[READ_SAMPLES];

    while (true) {
        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(s_rx_chan, samples, sizeof(samples),
                                         &bytes_read, 1000);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "read failed: %s", esp_err_to_name(err));
            continue;
        }

        int count = (int)(bytes_read / sizeof(samples[0]));
        if (count <= 0) {
            continue;
        }

        int64_t sum_sq = 0;
        for (int i = 0; i < count; ++i) {
            int32_t v = samples[i];
            sum_sq += v * v;
        }

        float rms = sqrtf((float)sum_sq / (float)count);
        float dbfs = 20.0f * log10f(rms / 32768.0f + 1e-9f);
        ESP_LOGI(TAG, "samples=%d  RMS=%.0f  level=%.1f dBFS", count, rms, dbfs);
    }
}
