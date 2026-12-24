#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "log.h"


extern FILE* g_conOut;


static INIT_ONCE g_logOnce = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION g_logCs;
static BOOL CALLBACK InitLogCs(PINIT_ONCE, PVOID, PVOID*) {
    InitializeCriticalSection(&g_logCs);
    return TRUE;
}

void GlogVC(bool con, const char* fmt, va_list ap) {
    InitOnceExecuteOnce(&g_logOnce, InitLogCs, nullptr, nullptr);
    EnterCriticalSection(&g_logCs);
    char buf[1024];
    _vsnprintf_s(buf, _TRUNCATE, fmt, ap);
    char path[MAX_PATH];
    GetTempPathA(MAX_PATH, path);
    strcat_s(path, "pet_fetch.log");
    if (FILE* f = nullptr; fopen_s(&f, path, "a") == 0 && f) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(f, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        fputs(buf, f);
        fclose(f);
    }
    if (con && g_conOut) {   
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(g_conOut, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        fputs(buf, g_conOut);
        fflush(g_conOut);
    }
    LeaveCriticalSection(&g_logCs);
}

void Glog(const char* fmt, ...) {   
    va_list ap;
    va_start(ap, fmt);
    GlogVC(true, fmt, ap);
    va_end(ap);
}

void GlogD(const char* fmt, ...) {  
    va_list ap;
    va_start(ap, fmt);
    GlogVC(g_logVerbose != 0, fmt, ap);
    va_end(ap);
}

void Plog(const char* fmt, ...) {   
    va_list ap;
    va_start(ap, fmt);
    GlogVC(true, fmt, ap);
    va_end(ap);
}
