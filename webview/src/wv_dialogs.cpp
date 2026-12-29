#include "wv_common.h"

#ifdef _WIN32
static std::wstring wv_buildFilterString(zeraVM* vm, zeraValue filters) {
    (void)vm;
    if (!zera_isArray(filters)) return std::wstring(L"All Files\0*.*\0\0", 16);
    std::wstring out;
    int len = zera_arrayLength(filters);
    for (int i = 0; i < len; i++) {
        zeraValue item = zera_arrayGet(filters, i);
        if (!zera_isMap(item)) continue;
        zeraValue nameVal = zera_valNull(), extVal = zera_valNull();
        zera_mapGetStr(item, "name", &nameVal);
        zera_mapGetStr(item, "extensions", &extVal);
        const char* nameC = zera_asCString(nameVal);
        out += nameC != NULL ? wv_utf8ToWide(nameC) : L"Files";
        out += L'\0';
        if (zera_isArray(extVal)) {
            int extLen = zera_arrayLength(extVal);
            for (int j = 0; j < extLen; j++) {
                const char* extC = zera_asCString(zera_arrayGet(extVal, j));
                if (extC == NULL) continue;
                if (j > 0) out += L';';
                std::string ext(extC);
                if (ext.size() >= 2 && ext[0] == '*' && ext[1] == '.') ext = ext.substr(2);
                out += L"*.";
                out += wv_utf8ToWide(ext.c_str());
            }
        } else {
            out += L"*.*";
        }
        out += L'\0';
    }
    if (out.empty()) return std::wstring(L"All Files\0*.*\0\0", 16);
    out += L'\0';
    return out;
}
#endif

static bool wv_dialogMessage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* type    = zera_asCString(args[0]);
    const char* title   = zera_asCString(args[1]);
    const char* message = zera_asCString(args[2]);
    const char* detail  = zera_asCString(args[3]);
    const char* buttons = zera_asCString(args[4]);
    if (!type || !title || !message || !detail || !buttons) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Dialog text arguments must be strings.");
    }

#ifdef _WIN32
    UINT uType = MB_OK;
    if (strcmp(type, "info") == 0)          uType |= MB_ICONINFORMATION;
    else if (strcmp(type, "warn") == 0 ||
             strcmp(type, "warning") == 0)  uType |= MB_ICONWARNING;
    else if (strcmp(type, "error") == 0)    uType |= MB_ICONERROR;
    else if (strcmp(type, "question") == 0) uType |= MB_ICONQUESTION;

    if (strcmp(buttons, "okcancel") == 0 || strcmp(buttons, "ok-cancel") == 0) {
        uType |= MB_OKCANCEL;
    } else if (strcmp(buttons, "yesno") == 0 || strcmp(buttons, "yes-no") == 0) {
        uType |= MB_YESNO;
    } else if (strcmp(buttons, "yesnocancel") == 0 || strcmp(buttons, "yes-no-cancel") == 0) {
        uType |= MB_YESNOCANCEL;
    } else if (strcmp(buttons, "retrycancel") == 0 || strcmp(buttons, "retry-cancel") == 0) {
        uType |= MB_RETRYCANCEL;
    }

    std::string fullMsg(message);
    if (detail[0] != '\0') {
        fullMsg += "\n";
        fullMsg += detail;
    }

    int res = MessageBoxW(NULL, wv_utf8ToWide(fullMsg.c_str()).c_str(),
                          wv_utf8ToWide(title).c_str(), uType);
    const char* label = "cancel";
    if (res == IDOK) label = "ok";
    else if (res == IDYES) label = "yes";
    else if (res == IDNO) label = "no";
    else if (res == IDRETRY) label = "retry";
    *out = zera_valCString(vm, label);
    return true;
#else
    printf("[%s] %s: %s\n", type, title, message);
    *out = zera_valCString(vm, "ok");
    return true;
#endif
}

static bool wv_dialogOpenFile(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* title = zera_asCString(args[0]);
    if (title == NULL) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Dialog title must be a string.");
    }
    bool multi = zera_asBool(args[3]);

#ifdef _WIN32
    wchar_t origCwd[MAX_PATH] = {0};
    GetCurrentDirectoryW(MAX_PATH, origCwd);

    OPENFILENAMEW ofn{};
    wchar_t fileName[32768] = {0};
    std::wstring wTitle = wv_utf8ToWide(title);
    std::wstring wDefault = zera_asCString(args[1]) ? wv_utf8ToWide(zera_asCString(args[1])) : L"";
    if (!wDefault.empty() && wDefault.size() < 32768) {
        wcscpy(fileName, wDefault.c_str());
    }
    std::wstring filterWide = wv_buildFilterString(vm, args[2]);

    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = (DWORD)(sizeof(fileName) / sizeof(wchar_t));
    ofn.lpstrTitle = wTitle.c_str();
    ofn.lpstrFilter = filterWide.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (multi) ofn.Flags |= OFN_ALLOWMULTISELECT;

    BOOL got = GetOpenFileNameW(&ofn);
    if (origCwd[0] != L'\0') SetCurrentDirectoryW(origCwd);
    if (!got) {
        *out = zera_valNull();
        return true;
    }

    if (!multi) {
        *out = zera_valCString(vm, wv_wideToUtf8(fileName).c_str());
        return true;
    }

    std::wstring dir(fileName);
    const wchar_t* p = fileName + dir.length() + 1;
    if (*p == L'\0') {
        *out = zera_valCString(vm, wv_wideToUtf8(fileName).c_str());
        return true;
    }

    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    std::wstring sep = (!dir.empty() && dir.back() == L'\\') ? L"" : L"\\";
    while (*p != L'\0') {
        zeraValue item = zera_valCString(vm, wv_wideToUtf8((dir + sep + p).c_str()).c_str());
        zera_push(vm, item);
        zera_arrayAppend(vm, arr, item);
        zera_pop(vm);
        p += wcslen(p) + 1;
    }
    zera_pop(vm);
    *out = arr;
    return true;
