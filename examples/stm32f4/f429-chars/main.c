#include "stm32f4xx_hal.h"
#include <string.h>

#define INPUT_DIM 2
#define HIDDEN_DIM 100
#define NUM_STEPS 30
#define NUM_CLASSES 26

static UART_HandleTypeDef uart_handle;

static const int16_t trajectory_a[NUM_STEPS][INPUT_DIM] = {
    {-800, -800}, {-750, -600}, {-700, -400}, {-650, -200}, {-600, 0},
    {-550, 200}, {-500, 400}, {-450, 600}, {-400, 800}, {-300, 950},
    {-150, 1000}, {0, 1000}, {150, 1000}, {300, 950}, {400, 800},
    {450, 600}, {500, 400}, {550, 200}, {600, 0}, {650, -200},
    {700, -400}, {750, -600}, {800, -800}, {850, -900},
    {500, -200}, {300, -200}, {100, -200}, {-100, -200}, {-300, -200}, {-500, -200},
};

static const int16_t trajectory_b[NUM_STEPS][INPUT_DIM] = {
    {-600, -800}, {-600, -622}, {-600, -444}, {-600, -267}, {-600, -89},
    {-600, 89}, {-600, 267}, {-600, 444}, {-600, 622}, {-600, 800},
    {-300, 850}, {0, 800}, {300, 650}, {450, 400}, {400, 150},
    {150, 0}, {-200, -50}, {-450, 0}, {-600, 100}, {-600, 200},
    {-300, 150}, {0, 100}, {300, 50}, {450, -200}, {400, -500},
    {150, -750}, {0, -850}, {-300, -850}, {-500, -700}, {-600, -500},
};

_Static_assert(sizeof(trajectory_a) / sizeof(trajectory_a[0]) == NUM_STEPS, "trajectory_a must have 30 points");
_Static_assert(sizeof(trajectory_b) / sizeof(trajectory_b[0]) == NUM_STEPS, "trajectory_b must have 30 points");

static float w_z[HIDDEN_DIM * INPUT_DIM];
static float w_r[HIDDEN_DIM * INPUT_DIM];
static float w_n[HIDDEN_DIM * INPUT_DIM];
static float u_z[HIDDEN_DIM * HIDDEN_DIM];
static float u_r[HIDDEN_DIM * HIDDEN_DIM];
static float u_n[HIDDEN_DIM * HIDDEN_DIM];
static float b_z[HIDDEN_DIM];
static float b_r[HIDDEN_DIM];
static float b_n[HIDDEN_DIM];
static float dense_w[NUM_CLASSES * HIDDEN_DIM];
static float dense_b[NUM_CLASSES];

static float hidden[HIDDEN_DIM];
static float gate_z[HIDDEN_DIM];
static float gate_r[HIDDEN_DIM];
static float candidate[HIDDEN_DIM];

static uint32_t rng_state;

