// узел: meridian/cs2_loader/injector
// deps: Windows SDK 10.0.22621
#pragma once
#include <Windows.h>
#include <string>
#include <vector>

namespace inj {
    DWORD FindProcessId(const std::wstring& name);
    bool  ReadFileToBuffer(const std::wstring& path, std::vector<BYTE>& out);
    bool  ManualMap(HANDLE hProc, const std::vector<BYTE>& raw);
    bool  Inject(const std::wstring& dllPath, const std::wstring& procName, std::wstring& err);
}