#else
    *out = zera_valNull();
    return true;
#endif
}

static bool wv_dialogSaveFile(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* title = zera_asCString(args[0]);
    const char* defaultPath = zera_asCString(args[1]);
    if (title == NULL) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Dialog title must be a string.");
    }

#ifdef _WIN32
    wchar_t origCwd[MAX_PATH] = {0};
    GetCurrentDirectoryW(MAX_PATH, origCwd);

    OPENFILENAMEW ofn{};
    wchar_t fileName[MAX_PATH] = {0};
    if (defaultPath != NULL && defaultPath[0] != '\0') {
        std::wstring wDef = wv_utf8ToWide(defaultPath);
        if (wDef.size() >= MAX_PATH) wDef.resize(MAX_PATH - 1);
        wcscpy(fileName, wDef.c_str());
    }
    std::wstring wTitle = wv_utf8ToWide(title);
    std::wstring filterWide = wv_buildFilterString(vm, args[2]);

    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = wTitle.c_str();
    ofn.lpstrFilter = filterWide.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;

    BOOL got = GetSaveFileNameW(&ofn);
    if (origCwd[0] != L'\0') SetCurrentDirectoryW(origCwd);
    *out = got ? zera_valCString(vm, wv_wideToUtf8(fileName).c_str()) : zera_valNull();
    return true;
#else
    (void)defaultPath;
    *out = zera_valNull();
    return true;
#endif
}

static bool wv_dialogOpenFolder(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* title = zera_asCString(args[0]);
    if (title == NULL) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Dialog title must be a string.");
    }

#ifdef _WIN32
    IFileOpenDialog* pDialog = NULL;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL,
                                  IID_IFileOpenDialog, reinterpret_cast<void**>(&pDialog));
    if (SUCCEEDED(hr) && pDialog != NULL) {
        DWORD opts = 0;
        if (SUCCEEDED(pDialog->GetOptions(&opts))) {
            pDialog->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        }
        pDialog->SetTitle(wv_utf8ToWide(title).c_str());

        zeraValue result = zera_valNull();
        if (SUCCEEDED(pDialog->Show(NULL))) {
            IShellItem* pItem = NULL;
            if (SUCCEEDED(pDialog->GetResult(&pItem)) && pItem != NULL) {
                PWSTR pathPtr = NULL;
                if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pathPtr)) && pathPtr != NULL) {
                    result = zera_valCString(vm, wv_wideToUtf8(pathPtr).c_str());
                    CoTaskMemFree(pathPtr);
                }
                pItem->Release();
            }
        }
        pDialog->Release();
        *out = result;
        return true;
    }

    std::wstring wTitle = wv_utf8ToWide(title);
    BROWSEINFOW bi{};
    bi.lpszTitle = wTitle.c_str();
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl != NULL) {
        wchar_t path[MAX_PATH];
        zeraValue res = zera_valNull();
        if (SHGetPathFromIDListW(pidl, path)) {
            res = zera_valCString(vm, wv_wideToUtf8(path).c_str());
        }
        IMalloc* imalloc = NULL;
        if (SUCCEEDED(SHGetMalloc(&imalloc)) && imalloc != NULL) {
            imalloc->Free(pidl);
            imalloc->Release();
        }
        *out = res;
        return true;
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_dialogPickColor(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
#ifdef _WIN32
    CHOOSECOLORW cc{};
    COLORREF cust[16] = {0};
    cc.lStructSize = sizeof(cc);
    cc.lpCustColors = cust;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&cc)) {
        int r = GetRValue(cc.rgbResult);
        int g = GetGValue(cc.rgbResult);
        int b = GetBValue(cc.rgbResult);
        char hexBuf[16];
        snprintf(hexBuf, sizeof(hexBuf), "#%02X%02X%02X", r, g, b);

        zeraValue map = zera_valMap(vm);
        zera_push(vm, map);
        zera_mapSetStr(vm, map, "r", zera_valInt(vm, r));
        zera_mapSetStr(vm, map, "g", zera_valInt(vm, g));
        zera_mapSetStr(vm, map, "b", zera_valInt(vm, b));
        zera_mapSetStr(vm, map, "a", zera_valInt(vm, 255));
        zeraValue hexVal = zera_valCString(vm, hexBuf);
        zera_push(vm, hexVal);
        zera_mapSetStr(vm, map, "hex", hexVal);
        zera_pop(vm);
        zera_pop(vm);
        *out = map;
        return true;
    }
#endif
    *out = zera_valNull();
    return true;
}

bool wv_registerDialogs(zeraVM* vm, zeraObjModule* mod) {
    static const zeraModuleEntry entries[] = {
        ZERA_MODULE_FN("dialogMessage",    wv_dialogMessage,    7),
        ZERA_MODULE_FN("dialogOpenFile",   wv_dialogOpenFile,   5),
        ZERA_MODULE_FN("dialogSaveFile",   wv_dialogSaveFile,   3),
        ZERA_MODULE_FN("dialogOpenFolder", wv_dialogOpenFolder, 2),
        ZERA_MODULE_FN("dialogPickColor",  wv_dialogPickColor,  1),
    };
    return zera_moduleExportEntries(vm, mod, entries, (int)(sizeof(entries) / sizeof(entries[0])));
}
