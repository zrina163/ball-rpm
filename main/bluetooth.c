#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"

#include "bluetooth.h"

// Adresa "kanala" na senzoru kroz koji dolaze podaci: 0000ffe4-0000-1000-8000-00805f9a34fb
// (bajtovi su zapisani obrnutim redom, tako NimBLE trazi)
static const ble_uuid128_t SENSOR_DATA_UUID = BLE_UUID128_INIT(
    0xfb, 0x34, 0x9a, 0x5f, 0x80, 0x00, 0x00, 0x80,
    0x00, 0x10, 0x00, 0x00, 0xe4, 0xff, 0x00, 0x00);

static bt_data_cb_t on_sensor_data;   // tvoja funkcija koja prima pakete
static uint16_t data_handle;          // "broj" kanala s podacima na senzoru
static bool sensor_ready;             // true kad je senzor spojen i salje podatke

static int on_ble_event(struct ble_gap_event *event, void *arg);

// Pocinje traziti BLE uredaje u blizini.
static void start_scanning(void) {
    const struct ble_gap_disc_params scan_params = {0};
    ble_gap_disc(BLE_OWN_ADDR_PUBLIC, BLE_HS_FOREVER, &scan_params, on_ble_event, NULL);
}

// Poziva se kad senzor odgovori koje kanale ima. Na kraju ukljucuje slanje podataka.
static int on_data_channel_found(uint16_t connection, const struct ble_gatt_error *error,
                                 const struct ble_gatt_chr *channel, void *arg) {
    if (error->status == 0) {
        data_handle = channel->val_handle;                    // nasao sam kanal, zapamti ga
    } else if (error->status == BLE_HS_EDONE && data_handle != 0) {
        const uint8_t turn_on[2] = {0x01, 0x00};              // "salji mi podatke"
        ble_gattc_write_flat(connection, data_handle + 1, turn_on, sizeof(turn_on), NULL, NULL);
        sensor_ready = true;
        printf("[+] Senzor spojen\n");
    } else {
        printf("[!] Kanal s podacima nije pronaden\n");
    }
    return 0;
}

// NimBLE poziva ovu funkciju svaki put kad se nesto dogodi.
static int on_ble_event(struct ble_gap_event *event, void *arg) {
    // Pronaden uredaj: ako mu ime pocinje s "WT", spoji se na njega.
    if (event->type == BLE_GAP_EVENT_DISC) {
        struct ble_hs_adv_fields device;
        ble_hs_adv_parse_fields(&device, event->disc.data, event->disc.length_data);
        if (device.name_len >= 2 && memcmp(device.name, "WT", 2) == 0) {
            ble_gap_disc_cancel();
            ble_gap_connect(BLE_OWN_ADDR_PUBLIC, &event->disc.addr, 10000, NULL, on_ble_event, NULL);
        }
    }
    // Spojeno: pitaj senzor gdje je kanal s podacima.
    else if (event->type == BLE_GAP_EVENT_CONNECT && event->connect.status == 0) {
        data_handle = 0;
        ble_gattc_disc_chrs_by_uuid(event->connect.conn_handle, 1, 0xffff,
                                    &SENSOR_DATA_UUID.u, on_data_channel_found, NULL);
    }
    // Stigao paket sa senzora: kopiraj ga i proslijedi dalje.
    else if (event->type == BLE_GAP_EVENT_NOTIFY_RX) {
        uint8_t packet[64];
        uint16_t length = 0;
        ble_hs_mbuf_to_flat(event->notify_rx.om, packet, sizeof(packet), &length);
        on_sensor_data(packet, length);
    }
    // Spajanje nije uspjelo ili je veza pukla: trazi ponovno.
    else if (event->type == BLE_GAP_EVENT_CONNECT || event->type == BLE_GAP_EVENT_DISCONNECT) {
        sensor_ready = false;
        start_scanning();
    }
    return 0;
}

// Task u kojem radi cijeli BLE.
static void ble_task(void *param) {
    nimble_port_run();
}

void bluetooth_connect(bt_data_cb_t on_data) {
    on_sensor_data = on_data;

    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = start_scanning;   // trazenje krece cim je BLE spreman
    nimble_port_freertos_init(ble_task);

    while (!sensor_ready) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}