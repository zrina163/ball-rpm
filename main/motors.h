#pragma once

// Upravljanje trima koracnim motorima (STEP/DIR signali preko LEDC PWM-a).

// Postavlja pinove u siguran pocetni polozaj. Pozvati jednom, na pocetku programa.
void motors_init(void);

// Zadaje brzinu svakom motoru u mikrostepovima u sekundi. Predznak je smjer vrtnje.
// Iznad 2500 Hz se ogranicava, ispod 100 Hz motor stoji.
// Motori nastavljaju s tom brzinom sve do sljedeceg poziva.
void motors_set(const float steps_per_sec[3]);

// Zaustavlja sva tri motora.
void motors_stop(void);