// developed by morlock
// Thin wrapper around ReadProcessMemory / WriteProcessMemory.
#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using ptr = uint64_t;

class Process {
public:
    HANDLE handle = nullptr;
    DWORD pid = 0;

    ~Process() { Close(); }

    void Close() {
        if (handle) CloseHandle(handle);
        handle = nullptr;
        pid = 0;
    }

    bool Open(const wchar_t* exeName) {
        Close();
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        PROCESSENTRY32W e{};
        e.dwSize = sizeof(e);
        for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e))
            if (!_wcsicmp(e.szExeFile, exeName)) { pid = e.th32ProcessID; break; }
        CloseHandle(snap);
        if (!pid) return false;
        handle = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                             PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
        if (!handle) pid = 0;
        return handle != nullptr;
    }

    bool Alive() const { return handle && WaitForSingleObject(handle, 0) == WAIT_TIMEOUT; }

    ptr Module(const wchar_t* name) const {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap == INVALID_HANDLE_VALUE) return 0;
        MODULEENTRY32W m{};
        m.dwSize = sizeof(m);
        ptr base = 0;
        for (BOOL ok = Module32FirstW(snap, &m); ok; ok = Module32NextW(snap, &m))
            if (!_wcsicmp(m.szModule, name)) { base = (ptr)m.modBaseAddr; break; }
        CloseHandle(snap);
        return base;
    }

    bool ReadRaw(ptr a, void* out, size_t n) const {
        SIZE_T got = 0;
        return a > 0xFFFF && ReadProcessMemory(handle, (LPCVOID)a, out, n, &got) && got == n;
    }
    bool WriteRaw(ptr a, const void* in, size_t n) const {
        SIZE_T done = 0;
        return a > 0xFFFF && WriteProcessMemory(handle, (LPVOID)a, in, n, &done) && done == n;
    }

    template <class T> T Read(ptr a) const { T v{}; return ReadRaw(a, &v, sizeof(T)) ? v : T{}; }
    template <class T> bool Write(ptr a, T v) const { return WriteRaw(a, &v, sizeof(T)); }

    std::string ReadStr(ptr a) const {
        std::string s;
        char buf[32];
        while (s.size() < 256) {
            // Read in small chunks that never cross a page boundary.
            size_t n = 32 - (a & 31);
            if (!ReadRaw(a, buf, n)) break;
            for (size_t i = 0; i < n; i++) { if (!buf[i]) return s; s += buf[i]; }
            a += n;
        }
        return s;
    }
};
