/*
 * Disabled optional PC-only middleware exports for fo4-nx (p029).
 *
 * Covers the 55 optional middleware symbols surfaced by the full 25,011-object
 * AArch64 COFF link dry-run: Bink2 video, GameWorks HBAO+ / Flex physics,
 * Steam API, and WinHTTP (Bethesda.net). All disabled cleanly by design on
 * Nintendo Switch (returning NULL / 0 / false so callers take fallback paths).
 */
#include <stddef.h>
#include <stdint.h>

/* Bink2 video player (8) */
void     BinkClose(void* bink) { (void)bink; }
int32_t  BinkCopyToBufferRect(void* bink, void* dst, int32_t pitch, uint32_t h, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t sw, uint32_t sh, uint32_t flags) { (void)bink; (void)dst; (void)pitch; (void)h; (void)x; (void)y; (void)sx; (void)sy; (void)sw; (void)sh; (void)flags; return 0; }
int32_t  BinkDoFrame(void* bink) { (void)bink; return 0; }
void     BinkNextFrame(void* bink) { (void)bink; }
int32_t  BinkPause(void* bink, int32_t pause) { (void)bink; (void)pause; return 0; }
void     BinkSetSoundTrack(uint32_t total, const uint32_t* ids) { (void)total; (void)ids; }
void     BinkSetVolume(void* bink, uint32_t track, int32_t vol) { (void)bink; (void)track; (void)vol; }
int32_t  BinkShouldSkip(void* bink) { (void)bink; return 0; }

/* NVIDIA GameWorks HBAO+ (1) */
int32_t  GFSDK_SSAO_CreateContext_D3D11(void* dev, void** out_ctx, const void* alloc) { (void)dev; (void)alloc; if (out_ctx) *out_ctx = NULL; return 1; }

/* Steam API (10) */
int32_t  SteamAPI_Init(void) { return 0; }
void     SteamAPI_RegisterCallResult(void* cb, uint64_t call) { (void)cb; (void)call; }
void     SteamAPI_RegisterCallback(void* cb, int32_t id) { (void)cb; (void)id; }
void     SteamAPI_RunCallbacks(void) {}
void     SteamAPI_UnregisterCallResult(void* cb, uint64_t call) { (void)cb; (void)call; }
void     SteamAPI_UnregisterCallback(void* cb) { (void)cb; }
void*    SteamApps(void) { return NULL; }
void*    SteamFriends(void) { return NULL; }
void*    SteamUser(void) { return NULL; }
void*    SteamUserStats(void) { return NULL; }

/* WinHTTP / Bethesda.net (7) */
int32_t  WinHttpCloseHandle(void* h) { (void)h; return 1; }
void*    WinHttpConnect(void* sess, const void* host, uint16_t port, uint32_t res) { (void)sess; (void)host; (void)port; (void)res; return NULL; }
void*    WinHttpOpen(const void* ua, uint32_t access, const void* proxy, const void* bypass, uint32_t flags) { (void)ua; (void)access; (void)proxy; (void)bypass; (void)flags; return NULL; }
int32_t  WinHttpQueryDataAvailable(void* req, uint32_t* out_avail) { (void)req; if (out_avail) *out_avail = 0u; return 0; }
int32_t  WinHttpReceiveResponse(void* req, void* res) { (void)req; (void)res; return 0; }
int32_t  WinHttpSetOption(void* h, uint32_t opt, void* buf, uint32_t len) { (void)h; (void)opt; (void)buf; (void)len; return 0; }
int32_t  WinHttpWriteData(void* req, const void* buf, uint32_t len, uint32_t* out_written) { (void)req; (void)buf; (void)len; if (out_written) *out_written = 0u; return 0; }

