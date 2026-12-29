#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fo4_win32_extra.h"

int main(void) {
    /* Magic static init */
    int32_t once = 0;
    fo4_init_thread_header(&once);
    assert(once == -1);
    fo4_init_thread_footer(&once);
    assert(once > 0);
    int32_t once2 = 0;
    fo4_init_thread_header(&once2);
    fo4_init_thread_abort(&once2);
    assert(once2 == 0);

    /* Heap & pointer encode */
    void* p = fo4_heap_alloc(fo4_get_process_heap(), 0x08u, 64u);
    assert(p != NULL);
    assert(((const uint8_t*)p)[0] == 0u);
    void* enc = fo4_encode_pointer(p);
    assert(enc != p && fo4_decode_pointer(enc) == p);
    assert(fo4_heap_free(fo4_get_process_heap(), 0u, p) == 1);

    /* Sysinfo */
    fo4_win32_sysinfo si;
    fo4_get_system_info(&si);
    assert(si.page_size == 4096u && si.num_processors >= 1u);

    /* Wide -> UTF-8 */
    const uint16_t ws[] = {'F', 'o', '4', 0};
    char u8[16] = {0};
    int32_t n = fo4_wide_to_utf8(ws, -1, u8, sizeof(u8));
    assert(n == 4 && strcmp(u8, "Fo4") == 0);

    /* File attrs & copy */
    assert(fo4_create_directory("/tmp/fo4_ex_dir") == 1 || fo4_get_file_attributes("/tmp/fo4_ex_dir") == 0x10u);
    assert(fo4_get_file_attributes("/tmp/fo4_ex_dir") == 0x10u);
    assert(fo4_compare_filetime(10u, 20u) == -1);
    assert(fo4_compare_filetime(20u, 20u) == 0);
    assert(fo4_compare_filetime(30u, 20u) == 1);

    printf("ALL WIN32 EXTRA CHECKS PASS (epoch=%d, cpus=%u, u8=%s)\n", once, si.num_processors, u8);
    return 0;
}
