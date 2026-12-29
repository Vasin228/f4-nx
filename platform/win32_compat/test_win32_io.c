#include "fo4_win32_io.h"

#include <stdio.h>
#include <string.h>

typedef struct thread_arg {
    fo4_handle_t ev;
    int result;
} thread_arg;

static fo4_dword_t signal_worker(void* p) {
    thread_arg* a = (thread_arg*)p;
    fo4_sleep_ms(15);
    a->result = 1234;
    fo4_set_event(a->ev);
    return 0;
}

int main(void) {
    const char* path = "/tmp/fo4_nx_io_test.bin";
    const char payload[] = "FO4-NX-BUFFERED-IO-TEST-OK";

    fo4_handle_t wf = fo4_create_file(path, FO4_GENERIC_READ | FO4_GENERIC_WRITE, FO4_CREATE_ALWAYS);
    if (wf == FO4_INVALID_HANDLE) {
        fprintf(stderr, "FAIL: create write file\n");
        return 1;
    }
    fo4_dword_t written = 0, readn = 0;
    fo4_i64_t fsz = 0, pos = 0;
    if (!fo4_write_file(wf, payload, (fo4_dword_t)(sizeof(payload) - 1), &written) ||
        written != sizeof(payload) - 1) {
        fprintf(stderr, "FAIL: write\n");
        return 1;
    }
    if (!fo4_get_file_size_ex(wf, &fsz) || fsz != (fo4_i64_t)(sizeof(payload) - 1)) {
        fprintf(stderr, "FAIL: size=%lld\n", (long long)fsz);
        return 1;
    }
    char buf[64] = {0};
    if (!fo4_set_file_pointer_ex(wf, 0, &pos, FO4_FILE_BEGIN) || pos != 0 ||
        !fo4_read_file(wf, buf, written, &readn) || readn != written ||
        memcmp(buf, payload, written) != 0) {
        fprintf(stderr, "FAIL: seek/read\n");
        return 1;
    }
    fo4_close_handle(wf);

    /* Event timeout + auto-reset + thread wakeup */
    fo4_handle_t ev = fo4_create_event(0, 0);
    if (fo4_wait_for_single_object(ev, 5) != FO4_WAIT_TIMEOUT) {
        fprintf(stderr, "FAIL: expected WAIT_TIMEOUT\n");
        return 1;
    }
    thread_arg ta = { ev, 0 };
    fo4_dword_t tid = 0;
    fo4_handle_t th = fo4_create_thread(signal_worker, &ta, &tid);
    if (!th || fo4_wait_for_single_object(ev, 1000) != FO4_WAIT_OBJECT_0) {
        fprintf(stderr, "FAIL: event wait\n");
        return 1;
    }
    /* Auto-reset event must now be non-signaled again */
    if (fo4_wait_for_single_object(ev, 0) != FO4_WAIT_TIMEOUT) {
        fprintf(stderr, "FAIL: auto-reset did not clear\n");
        return 1;
    }
    if (fo4_wait_for_single_object(th, FO4_INFINITE) != FO4_WAIT_OBJECT_0 || ta.result != 1234) {
        fprintf(stderr, "FAIL: thread join\n");
        return 1;
    }
    fo4_close_handle(th);
    fo4_close_handle(ev);
    remove(path);

    printf("ALL WIN32 IO & SYNC CHECKS PASS (bytes=%u, tid=%u, result=%d)\n", written, tid, ta.result);
    return 0;
}