static uint32_t rng_next(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void fill_weights(float *dst, int count, float scale)
{
    int i;

    for (i = 0; i < count; i++) {
        dst[i] = ((float)((int32_t)(rng_next() % 2001U) - 1000)) / 1000.0f * scale;
    }
}

static void init_weights(void)
{
    rng_state = 0x12345678U;
    fill_weights(w_z, HIDDEN_DIM * INPUT_DIM, 0.1f);
    fill_weights(w_r, HIDDEN_DIM * INPUT_DIM, 0.1f);
    fill_weights(w_n, HIDDEN_DIM * INPUT_DIM, 0.1f);
    fill_weights(u_z, HIDDEN_DIM * HIDDEN_DIM, 0.05f);
    fill_weights(u_r, HIDDEN_DIM * HIDDEN_DIM, 0.05f);
    fill_weights(u_n, HIDDEN_DIM * HIDDEN_DIM, 0.05f);
    fill_weights(b_z, HIDDEN_DIM, 0.1f);
    fill_weights(b_r, HIDDEN_DIM, 0.1f);
    fill_weights(b_n, HIDDEN_DIM, 0.1f);
    fill_weights(dense_w, NUM_CLASSES * HIDDEN_DIM, 0.1f);
    fill_weights(dense_b, NUM_CLASSES, 0.1f);
}

static float approx_exp(float x)
{
    int k;
    float r;
    float poly;
    float result;

    if (x > 20.0f) {
        x = 20.0f;
    } else if (x < -20.0f) {
        x = -20.0f;
    }
    k = (int32_t)(x * 1.4426950408889634f);
    r = x - (float)k * 0.6931471805599453f;
    if (r > 0.34657359f) {
        k += 1;
        r -= 0.6931471805599453f;
    } else if (r < -0.34657359f) {
        k -= 1;
        r += 0.6931471805599453f;
    }
    poly = 1.0f + r * (1.0f + r * (0.5f + r * (0.16666667f + r * (0.041666668f + r * (0.008333334f + r * 0.0013888889f)))));
    result = poly;
    while (k > 0) {
        result *= 2.0f;
        k -= 1;
    }
    while (k < 0) {
        result *= 0.5f;
        k += 1;
    }
    return result;
}

static float gru_sigmoid(float x)
{
    return 1.0f / (1.0f + approx_exp(-x));
}

static float gru_tanh(float x)
{
    return 1.0f - 2.0f / (approx_exp(2.0f * x) + 1.0f);
}

static void run_gru(const int16_t trajectory[NUM_STEPS][INPUT_DIM], float *scores)
{
    int step;
    int j;
    int k;

    memset(hidden, 0, sizeof(hidden));

    for (step = 0; step < NUM_STEPS; step++) {
        float x0 = (float)trajectory[step][0] / 1000.0f;
        float x1 = (float)trajectory[step][1] / 1000.0f;

        for (j = 0; j < HIDDEN_DIM; j++) {
            float z_pre = b_z[j] + w_z[j * INPUT_DIM] * x0 + w_z[j * INPUT_DIM + 1] * x1;
            float r_pre = b_r[j] + w_r[j * INPUT_DIM] * x0 + w_r[j * INPUT_DIM + 1] * x1;

            for (k = 0; k < HIDDEN_DIM; k++) {
                z_pre += u_z[j * HIDDEN_DIM + k] * hidden[k];
                r_pre += u_r[j * HIDDEN_DIM + k] * hidden[k];
            }
            gate_z[j] = gru_sigmoid(z_pre);
            gate_r[j] = gru_sigmoid(r_pre);
        }

        for (j = 0; j < HIDDEN_DIM; j++) {
            float n_pre = b_n[j] + w_n[j * INPUT_DIM] * x0 + w_n[j * INPUT_DIM + 1] * x1;

            for (k = 0; k < HIDDEN_DIM; k++) {
                n_pre += u_n[j * HIDDEN_DIM + k] * (gate_r[k] * hidden[k]);
            }
            candidate[j] = gru_tanh(n_pre);
        }

        for (j = 0; j < HIDDEN_DIM; j++) {
            hidden[j] = (1.0f - gate_z[j]) * candidate[j] + gate_z[j] * hidden[j];
        }
    }

    for (j = 0; j < NUM_CLASSES; j++) {
        float acc = dense_b[j];

        for (k = 0; k < HIDDEN_DIM; k++) {
            acc += dense_w[j * HIDDEN_DIM + k] * hidden[k];
        }
        scores[j] = acc;
    }
}

static void uart_write(const char *text)
{
    HAL_UART_Transmit(&uart_handle, (uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

static void print_uint(uint32_t value)
{
    char buf[11];
    int pos = 10;
    buf[pos] = '\0';
    if (value == 0U) {
        buf[--pos] = '0';
    }
    while (value > 0U) {
        buf[--pos] = (char)('0' + (value % 10U));
        value /= 10U;
    }
    uart_write(&buf[pos]);
}

static void print_float4(float value)
{
    uint32_t whole;
    uint32_t frac;

    if (value < 0.0f) {
        uart_write("-");
        value = -value;
    }
    whole = (uint32_t)value;
    frac = (uint32_t)((value - (float)whole) * 10000.0f + 0.5f);
    if (frac >= 10000U) {
        frac -= 10000U;
        whole += 1U;
    }
    print_uint(whole);
    uart_write(".");
    {
        char buf[5];
        int i;

        buf[4] = '\0';
        for (i = 3; i >= 0; i--) {
            buf[i] = (char)('0' + (frac % 10U));
            frac /= 10U;
        }
        uart_write(buf);
    }
}

static void uart_init(void)
{
    uart_handle.Instance = USART2;
    uart_handle.Init.BaudRate = 115200;
    uart_handle.Init.WordLength = UART_WORDLENGTH_8B;
    uart_handle.Init.StopBits = UART_STOPBITS_1;
    uart_handle.Init.Parity = UART_PARITY_NONE;
    uart_handle.Init.Mode = UART_MODE_TX_RX;
    uart_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&uart_handle);
}

static void report(const char *name, const int16_t trajectory[NUM_STEPS][INPUT_DIM])
{
    float scores[NUM_CLASSES];
    int best = 0;
    int second = -1;
    int i;
    uint32_t start;
    uint32_t elapsed;

    uart_write("pattern=");
    uart_write(name);
    uart_write("\n");

    start = HAL_GetTick();
    run_gru(trajectory, scores);
    elapsed = HAL_GetTick() - start;

    for (i = 1; i < NUM_CLASSES; i++) {
        if (scores[i] > scores[best]) {
            second = best;
            best = i;
        } else if (second < 0 || scores[i] > scores[second]) {
            second = i;
        }
    }

    uart_write("predicted='");
    {
        char letter[2];

        letter[0] = (char)('A' + best);
        letter[1] = '\0';
        uart_write(letter);
    }
    uart_write("' (index ");
    print_uint((uint32_t)best);
    uart_write(") confidence=");
    print_float4(scores[best] - scores[second]);
    uart_write("\n");
    uart_write("latency_ms=");
    print_uint(elapsed);
    uart_write("\n");
}

int main(void)
{
    HAL_Init();
    uart_init();
    init_weights();
    uart_write("f429-chars start\n");

    while (1) {
        report("A-like", trajectory_a);
        report("B-like", trajectory_b);
        HAL_Delay(1000);
    }
}
