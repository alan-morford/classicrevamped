// classic_scale_rows() against classic_scale(): the same pixels, for a whole
// frame and for the rows classic_rows_out() gives for a change. Runs on the
// build machine: make test.
#include "../src/classic_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t fb[PALM_W * PALM_H];

int main(void)
{
    static const int sides[] = { 320, 400, 640, 704, 768, 960, 1024 };
    int failed = 0;
    srand(7);
    for (int i = 0; i < PALM_W * PALM_H; i++)
        fb[i] = (uint16_t)(rand() & 0xffff);
    for (size_t k = 0; k < sizeof(sides) / sizeof(sides[0]); k++) {
        const int side = sides[k], pitch = side + 13;
        uint32_t *want = calloc((size_t)pitch * side, 4), *got = calloc((size_t)pitch * side, 4);
        classic_scale(fb, want, side, pitch);
        classic_scale_rows(fb, got, side, pitch, 0, side);
        for (int y = 0; y < side; y++)
            if (memcmp(want + (size_t)y * pitch, got + (size_t)y * pitch, (size_t)side * 4)) {
                printf("side %d: whole frame differs at row %d\n", side, y);
                failed = 1;
                break;
            }
        // change Palm rows r0..r1-1; redraw only the rows it reaches
        for (int t = 0; t < 50; t++) {
            const int r0 = rand() % PALM_H, r1 = r0 + 1 + rand() % (PALM_H - r0);
            for (int r = r0; r < r1; r++)
                for (int x = 0; x < PALM_W; x++)
                    fb[r * PALM_W + x] = (uint16_t)(rand() & 0xffff);
            int y0, y1;
            classic_rows_out(side, r0, r1, &y0, &y1);
            classic_scale(fb, want, side, pitch);
            classic_scale_rows(fb, got, side, pitch, y0, y1);
            for (int y = 0; y < side; y++)
                if (memcmp(want + (size_t)y * pitch, got + (size_t)y * pitch, (size_t)side * 4)) {
                    printf("side %d: rows %d-%d changed, out %d-%d redrawn, row %d differs\n",
                           side, r0, r1, y0, y1, y);
                    failed = 1;
                    break;
                }
        }
        free(want);
        free(got);
    }
    puts(failed ? "FAIL" : "ok");
    return failed;
}
