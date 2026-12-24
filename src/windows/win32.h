// The Windows functions this package's Windows units call, declared here rather
// than taken from <windows.h> (part 2 §6.2): the units then compile the same
// under the MSVC ABI and under any C environment, and what they reach of the
// system is this list.
//
// THE TYPES ARE THE SYSTEM'S AND NOT THE C ENVIRONMENT'S. A C library that
// presents POSIX on Windows (openkal-musl, mcpp docs/24) brings the LP64 data
// model and a 32-bit `wchar_t', so `unsigned long' and `wchar_t' are not
// DWORD and WCHAR there. A DWORD is written `okos_dword' (32 bits) and a
// WCHAR `char16_t' (UTF-16) in every environment.
//
// TWO KINDS OF BINDING. The names declared `dllimport' are bound when the
// program is linked, and they are names every program over openkal links:
// openkal-windows calls each of them itself, so the import library of any
// toolchain --- the system's, or the one openkal-windows generates from its own
// list where the system's is absent --- carries them. The names in `late' are
// kernel32's too, and are found when first called (LoadLibraryW and
// GetProcAddress), so that a toolchain without the system's import libraries
// links this package unchanged. advapi32 is reached the same way, so that a
// program links nothing beyond kernel32 for a question few programs ask.
#pragma once

extern "C" {
using okos_bool = int;
using okos_dword = unsigned int;
using okos_handle = void*;
using okos_wchar = char16_t;

struct okos_memory_status {
    okos_dword length, load;
    unsigned long long total_physical, available_physical, total_page_file,
        available_page_file, total_virtual, available_virtual, available_extended_virtual;
};
struct okos_persistent_volume {
    okos_dword volume_flags, flag_mask, version, reserved;
};
struct okos_token_elevation { okos_dword elevated; };
// PROCESS_MEMORY_COUNTERS.
struct okos_memory_counters {
    okos_dword cb, page_faults;
    unsigned long long peak_working_set, working_set, quota_peak_paged, quota_paged,
        quota_peak_nonpaged, quota_nonpaged, pagefile, peak_pagefile;
};

__declspec(dllimport) okos_handle __stdcall CreateFileW(const okos_wchar*, okos_dword, okos_dword, void*, okos_dword, okos_dword, okos_handle);
__declspec(dllimport) okos_bool __stdcall DeviceIoControl(okos_handle, okos_dword, void*, okos_dword, void*, okos_dword, okos_dword*, void*);
__declspec(dllimport) okos_bool __stdcall CloseHandle(okos_handle);
__declspec(dllimport) okos_handle __stdcall GetCurrentProcess(void);
__declspec(dllimport) okos_handle __stdcall LoadLibraryW(const okos_wchar*);
__declspec(dllimport) void* __stdcall GetProcAddress(okos_handle, const char*);
__declspec(dllimport) okos_dword __stdcall GetLastError(void);
__declspec(dllimport) int __stdcall MultiByteToWideChar(unsigned, okos_dword, const char*, int, okos_wchar*, int);
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned, okos_dword, const okos_wchar*, int, char*, int,
                                                        const char*, okos_bool*);
__declspec(dllimport) okos_bool __stdcall FlushFileBuffers(okos_handle);
__declspec(dllimport) void* __stdcall LocalFree(void*);
__declspec(dllimport) okos_bool __stdcall GetConsoleMode(okos_handle, okos_dword*);
__declspec(dllimport) okos_dword __stdcall GetCurrentProcessId(void);
__declspec(dllimport) okos_bool __stdcall SetHandleInformation(okos_handle, okos_dword, okos_dword);
// 0.2.1: the process's standard handles (STD_OUTPUT_HANDLE = -11, STD_ERROR_HANDLE = -12).
__declspec(dllimport) okos_handle __stdcall GetStdHandle(okos_dword);
__declspec(dllimport) okos_bool __stdcall GetHandleInformation(okos_handle, okos_dword*);
}

// OVERLAPPED (0.4.2, `fs::watcher'): two pointer-sized words, two DWORDs, the event.
struct okos_overlapped {
    unsigned long long internal, internal_high;
    okos_dword offset, offset_high;
    okos_handle event;
};

