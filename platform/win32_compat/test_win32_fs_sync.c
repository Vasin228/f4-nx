#include "fo4_win32_abi.h"
#include "fo4_win32_core.h"
#include "fo4_win32_extra.h"
#include "fo4_win32_fs_sync.h"
#include "fo4_win32_io.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++fails; } } while (0)

static fo4_dword_t worker_exit_code(void* p) {
    (void)p;
    fo4_sleep_ms(20);
    return 42u;
}

static fo4_dword_t worker_exit_thread(void* p) {
    (void)p;
    fo4_sleep_ms(20);
    fo4_exit_thread(77u);
    return 1u; /* not reached */
}

static void to_utf16(const char* s, uint16_t* out, size_t cap) {
    size_t i = 0;
    for (; s[i] && i + 1 < cap; ++i) out[i] = (uint16_t)(unsigned char)s[i];
    out[i] = 0;
}

static void make_file(const char* path, const char* content) {
    FILE* f = fopen(path, "wb");
    if (f) { fputs(content, f); fclose(f); }
}

int main(void) {
    const char* dir = "/tmp/fo4_p030_dir";
    (void)mkdir(dir, 0755);
    make_file("/tmp/fo4_p030_dir/alpha.txt", "hello");
    make_file("/tmp/fo4_p030_dir/beta.bin", "BETA");
    (void)mkdir("/tmp/fo4_p030_dir/sub", 0755);

    /* FindFirstFileA / FindNextFileA / FindClose */
    fo4_win32_find_data_a fda;
    void* fh = fo4_find_first_file_a("/tmp/fo4_p030_dir/*.txt", &fda);
    CHECK(fh != FO4_INVALID_HANDLE_VALUE);
    CHECK(strcmp(fda.cFileName, "alpha.txt") == 0);
    CHECK(fda.nFileSizeLow == 5u && fda.nFileSizeHigh == 0u);
    CHECK((fda.dwFileAttributes & FO4_FILE_ATTRIBUTE_DIRECTORY) == 0u);
    CHECK(fo4_find_next_file_a(fh, &fda) == 0);
    CHECK(fo4_get_last_error() == FO4_ERR_NO_MORE_FILES);
    CHECK(fo4_find_close(fh) == 1);

    /* case-insensitive wildcard + directory attribute */
    fh = fo4_find_first_file_a("/tmp/fo4_p030_dir/BETA.*", &fda);
    CHECK(fh != FO4_INVALID_HANDLE_VALUE && strcmp(fda.cFileName, "beta.bin") == 0);
    if (fh != FO4_INVALID_HANDLE_VALUE) fo4_find_close(fh);
    int count = 0, saw_dir = 0;
    fh = fo4_find_first_file_a("/tmp/fo4_p030_dir/*", &fda);
    CHECK(fh != FO4_INVALID_HANDLE_VALUE);
    while (fh != FO4_INVALID_HANDLE_VALUE) {
        ++count;
        if (strcmp(fda.cFileName, "sub") == 0 && (fda.dwFileAttributes & FO4_FILE_ATTRIBUTE_DIRECTORY)) saw_dir = 1;
        if (!fo4_find_next_file_a(fh, &fda)) break;
    }
    CHECK(count == 3 && saw_dir == 1);
    if (fh != FO4_INVALID_HANDLE_VALUE) fo4_find_close(fh);

    /* W variants */
    uint16_t wdir[128]; to_utf16("/tmp/fo4_p030_dir", wdir, 128);
    uint16_t wpat[128]; to_utf16("/tmp/fo4_p030_dir/*.txt", wpat, 128);
    uint16_t wfile[128]; to_utf16("/tmp/fo4_p030_dir/alpha.txt", wfile, 128);
    fo4_win32_find_data_w fdw;
    void* fhw = fo4_find_first_file_w(wpat, &fdw);
    CHECK(fhw != FO4_INVALID_HANDLE_VALUE);
    CHECK(fdw.cFileName[0] == 'a' && fdw.cFileName[5] == '.' && fdw.cFileName[8] == 't' && fdw.cFileName[9] == 0);
    CHECK(fo4_find_next_file_w(fhw, &fdw) == 0);
    CHECK(fo4_find_close(fhw) == 1);
    CHECK(fo4_get_file_attributes_w(wfile) == FO4_FILE_ATTRIBUTE_NORMAL);
    CHECK(fo4_get_file_attributes_w(wdir) == FO4_FILE_ATTRIBUTE_DIRECTORY);
    uint16_t wmissing[64]; to_utf16("/tmp/fo4_p030_dir/nope", wmissing, 64);
    CHECK(fo4_get_file_attributes_w(wmissing) == FO4_INVALID_FILE_ATTRIBUTES);

    /* CreateFileW + handle information */
    void* hw = fo4_create_file_w(wfile, FO4_GENERIC_READ, FO4_OPEN_EXISTING);
    CHECK(hw != FO4_INVALID_HANDLE_VALUE && hw != NULL);
    char rbuf[16] = {0};
    fo4_dword_t got = 0;
    CHECK(fo4_read_file(hw, rbuf, 5, &got) == 1 && got == 5 && memcmp(rbuf, "hello", 5) == 0);
    fo4_by_handle_file_information bhfi;
    CHECK(fo4_get_file_information_by_handle(hw, &bhfi) == 1);
    CHECK(bhfi.nFileSizeLow == 5u && bhfi.nFileSizeHigh == 0u && bhfi.nNumberOfLinks >= 1u);
    fo4_file_standard_info fsi;
    uint32_t ret_len = 0;
    CHECK(fo4_get_file_information_by_handle_ex(hw, FO4_FILE_STANDARD_INFO_CLASS, &fsi, sizeof(fsi), &ret_len) == 1);
    CHECK(fsi.EndOfFile == 5 && fsi.Directory == 0u && ret_len == sizeof(fsi));
    CHECK(fo4_get_file_information_by_handle_ex(hw, 99u, &fsi, sizeof(fsi), &ret_len) == 0);
    fo4_file_basic_info fbi;
    CHECK(fo4_get_file_information_by_handle_ex(hw, FO4_FILE_BASIC_INFO_CLASS, &fbi, sizeof(fbi), &ret_len) == 1);
    CHECK(fbi.LastWriteTime > 0);
    CHECK(fo4_get_file_information_by_handle_ex(hw, FO4_FILE_STANDARD_INFO_CLASS, &fsi, 4u, &ret_len) == 0);
    CHECK(fo4_get_last_error() == FO4_ERR_INSUFFICIENT_BUFFER);
    fo4_close_handle(hw);
    CHECK(fo4_set_file_attributes_a("/tmp/fo4_p030_dir/alpha.txt", FO4_FILE_ATTRIBUTE_NORMAL) == 1);

    /* Current directory / module path / drives / user */
    char cwd_a[512] = {0};
    uint32_t cwd_len = fo4_get_current_directory(sizeof(cwd_a), cwd_a);
    CHECK(cwd_len > 0u && strlen(cwd_a) == cwd_len);
    uint16_t cwd_w[512];
    uint32_t cwd_w_len = fo4_get_current_directory_w(512u, cwd_w);
    CHECK(cwd_w_len == cwd_len && cwd_w[0] == (uint16_t)(unsigned char)cwd_a[0]);
    fo4_set_module_file_name_a("sdmc:/Fallout 4 GOTY/Fallout4.exe");
    char mod[128] = {0};
    uint32_t mod_len = fo4_get_module_file_name_a(NULL, mod, sizeof(mod));
    CHECK(mod_len == strlen("sdmc:/Fallout 4 GOTY/Fallout4.exe") && strcmp(mod, "sdmc:/Fallout 4 GOTY/Fallout4.exe") == 0);
    uint16_t modw[128];
    uint32_t modw_len = fo4_get_module_file_name_w(NULL, modw, 128u);
    CHECK(modw_len == mod_len && modw[0] == 's' && modw[1] == 'd');
    CHECK(fo4_get_drive_type_a("sdmc:\\") == FO4_DRIVE_REMOVABLE);
    CHECK(fo4_get_drive_type_a("nand:\\") == FO4_DRIVE_FIXED);
    CHECK(fo4_get_drive_type_a("Z:\\") == FO4_DRIVE_UNKNOWN);
    char drives[64];
    uint32_t dr = fo4_get_logical_drive_strings_a(sizeof(drives), drives);
    CHECK(dr == 14u && strcmp(drives, "sdmc:\\") == 0);
    CHECK(strcmp(drives + strlen(drives) + 1, "nand:\\") == 0);
    CHECK(fo4_get_logical_drive_strings_a(4u, drives) == 15u);
    char user[64];
    uint32_t usize = 2u;
    CHECK(fo4_get_user_name_a(user, &usize) == 0 && usize > 2u);
    usize = sizeof(user);
    CHECK(fo4_get_user_name_a(user, &usize) == 1 && user[0] != 0 && usize == strlen(user) + 1u);

    /* FILETIME / SYSTEMTIME */
    fo4_systemtime st = { 2024u, 3u, 0u, 15u, 12u, 34u, 56u, 789u };
    fo4_filetime ft;
    CHECK(fo4_system_time_to_file_time(&st, &ft) == 1);
    fo4_systemtime back;
    CHECK(fo4_file_time_to_system_time(&ft, &back) == 1);
    CHECK(back.wYear == 2024u && back.wMonth == 3u && back.wDay == 15u && back.wHour == 12u && back.wMinute == 34u && back.wSecond == 56u && back.wMilliseconds == 789u);
    CHECK(back.wDayOfWeek == 5u); /* 2024-03-15 was a Friday */
    fo4_systemtime bad = { 2024u, 13u, 0u, 1u, 0u, 0u, 0u, 0u };
    CHECK(fo4_system_time_to_file_time(&bad, &ft) == 0);
    fo4_systemtime now_local, now_utc;
    fo4_get_local_time(&now_local);
    fo4_get_system_time(&now_utc);
    CHECK(now_local.wYear >= 2024u && now_utc.wYear >= 2024u);
    CHECK(now_utc.wMonth >= 1u && now_utc.wMonth <= 12u);
    fo4_time_zone_information tz;
    int tzid = fo4_get_time_zone_information(&tz);
    CHECK(tzid >= 0 && tzid <= 2);
    CHECK(tz.StandardName[0] != 0u);
    fo4_systemtime local2;
    CHECK(fo4_system_time_to_tz_specific_local_time(&tz, &now_utc, &local2) == 1);
    fo4_filetime lft, uft;
    CHECK(fo4_file_time_to_local_file_time(&ft, &lft) == 1);
    CHECK(fo4_local_file_time_to_file_time(&lft, &uft) == 1);
    CHECK(uft.dwLowDateTime == ft.dwLowDateTime && uft.dwHighDateTime == ft.dwHighDateTime);

    /* Mutexes */
    fo4_handle_t m1 = fo4_create_mutex("fo4_p030_named_mtx", 1);
    CHECK(m1 != NULL);
    fo4_handle_t m2 = fo4_create_mutex("fo4_p030_named_mtx", 0);
    CHECK(m2 == m1 && fo4_get_last_error() == FO4_ERR_ALREADY_EXISTS);
    CHECK(fo4_release_mutex(m1) == 1);
    CHECK(fo4_wait_for_single_object(m2, 0u) == FO4_WAIT_OBJECT_0);
    CHECK(fo4_wait_for_single_object(m2, 0u) == FO4_WAIT_OBJECT_0); /* recursive */
    CHECK(fo4_release_mutex(m2) == 1);
    CHECK(fo4_release_mutex(m2) == 1);
    CHECK(fo4_close_handle(m1) == 1);
    CHECK(fo4_close_handle(m2) == 1);
    fo4_handle_t m3 = fo4_create_mutex(NULL, 0);
    CHECK(m3 != NULL && fo4_wait_for_single_object(m3, 0u) == FO4_WAIT_OBJECT_0);
    CHECK(fo4_release_mutex(m3) == 1);
    fo4_close_handle(m3);

    /* Semaphores */
    fo4_handle_t sem = fo4_create_semaphore(1, 2, NULL);
    CHECK(sem != NULL);
    CHECK(fo4_wait_for_single_object(sem, 0u) == FO4_WAIT_OBJECT_0);
    CHECK(fo4_wait_for_single_object(sem, 0u) == FO4_WAIT_TIMEOUT);
    int32_t prev = -1;
    CHECK(fo4_release_semaphore(sem, 2, &prev) == 1 && prev == 0);
    CHECK(fo4_wait_for_single_object(sem, 0u) == FO4_WAIT_OBJECT_0);
    CHECK(fo4_wait_for_single_object(sem, 0u) == FO4_WAIT_OBJECT_0);
    CHECK(fo4_release_semaphore(sem, 5, &prev) == 0 && fo4_get_last_error() == FO4_ERR_TOO_MANY_POSTS);
    fo4_handle_t sem2 = fo4_create_semaphore(0, 1, "fo4_p030_named_sem");
    fo4_handle_t sem3 = fo4_create_semaphore(0, 1, "fo4_p030_named_sem");
    CHECK(sem2 != NULL && sem3 == sem2);
    fo4_close_handle(sem2);
    fo4_close_handle(sem3);
    fo4_close_handle(sem);

    /* Threads: exit code, priority, resume, ExitThread, WaitForSingleObjectEx */
    fo4_dword_t tid = 0;
    fo4_handle_t th = fo4_create_thread(worker_exit_code, NULL, &tid);
    CHECK(th != NULL && tid != 0u);
    CHECK(fo4_set_thread_priority(th, 1) == 1);
    CHECK(fo4_resume_thread(th) == 0u);
    CHECK(fo4_wait_for_single_object_ex(th, 2000u, 1) == FO4_WAIT_OBJECT_0);
    fo4_dword_t code = 0;
    CHECK(fo4_get_exit_code_thread(th, &code) == 1 && code == 42u);
    fo4_close_handle(th);
    fo4_handle_t th2 = fo4_create_thread(worker_exit_thread, NULL, &tid);
    CHECK(th2 != NULL);
    CHECK(fo4_wait_for_single_object(th2, 2000u) == FO4_WAIT_OBJECT_0);
    code = 0;
    CHECK(fo4_get_exit_code_thread(th2, &code) == 1 && code == 77u);
    fo4_close_handle(th2);

    /* Misc Win32 */
    char msg[64] = {0};
    CHECK(fo4_format_message_a(0x1000u, NULL, 2u, 0u, msg, sizeof(msg), NULL) > 0u && strstr(msg, "cannot find the file") != NULL);
    const uint16_t wstr[] = { 'A', 'B', 'C', 0 };
    CHECK(fo4_lstrlen_w(wstr) == 3);
    CHECK(fo4_load_library_a("kernel32.dll") == NULL && fo4_get_last_error() == FO4_ERR_MOD_NOT_FOUND);
    CHECK(fo4_get_proc_address(NULL, "X") == NULL && fo4_get_last_error() == FO4_ERR_PROC_NOT_FOUND);
    CHECK(fo4_get_device_caps(fo4_get_dc(NULL), 8) == 1280);
    CHECK(fo4_get_device_caps(fo4_get_dc(NULL), 10) == 720);
    CHECK(fo4_get_async_key_state(9) == 0);
    void* com = (void*)1;
    CHECK(fo4_co_create_instance(NULL, NULL, 1u, NULL, &com) == (int32_t)0x80040154u && com == NULL);

    (void)unlink("/tmp/fo4_p030_dir/alpha.txt");
    (void)unlink("/tmp/fo4_p030_dir/beta.bin");
    (void)rmdir("/tmp/fo4_p030_dir/sub");
    (void)rmdir(dir);
    if (fails != 0) {
        fprintf(stderr, "WIN32 FS/SYNC TESTS FAILED: %d\n", fails);
        return 1;
    }
    printf("ALL WIN32 FS/SYNC/TIME CHECKS PASS (drives=%u, module=%s, user=%s)\n", dr, mod, user);
    return 0;
}