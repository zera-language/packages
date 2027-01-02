#include "wv_runtime.h"

#ifdef _WIN32
#include <cstdio>
#elif defined(__linux__) || defined(__APPLE__)
#include <cstdio>
#include <dlfcn.h>
#endif
#include <vector>

namespace zwv {

static std::string readOpenStream(FILE* f) {
    if (!f) return std::string();
    std::string out;
    char buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        out.append(buf, n);
    }
    std::fclose(f);
    return out;
}

static std::string loadAdjacentBridgeJs() {
#ifdef _WIN32
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&loadAdjacentBridgeJs), &mod) || !mod) {
        return std::string();
    }
    wchar_t path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(mod, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return std::string();

    std::wstring dir(path, len);
    size_t slash = dir.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return std::string();
    dir.resize(slash + 1);
    dir += L"assets\\zera_bridge.js";

    return readOpenStream(_wfopen(dir.c_str(), L"rb"));
#elif defined(__linux__) || defined(__APPLE__)
    Dl_info info{};
    if (!dladdr(reinterpret_cast<const void*>(&loadAdjacentBridgeJs), &info) || !info.dli_fname) {
        return std::string();
    }
    std::string dir(info.dli_fname);
    size_t slash = dir.find_last_of('/');
    if (slash == std::string::npos) return std::string();
    dir.resize(slash + 1);
    dir += "assets/zera_bridge.js";
    return readOpenStream(std::fopen(dir.c_str(), "rb"));
#else
    return std::string();
#endif
}

} // namespace zwv

extern "C" ZERA_EXPORT bool zera_plugin_init(zeraVM* vm, zeraObjModule* mod) {
    if (!vm || !mod) return false;
    zwv::wvEnsureRuntime(vm);

    std::string bridge = zwv::loadAdjacentBridgeJs();
    if (!bridge.empty()) {
        zwv::rt().bridgeJs = std::move(bridge);
    }

    std::vector<zeraModuleEntry> entries;
    zwv::wvRegisterWindowFns(entries);
    zwv::wvRegisterOsUiFns(entries);

    return zera_moduleExportEntries(vm, mod, entries.data(), static_cast<int>(entries.size()));
}
