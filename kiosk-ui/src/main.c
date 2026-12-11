#define SDL_MAIN_HANDLED

#include "lvgl.h"
#include "src/drivers/sdl/lv_sdl_keyboard.h"
#include "src/drivers/sdl/lv_sdl_mouse.h"
#include "src/drivers/sdl/lv_sdl_mousewheel.h"
#include "src/drivers/sdl/lv_sdl_window.h"
#include "ui.h"

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_bmp(const char *path, const uint8_t *rgb, int32_t w, int32_t h, uint32_t stride, int bpp)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        printf("gagal menulis %s\n", path);
        return;
    }
    uint32_t row = (uint32_t)w * 3u;
    uint32_t pad = (4u - (row & 3u)) & 3u;
    uint32_t stride_out = row + pad;
    uint32_t image = stride_out * (uint32_t)h;
    uint32_t file_size = 54u + image;
    uint8_t header[54] = {
        'B', 'M',
        0, 0, 0, 0,
        0, 0, 0, 0,
        54, 0, 0, 0,
        40, 0, 0, 0,
    };
    memcpy(header + 2, &file_size, 4);
    memcpy(header + 18, &w, 4);
    int32_t neg_h = -h;
    memcpy(header + 22, &neg_h, 4);
    header[26] = 1;
    header[28] = 24;
    fwrite(header, 1, 54, f);
    uint8_t *line = malloc(stride_out);
    if (!line) {
        fclose(f);
        return;
    }
    memset(line, 0, stride_out);
    for (int32_t y = 0; y < h; y++) {
        const uint8_t *src = rgb + (uint32_t)y * stride;
        for (int32_t x = 0; x < w; x++) {
            const uint8_t *px = src + (uint32_t)x * (uint32_t)bpp;
            if (bpp == 4) {
                line[x * 3] = px[0];
                line[x * 3 + 1] = px[1];
                line[x * 3 + 2] = px[2];
            } else {
                line[x * 3] = px[2];
                line[x * 3 + 1] = px[1];
                line[x * 3 + 2] = px[0];
            }
        }
        fwrite(line, 1, stride_out, f);
    }
    free(line);
    fclose(f);
    printf("simpan %s\n", path);
    fflush(stdout);
}

static void snap(const char *path)
{
    printf("gambar %s\n", path);
    fflush(stdout);
    lv_obj_t *screen = lv_screen_active();
    lv_obj_update_layout(screen);
    printf("ukuran %d x %d\n", (int)lv_obj_get_width(screen), (int)lv_obj_get_height(screen));
    fflush(stdout);
    lv_refr_now(NULL);
    lv_draw_buf_t *buf = lv_snapshot_take(screen, LV_COLOR_FORMAT_XRGB8888);
    if (!buf) {
        printf("snapshot gagal %s\n", path);
        return;
    }
    write_bmp(path, buf->data, buf->header.w, buf->header.h, buf->header.stride, 4);
    lv_draw_buf_destroy(buf);
}

static void dump_screens(void)
{
    ui_init();
    snap("preview/01-login.bmp");
    ui_show(SCR_IDLE);
    snap("preview/02-idle.bmp");
    ui_show(SCR_PICK);
    snap("preview/03-pilih.bmp");
    ui_show(SCR_QRIS);
    snap("preview/04-qris.bmp");
    kiosk.ask_cash = 1;
    ui_show(SCR_QRIS);
    snap("preview/05-tunai.bmp");
    kiosk.ask_cash = 0;
    kiosk.offline = 1;
    ui_show(SCR_OFFLINE);
    snap("preview/06-offline.bmp");
    kiosk.offline = 0;
    ui_show(SCR_RINSE_READY);
    snap("preview/07-bilas-siap.bmp");
    kiosk.rinse_left = 12;
    kiosk.rinse_session = 1;
    ui_show(SCR_RINSE_RUN);
    snap("preview/08-bilas.bmp");
    ui_show(SCR_PLACE);
    snap("preview/09-wadah.bmp");
    kiosk.target_tenths = 190;
    kiosk.filled_tenths = 124;
    kiosk.price = 9500;
    kiosk.paused = 1;
    ui_show(SCR_FILL);
    snap("preview/10-isi.bmp");
    kiosk.paused = 0;
    kiosk.filled_tenths = 190;
    ui_show(SCR_DONE);
    snap("preview/11-selesai.bmp");
    ui_show(SCR_STAFF);
    snap("preview/12-petugas.bmp");
    ui_show(SCR_DOWN);
    snap("preview/13-tidak-tersedia.bmp");
}

int main(int argc, char **argv)
{
    int dump = argc > 1 && strcmp(argv[1], "--dump") == 0;
    lv_init();
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "unaware");
    lv_display_t *disp = lv_sdl_window_create(800, 1280);
    lv_sdl_window_set_title(disp, "Insaf Kiosk");
    lv_sdl_window_set_zoom(disp, 0.5f);
    lv_indev_t *mouse = lv_sdl_mouse_create();
    lv_indev_set_long_press_time(mouse, 3000);
    lv_sdl_mousewheel_create();
    lv_sdl_keyboard_create();

    if (dump) {
        printf("ui\n");
        fflush(stdout);
        dump_screens();
        printf("selesai\n");
        fflush(stdout);
        return 0;
    }

    ui_init();
    while (1) {
        uint32_t wait = lv_timer_handler();
        if (wait > 16) {
            wait = 16;
        }
        lv_delay_ms(wait ? wait : 5);
    }
    return 0;
}
