// узел: meridian/cs2_loader/injector
// deps: Windows SDK 10.0.22621
#include "injector.hpp"
#include <TlHelp32.h>

namespace inj {

DWORD FindProcessId(const std::wstring& name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{ sizeof(pe) };
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name.c_str()) == 0) { pid = pe.th32ProcessID; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

bool ReadFileToBuffer(const std::wstring& path, std::vector<BYTE>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(h, nullptr);
    if (size == INVALID_FILE_SIZE || size == 0) { CloseHandle(h); return false; }
    out.resize(size);
    DWORD read = 0;
    bool ok = ReadFile(h, out.data(), size, &read, nullptr) && read == size;
    CloseHandle(h);
    return ok;
}

bool ManualMap(HANDLE hProc, const std::vector<BYTE>& raw) {
    auto* dos = (IMAGE_DOS_HEADER*)raw.data();
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = (IMAGE_NT_HEADERS*)(raw.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    const SIZE_T imageSize   = nt->OptionalHeader.SizeOfImage;
    const SIZE_T headersSize = nt->OptionalHeader.SizeOfHeaders;
    const DWORD  entryRva    = nt->OptionalHeader.AddressOfEntryPoint;
    const DWORD  imageBase   = nt->OptionalHeader.ImageBase;

    void* remote = VirtualAllocEx(hProc, nullptr, imageSize,
                                  MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!remote) return false;

    if (!WriteProcessMemory(hProc, remote, raw.data(), headersSize, nullptr)) return false;

    auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->SizeOfRawData == 0) continue;
        void* dst = (BYTE*)remote + sec->VirtualAddress;
        const BYTE* src = raw.data() + sec->PointerToRawData;
        if (!WriteProcessMemory(hProc, dst, src, sec->SizeOfRawData, nullptr)) return false;
    }

    const auto delta = (BYTE*)remote - imageBase;
    if (delta) {
        auto relocDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
        if (relocDir.Size) {
            auto* block = (IMAGE_BASE_RELOCATION*)(raw.data() + relocDir.VirtualAddress);
            while (block->SizeOfBlock) {
                const DWORD count = (block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
                auto* entry = (WORD*)(block + 1);
                for (DWORD i = 0; i < count; ++i) {
                    if ((entry[i] >> 12) == IMAGE_REL_BASED_DIR64) {
                        BYTE* patch = (BYTE*)remote + block->VirtualAddress + (entry[i] & 0xFFF);
                        ULONGLONG val = 0;
                        ReadProcessMemory(hProc, patch, &val, sizeof(val), nullptr);
                        val += (ULONGLONG)delta;
                        WriteProcessMemory(hProc, patch, &val, sizeof(val), nullptr);
                    }
                }
                block = (IMAGE_BASE_RELOCATION*)((BYTE*)block + block->SizeOfBlock);
            }
        }
    }

    auto impDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (impDir.Size) {
        auto* imp = (IMAGE_IMPORT_DESCRIPTOR*)(raw.data() + impDir.VirtualAddress);
        for (; imp->Name; ++imp) {
            const char* modName = (const char*)(raw.data() + imp->Name);
            HMODULE hMod = LoadLibraryA(modName);
            if (!hMod) return false;
            auto* thunk = (IMAGE_THUNK_DATA*)((BYTE*)remote + imp->FirstThunk);
            auto* orig  = (IMAGE_THUNK_DATA*)(raw.data() +
                (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
            for (; orig->u1.AddressOfData; ++orig, ++thunk) {
                FARPROC fn = nullptr;
                if (IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal)) {
                    fn = GetProcAddress(hMod, (LPCSTR)IMAGE_ORDINAL(orig->u1.Ordinal));
                } else {
                    auto* ibn = (IMAGE_IMPORT_BY_NAME*)(raw.data() + orig->u1.AddressOfData);
                    fn = GetProcAddress(hMod, (LPCSTR)ibn->Name);
                }
                if (!fn) return false;
                WriteProcessMemory(hProc, thunk, &fn, sizeof(fn), nullptr);
            }
        }
    }

    sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        DWORD prot = PAGE_READONLY;
        if (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) prot = PAGE_EXECUTE_READ;
        if (sec->Characteristics & IMAGE_SCN_MEM_WRITE)   prot = PAGE_READWRITE;
        DWORD old = 0;
        VirtualProtectEx(hProc, (BYTE*)remote + sec->VirtualAddress,
                         sec->Misc.VirtualSize, prot, &old);
    }

    if (entryRva) {
        HANDLE hThread = CreateRemoteThread(hProc, nullptr, 0,
            (LPTHREAD_START_ROUTINE)((BYTE*)remote + entryRva), remote, 0, nullptr);
        if (!hThread) return false;
        WaitForSingleObject(hThread, 5000);
        CloseHandle(hThread);
    }
    return true;
}

bool Inject(const std::wstring& dllPath, const std::wstring& procName, std::wstring& err) {
    std::vector<BYTE> raw;
    if (!ReadFileToBuffer(dllPath, raw)) { err = L"не читается DLL"; return false; }
    DWORD pid = FindProcessId(procName);
    if (!pid) { err = L"процесс не найден"; return false; }
    HANDLE hProc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!hProc) { err = L"OpenProcess failed"; return false; }
    bool ok = ManualMap(hProc, raw);
    CloseHandle(hProc);
    if (!ok) { err = L"ManualMap failed"; return false; }
    return true;
}

} // namespace inj
