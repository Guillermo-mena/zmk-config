/*
 * Pantalla OLED para Lily58 (ZMK v0.3), igual en las dos mitades:
 *  - Izquierda (central): capa activa + teclas escritas (de ambas mitades).
 *  - Derecha (periferica): "DER" + teclas de esa mitad (segun la capa base).
 *  - Sin teclas por 2.5 s: aparecen dos minions animados. Siempre encendida.
 * Se adapta solo si la OLED esta en vertical (32x128) u horizontal (128x32).
 */
#include <zephyr/kernel.h>
#include <string.h>
#include <lvgl.h>
#include <zmk/display.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
#include <zmk/events/keycode_state_changed.h>
#include <zmk/keymap.h>
#endif

#define INVERTIDO 0 /* pon 1 si los colores se ven al reves */
#if INVERTIDO
#define FG lv_color_black()
#define BG lv_color_white()
#else
#define FG lv_color_white()
#define BG lv_color_black()
#endif
#define IDLE_MS 2500

static char hist[9];
static volatile int64_t last_act;

static void push(char c) {
    size_t n = strlen(hist);
    if (n >= 8) { memmove(hist, hist + 1, 7); n = 7; }
    hist[n] = c; hist[n + 1] = 0;
    last_act = k_uptime_get();
}

#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
/* Codigos HID -> caracter. Espacio=_  Enter=>  Borrar=<  Tab=|  Esc=e */
static char hid_char(uint32_t k) {
    if (k >= 4 && k <= 29) return 'A' + (k - 4);
    if (k >= 30 && k <= 38) return '1' + (k - 30);
    if (k == 39) return '0';
    if (k >= 224) return 0; /* modificadores */
    switch (k) {
    case 40: return '>'; case 41: return 'e'; case 42: return '<';
    case 43: return '|'; case 44: return '_'; default: return '*';
    }
}
static int on_key(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);
    if (ev && ev->state && ev->usage_page == 0x07) {
        char c = hid_char(ev->keycode);
        if (c) push(c);
    }
    return ZMK_EV_EVENT_BUBBLE;
}
ZMK_LISTENER(l58_key, on_key);
ZMK_SUBSCRIPTION(l58_key, zmk_keycode_state_changed);
static const char *lnames[] = {"QWE", "LOW", "RSE", "ADJ"};
#else
/* Un caracter por posicion (58), capa base */
static const char base[] = "e12345" "67890`" "|QWERT" "YUIOP<" "cASDFG" "HJKL;'"
                           "sZXCVB[" "]NM,./s" "awL_" ">R*a";
static int on_pos(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);
    if (ev && ev->state && ev->position < 58) push(base[ev->position]);
    return ZMK_EV_EVENT_BUBBLE;
}
ZMK_LISTENER(l58_pos, on_pos);
ZMK_SUBSCRIPTION(l58_pos, zmk_position_state_changed);
#endif

typedef struct { lv_obj_t *box, *eye, *pupil; } minion_t;
static lv_obj_t *lay, *keys, *grp;
static minion_t m1, m2;
static bool portrait;

static lv_obj_t *rect(lv_obj_t *p, int x, int y, int w, int h, int r, lv_color_t c) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_radius(o, r, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    return o;
}

static minion_t mk_minion(lv_obj_t *p, int x) {
    minion_t m;
    m.box = rect(p, x, 2, 13, 22, 6, FG);            /* cuerpo */
    lv_obj_t *g = rect(m.box, 2, 5, 9, 9, 5, BG);    /* lente */
    m.eye = rect(g, 2, 2, 5, 5, 3, FG);              /* ojo */
    m.pupil = rect(m.eye, 1, 2, 2, 2, 1, BG);        /* pupila */
    rect(m.box, 4, 17, 5, 1, 0, BG);                 /* boca */
    return m;
}

static void estilo(lv_obj_t *l) {
    lv_obj_set_style_text_color(l, FG, 0);
    lv_obj_set_style_text_font(l, &lv_font_unscii_8, 0);
}

static void tick(lv_timer_t *t) {
    static uint32_t n;
    static char last_k[9] = "?";
    static int last_idle = -1;
    n++;
    bool idle = (k_uptime_get() - last_act) > IDLE_MS;
    if (idle) hist[0] = 0;
#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    static uint8_t last_l = 255;
    uint8_t l = zmk_keymap_highest_layer_active();
    if (l > 3) l = 3;
    if (l != last_l) { last_l = l; lv_label_set_text(lay, lnames[l]); }
#endif
    size_t len = strlen(hist), lim = portrait ? 4 : 8;
    const char *s = hist + (len > lim ? len - lim : 0);
    if (strcmp(s, last_k)) { strcpy(last_k, s); lv_label_set_text(keys, s); }
    if (idle != last_idle) {
        last_idle = idle;
        if (idle) { lv_obj_clear_flag(grp, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(keys, LV_OBJ_FLAG_HIDDEN); }
        else { lv_obj_add_flag(grp, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(keys, LV_OBJ_FLAG_HIDDEN); }
    }
    if (!idle) return;
    int b = (n / 4) & 1;
    lv_obj_set_y(m1.box, b ? 0 : 2);
    lv_obj_set_y(m2.box, b ? 2 : 0);
    bool blink = (n % 30) < 2;
    if (blink) { lv_obj_add_flag(m1.eye, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(m2.eye, LV_OBJ_FLAG_HIDDEN); }
    else { lv_obj_clear_flag(m1.eye, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(m2.eye, LV_OBJ_FLAG_HIDDEN); }
    int px = ((n / 12) & 1) ? 2 : 1;
    lv_obj_set_x(m1.pupil, px);
    lv_obj_set_x(m2.pupil, px);
}

lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    portrait = lv_disp_get_ver_res(NULL) > lv_disp_get_hor_res(NULL);

    lay = lv_label_create(scr); estilo(lay);
#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    lv_label_set_text(lay, "QWE");
#else
    lv_label_set_text(lay, "DER");
#endif
    keys = lv_label_create(scr); estilo(keys);
    lv_label_set_text(keys, "");
    grp = lv_obj_create(scr);
    lv_obj_remove_style_all(grp);
    lv_obj_set_size(grp, 30, 26);
    lv_obj_clear_flag(grp, LV_OBJ_FLAG_SCROLLABLE);
    m1 = mk_minion(grp, 0);
    m2 = mk_minion(grp, 16);

    if (portrait) {
        lv_obj_align(lay, LV_ALIGN_TOP_MID, 0, 2);
        lv_obj_align(keys, LV_ALIGN_TOP_MID, 0, 16);
        lv_obj_align(grp, LV_ALIGN_BOTTOM_MID, 0, -6);
    } else {
        lv_obj_align(lay, LV_ALIGN_TOP_LEFT, 2, 2);
        lv_obj_align(keys, LV_ALIGN_BOTTOM_LEFT, 2, -2);
        lv_obj_align(grp, LV_ALIGN_RIGHT_MID, -6, 0);
    }
    lv_timer_create(tick, 100, NULL);
    return scr;
}
