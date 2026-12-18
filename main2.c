#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 1. KONFIGURACIJA
#define BROJ_MOTORA 3
#define DT_US 200
#define DT_S (DT_US / 1000000.0f)

#define MIN_FREQ 100
#define MAX_FREQ 2500
#define PWM_MODE LEDC_LOW_SPEED_MODE
#define PWM_DUTY 1024  // 50% duty, 11-bit timer

static const gpio_num_t STEP_PIN[3] = {14, 11, 8};
static const gpio_num_t DIR_PIN[3] = {13, 10, 7};
static const ledc_timer_t TIMER[3] = {
    LEDC_TIMER_0, LEDC_TIMER_1, LEDC_TIMER_2
};
static const ledc_channel_t KANAL[3] = {
    LEDC_CHANNEL_0, LEDC_CHANNEL_1, LEDC_CHANNEL_2
};

static uint32_t zadnja_freq[3] = {0};
static bool zadnji_smjer[3] = {false};

// 2. INICIJALIZACIJA
static void init_motori(void)
{
    for (int i = 0; i < BROJ_MOTORA; i++) {
        ESP_ERROR_CHECK(gpio_set_direction(DIR_PIN[i], GPIO_MODE_OUTPUT));
        ESP_ERROR_CHECK(gpio_set_level(DIR_PIN[i], 0));
        ESP_ERROR_CHECK(gpio_set_direction(STEP_PIN[i], GPIO_MODE_OUTPUT));
        ESP_ERROR_CHECK(gpio_set_level(STEP_PIN[i], 0));

        ledc_timer_config_t timer = {
            .speed_mode = PWM_MODE,
            .duty_resolution = LEDC_TIMER_11_BIT,
            .timer_num = TIMER[i],
            .freq_hz = MIN_FREQ,
            .clk_cfg = LEDC_USE_XTAL_CLK
        };
        ESP_ERROR_CHECK(ledc_timer_config(&timer));

        ledc_channel_config_t kanal = {
            .gpio_num = STEP_PIN[i],
            .speed_mode = PWM_MODE,
            .channel = KANAL[i],
            .intr_type = LEDC_INTR_DISABLE,
            .timer_sel = TIMER[i],
            .duty = 0,
            .hpoint = 0
        };
         ESP_ERROR_CHECK(ledc_channel_config(&kanal));
        ESP_ERROR_CHECK(ledc_stop(PWM_MODE, KANAL[i], 0));
    }
}

// 3. STOP
static void stop_motor(int i)
{
    if (zadnja_freq[i] != 0) {
        ESP_ERROR_CHECK(ledc_stop(PWM_MODE, KANAL[i], 0));
        zadnja_freq[i] = 0;
    }
}

static void stop_svi(void)
{
    for (int i = 0; i < BROJ_MOTORA; i++)
        stop_motor(i);
}

// 4. PRETVORBA I UPRAVLJANJE JEDNIM MOTOROM
static void postavi_motor(int i, float steps)
{
    // Broj MIKROSTEPOVA u 200 us -> impulsi u sekundi
    float f = fabsf(steps) / DT_S;

    // Frekvencije ispod granice za ovaj LEDC timer ne generiramo.
    if (f < MIN_FREQ) {
        stop_motor(i);
        return;
    }

    // Ulaz je prethodno provjeren i ne prelazi MAX_FREQ.
    uint32_t freq = (uint32_t)(f + 0.5f);
    bool smjer = steps > 0.0f;

    // Ne mijenjaj smjer dok se salju STEP impulsi.
    if (smjer != zadnji_smjer[i]) {
        stop_motor(i);
        esp_rom_delay_us(5);
        ESP_ERROR_CHECK(gpio_set_level(DIR_PIN[i], smjer));
        esp_rom_delay_us(5);
        zadnji_smjer[i] = smjer;
    }

        // Promijeni frekvenciju samo ako se razlikuje.
    if (freq != zadnja_freq[i]) {
        ESP_ERROR_CHECK(ledc_set_freq(PWM_MODE, TIMER[i], freq));

        if (zadnja_freq[i] == 0) {
            ESP_ERROR_CHECK(ledc_set_duty(PWM_MODE, KANAL[i], PWM_DUTY));
            ESP_ERROR_CHECK(ledc_update_duty(PWM_MODE, KANAL[i]));
        }

        zadnja_freq[i] = freq;
    }
}

// 5.MATEMATICKI MODEL
static void izracunaj_stepove(float steps[3])
{
    // Vrijednosti moraju biti mikrostepovi po DT_S, s predznakom.
    steps[0] = 0.0f;
    steps[1] = 0.0f;
    steps[2] = 0.0f;

}

// 6. PERIODICKI TIMER
static void timer_callback(void *arg)
{
    xTaskNotifyGive((TaskHandle_t)arg);
}

// 7. GLAVNI PROGRAM
void app_main(void)
{
    init_motori();

    esp_timer_handle_t timer;
    esp_timer_create_args_t timer_config = {
        .callback = timer_callback,
        .arg = xTaskGetCurrentTaskHandle(),
        .dispatch_method = ESP_TIMER_TASK,
        .name = "rpm_dt"
    };

    ESP_ERROR_CHECK(esp_timer_create(&timer_config, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, DT_US));

    while (1) {
        // Cekaj sljedeci interval (nominalno 200 us).
        uint32_t n = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (n > 1) {
            stop_svi();
            ESP_ERROR_CHECK(esp_timer_stop(timer));
            ESP_ERROR_CHECK(esp_timer_delete(timer));
            puts("STOP: model ne stize pratiti zadani interval.");
            return;
        }

                float steps[3];
        izracunaj_stepove(steps);

        // Provjeri sve izlaze prije slanja bilo kojem motoru.
        bool valjano = true;
        for (int i = 0; i < BROJ_MOTORA; i++) {
            if (!isfinite(steps[i]) ||
                fabsf(steps[i]) / DT_S > MAX_FREQ + 0.01f) {
                valjano = false;
                break;
            }
        }

        if (!valjano) {
            stop_svi();
            ESP_ERROR_CHECK(esp_timer_stop(timer));
            ESP_ERROR_CHECK(esp_timer_delete(timer));
            puts("STOP: neispravan izlaz modela ili prevelika frekvencija.");
            return;
        }

        for (int i = 0; i < BROJ_MOTORA; i++)
            postavi_motor(i, steps[i]);
    }
}
