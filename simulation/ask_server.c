#include <arpa/inet.h>
#include <cjson/cJSON.h>
#include <math.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sys/time.h>

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 5000
#define MAX_M 1000
#define TIMEOUT_SEC 5
#define BYTES_PER_POINT 120
#define PARAMS_RX_BUFFER 4096
#define TOLERANCE 1e-5f
#define DEFAULT_M 32
#define DEFAULT_G_CILJ 0.05f

typedef struct {
    float x, y, z;
} vec3_t;


typedef struct {
    float g_cilj, n_c, omega_c;
    float centrifugal_g, t_estimate_s;
    float r_ball, r_wheel, alpha_wheel;
    float w_acc_max;
} params_t;


// Prima jednu poruku do znaka novog retka.
static int recv_line(const int sock, char *buf, const int max_len) {
    int total = 0;
    while (total < max_len - 1) {
        const ssize_t n = recv(sock, buf + total, (size_t)(max_len - 1 - total), 0);
        if (n < 0) {
            perror("recv");
            return -1;
        }
        if (n == 0) {
            break;
        }
        char *n1 = memchr(buf + total, '\n', (size_t)n);
        total += (int)n;
        if (n1) {
            *n1 = '\0';
            return (int)(n1 - buf);
        }
    }
    fprintf(stderr, "[!] Odgovor nije potpun (primljeno %d B, buffer %d B, nema '\\n')\n", total, max_len);
    return -1;
}

