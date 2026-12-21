#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"

#include "wifi.h"

#define WIFI_SSID "Maxov iPhone"
#define WIFI_PASS "12345678"
#define GOT_IP BIT0 // Zastavica za dobivanje ip adrese

static EventGroupHandle_t wifi_events; // Struktura za zapisivanje dogadaja

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) { // Ovo se poziva kada se dogodi neki dogadaj
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        esp_wifi_connect(); // Ako je dogadaj da je driver pokrenut ili da je espica izgubila wifi mrezu, pokreni connect
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_events, GOT_IP); // Ako je dobila ip adresu, postavi to kao event
    }
}

bool wifi_connect(void) { // Setupiraj wifi, to se zove u app_main od komandi motora
    ESP_ERROR_CHECK(nvs_flash_init()); // Inicijaliziraj perma memoriju i provjeri errore

    wifi_events = xEventGroupCreate(); // Inicijaliziraj dogadaje

    ESP_ERROR_CHECK(esp_netif_init()); // Inicijaliziraj mrezni interface
    ESP_ERROR_CHECK(esp_event_loop_create_default()); // Inicijaliziarj sustav za obradu dogadaja

    esp_netif_create_default_wifi_sta(); // Stvori mrezni interface za station nacin rada

    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT(); // Config za inicijalizaciju
    ESP_ERROR_CHECK(esp_wifi_init(&init)); // Inicijaliziraj wifi sa zadanim postavkama
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL)); // Kada se dogodi wifi event, pozovi on_event()
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL)); // Kada se dogodi wifi event, pozovi on_event()

    wifi_config_t config = {0}; // Default wifi config
    strlcpy((char *)config.sta.ssid, WIFI_SSID, sizeof(config.sta.ssid)); // Stavi ssid
    strlcpy((char *)config.sta.password, WIFI_PASS, sizeof(config.sta.password)); // Stavi lozinku
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA)); // Postavi na station nacin
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config)); // Stavi station wifi config
    ESP_ERROR_CHECK(esp_wifi_start()); // Startaj wifi

    const EventBits_t bits = xEventGroupWaitBits(wifi_events, GOT_IP, pdFALSE, pdTRUE, pdMS_TO_TICKS(20000)); // Cekaj da se dogodi GOT_IP
    // prati wifi events, cekaj GOT_IP, ne brisi ga nakon citanja, cekaj da sve trazeno bude postavljeno, cekaj 20000 tickova
    return (bits & GOT_IP) != 0; // Vrati je li dobivanje ip adrese uspjesno
}
