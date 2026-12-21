#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_rom_sys.h"

#include "motors.h"

// 1. KONFIGURACIJA
#define NUM_WHEELS 3
#define DT_US 200
#define DT_S (DT_US / 1000000.0f)  // postavi_motor() ocekuje mikrostepove u ovom intervalu

#define MIN_FREQ 100
#define MAX_FREQ 2500
#define PWM_MODE LEDC_LOW_SPEED_MODE
#define PWM_DUTY 1024  // 50% duty, 11-bit timer

static const gpio_num_t STEP_PIN[3] = {14, 11, 8};
static const gpio_num_t DIR_PIN[3] = {13, 10, 7};
static const ledc_timer_t TIMER[3] = {
    LEDC_TIMER_0, LEDC_TIMER_1, LEDC_TIMER_2
};
static const ledc_channel_t CHANNEL[3] = {
    LEDC_CHANNEL_0, LEDC_CHANNEL_1, LEDC_CHANNEL_2
};

static uint32_t last_freq[3] = {0};
static bool last_dir[3] = {false};

// 2. INICIJALIZACIJA
void motors_init(void)
{
    for (int i = 0; i < NUM_WHEELS; i++) {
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

        ledc_channel_config_t channel = {
            .gpio_num = STEP_PIN[i],
            .speed_mode = PWM_MODE,
            .channel = CHANNEL[i],
            .intr_type = LEDC_INTR_DISABLE,
            .timer_sel = TIMER[i],
            .duty = 0,
            .hpoint = 0
        };
        ESP_ERROR_CHECK(ledc_channel_config(&channel));
        ESP_ERROR_CHECK(ledc_stop(PWM_MODE, CHANNEL[i], 0));
    }
}

// 3. STOP
static void stop_motor(int i)
{
    if (last_freq[i] != 0) {
        ESP_ERROR_CHECK(ledc_stop(PWM_MODE, CHANNEL[i], 0));
        last_freq[i] = 0;
    }
}

void motors_stop(void)
{
    for (int i = 0; i < NUM_WHEELS; i++)
        stop_motor(i);
}

// 4. PRETVORBA I UPRAVLJANJE JEDNIM MOTOROM (nepromijenjeno u odnosu na kolegin kod)
static void set_motor(int i, float steps)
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
    bool dir = steps > 0.0f;

    // Ne mijenjaj smjer dok se salju STEP impulsi.
    if (dir != last_dir[i]) {
        stop_motor(i);
        esp_rom_delay_us(5);
        ESP_ERROR_CHECK(gpio_set_level(DIR_PIN[i], dir));
        esp_rom_delay_us(5);
        last_dir[i] = dir;
    }

    // Promijeni frekvenciju samo ako se razlikuje.
    if (freq != last_freq[i]) {
        ESP_ERROR_CHECK(ledc_set_freq(PWM_MODE, TIMER[i], freq));

        if (last_freq[i] == 0) {
            ESP_ERROR_CHECK(ledc_set_duty(PWM_MODE, CHANNEL[i], PWM_DUTY));
            ESP_ERROR_CHECK(ledc_update_duty(PWM_MODE, CHANNEL[i]));
        }

        last_freq[i] = freq;
    }
}

// 5. JAVNO SUCELJE: brzine u mikrostepovima u sekundi
void motors_set(const float steps_per_sec[3])
{
    // Neispravan ulaz (NaN, beskonacno) zaustavlja sve motore.
    for (int i = 0; i < NUM_WHEELS; i++) {
        if (!isfinite(steps_per_sec[i])) {
            motors_stop();
            return;
        }
    }

    for (int i = 0; i < NUM_WHEELS; i++) {
        float s = steps_per_sec[i];
        if (s > MAX_FREQ) s = MAX_FREQ;
        if (s < -MAX_FREQ) s = -MAX_FREQ;
        set_motor(i, s * DT_S);  // pretvorba u mikrostepove po DT_S
    }
}