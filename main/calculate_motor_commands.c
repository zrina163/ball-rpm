#include <stdlib.h>
#include <stdio.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "wifi.h"
#include "ask_server.h"
#include "calculate_motor_commands.h"
#include "bluetooth.h"
#include "imu.h"
#include "motors.h"

#define DT 0.02f
#define NUM_WHEELS 3
#define KP 0.5f
#define K_IMU 0.1f
#define STEPS_PER_REV 200
#define MICROSTEP 16


typedef struct {
    float w, x, y, z;
} quat_t;

// Normalizira kvaternion kako bi ostao valjana rotacija.
void quat_normalize(quat_t *q) {
    const float n = sqrtf(q->w * q->w + q->x * q->x + q->y * q->y + q->z * q->z);
    *q = (quat_t){.w = q->w / n, .x = q->x / n, .y = q->y / n, .z = q->z / n};
}

// Iz kvaterniona izracunava matricu rotacije 3x3.
void quat_to_matrix(quat_t q, float R[3][3]) {
    quat_normalize(&q);
    const float w = q.w, x = q.x, y = q.y, z = q.z;
    R[0][0] = 1 - 2 * (y * y + z * z); R[0][1] = 2 * (x * y - w * z);     R[0][2] = 2 * (x * z + w * y);
    R[1][0] = 2 * (x * y + w * z);     R[1][1] = 1 - 2 * (x * x + z * z); R[1][2] = 2 * (y * z - w * x);
    R[2][0] = 2 * (x * z - w * y);     R[2][1] = 2 * (y * z + w * x);     R[2][2] = 1 - 2 * (x * x + y * y);
}

// Mnozi vektor matricom rotacije.
vec3_t apply_rotation_matrix_to_vec3(const float R[3][3], const vec3_t v) {
    return (vec3_t){
        R[0][0] * v.x + R[0][1] * v.y + R[0][2] * v.z + 0.0f,
        R[1][0] * v.x + R[1][1] * v.y + R[1][2] * v.z + 0.0f,
        R[2][0] * v.x + R[2][1] * v.y + R[2][2] * v.z + 0.0f
    };
}

// Pretvara kutnu brzinu iz koordinata kugle u koordinatni sustav kotaca.
vec3_t omega_to_wheel_frame(const quat_t q, const vec3_t w_B) {
    float R[3][3];
    quat_to_matrix(q, R);
    vec3_t w_L = apply_rotation_matrix_to_vec3(R, w_B);
    // Kotaci stvaraju vrtnju samo u ravnini x-y.
    w_L.z = 0.0f;
    return w_L;
}

// Racuna vektorski umnozak dvaju 3D vektora.
static vec3_t vector_product(const vec3_t point_a, const vec3_t point_b) {
    return (vec3_t){
        .x = point_a.y * point_b.z - point_a.z * point_b.y,
        .y = point_a.z * point_b.x - point_a.x * point_b.z,
        .z = point_a.x * point_b.y - point_a.y * point_b.x
    };
}

// Racuna skalarni umnozak dvaju 3D vektora.
static float dot_product(const vec3_t point_a, const vec3_t point_b) {
    return point_a.x * point_b.x + point_a.y * point_b.y + point_a.z * point_b.z;
}

// Vraca euklidsku duljinu 3D vektora.
static float modulo(const vec3_t point) {
    return sqrtf(point.x * point.x + point.y * point.y + point.z * point.z);
}

// Iz krajnjih tocaka luka racuna kut i jedinicnu os rotacije.
static int calculate_arc(const vec3_t point_a, const vec3_t point_b, float *theta, vec3_t *u) {
    // Vektorski umnozak
    const vec3_t point_c = vector_product(point_a, point_b);
    // Nulti umnozak znaci da os rotacije nije definirana.
    const float sin = modulo(point_c);
    if (sin < TOLERANCE) return -1;
    const float cos = dot_product(point_a, point_b);
    *theta = atan2f(sin, cos);
    *u = (vec3_t){.x = point_c.x / sin, .y = point_c.y / sin, .z = point_c.z / sin};
    return 0;
}

// Racuna zadanu kutnu brzinu kugle duz osi luka.
static vec3_t feedforward_omega(const vec3_t u, const float omega_c) {
    return (vec3_t){
        .x = -omega_c * u.x + 0.0f,
        .y = -omega_c * u.y + 0.0f,
        .z = -omega_c * u.z + 0.0f
    };
}

