#pragma once
#include "ask_server.h" // vec3_t

// Spaja se na senzor i ceka prvo ocitanje.
void imu_start(void);

// Smjer gravitacije u koordinatama senzora (jedinicni vektor,
// vodoravan senzor daje (0, 0, -1)).
vec3_t imu_get_gravity(void);