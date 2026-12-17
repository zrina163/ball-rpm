//
// Created by max5575 on 11/26/26.
//

#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <math.h>

#include "ask_server.h"
#include "calculate_motor_commands.h"

#define DT 0.02f
#define NUM_WHEELS 3
#define KP 0.5f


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


vec3_t feedback_omega(
    const vec3_t g_ref,
    const vec3_t g_est,
    const float kp
) {
    return (vec3_t){
        .x = kp * (g_ref.y * g_est.z - g_ref.z * g_est.y),
        .y = kp * (g_ref.z * g_est.x - g_ref.x * g_est.z),
        .z = kp * (g_ref.x * g_est.y - g_ref.y * g_est.x)
    };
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


vec3_t limit_omega_change(
    const vec3_t w_prev,
    const vec3_t w_des,
    const float acc_max,
    const float dt
) {
    const vec3_t d = {
        .x = w_des.x - w_prev.x,
        .y = w_des.y - w_prev.y,
        .z = w_des.z - w_prev.z
    };

    const float len = modulo(d);
    const float max_step = acc_max * dt;

    if (len <= max_step) {
        return w_des;
    }

    const float k = max_step / len;

    return (vec3_t){
        .x = w_prev.x + d.x * k,
        .y = w_prev.y + d.y * k,
        .z = w_prev.z + d.z * k
    };
}



// Iz orijentacije racuna smjer gravitacije u koordinatama kugle.
vec3_t gravity_in_B(const quat_t q) {
    return (vec3_t) {
    -2.0f * (q.x * q.z - q.w * q.y),
        -2.0f * (q.y * q.z + q.w * q.x),
        -1.0f + 2.0f * (q.x * q.x + q.y * q.y)
    };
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

    // Matematika sferne interpolacije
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


vec3_t limit_omega_magnitude(
    const vec3_t w,
    const float max_omega
) {
    const float len = modulo(w);

    if (len <= max_omega) {
        return w;
    }

    const float k = max_omega / len;

    return (vec3_t){
        .x = w.x * k,
        .y = w.y * k,
        .z = w.z * k
    };
}



void motor_step(
    quat_t *q,
    vec3_t *w_cntrl,
    const vec3_t w_B,
    const params_t *params,
    float omega[NUM_WHEELS],
    const float dt
) {
    // Zeljenа kutna brzina u sustavu kotaca
   vec3_t w_des =
    omega_to_wheel_frame(*q, w_B);

w_des = limit_omega_magnitude(
    w_des,
    params->omega_c
);

    // Ogranicavanje promjene kutne brzine
    *w_cntrl = limit_omega_change(
        *w_cntrl,
        w_des,
        params->w_acc_max,
        dt
    );

    // Izracun brzina motora
    wheel_speeds(*w_cntrl, params, omega);

    // Azuriranje simulirane orijentacije
    quat_update(q, *w_cntrl, dt);
}


// Dohvaca parametre i petlju te simulira kretanje i brzine motora.
int main(void) {
    // const float p0[3] = {0.0f, 0.0f, -1.0f};
    // vec3_t *loop = NULL;
    // request_loop(p0, DEFAULT_M, &loop);
    // vec3_t point_a = {.x = 0.0f, .y = 0.0f, .z = 1.0f};
    // vec3_t point_b = {.x = 0.0f, .y = 1.0f, .z = 0.0f};
    // float theta;
    // vec3_t u = {0};
    //
    // params_t params = {0};
    // request_params(DEFAULT_G_CILJ, &params);
    //
    // const vec3_t starting_position = {.x = 0.0f, .y = 0.0f, .z = 1.0f};
    // printf("starting_position = (%.3f, %.3f, %.3f)\n", starting_position.x, starting_position.y, starting_position.z);
    //
    // if (calculate_arc(point_a, point_b, &theta, &u) == 0) {
    //     printf("luk 0: theta = %.2f deg, u = (%.3f, %.3f, %.3f), trajanje = %.2f s\n",
    //        theta * 180.0f / 3.14159265f, u.x, u.y, u.z, theta / params.omega_c);
    // }
    //
    // const vec3_t w_B = feedforward_omega(u, params.omega_c);
    // printf("\nFeedforward omega_B = (%.3f, %.3f, %.3f) rad/s\n",
    //     w_B.x, w_B.y, w_B.z
    // );
    // const float arc = theta / params.omega_c;
    // printf("omega_B = (%.3f, %.3f, %.3f) rad/s, trajanje %.3f s = %.1f taktova\n",
    //        w_B.x, w_B.y, w_B.z, arc, arc / DT);

    // const quat_t q = {.w = 1, .x = 0, .y = 0 , .z = 0};
    // const vec3_t w_L = omega_to_wheel_frame(q, w_B);
    // printf("omega_L = (%.3f, %.3f, %.3f) rad/s\n", w_L.x, w_L.y, w_L.z);

    // float omega[NUM_WHEELS];
    // wheel_speeds(w_L, &params, omega);
    // const float conv = 60.0f / (2.0f * (float)M_PI);
    // printf("motori = (%.2f, %.2f, %.2f) okr/min, zbroj = %.6f\n",
    //     omega[0] * conv, omega[1] * conv, omega[2] * conv, (omega[0] + omega[1] + omega[2]) * conv);

    // quat_t q = {.w = 1.0f, .x = 0.0f, .y = 0.0f, .z = 0.0f};
    // float omega[NUM_WHEELS];
    // float s = 0.0f;
    // int k = 0;
    //
    // while (s < theta - TOLERANCE) {
    //     const float remaining_angle = theta - s;
    //     const float remaining_time = remaining_angle / params.omega_c;
    //     const float dt_step = fminf(DT, remaining_time);
    //
    //     s += params.omega_c * dt_step;
    //     if (s > theta) {
    //         s = theta;
    //     }
    //
    //     const vec3_t g_ref = slerp(point_a, point_b, theta, s);
    //
    //     const vec3_t w_L = omega_to_wheel_frame(q, w_B);
    //
    //     motor_step(&q, w_B, &params, omega, dt_step);
    //
    //     const vec3_t g_actual = quat_to_vec3(q, point_a);
    //
    //     printf("\n======= KORAK %d =======\n", ++k);
    //
    //     printf("Vrijeme: %.3f s\n", (float)k * DT);
    //
    //     printf("Prijedeni kut s: %.4f rad = %.2f deg\n",
    //            s,
    //            s * 180.0f / (float)M_PI);
    //
    //     printf(
    //         "Referentna tocka g_ref: (%.4f, %.4f, %.4f)\n",
    //         g_ref.x,
    //         g_ref.y,
    //         g_ref.z
    //     );
    //
    //     printf(
    //         "Stvarna tocka g_actual: (%.4f, %.4f, %.4f)\n",
    //         g_actual.x,
    //         g_actual.y,
    //         g_actual.z
    //     );
    //
    //     printf(
    //         "w_L: (%.4f, %.4f, %.4f) rad/s\n",
    //         w_L.x,
    //         w_L.y,
    //         w_L.z
    //     );
    //
    //     printf("Kvaternion q:\n");
    //     printf("  w = %.6f\n", q.w);
    //     printf("  x = %.6f\n", q.x);
    //     printf("  y = %.6f\n", q.y);
    //     printf("  z = %.6f\n", q.z);
    //
    //     printf("Brzine motora:\n");
    //
    //     for (int i = 0; i < NUM_WHEELS; i++) {
    //         printf(
    //             "  Motor %d: %.4f rad/s = %.2f okr/min\n",
    //             i + 1,
    //             omega[i],
    //             omega[i] * 60.0f / (2.0f * (float)M_PI)
    //         );
    //     }
    //
    //     printf(
    //         "Zavrsna pozicija: (%.4f, %.4f, %.4f)\n",
    //         g_actual.x,
    //         g_actual.y,
    //         g_actual.z
    //     );
    // }
    //
    // printf("\n[+] Putanja zavrsena.\n");
    //
    // return EXIT_SUCCESS;
    // while (1) {
    //     //     const float g_cilj = 0.05;
    //     params_t params = {0};
    //     const int res = request_params(g_cilj, &params);
    //     if (res == 0) {
    //         printf("[+] Primljeni parametri\n");
    //         printf(
    //          "\t[?] g_cilj : %.2f\n"
    //                "\t[?] n_c : %.2f\n"
    //                "\t[?] omega_c : %.2f\n"
    //                "\t[?] centrifugal_g : %.2f\n"
    //                "\t[?] t_estimate : %.2f\n",
    //                params.g_cilj, params.n_c, params.omega_c, params.centrifugal_g, params.t_estimate_s);
    //     } else {
    //         fprintf(stderr, "[!] Dohvat parametara nije uspio\n");
    //     }
    //
    //     const float p0[3] = {0.0f, 0.0f, -1.0f};
    //     vec3_t *loop = NULL;
    //
    //     const int n = request_loop(p0, DEFAULT_M, &loop);
    //     if (n > 0 && loop != NULL) {
    //         const int m = (n - 1) / 2;
    //         printf("[+] Primljeno %d tocaka (m = %d)\n", n, m);
    //         for (int i = 0; i < n; i++) {
    //             printf("\t[?] %3d: %8.5f %8.5f %8.5f\n",
    //                 i, loop[i].x, loop[i].y, loop[i].z);
    //         }
    //         printf("[?] Validacija : %s\n", check_loop(loop, n) ? "OK" : "FAIL");
    //         free(loop);
    //     } else {
    //         fprintf(stderr, "[!] Dohvat petlje nije uspio\n");
    //     }
    //

    //
    //     sleep(5);
    // }

params_t params = {0};

if (request_params(DEFAULT_G_CILJ, &params) != 0) {
    fprintf(stderr, "[!] Dohvat parametara nije uspio\n");
    return EXIT_FAILURE;
}

if (!isfinite(params.r_ball) ||
    !isfinite(params.r_wheel) ||
    !isfinite(params.omega_c) ||
    params.r_ball <= 0.0f ||
    params.r_wheel <= 0.0f ||
    params.omega_c <= 0.0f) {

    fprintf(stderr, "[!] Neispravni parametri\n");
    return EXIT_FAILURE;
}


    // Trajanje simulacije i ciljne parametre daje server.
    const float t_total = params.t_estimate_s;
    printf("[+] Procijenjeno trajanje: %.2f s | Ciljani g_cilj: %.2fg\n",
           t_total, params.g_cilj);
    printf("============================================================\n");

    const float p0[3] = {0.0f, 0.0f, -1.0f};
    vec3_t *loop = NULL;
    vec3_t *next_loop = NULL;
    int n = request_loop(p0, DEFAULT_M, &loop);

if (n < 2 || loop == NULL) {
    fprintf(stderr, "[!] Dohvat petlje nije uspio\n");
    free(loop);
    return EXIT_FAILURE;
}

    int next_n = 0;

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

    while ((float)tick * DT < t_total) {
        // Zatrazi iducu petlju prije nego sto se trenutna zavrsi.
        if (i >= n - 2 && next_loop == NULL) {
            const float p_end[3] = { loop[n - 1].x, loop[n - 1].y, loop[n - 1].z };
            next_n = request_loop(p_end, DEFAULT_M, &next_loop);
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



// Procijenjeni smjer gravitacije
const vec3_t g_est = gravity_in_B(q);


const float cos_error = fmaxf(
    -1.0f,
    fminf(1.0f, dot_product(g_ref, g_est))
);

const float tracking_error =
    acosf(cos_error);

const float tracking_error_deg =
    tracking_error * 180.0f / (float)M_PI;

printf(
    "Tracking error: %.3f deg\n",
    tracking_error_deg
);



// Proporcionalna korekcija
const vec3_t w_fb =
    feedback_omega(g_ref, g_est, KP);

// Feedforward + feedback
w_B.x += w_fb.x;
w_B.y += w_fb.y;
w_B.z += w_fb.z;



motor_step(
    &q,
    &w_cntrl,
    w_B,
    &params,
    omega,
    DT
);
        s = s_next;

        const vec3_t g_B = gravity_in_B(q);
        g_sum.x += g_B.x;
        g_sum.y += g_B.y;
        g_sum.z += g_B.z;
        g_count++;

        // Racuna tekuci prosjek gravitacijskog vektora za pracenje cilja.
        const vec3_t g_mean = {
            .x = g_sum.x / (float)g_count,
            .y = g_sum.y / (float)g_count,
            .z = g_sum.z / (float)g_count
        };
        g_avg = modulo(g_mean);

        printf("[%6.2f s] seg %2d/%2d | ref: (%+.3f, %+.3f, %+.3f) | g_avg: %.4f | motori: %6.2f, %6.2f, %6.2f rpm\n",
               (float)tick * DT,
               i + 1, n - 1,
               g_ref.x, g_ref.y, g_ref.z,
               g_avg + params.centrifugal_g,
               omega[0] * 60.0f / (2.0f * (float)M_PI),
               omega[1] * 60.0f / (2.0f * (float)M_PI),
               omega[2] * 60.0f / (2.0f * (float)M_PI));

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

                if (next_n < 2 || next_loop == NULL) {
                    fprintf(stderr, "[!] Nova petlja nije dostupna\n");
                    free(loop);
                    free(next_loop);
                    return EXIT_FAILURE;
                }

                free(loop);
                loop = next_loop;
                n = next_n;
                next_loop = NULL;
                i = 0;
            }

            calculate_arc(loop[i], loop[i + 1], &theta, &u);
        }

        tick++;
        usleep((useconds_t)(DT * 1000000));
    }

    printf("============================================================\n");
    printf("[+] Gotovo nakon %.2f s | Konacni g_avg = %.4f | g_cilj = %.4f\n",
           (float)tick * DT, g_avg + params.centrifugal_g, params.g_cilj);

    free(loop);
    free(next_loop);

    return EXIT_SUCCESS;
}