// Racuna povratni clan.
static vec3_t feedback_omega(const vec3_t g_ref, const vec3_t g_est, const float kp) {
    const vec3_t c = vector_product(g_ref, g_est);
    return (vec3_t){.x = kp * c.x, .y = kp * c.y, .z = kp * c.z};
}

// Pretvara kutnu brzinu kugle u brzine triju pogonskih kotaca.
void wheel_speeds(const vec3_t w_L, const params_t *params, float omega[NUM_WHEELS]) {
    for (int i = 0; i < NUM_WHEELS; i++) {
        const float phi = 2.0f * (float)M_PI * (float)i / NUM_WHEELS;
        const vec3_t a = {
            .x = cosf(params->alpha_wheel) * cosf(phi),
            .y = cosf(params->alpha_wheel) * sinf(phi),
            .z = sinf(params->alpha_wheel)
        };
        // Projekcija na os kotaca odreduje smjer i iznos njegove brzine.
        omega[i] = -(params->r_ball / params->r_wheel) * dot_product(w_L, a) + 0.0f;
    }
}

// Mnozi dva kvaterniona prema Hamiltonovom pravilu.
quat_t quat_product(const quat_t p, const quat_t q) {
    return (quat_t){
        .w = p.w * q.w - p.x * q.x - p.y * q.y - p.z * q.z,
        .x = p.w * q.x + q.w * p.x + (p.y * q.z - p.z * q.y),
        .y = p.w * q.y + q.w * p.y + (p.z * q.x - p.x * q.z),
        .z = p.w * q.z + q.w * p.z + (p.x * q.y - p.y * q.x)
    };
}

// Rotira 3D vektor kvaternionom.
vec3_t quat_to_vec3(const quat_t q, const vec3_t v) {
    float R[3][3];
    quat_to_matrix(q, R);
    return apply_rotation_matrix_to_vec3(R, v);
}

// Pretvara rotacijski vektor u kvaternion rotacije.
quat_t quat_from_rotvec(const vec3_t v) {
    // Ovaj a je zapravo kut rotacije, matematika kvaterniona ako treba znati vise
    const float a = modulo(v);
    if (a < TOLERANCE) return (quat_t){.w = 1.0f, .x = v.x / 2, .y = v.y / 2, .z = v.z / 2};
    // Kut je duljina vektora, a njegov smjer je os rotacije.
    const float k = sinf(a / 2.0f) / a;
    return (quat_t){.w = cosf(a / 2.0f), .x = v.x * k, .y = v.y * k, .z = v.z * k};
}

// Integrira kutnu brzinu kroz vremenski korak i azurira orijentaciju.
void quat_update(quat_t *q, const vec3_t w_L, const float dt) {
    const quat_t dq = quat_from_rotvec((vec3_t){w_L.x * dt, w_L.y * dt, w_L.z * dt});
    *q = quat_product(dq, *q);
    quat_normalize(q);
}

// Iz orijentacije racuna smjer gravitacije u koordinatama kugle.
vec3_t gravity_in_B(const quat_t q) {
    return (vec3_t) {
        -2.0f * (q.x * q.z - q.w * q.y),
        -2.0f * (q.y * q.z + q.w * q.x),
        -1.0f + 2.0f * (q.x * q.x + q.y * q.y)
    };
}

// Ispravlja nagib modelirane orijentacije prema izmjerenoj
static void quat_correct(quat_t *q, const vec3_t g_meas) {
    const vec3_t e = vector_product(g_meas, gravity_in_B(*q));
    const quat_t dq = quat_from_rotvec((vec3_t){K_IMU * e.x, K_IMU * e.y, K_IMU * e.z});
    *q = quat_product(*q, dq); // mnozenje zdesna = rotacija u sustavu kugle
    quat_normalize(q);
}

// Regulacija promjene kutne brzine, ne smije biti prevelika po parametru w_acc_max.
vec3_t limit_omega_change(const vec3_t w_prev, const vec3_t w_des, const float acc_max, const float dt) {
    const vec3_t d = {w_des.x - w_prev.x, w_des.y - w_prev.y, w_des.z - w_prev.z};
    const float len = modulo(d);
    const float max_step = acc_max * dt;
    if (len <= max_step) return w_des;
    const float k = max_step / len;
    return (vec3_t){.x = w_prev.x + d.x * k, .y = w_prev.y + d.y * k, .z = w_prev.z + d.z * k};
}