// Salje sve bajtove poruke, ukljucujuci slucaj djelomicnog slanja.
static int send_all(const int sock, const char *data, const size_t len) {
    size_t sent = 0;
    while (sent < len) {
        const ssize_t n = send(sock, data + sent, len - sent, MSG_NOSIGNAL);
        if (n <= 0) {
            perror("send");
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

// Otvara vezu sa serverom, razmjenjuje jednu JSON poruku i vraca parsirani odgovor.
static cJSON *send_json_request(const char *json_line, const int max_rx_bytes) {
    int sock = -1;
    char *rx = NULL;
    cJSON *root = NULL;
    bool ok = false;

    do {
        sock = socket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0) {
            perror("socket");
            break;
        }

        // Ogranicava cekanje na slanje i primitak odgovora.
        const struct timeval tv = { .tv_sec = TIMEOUT_SEC, .tv_usec = 0 };
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        struct sockaddr_in dest = {0};
        dest.sin_family = AF_INET;
        dest.sin_port = htons(SERVER_PORT);
        if (inet_pton(AF_INET, SERVER_IP, &dest.sin_addr) != 1) {
            fprintf(stderr, "[!] Neispravna IP adresa %s\n", SERVER_IP);
            break;
        }

        if (connect(sock, (struct sockaddr *)&dest, sizeof(dest)) != 0) {
            perror("connect");
            break;
        }

        if (send_all(sock, json_line, strlen(json_line)) != 0) {
            fprintf(stderr, "[!] Greska pri slanju zahtjeva\n");
            break;
        }

        rx = malloc((size_t)max_rx_bytes);
        if (!rx) {
            fprintf(stderr, "[!] Nema dovoljno memorije za rx buffer\n");
            break;
        }

        if (recv_line(sock, rx, max_rx_bytes) < 0) {
            break;
        }

        root = cJSON_Parse(rx);
        if (!root) {
            fprintf(stderr, "[!] Greska pri parsiranju JSON-a\n");
            break;
        }

        const cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "type");
        if (!cJSON_IsString(type) || type->valuestring == NULL) {
            fprintf(stderr, "[!] Poruka nema ispravan 'type'\n");
            break;
        }
        if (strcmp(type->valuestring, "error") == 0) {
            const cJSON *msg = cJSON_GetObjectItemCaseSensitive(root, "message");
            fprintf(stderr, "[!] Server error: %s\n",
                cJSON_IsString(msg) && msg->valuestring ? msg->valuestring : "Nepoznat error"
            );
            break;
        }

        ok = true;
    } while (0);

    free(rx);
    if (sock >= 0) close(sock);
    if (!ok) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

// Zatrazene parametre dohvaca sa servera i pohranjuje u izlaznu strukturu.
int request_params(const float g_cilj, params_t *out) {
    if (!out) return -1;

    char req[128];
    const int req_len = snprintf(req, sizeof(req), "{\"type\":\"params\",\"g_cilj\":%.6f}\n", g_cilj);
    if (req_len < 0 || req_len >= (int)sizeof(req)) {
        fprintf(stderr, "[!] Greska kod inicijaliziranja polja za zahtjev\n");
        return -1;
    }

    // Odbacuje zahtjev ako veza ili JSON odgovor nisu valjani.
    cJSON *root = send_json_request(req, PARAMS_RX_BUFFER);
    if (!root) {
        return -1;
    }

    int ret = -1;
    do {
        const cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "type");
        if (!cJSON_IsString(type) || type->valuestring == NULL || strcmp(type->valuestring, "params") != 0) {
            fprintf(stderr, "[!] Poruka nema ispravan 'type'\n");
            break;
        }

        const cJSON *g_target = cJSON_GetObjectItemCaseSensitive(root, "g_cilj");
        if (!cJSON_IsNumber(g_target)) {
            fprintf(stderr, "[!] g_cilj bi trebao biti broj\n");
            break;
        }
        out->g_cilj = (float)g_target->valuedouble;

        const cJSON *n_c = cJSON_GetObjectItemCaseSensitive(root, "n_c");
        if (!cJSON_IsNumber(n_c)) {
            fprintf(stderr, "[!] Radna brzina n_c [okr/min] bi trebao biti broj\n");
            break;
        }
        out->n_c = (float)n_c->valuedouble;

        const cJSON *omega_c = cJSON_GetObjectItemCaseSensitive(root, "omega_c");
        if (!cJSON_IsNumber(omega_c)) {
            fprintf(stderr, "[!] Radna brzina omega_c [rad/s] bi trebao biti broj\n");
            break;
        }
        out->omega_c = (float)omega_c->valuedouble;

        const cJSON *centrifugal_g = cJSON_GetObjectItemCaseSensitive(root, "centrifugal_g");
        if (!cJSON_IsNumber(centrifugal_g)) {
            fprintf(stderr, "[!] Centrifugalni ostatak centrifugal_g bi trebao biti broj\n");
            break;
        }
        out->centrifugal_g = (float)centrifugal_g->valuedouble;

        const cJSON *time_estimate = cJSON_GetObjectItemCaseSensitive(root, "t_estimate_s");
        if (!cJSON_IsNumber(time_estimate)) {
            fprintf(stderr, "[!] Procijenjeno vrijeme t_estimate_s bi trebalo biti broj\n");
            break;
        }
        out->t_estimate_s = (float)time_estimate->valuedouble;

        const cJSON *r_ball = cJSON_GetObjectItemCaseSensitive(root, "r_ball");
        if (!cJSON_IsNumber(r_ball)) {
            fprintf(stderr, "[!] Polumjer kugle r_ball bi trebao biti broj\n");
            break;
        }
        out->r_ball = (float)r_ball->valuedouble;
        
        const cJSON *r_wheel = cJSON_GetObjectItemCaseSensitive(root, "r_wheel");
        if (!cJSON_IsNumber(r_wheel)) {
            fprintf(stderr, "[!] Polumjer kotača r_wheel bi trebao biti broj\n");
            break;
        }
        out->r_wheel = (float)r_wheel->valuedouble;

        const cJSON *alpha_wheel = cJSON_GetObjectItemCaseSensitive(root, "alpha_wheel");
        if (!cJSON_IsNumber(alpha_wheel)) {
            fprintf(stderr, "[!] Kut kotača alpha_wheel bi trebao biti broj\n");
            break;
        }
        out->alpha_wheel = (float)alpha_wheel->valuedouble;


const cJSON *w_acc_max =
    cJSON_GetObjectItemCaseSensitive(root, "w_acc_max");

if (!cJSON_IsNumber(w_acc_max)) {
    fprintf(stderr, "[!] Nedostaje w_acc_max\n");
    break;
}

out->w_acc_max = (float)w_acc_max->valuedouble;

if (!isfinite(out->w_acc_max) ||
    out->w_acc_max <= 0.0f) {
    fprintf(stderr, "[!] Neispravan w_acc_max\n");
    break;
}


        ret = 0;
    } while (0);

    cJSON_Delete(root);
    return ret;
}

// Zatrazene tocke petlje dohvaca i pretvara u polje vec3_t.
int request_loop(const float p0[3], int m, vec3_t **out) {
    if (!p0 || !out) {
        fprintf(stderr, "[!] Neispravni argumenti za dohvat petlje\n");
        return -1;
    }

    *out = NULL;

    if (m < 1 || m > MAX_M) {
        fprintf(stderr, "[!] m mora biti u rasponu 1..%d\n", MAX_M);
        return -1;
    }

    char req[128];
    const int params_req = snprintf(req, sizeof(req),
        "{\"type\":\"points\",\"p0\":[%.6f,%.6f,%.6f],\"m\":%d}\n", p0[0], p0[1], p0[2], m
        );
    if (params_req < 0 || params_req >= (int)sizeof(req)) {
        fprintf(stderr, "[!] Greska kod inicijaliziranja polja za zahtjev\n");
        return -1;
    }
    // Petlja s m parova antipodalnih tocaka ima 2*m+1 elemenata.
    const int rx_size = (2 * m + 1) * BYTES_PER_POINT + 256;

    cJSON *root = send_json_request(req, rx_size);
    if (!root) {
        return -1;
    }

    int ret = -1;
    vec3_t *arr = NULL;
    bool points_valid = true;

    do {
        const cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "type");
        if (!cJSON_IsString(type) || type->valuestring == NULL) {
            fprintf(stderr, "[!] Poruka nema ispravan 'type'\n");
            break;
        }

        if (strcmp(type->valuestring, "antipodal_loop") != 0) {
            fprintf(stderr, "[!] Neocekivani tip poruke: %s\n", type->valuestring);
            break;
        }

        const cJSON *points = cJSON_GetObjectItemCaseSensitive(root, "points");
        const cJSON *count = cJSON_GetObjectItemCaseSensitive(root, "point_count");
        if (!cJSON_IsArray(points) || !cJSON_IsNumber(count)) {
            fprintf(stderr, "[!] Nedostaje 'points' ili 'point_count' dio poruke\n");
            break;
        }

        const int n = cJSON_GetArraySize(points);
        if (n != count->valueint) {
            fprintf(stderr, "[!] 'point_count' %d != stvarni broj tocaka %d\n", count->valueint, n);
            break;
        }
        if (n != m * 2 + 1) {
            fprintf(stderr, "[!] Ocekivano %d tocaka za m = %d, stiglo %d", m * 2 + 1, m, n);
            break;
        }

        // Alocira tocno koliko je elemenata provjereno u odgovoru.
        arr = malloc(sizeof(vec3_t) * (size_t) n);
        if (!arr) {
            fprintf(stderr, "[!] Greska pri alokaciji polja tocaka\n");
            break;
        }
        for (int i = 0; i < n; i++) {
            const cJSON *p = cJSON_GetArrayItem(points, i);
            const cJSON *px = cJSON_GetObjectItemCaseSensitive(p, "x");
            const cJSON *py = cJSON_GetObjectItemCaseSensitive(p, "y");
            const cJSON *pz = cJSON_GetObjectItemCaseSensitive(p, "z");

            if (!cJSON_IsNumber(px) || !cJSON_IsNumber(py) || !cJSON_IsNumber(pz)) {
                fprintf(stderr, "Tocka %d ima neispravne koordinate", i);
                points_valid = false;
                break;
            }

            arr[i].x = (float)px->valuedouble;
            arr[i].y = (float)py->valuedouble;
            arr[i].z = (float)pz->valuedouble;
        }

        if (!points_valid) break;
        *out = arr;
        arr = NULL;
        ret = n;
    } while (0);

    free(arr);
    cJSON_Delete(root);
    return ret;
}

