/*
 * Minimal Scaleform/GFx runtime shims for fo4-nx (p110).
 *
 * The GFx middleware is built from recovered bodies; a few inline/template
 * helpers and one virtual (BSResourceStreamParser::GetStream) have no body in
 * the decompile. These C functions stand in for them and are mapped onto the
 * mangled MSVC symbols by the /alternatename overrides in tools/build_boot_pe.py.
 */
#include <stddef.h>
#include <stdint.h>

/* Scaleform::Render::Rect<float>::Rect() — four floats (x1, y1, x2, y2), zeroed. */
void f4nx_gfx_rectf_ctor(void* self) {
    float* p = (float*)self;
    p[0] = 0.0f;
    p[1] = 0.0f;
    p[2] = 0.0f;
    p[3] = 0.0f;
}

/* Scaleform::Render::Color::Color() — empty body in the decompile. */
void f4nx_gfx_color_ctor(void* self) { (void)self; }

/* Scaleform::Render::Viewport::Viewport() — 10 ints + UInt32 flags, zeroed. */
void f4nx_gfx_viewport_ctor(void* self) {
    int32_t* p = (int32_t*)self;
    for (int i = 0; i < 11; ++i) p[i] = 0;
}

/* Scaleform::Render::ContextImpl::EntryData::EntryData(EntryType, UInt16).
 * The base subobject is 0x70 bytes (derived data follows at +0x70); the derived
 * ctor overwrites the vptr right after. Type/flags are cleared until the real
 * field layout is recovered. */
void f4nx_gfx_entrydata_ctor(void* self, int32_t type, uint32_t flags) {
    (void)type;
    (void)flags;
    uint8_t* p = (uint8_t*)self;
    for (size_t i = 0; i < 0x70u; ++i) p[i] = 0;
}

/* Scaleform::BSResourceStreamParser::GetStream() const — the parser derives
 * from BSResourceNiBinaryStream (a NiBinaryStream) at offset 0. */
void* f4nx_gfx_streamparser_getstream(void* self) { return self; }
