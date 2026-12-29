#include "stm32f4xx_hal.h"
#include "arm_nnfunctions.h"
#include <string.h>

#define IMG_W 28
#define IMG_H 28
#define CONV_OUT_W 26
#define CONV_OUT_H 26
#define CONV_CHANNELS 4
#define POOL_W 13
#define POOL_H 13
#define DENSE_IN (POOL_W * POOL_H * CONV_CHANNELS)
#define DENSE_OUT 10

static UART_HandleTypeDef uart_handle;
static int8_t conv_input[IMG_W * IMG_H];
static int8_t conv_output[CONV_OUT_W * CONV_OUT_H * CONV_CHANNELS];
static int8_t pooled[DENSE_IN];
static int8_t conv_weights[CONV_CHANNELS * 3 * 3];
static int32_t conv_biases[CONV_CHANNELS];
static int8_t dense_weights[DENSE_OUT * DENSE_IN];
static int32_t dense_biases[DENSE_OUT];
static int16_t conv_scratch[32];

static uint32_t rng_state;

static uint32_t rng_next(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void init_weights(void)
{
    int i;

    rng_state = 0x12345678U;
    for (i = 0; i < CONV_CHANNELS * 3 * 3; i++) {
        conv_weights[i] = (int8_t)(rng_next() % 17U) - 8;
    }
    for (i = 0; i < CONV_CHANNELS; i++) {
        conv_biases[i] = (int32_t)(rng_next() % 33U) - 16;
    }
    for (i = 0; i < DENSE_OUT * DENSE_IN; i++) {
        dense_weights[i] = (int8_t)(rng_next() % 9U) - 4;
    }
    for (i = 0; i < DENSE_OUT; i++) {
        dense_biases[i] = (int32_t)(rng_next() % 65U) - 32;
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

static void print_int(int32_t value)
{
    if (value < 0) {
        uart_write("-");
        print_uint((uint32_t)(-(value + 1)) + 1U);
    } else {
        print_uint((uint32_t)value);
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

static void fill_rect(uint8_t *img, uint8_t y0, uint8_t y1, uint8_t x0, uint8_t x1)
{
    uint8_t y;
    uint8_t x;

    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            img[y * IMG_W + x] = 255U;
        }
    }
}

static void make_digit_five(uint8_t *img)
{
    memset(img, 0, IMG_W * IMG_H);
    fill_rect(img, 3, 5, 4, 23);
    fill_rect(img, 3, 13, 4, 6);
    fill_rect(img, 12, 14, 4, 23);
    fill_rect(img, 13, 23, 20, 22);
    fill_rect(img, 22, 24, 4, 23);
}

static void make_blank(uint8_t *img)
{
    memset(img, 0, IMG_W * IMG_H);
}

static void run_inference(const uint8_t *img, int32_t *scores)
{
    cmsis_nn_context ctx;
    cmsis_nn_conv_params conv_params;
    cmsis_nn_per_channel_quant_params quant_params;
    cmsis_nn_dims input_dims;
    cmsis_nn_dims filter_dims;
    cmsis_nn_dims bias_dims;
    cmsis_nn_dims output_dims;
    int32_t multipliers[CONV_CHANNELS];
    int32_t shifts[CONV_CHANNELS];
    int i;
    int oy;
    int ox;
    int ch;
    int o;

    for (i = 0; i < IMG_W * IMG_H; i++) {
        conv_input[i] = (int8_t)((int32_t)img[i] - 128);
    }

    input_dims.n = 1;
    input_dims.h = IMG_H;
    input_dims.w = IMG_W;
    input_dims.c = 1;
    filter_dims.n = CONV_CHANNELS;
    filter_dims.h = 3;
    filter_dims.w = 3;
    filter_dims.c = 1;
    bias_dims.n = CONV_CHANNELS;
    bias_dims.h = 1;
    bias_dims.w = 1;
    bias_dims.c = 1;
    output_dims.n = 1;
    output_dims.h = CONV_OUT_H;
    output_dims.w = CONV_OUT_W;
    output_dims.c = CONV_CHANNELS;

    conv_params.input_offset = 0;
    conv_params.output_offset = 0;
    conv_params.stride.w = 1;
    conv_params.stride.h = 1;
    conv_params.padding.w = 0;
    conv_params.padding.h = 0;
    conv_params.dilation.w = 1;
    conv_params.dilation.h = 1;
    conv_params.activation.min = 0;
    conv_params.activation.max = 127;

    for (i = 0; i < CONV_CHANNELS; i++) {
        multipliers[i] = (int32_t)0x40000000;
        shifts[i] = 0;
    }
    quant_params.multiplier = multipliers;
    quant_params.shift = shifts;

    ctx.buf = conv_scratch;
    ctx.size = arm_convolve_s8_get_buffer_size(&input_dims, &filter_dims);
    (void)arm_convolve_s8(&ctx, &conv_params, &quant_params, &input_dims, conv_input,
                          &filter_dims, conv_weights, &bias_dims, conv_biases,
                          &output_dims, conv_output);

    for (oy = 0; oy < POOL_H; oy++) {
        for (ox = 0; ox < POOL_W; ox++) {
            for (ch = 0; ch < CONV_CHANNELS; ch++) {
                int8_t best = conv_output[((2 * oy) * CONV_OUT_W + 2 * ox) * CONV_CHANNELS + ch];
                int dy;
                int dx;

                for (dy = 0; dy < 2; dy++) {
                    for (dx = 0; dx < 2; dx++) {
                        int8_t v = conv_output[((2 * oy + dy) * CONV_OUT_W + 2 * ox + dx) * CONV_CHANNELS + ch];
                        if (v > best) {
                            best = v;
                        }
                    }
                }
                pooled[(oy * POOL_W + ox) * CONV_CHANNELS + ch] = best;
            }
        }
    }

    for (o = 0; o < DENSE_OUT; o++) {
        int32_t acc = dense_biases[o];
        int k;

        for (k = 0; k < DENSE_IN; k++) {
            acc += (int32_t)pooled[k] * (int32_t)dense_weights[o * DENSE_IN + k];
        }
        scores[o] = acc;
    }
}

static void report(const char *name, const uint8_t *img)
{
    int32_t scores[DENSE_OUT];
    int best = 0;
    int second = -1;
    int i;
    uint32_t start;
    uint32_t elapsed;

    start = HAL_GetTick();
    run_inference(img, scores);
    elapsed = HAL_GetTick() - start;

    for (i = 1; i < DENSE_OUT; i++) {
        if (scores[i] > scores[best]) {
            second = best;
            best = i;
        } else if (second < 0 || scores[i] > scores[second]) {
            second = i;
        }
    }

    uart_write("pattern=");
    uart_write(name);
    uart_write(" predicted=");
    print_int(best);
    uart_write(" confidence=");
    print_int(scores[best] - scores[second]);
    uart_write(" latency_ms=");
    print_uint(elapsed);
    uart_write("\n");
}

int main(void)
{
    uint8_t img[IMG_W * IMG_H];

    HAL_Init();
    uart_init();
    init_weights();
    uart_write("f429-mnist start\n");

    while (1) {
        make_digit_five(img);
        report("5", img);
        make_blank(img);
        report("blank", img);
        HAL_Delay(1000);
    }
}
