#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "mtcnn_core";

#define WINDOW_SIZE 12
#define BRIGHT_PIXEL 128
#define BRIGHT_VALUE 240
#define FRAME_SEED 0x4D5443u

#if CONFIG_MTCNN_FRAME_WIDTH < WINDOW_SIZE || CONFIG_MTCNN_FRAME_HEIGHT < WINDOW_SIZE
#define MAX_CANDIDATES 1
#else
#define MAX_CANDIDATES (((CONFIG_MTCNN_FRAME_WIDTH - WINDOW_SIZE) / CONFIG_MTCNN_STRIDE + 1) * \
                        ((CONFIG_MTCNN_FRAME_HEIGHT - WINDOW_SIZE) / CONFIG_MTCNN_STRIDE + 1))
#endif

typedef struct {
    uint8_t *data;
    int width;
    int height;
} frame_t;

typedef struct {
    int x, y, w, h;
    float score;
    float dx, dy, dw, dh;
} candidate_t;

typedef struct {
    int x, y, w, h;
    float score;
} detection_t;

typedef struct {
    int x, y, size;
} square_t;

static const square_t k_squares[] = {
    {32, 32, 12},
    {160, 80, 12},
    {240, 140, 12},
};

static void generate_frame(frame_t *frame)
{
    uint32_t state = FRAME_SEED;
    int count = frame->width * frame->height;

    for (int i = 0; i < count; i++) {
        state = state * 1664525u + 1013904223u;
        frame->data[i] = (uint8_t)((state >> 24) & 0x3F);
    }

    for (size_t s = 0; s < sizeof(k_squares) / sizeof(k_squares[0]); s++) {
        int x0 = k_squares[s].x;
        int y0 = k_squares[s].y;
        int size = k_squares[s].size;
        if (x0 + size > frame->width || y0 + size > frame->height) {
            continue;
        }
        for (int y = y0; y < y0 + size; y++) {
            for (int x = x0; x < x0 + size; x++) {
                frame->data[y * frame->width + x] = BRIGHT_VALUE;
            }
        }
    }
}

static detection_t regress_candidate(const frame_t *frame, const candidate_t *candidate)
{
    float shrink = 1.0f - 0.25f * candidate->score;
    detection_t detection;
    detection.x = candidate->x;
    detection.y = candidate->y;
    detection.w = (int)(candidate->w * shrink + 0.5f);
    detection.h = (int)(candidate->h * shrink + 0.5f);
    if (detection.x < 0) {
        detection.x = 0;
    }
    if (detection.y < 0) {
        detection.y = 0;
    }
    if (detection.x + detection.w > frame->width) {
        detection.w = frame->width - detection.x;
    }
    if (detection.y + detection.h > frame->height) {
        detection.h = frame->height - detection.y;
    }
    if (detection.w < 1) {
        detection.w = 1;
    }
    if (detection.h < 1) {
        detection.h = 1;
    }
    detection.score = candidate->score;
    return detection;
}

static int scan_frame(const frame_t *frame, detection_t *detections)
{
    int count = 0;
    for (int y = 0; y + WINDOW_SIZE <= frame->height; y += CONFIG_MTCNN_STRIDE) {
        for (int x = 0; x + WINDOW_SIZE <= frame->width; x += CONFIG_MTCNN_STRIDE) {
            int bright = 0;
            for (int wy = 0; wy < WINDOW_SIZE; wy++) {
                for (int wx = 0; wx < WINDOW_SIZE; wx++) {
                    if (frame->data[(y + wy) * frame->width + (x + wx)] >= BRIGHT_PIXEL) {
                        bright++;
                    }
                }
            }
            float score = (float)bright / (float)(WINDOW_SIZE * WINDOW_SIZE);
            if (score * 1000.0f >= (float)CONFIG_MTCNN_SCORE_THRESHOLD_PERMILLE) {
                candidate_t candidate = {
                    .x = x,
                    .y = y,
                    .w = WINDOW_SIZE,
                    .h = WINDOW_SIZE,
                    .score = score,
                    .dx = 0.0f,
                    .dy = 0.0f,
                    .dw = 0.0f,
                    .dh = 0.0f,
                };
                detections[count++] = regress_candidate(frame, &candidate);
            }
        }
    }
    return count;
}

static int compare_detections(const void *a, const void *b)
{
    float score_a = ((const detection_t *)a)->score;
    float score_b = ((const detection_t *)b)->score;
    if (score_a < score_b) {
        return 1;
    }
    if (score_a > score_b) {
        return -1;
    }
    return 0;
}

static float box_iou(const detection_t *a, const detection_t *b)
{
    int x1 = a->x > b->x ? a->x : b->x;
    int y1 = a->y > b->y ? a->y : b->y;
    int x2 = a->x + a->w < b->x + b->w ? a->x + a->w : b->x + b->w;
    int y2 = a->y + a->h < b->y + b->h ? a->y + a->h : b->y + b->h;
    int inter_w = x2 - x1;
    int inter_h = y2 - y1;
    if (inter_w <= 0 || inter_h <= 0) {
        return 0.0f;
    }
    float inter = (float)(inter_w * inter_h);
    float union_area = (float)(a->w * a->h) + (float)(b->w * b->h) - inter;
    return inter / union_area;
}

static int apply_nms(detection_t *detections, int count, detection_t *kept)
{
    qsort(detections, (size_t)count, sizeof(detection_t), compare_detections);
    int kept_count = 0;
    for (int i = 0; i < count && kept_count < CONFIG_MTCNN_MAX_DETECTIONS; i++) {
        bool suppressed = false;
        for (int j = 0; j < kept_count; j++) {
            if (box_iou(&detections[i], &kept[j]) * 1000.0f > (float)CONFIG_MTCNN_NMS_IOU_PERMILLE) {
                suppressed = true;
                break;
            }
        }
        if (!suppressed) {
            kept[kept_count++] = detections[i];
        }
    }
    return kept_count;
}

void app_main(void)
{
    static uint8_t frame_storage[CONFIG_MTCNN_FRAME_WIDTH * CONFIG_MTCNN_FRAME_HEIGHT];
    static detection_t detections[MAX_CANDIDATES];
    static detection_t kept[CONFIG_MTCNN_MAX_DETECTIONS];
    frame_t frame = {
        .data = frame_storage,
        .width = CONFIG_MTCNN_FRAME_WIDTH,
        .height = CONFIG_MTCNN_FRAME_HEIGHT,
    };

    while (1) {
        generate_frame(&frame);
        int candidate_count = scan_frame(&frame, detections);
        int kept_count = apply_nms(detections, candidate_count, kept);

        ESP_LOGI(TAG, "stage=pnet frame=%dx%d candidates=%d detections=%d",
                 frame.width, frame.height, candidate_count, kept_count);
        for (int i = 0; i < kept_count; i++) {
            ESP_LOGI(TAG, "stage=pnet box=%d x=%d y=%d w=%d h=%d score=%.3f",
                     i, kept[i].x, kept[i].y, kept[i].w, kept[i].h, kept[i].score);
        }
        ESP_LOGI(TAG, "stage=pnet summary candidates=%d detections=%d",
                 candidate_count, kept_count);

        vTaskDelay(pdMS_TO_TICKS(CONFIG_MTCNN_INTERVAL_MS));
    }
}