/* NVIDIA Flex debris physics (29) */
void*    flexAlloc(size_t sz) { (void)sz; return NULL; }
void*    flexCreateSolver(int32_t max_p, int32_t max_d, uint8_t dim) { (void)max_p; (void)max_d; (void)dim; return NULL; }
void*    flexCreateTriangleMesh(void) { return NULL; }
void     flexDestroySolver(void* s) { (void)s; }
void     flexDestroyTriangleMesh(void* m) { (void)m; }
void*    flexExtCreateContainer(void* s, int32_t max_p) { (void)s; (void)max_p; return NULL; }
void*    flexExtCreateRigidFromMesh(const float* v, int32_t nv, const int32_t* idx, int32_t nt, float rad, float mass) { (void)v; (void)nv; (void)idx; (void)nt; (void)rad; (void)mass; return NULL; }
void     flexExtDestroyAsset(void* a) { (void)a; }
void     flexExtDestroyContainer(void* c) { (void)c; }
void     flexExtGetParticleData(void* c, float** p, float** v, int32_t** ph, float** n) { (void)c; if (p) *p = NULL; if (v) *v = NULL; if (ph) *ph = NULL; if (n) *n = NULL; }
void     flexExtSetForceFields(void* c, const void* ff, int32_t n) { (void)c; (void)ff; (void)n; }
void     flexFree(void* p) { (void)p; }
void     flexGetBounds(void* s, float* lo, float* hi) { (void)s; if (lo) { lo[0]=lo[1]=lo[2]=0.0f; } if (hi) { hi[0]=hi[1]=hi[2]=0.0f; } }
void     flexGetParticles(void* s, float* p, int32_t n) { (void)s; (void)p; (void)n; }
void     flexGetRigidTransforms(void* s, float* q, float* t) { (void)s; (void)q; (void)t; }
void     flexGetVelocities(void* s, float* v, int32_t n) { (void)s; (void)v; (void)n; }
int32_t  flexInit(int32_t ver, void* err_cb, int32_t dev_idx) { (void)ver; (void)err_cb; (void)dev_idx; return 1; }
void     flexSetActive(void* s, const int32_t* idx, int32_t n) { (void)s; (void)idx; (void)n; }
void     flexSetFence(void) {}
void     flexSetParams(void* s, const void* p) { (void)s; (void)p; }
void     flexSetParticles(void* s, const float* p, int32_t n) { (void)s; (void)p; (void)n; }
void     flexSetPhases(void* s, const int32_t* ph, int32_t n) { (void)s; (void)ph; (void)n; }
void     flexSetRigids(void* s, const int32_t* off, const int32_t* idx, const float* rest, const float* stiff, float* t, int32_t nr) { (void)s; (void)off; (void)idx; (void)rest; (void)stiff; (void)t; (void)nr; }
void     flexSetShapes(void* s, const void* geom, int32_t n, const void* pos, const void* rot, const void* ppos, const void* prot, const int32_t* flags) { (void)s; (void)geom; (void)n; (void)pos; (void)rot; (void)ppos; (void)prot; (void)flags; }
void     flexSetVelocities(void* s, const float* v, int32_t n) { (void)s; (void)v; (void)n; }
void     flexShutdown(void) {}
void     flexUpdateSolver(void* s, float dt, int32_t substeps, void* timers) { (void)s; (void)dt; (void)substeps; (void)timers; }
void     flexUpdateTriangleMesh(void* m, const float* v, const int32_t* idx, int32_t nv, int32_t nt, const float* lo, const float* hi) { (void)m; (void)v; (void)idx; (void)nv; (void)nt; (void)lo; (void)hi; }
void     flexWaitFence(void) {}

/* WinSock2 (p030): no network stack in the port; WSAStartup succeeds with v2.2 so callers
   take the offline/disabled path instead of failing at startup. */
typedef struct fo4_wsadata {
    uint16_t wVersion;
    uint16_t wHighVersion;
    char szDescription[257];
    char szSystemStatus[129];
    uint16_t iMaxSockets;
    uint16_t iMaxUdpDg;
    uint32_t _pad;
    char* lpVendorInfo;
} fo4_wsadata;

int32_t WSAStartup(uint16_t version, void* data) {
    if (data) {
        fo4_wsadata* w = (fo4_wsadata*)data;
        for (size_t i = 0; i < sizeof(*w); ++i) ((uint8_t*)w)[i] = 0;
        w->wVersion = (version >= 0x0202u) ? 0x0202u : version;
        w->wHighVersion = 0x0202u;
        const char* desc = "fo4-nx WinSock2 (networking disabled)";
        size_t n = 0;
        while (desc[n] && n < 255u) { w->szDescription[n] = desc[n]; ++n; }
    }
    return 0;
}
int32_t WSACleanup(void) { return 0; }

/* X3DAudio (p030): XAudio2 3D audio helper; audio backend not implemented yet, so the
   handle is a zeroed 20-byte token and DSP output is zeroed (silent). */
int32_t X3DAudioInitialize(uint32_t speaker_channel_mask, float speed_of_sound, uint8_t* instance) {
    (void)speaker_channel_mask; (void)speed_of_sound;
    if (instance) { for (size_t i = 0; i < 20u; ++i) instance[i] = 0; }
    return 0; /* S_OK */
}
void X3DAudioCalculate(const void* instance, const void* listener, const void* emitter, uint32_t flags, void* dsp_settings) {
    (void)instance; (void)listener; (void)emitter; (void)flags;
    if (dsp_settings) { for (size_t i = 0; i < 64u; ++i) ((uint8_t*)dsp_settings)[i] = 0; }
}

/* HID API (p030): gamepad input is delivered through XINPUT1_3 (fo4_input_time.c). */
int32_t HidD_GetPreparsedData(void* device, void** out_data) { (void)device; if (out_data) *out_data = NULL; return 0; }
int32_t HidD_FreePreparsedData(void* data) { (void)data; return 1; }
int32_t HidD_GetFeature(void* device, void* buf, uint32_t len) { (void)device; (void)buf; (void)len; return 0; }
int32_t HidP_GetCaps(void* preparsed, void* caps) { (void)preparsed; (void)caps; return 0x110000; /* HIDP_STATUS_INVALID_PREPARSED_DATA */ }

/* NVIDIA NVTX profiling markers (p030): disabled. */
int32_t nvtxRangePushA(const char* name) { (void)name; return 0; }
int32_t nvtxRangePop(void) { return 0; }
