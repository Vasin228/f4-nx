#include "fo4_menu_ui.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    fo4_menu_state st;
    fo4_menu_init(&st);
    assert(st.selected == 0 && st.page == 0 && st.want_exit == 0);

    /* Move down, wrap around, open modal, close modal */
    fo4_menu_update(&st, 0x0002u, 0); /* DPAD_DOWN */
    assert(st.selected == 1);
    fo4_menu_update(&st, 0x0000u, 0);
    fo4_menu_update(&st, 0x1000u, 0); /* A -> modal */
    assert(st.page == 1);
    fo4_menu_update(&st, 0x0000u, 0);
    fo4_menu_update(&st, 0x2000u, 0); /* B -> main */
    assert(st.page == 0);

    fo4_menu_data d;
    memset(&d, 0, sizeof(d));
    d.pe_ok = 1;
    d.dat_ok = 9701; d.dat_total = 9711;
    d.boot_dat_ok = 3478; d.boot_dat_total = 3566;
    d.iat_bound = 169; d.iat_total = 169;
    d.shader_count = 3893;
    d.esm_mb = 315; d.iface_files = 904;
    d.swf_fws_len = 127844; d.swf_tags = 189; d.swf_abc_bytes = 105743;
    d.swf_syms = 37; d.swf_sprites = 82; d.swf_shapes = 27; d.swf_texts = 34;
    d.font_hits = 4; d.font_fnt = 2;
    snprintf(d.sym0_name, sizeof(d.sym0_name), "MainMenu");
    snprintf(d.import_url, sizeof(d.import_url), "fonts_en.swf");
    snprintf(d.sym_preview[0], sizeof(d.sym_preview[0]), "149: MainMenu");
    d.sym_preview_count = 1;

    uint32_t* fb = (uint32_t*)calloc((size_t)FO4_MENU_W * FO4_MENU_H, sizeof(uint32_t));
    assert(fb != NULL);
    fo4_menu_render(fb, FO4_MENU_W, FO4_MENU_H, &st, &d);
    /* Verify framebuffer is non-zero and alpha is opaque */
    assert((fb[0] >> 24) == 0xFFu);
    assert(fb[(size_t)FO4_MENU_W * 100u + 100u] != fb[0]);

    free(fb);
    printf("MENU_UI_TEST_OK\n");
    return 0;
}
