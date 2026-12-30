#pragma once
/* Minimal <io.h> stub for f4_decomp staging units on Switch (no Windows CRT). */
#ifndef FO4_NX_IO_H
#define FO4_NX_IO_H
#ifdef __cplusplus
extern "C" {
#endif
int _access(const char* path, int mode);
int _close(int fd);
int _read(int fd, void* buf, unsigned int count);
int _write(int fd, const void* buf, unsigned int count);
long _lseek(int fd, long offset, int origin);
#ifdef __cplusplus
}
#endif
#endif
