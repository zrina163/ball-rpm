//
// Created by max5575 on 11/26/26.
//

#ifndef ASK_SERVER_FOR_LOOP_H
#define ASK_SERVER_FOR_LOOP_H

#define DEFAULT_M 32
#define TOLERANCE 1e-5f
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


int request_params(float g_cilj, params_t *out);

int request_loop(const float p0[3], int m, vec3_t **out);
int check_loop(const vec3_t *p, int n);

#endif // ASK_SERVER_FOR_LOOP_H
