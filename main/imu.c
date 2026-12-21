#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "bluetooth.h"
#include "imu.h"

#define DEGREES_TO_RADIANS 0.0174532925f

static vec3_t latest_gravity;      // zadnji izracunati smjer gravitacije
static bool got_first_packet;      // true kad je stigao prvi ispravan paket

// Dva bajta sa senzora (prvo nizi) pretvara u kut u stupnjevima.
static float bytes_to_degrees(const uint8_t *bytes) {
    const int16_t raw = (int16_t)(bytes[0] | (bytes[1] << 8));
    return raw / 32768.0f * 180.0f;
}

// Poziva se za svaki paket sa senzora.
// Paket (20 B): 55 61 | akceleracija (6 B) | kutna brzina (6 B) | roll, pitch, yaw (6 B)
static void on_imu_packet(const uint8_t *packet, size_t length) {
    if (length < 20 || packet[0] != 0x55 || packet[1] != 0x61) return;

    const float roll  = bytes_to_degrees(&packet[14]) * DEGREES_TO_RADIANS;
    const float pitch = bytes_to_degrees(&packet[16]) * DEGREES_TO_RADIANS;
    // Yaw (zakret oko vertikale) ne treba: ne mijenja smjer gravitacije.

    latest_gravity.x = sinf(pitch);
    latest_gravity.y = -sinf(roll) * cosf(pitch);
    latest_gravity.z = -cosf(roll) * cosf(pitch);
    got_first_packet = true;
}

void imu_start(void) {
    bluetooth_connect(on_imu_packet);

    while (!got_first_packet) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

vec3_t imu_get_gravity(void) {
    return latest_gravity;
}