// Interpolira izmedu dviju jedinicnih tocaka po velikom krugu.
static vec3_t slerp(const vec3_t point_a, const vec3_t point_b, const float theta, const float s) {
    if (fabsf(theta) < TOLERANCE) {
        return point_a;
    }

    const float sin = sinf(theta);
    if (fabsf(sin) < TOLERANCE) {
        return point_a;
    }

    // Sferni linearni omjeri odrzavaju interpolaciju na sferi.
    const float wa = sinf(theta - s) / sin;
    const float wb = sinf(s) / sin;

    vec3_t ref = {
        .x = wa * point_a.x + wb * point_b.x,
        .y = wa * point_a.y + wb * point_b.y,
        .z = wa * point_a.z + wb * point_b.z
    };

    const float n = modulo(ref);
    if (n > TOLERANCE) {
        ref.x /= n;
        ref.y /= n;
        ref.z /= n;
    }

    return ref;
}

// Racuna brzine kotaca i pomice orijentaciju za jedan korak.
void motor_speed_rads(quat_t *q, vec3_t *w_cntrl, const vec3_t w_B, const params_t *params, float omega[NUM_WHEELS], const float dt) {
    const vec3_t w_des = omega_to_wheel_frame(*q, w_B);
    *w_cntrl = limit_omega_change(*w_cntrl, w_des, params->w_acc_max, dt);
    wheel_speeds(*w_cntrl, params, omega);
    quat_update(q, *w_cntrl, dt);
}

// Prebacuje iz rpma u naredbu za driver motora
float rads_to_step(float rads) {
    return (rads / (2.0f * (float)M_PI)) * STEPS_PER_REV * MICROSTEP;
}