namespace late {

template <class F>
F find(const char* name) {
    return reinterpret_cast<F>(GetProcAddress(LoadLibraryW(u"kernel32.dll"), name));
}

inline okos_bool GlobalMemoryStatusEx(okos_memory_status* a0) {
    static const auto f = find<okos_bool (__stdcall*)(okos_memory_status*)>("GlobalMemoryStatusEx");
    return f(a0);
}
inline okos_bool IsWow64Process2(okos_handle a0, unsigned short* a1, unsigned short* a2) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, unsigned short*, unsigned short*)>("IsWow64Process2");
    return f(a0, a1, a2);
}
inline okos_bool FreeLibrary(okos_handle a0) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle)>("FreeLibrary");
    return f(a0);
}
inline okos_handle GetModuleHandleW(const okos_wchar* a0) {
    static const auto f = find<okos_handle (__stdcall*)(const okos_wchar*)>("GetModuleHandleW");
    return f(a0);
}
inline okos_dword GetModuleFileNameW(okos_handle a0, okos_wchar* a1, okos_dword a2) {
    static const auto f = find<okos_dword (__stdcall*)(okos_handle, okos_wchar*, okos_dword)>("GetModuleFileNameW");
    return f(a0, a1, a2);
}
inline okos_bool K32EnumProcessModules(okos_handle a0, okos_handle* a1, okos_dword a2, okos_dword* a3) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, okos_handle*, okos_dword, okos_dword*)>("K32EnumProcessModules");
    return f(a0, a1, a2, a3);
}
// 0.4.2, `fs::watcher': a directory's changes (ReadDirectoryChangesW) read
// overlapped, an event per directory and a wait upon several.
inline okos_bool ReadDirectoryChangesW(okos_handle a0, void* a1, okos_dword a2, okos_bool a3, okos_dword a4, okos_dword* a5,
                                       okos_overlapped* a6, void* a7) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, void*, okos_dword, okos_bool, okos_dword, okos_dword*,
                                                      okos_overlapped*, void*)>("ReadDirectoryChangesW");
    return f(a0, a1, a2, a3, a4, a5, a6, a7);
}
inline okos_handle CreateEventW(void* a0, okos_bool a1, okos_bool a2, const okos_wchar* a3) {
    static const auto f = find<okos_handle (__stdcall*)(void*, okos_bool, okos_bool, const okos_wchar*)>("CreateEventW");
    return f(a0, a1, a2, a3);
}
inline okos_bool ResetEvent(okos_handle a0) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle)>("ResetEvent");
    return f(a0);
}
inline okos_dword WaitForMultipleObjects(okos_dword a0, const okos_handle* a1, okos_bool a2, okos_dword a3) {
    static const auto f = find<okos_dword (__stdcall*)(okos_dword, const okos_handle*, okos_bool, okos_dword)>("WaitForMultipleObjects");
    return f(a0, a1, a2, a3);
}
inline okos_bool GetOverlappedResult(okos_handle a0, okos_overlapped* a1, okos_dword* a2, okos_bool a3) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, okos_overlapped*, okos_dword*, okos_bool)>("GetOverlappedResult");
    return f(a0, a1, a2, a3);
}
inline okos_bool CancelIoEx(okos_handle a0, okos_overlapped* a1) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, okos_overlapped*)>("CancelIoEx");
    return f(a0, a1);
}
inline okos_bool GetVolumePathNameW(const okos_wchar* a0, okos_wchar* a1, okos_dword a2) {
    static const auto f = find<okos_bool (__stdcall*)(const okos_wchar*, okos_wchar*, okos_dword)>("GetVolumePathNameW");
    return f(a0, a1, a2);
}
inline okos_bool GetVolumeInformationW(const okos_wchar* a0, okos_wchar* a1, okos_dword a2, okos_dword* a3, okos_dword* a4, okos_dword* a5, okos_wchar* a6, okos_dword a7) {
    static const auto f = find<okos_bool (__stdcall*)(const okos_wchar*, okos_wchar*, okos_dword, okos_dword*, okos_dword*, okos_dword*, okos_wchar*, okos_dword)>("GetVolumeInformationW");
    return f(a0, a1, a2, a3, a4, a5, a6, a7);
}
inline okos_dword GetActiveProcessorCount(unsigned short a0) {
    static const auto f = find<okos_dword (__stdcall*)(unsigned short)>("GetActiveProcessorCount");
    return f(a0);
}
inline okos_bool GetLogicalProcessorInformationEx(int a0, void* a1, okos_dword* a2) {
    static const auto f = find<okos_bool (__stdcall*)(int, void*, okos_dword*)>("GetLogicalProcessorInformationEx");
    return f(a0, a1, a2);
}
inline unsigned GetACP() {
    static const auto f = find<unsigned (__stdcall*)()>("GetACP");
    return f();
}
inline unsigned GetConsoleOutputCP() {
    static const auto f = find<unsigned (__stdcall*)()>("GetConsoleOutputCP");
    return f();
}
inline unsigned GetDriveTypeW(const okos_wchar* a0) {
    static const auto f = find<unsigned (__stdcall*)(const okos_wchar*)>("GetDriveTypeW");
    return f(a0);
}
inline okos_dword GetFileAttributesW(const okos_wchar* a0) {
    static const auto f = find<okos_dword (__stdcall*)(const okos_wchar*)>("GetFileAttributesW");
    return f(a0);
}
inline okos_bool SetFileAttributesW(const okos_wchar* a0, okos_dword a1) {
    static const auto f = find<okos_bool (__stdcall*)(const okos_wchar*, okos_dword)>("SetFileAttributesW");
    return f(a0, a1);
}
inline unsigned long long GetTickCount64() {
    static const auto f = find<unsigned long long (__stdcall*)()>("GetTickCount64");
    return f();
}
// The process's times (FILETIME: two dwords each), its memory counters
// (PROCESS_MEMORY_COUNTERS) and its I/O counters (IO_COUNTERS: six 64-bit counts).
inline okos_bool GetProcessTimes(okos_handle a0, unsigned long long* a1, unsigned long long* a2,
                                 unsigned long long* a3, unsigned long long* a4) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, unsigned long long*, unsigned long long*,
                                                      unsigned long long*, unsigned long long*)>("GetProcessTimes");
    return f(a0, a1, a2, a3, a4);
}
inline okos_bool K32GetProcessMemoryInfo(okos_handle a0, okos_memory_counters* a1, okos_dword a2) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, okos_memory_counters*, okos_dword)>(
        "K32GetProcessMemoryInfo");
    return f(a0, a1, a2);
}
inline okos_bool GetProcessIoCounters(okos_handle a0, unsigned long long (*a1)[6]) {
    static const auto f = find<okos_bool (__stdcall*)(okos_handle, unsigned long long (*)[6])>("GetProcessIoCounters");
    return f(a0, a1);
}
inline okos_bool SetStdHandle(okos_dword a0, okos_handle a1) {
    static const auto f = find<okos_bool (__stdcall*)(okos_dword, okos_handle)>("SetStdHandle");
    return f(a0, a1);
}

}  // namespace late
