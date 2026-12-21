#pragma once
#include <stddef.h>
#include <stdint.h>

// Poziva se za svaki paket sa senzora.
typedef void (*bt_data_cb_t)(const uint8_t *data, size_t len);

// Spaja se na WitMotion senzor i ceka dok veza nije uspostavljena.
// Pozvati jednom, nakon wifi_connect().
void bluetooth_connect(bt_data_cb_t on_data);