// Ulazna tocka na ESP32 (umjesto main), mora biti app_main.
void app_main(void) {
    motors_init(); // Inicijalizacija motora

    while (!wifi_connect()) {
        printf("[!] Pokusaj spajanja na wifi nije uspio -> pokusavam ponovo...\n");
        vTaskDelay(pdMS_TO_TICKS(3000)); // kratka pauza prije novog pokusaja
    }

    imu_start();

    params_t params = {0};
    if (request_params(DEFAULT_G_CILJ, &params) != 0) {
        printf("[!] Dohvat parametara nije uspio\n");
        return;
    }

    // Trajanje simulacije i ciljne parametre daje server.
    const float t_total = params.t_estimate_s;
    printf("[+] Procijenjeno trajanje: %.2f s | Ciljani g_cilj: %.2fg\n",
           t_total, params.g_cilj);
    printf("============================================================\n");

    const vec3_t p0 = imu_get_gravity();
    printf("[+] Pocetni p0: %.3f %.3f %.3f\n", p0.x, p0.y, p0.z);
    const float p0_list[3] = {p0.x, p0.y, p0.z};
    vec3_t *loop = NULL;
    vec3_t *next_loop = NULL;
    int n = request_loop(p0_list, DEFAULT_M, &loop);
    int next_n = 0;

    if (n < 2 || loop == NULL) {
        printf("[!] Dohvat petlje nije uspio\n");
        return;
    }

    quat_t q = {.w = 1.0f, .x = 0.0f, .y = 0.0f, .z = 0.0f};
    vec3_t w_cntrl = {0};
    float omega[NUM_WHEELS];
    float theta = 0.0f, s = 0.0f;
    vec3_t u = {0};
    int i = 0;
    int tick = 0;
    int loop_num = 1;

    vec3_t g_sum = { .x = 0.0f, .y = 0.0f, .z = 0.0f };
    int g_count = 0;
    float g_avg = 1.0f;

    calculate_arc(loop[0], loop[1], &theta, &u);

    const TickType_t period = pdMS_TO_TICKS((int) (DT * 1000));
    TickType_t last_wake = xTaskGetTickCount();

    while ((float)tick * DT < t_total) {
        // Zatrazi iducu petlju prije nego sto se trenutna zavrsi.
        if (i >= n - 2 && next_loop == NULL) {
            const float p_end[3] = { loop[n - 1].x, loop[n - 1].y, loop[n - 1].z };
            next_n = request_loop(p_end, DEFAULT_M, &next_loop);
            // Mrezni zahtjev traje; ne nadoknaduj propustene taktove.
            last_wake = xTaskGetTickCount();
        }

        const vec3_t g_ref = slerp(loop[i], loop[i + 1], theta, s);
        const float s_next = fminf(theta, s + params.omega_c * DT);
        const vec3_t g_ref_next = slerp(loop[i], loop[i + 1], theta, s_next);

        // Brzina se izvodi iz pomaka izmedu uzastopnih uzoraka slerp putanje.
        float sample_angle;
        vec3_t sample_axis;
        vec3_t w_B = {0};
        if (calculate_arc(g_ref, g_ref_next, &sample_angle, &sample_axis) == 0) {
            w_B = feedforward_omega(sample_axis, sample_angle / DT);
        }

        // Povratna veza
        const vec3_t g_est = imu_get_gravity();
        quat_correct(&q, g_est);
        const vec3_t w_fb = feedback_omega(g_ref, g_est, KP);
        w_B.x += w_fb.x;
        w_B.y += w_fb.y;
        w_B.z += w_fb.z;

        motor_speed_rads(&q, &w_cntrl, w_B, &params, omega, DT);
        
        // Brzine motora u mikrostepovima po sekundi, predznak kao smjer, hardver rjesava
        float steps_per_sec[NUM_WHEELS];
        for (int j = 0; j < NUM_WHEELS; j++) {
            steps_per_sec[j] = rads_to_step(omega[j]);
        }
        motors_set(steps_per_sec);

        s = s_next;

        g_sum.x += g_est.x;
        g_sum.y += g_est.y;
        g_sum.z += g_est.z;
        g_count++;

        // Racuna tekuci prosjek gravitacijskog vektora za pracenje cilja.
        const vec3_t g_mean = {
            .x = g_sum.x / (float)g_count,
            .y = g_sum.y / (float)g_count,
            .z = g_sum.z / (float)g_count
        };
        g_avg = modulo(g_mean);

        printf("[%6.2f s] seg %2d/%2d | ref: (%+.3f, %+.3f, %+.3f) | est: (%+.3f, %+.3f, %+.3f) | g_avg: %.4f | motori: %+.0f, %+.0f, %+.0f Hz\n",
               (float)tick * DT,
               i + 1, n - 1,
               g_ref.x, g_ref.y, g_ref.z,
               g_est.x, g_est.y, g_est.z,
               g_avg + params.centrifugal_g,
               steps_per_sec[0],
               steps_per_sec[1],
               steps_per_sec[2]);

        // omega[i] treba pomnoziti s 60.0f / (2.0f * (float)M_PI)) za rpmove
        // stepove treba pretvoriti u impulse!!!!!!!!!!!!!!!!!

        // Na kraju luka prelazi na sljedeci segment, odnosno novu petlju.
        if (s >= theta - TOLERANCE) {
            s = 0.0f;
            i++;

            if (i >= n - 1) {
                printf("------------------------------------------------------------\n");
                printf("  Zavrsena petlja #%d (prosjek |g| = %.4f) -> krece petlja #%d\n",
                       loop_num, g_avg + params.centrifugal_g, loop_num + 1);
                printf("------------------------------------------------------------\n");
                loop_num++;
                free(loop);
                loop = next_loop;
                n = next_n;
                next_loop = NULL;
                i = 0;

                if (n < 2 || loop == NULL) {
                    printf("[!] Dohvat iduce petlje nije uspio\n");
                    break;
                }
            }

            calculate_arc(loop[i], loop[i + 1], &theta, &u);
        }

        tick++;
        vTaskDelayUntil(&last_wake, period);
    }

    motors_stop();

    printf("============================================================\n");
    printf("[+] Gotovo nakon %.2f s | Konacni g_avg = %.4f | g_cilj = %.4f\n",
           (float)tick * DT, g_avg + params.centrifugal_g, params.g_cilj);

    free(loop);
    free(next_loop);
}


// // PRIVREMENI TEST IMU-a
// void app_main(void) {
//     // Wi-Fi ostaje jer on inicijalizira NVS, koji treba i Bluetoothu.
//     while (!wifi_connect()) {
//         printf("[!] Pokusaj spajanja na wifi nije uspio -> pokusavam ponovo...\n");
//         vTaskDelay(pdMS_TO_TICKS(3000));
//     }

//     imu_start();
//     printf("[+] Test IMU-a, nagibaj senzor\n");

//     quat_t q = {.w = 1.0f, .x = 0.0f, .y = 0.0f, .z = 0.0f};

//     while (1) {
//         const vec3_t g = imu_get_gravity();
//         quat_correct(&q, g);
//         const vec3_t m = gravity_in_B(q);

//         printf("imu: %+.2f %+.2f %+.2f | model: %+.2f %+.2f %+.2f\n",
//                g.x, g.y, g.z, m.x, m.y, m.z);

//         vTaskDelay(pdMS_TO_TICKS(100));
//     }
// }