// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdio.h>
#include <errno.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#endif

// Open atomically, including on older Windows CRTs without C11 fopen "x".
static FILE *new_output(const char *path)
{
#ifdef _WIN32
    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        DWORD code = GetLastError();
        char msg[512] = {0};
        FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0, msg,
                       sizeof msg, NULL);
        fprintf(stderr, "Cannot create %s (Windows error %lu). %s\n", path, (unsigned long)code, msg);
        return NULL;
    }
    int fd = _open_osfhandle((intptr_t)h, _O_BINARY | _O_RDWR);
    if (fd < 0)
    {
        CloseHandle(h);
        fprintf(stderr, "Cannot open %s as a binary file. %s\n", path, strerror(errno));
        return NULL;
    }
    FILE *out = _fdopen(fd, "r+b");
    if (!out)
        _close(fd);
#else
    FILE *out = fopen(path, "w+bx");
#endif
    if (!out)
        fprintf(stderr, "Cannot create %s. %s\n", path, strerror(errno));
    return out;
}

static int output_error(const char *path)
{
    fprintf(stderr, "Could not finish writing %s. Check free space and folder access. %s\n", path,
            errno ? strerror(errno) : "");
    return 2;
}
