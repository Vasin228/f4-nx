#pragma once
/* Minimal XAPO declaration header for compiling f4_decomp audio DSP units on Switch. */
#include <stdint.h>
#include "windows.h"

#ifndef FO4_NX_XAPO_H
#define FO4_NX_XAPO_H

#ifndef UINT32
typedef uint32_t UINT32;
#endif

#define XAPO_FLAG_CHANNELS_MUST_MATCH     0x00000001u
#define XAPO_FLAG_FRAMERATE_MUST_MATCH    0x00000002u
#define XAPO_FLAG_BITSPERSAMPLE_MUST_MATCH 0x00000004u
#define XAPO_FLAG_BUFFERCOUNT_MUST_MATCH  0x00000008u
#define XAPO_FLAG_INPLACE_REQUIRED        0x00000020u
#define XAPO_FLAG_INPLACE_SUPPORTED       0x00000010u

typedef struct WAVEFORMATEX {
    WORD wFormatTag;
    WORD nChannels;
    DWORD nSamplesPerSec;
    DWORD nAvgBytesPerSec;
    WORD nBlockAlign;
    WORD wBitsPerSample;
    WORD cbSize;
} WAVEFORMATEX;

typedef enum XAPO_BUFFER_FLAGS {
    XAPO_BUFFER_SILENT = 0,
    XAPO_BUFFER_VALID  = 1
} XAPO_BUFFER_FLAGS;

typedef struct XAPO_REGISTRATION_PROPERTIES {
    CLSID clsid;
    WCHAR FriendlyName[256];
    WCHAR CopyrightInfo[256];
    UINT32 MajorVersion;
    UINT32 MinorVersion;
    UINT32 Flags;
    UINT32 MinInputBufferCount;
    UINT32 MaxInputBufferCount;
    UINT32 MinOutputBufferCount;
    UINT32 MaxOutputBufferCount;
} XAPO_REGISTRATION_PROPERTIES;

typedef struct XAPO_LOCKFORPROCESS_PARAMETERS {
    const WAVEFORMATEX* pFormat;
    UINT32 MaxFrameCount;
} XAPO_LOCKFORPROCESS_PARAMETERS;

typedef struct XAPO_PROCESS_BUFFER_PARAMETERS {
    void* pBuffer;
    XAPO_BUFFER_FLAGS BufferFlags;
    UINT32 ValidFrameCount;
} XAPO_PROCESS_BUFFER_PARAMETERS;

struct IUnknown {
    virtual HRESULT QueryInterface(REFIID riid, void** ppvObject) = 0;
    virtual ULONG AddRef(void) = 0;
    virtual ULONG Release(void) = 0;
};

struct IXAPO : public IUnknown {
    virtual HRESULT GetRegistrationProperties(XAPO_REGISTRATION_PROPERTIES** ppRegistrationProperties) = 0;
    virtual HRESULT IsInputFormatSupported(const WAVEFORMATEX* pOutputFormat, const WAVEFORMATEX* pRequestedInputFormat, WAVEFORMATEX** ppSupportedInputFormat) = 0;
    virtual HRESULT IsOutputFormatSupported(const WAVEFORMATEX* pInputFormat, const WAVEFORMATEX* pRequestedOutputFormat, WAVEFORMATEX** ppSupportedOutputFormat) = 0;
    virtual HRESULT Initialize(const void* pData, UINT32 DataByteSize) = 0;
    virtual void Reset(void) = 0;
    virtual HRESULT LockForProcess(UINT32 InputLockedParameterCount, const XAPO_LOCKFORPROCESS_PARAMETERS* pInputLockedParameters, UINT32 OutputLockedParameterCount, const XAPO_LOCKFORPROCESS_PARAMETERS* pOutputLockedParameters) = 0;
    virtual void UnlockForProcess(void) = 0;
    virtual void Process(UINT32 InputProcessParameterCount, const XAPO_PROCESS_BUFFER_PARAMETERS* pInputProcessParameters, UINT32 OutputProcessParameterCount, XAPO_PROCESS_BUFFER_PARAMETERS* pOutputProcessParameters, BOOL IsEnabled) = 0;
    virtual UINT32 CalcInputFrames(UINT32 OutputFrameCount) = 0;
    virtual UINT32 CalcOutputFrames(UINT32 InputFrameCount) = 0;
};

struct IXAPOParameters {
    virtual void SetParameters(const void* pParameters, UINT32 ParameterByteSize) = 0;
    virtual void GetParameters(void* pParameters, UINT32 ParameterByteSize) = 0;
};

#endif