// Provjerava jedinicnu duljinu, antipodalne parove i zatvorenost petlje.
int check_loop(const vec3_t *p, int n) {
    const int m = (n - 1) / 2;
    int ok = 1;

    for (int i = 0; i < n; i++) {
        const float len = sqrtf((float)pow(p[i].x, 2) + (float)pow(p[i].y, 2) + (float)pow(p[i].z, 2));
        if (fabsf(len - 1.0f) > TOLERANCE) {
            fprintf(stderr, "[!] Tocka %d nije jedinicni vektor (|p| = %.7f)\n", i, len);
            ok = 0;
        }
    }
    for (int i = 0; i < m; i++) {
        if (fabsf(p[m + i].x + p[i].x) > TOLERANCE ||
            fabsf(p[m + i].y + p[i].y) > TOLERANCE ||
            fabsf(p[m + i].z + p[i].z) > TOLERANCE) {
            fprintf(stderr, "[!] Tocka %d nije antipodalna tocki %d", m + i, i);
            ok = 0;
        }
    }
    if (fabsf(p[n - 1].x - p[0].x) > TOLERANCE ||
        fabsf(p[n - 1].y - p[0].y) > TOLERANCE ||
        fabsf(p[n - 1].z - p[0].z) > TOLERANCE) {
            fprintf(stderr, "[!] Petlja nije zatvorena (zadnja tocka != prva)\n");
            ok = 0;
        }

    return ok;
}