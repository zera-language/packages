#include "wv_runtime.h"

#ifdef _WIN32
#include <commdlg.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace zwv {

#ifdef _WIN32

// ---------- Native Menus ----------

struct MenuEntry {
    int64_t id = 0;
    HMENU   hmenu = nullptr;
    bool    isPopup = true;
    std::vector<UINT> ownedCmdIds;
};

static std::unordered_map<int64_t, std::unique_ptr<MenuEntry>> g_menus;
static std::unordered_map<UINT, int> g_menuCallbacks; // cmdId -> pinned Zera callback
static UINT g_nextMenuCmd = 10001;

// ---------- Native System Tray ----------

constexpr UINT kTrayCallbackMsg = WM_APP + 0x412;
constexpr UINT kTrayCmdIdBase   = 1;

struct TrayEntry {
    int64_t     id = 0;
    HWND        msgHwnd = nullptr;
    HICON       hicon = nullptr;
    HICON       ownedIcon = nullptr;
    std::string tooltip = "Zera App";
    int64_t     menuId = 0;
    int         onClickPin = -1;
    NOTIFYICONDATAW nid{};
    bool        active = false;
};

static std::unordered_map<int64_t, std::unique_ptr<TrayEntry>> g_trays;
static std::vector<HANDLE> g_singleInstanceMutexes;
static ATOM g_trayWndClass = 0;

static void dispatchMenuCmd(UINT cmd) {
    zeraVM* vm = rt().vm;
    if (!vm) return;
    auto it = g_menuCallbacks.find(cmd);
    if (it != g_menuCallbacks.end() && it->second >= 0) {
        wvCallPin(vm, it->second, 0, nullptr);
    }
}

static LRESULT CALLBACK trayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == kTrayCallbackMsg) {
        int64_t trayId = static_cast<int64_t>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        auto it = g_trays.find(trayId);
        if (it != g_trays.end() && it->second) {
            TrayEntry* te = it->second.get();
            UINT ev = LOWORD(lParam);
            if (ev == WM_LBUTTONUP || ev == WM_LBUTTONDBLCLK) {
                if (rt().vm && te->onClickPin >= 0) {
                    wvCallPin(rt().vm, te->onClickPin, 0, nullptr);
                }
            } else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
                if (te->menuId > 0) {
                    auto mit = g_menus.find(te->menuId);
                    if (mit != g_menus.end() && mit->second && mit->second->hmenu) {
                        POINT pt{};
                        GetCursorPos(&pt);
                        SetForegroundWindow(hwnd);
                        UINT cmd = static_cast<UINT>(TrackPopupMenu(
                            mit->second->hmenu,
                            TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                            pt.x, pt.y, 0, hwnd, nullptr));
                        PostMessageW(hwnd, WM_NULL, 0, 0);
                        if (cmd != 0) dispatchMenuCmd(cmd);
                    }
                }
            }
        }
        return 0;
    }
    if (msg == WM_COMMAND) {
        UINT cmd = LOWORD(wParam);
        if (cmd != 0) dispatchMenuCmd(cmd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void ensureTrayWindowClass() {
    if (g_trayWndClass != 0) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = trayWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ZeraWebViewTrayHost";
    g_trayWndClass = RegisterClassExW(&wc);
}

static void destroyMenuEntry(int64_t id) {
    auto it = g_menus.find(id);
    if (it == g_menus.end()) return;
    MenuEntry* me = it->second.get();
    if (me) {
        for (UINT cmd : me->ownedCmdIds) {
            auto cit = g_menuCallbacks.find(cmd);
            if (cit != g_menuCallbacks.end()) {
                wvUnpin(rt().vm, cit->second);
                g_menuCallbacks.erase(cit);
            }
        }
        if (me->hmenu) {
            DestroyMenu(me->hmenu);
            me->hmenu = nullptr;
        }
    }
    g_menus.erase(it);
}

static void destroyTrayEntry(int64_t id) {
    auto it = g_trays.find(id);
    if (it == g_trays.end()) return;
    TrayEntry* te = it->second.get();
    if (te) {
        if (te->active) {
            Shell_NotifyIconW(NIM_DELETE, &te->nid);
            te->active = false;
        }
        wvUnpin(rt().vm, te->onClickPin);
        if (te->ownedIcon) {
            DestroyIcon(te->ownedIcon);
            te->ownedIcon = nullptr;
        }
        if (te->msgHwnd) {
            DestroyWindow(te->msgHwnd);
            te->msgHwnd = nullptr;
        }
    }
    g_trays.erase(it);
}

static std::vector<std::wstring> parseFilterString(zeraValue opts) {
    // Converts `filters: [ { name: "Images", extensions: ["png", "jpg"] } ]` into COMDLG_FILTERSPEC pairs.
    std::vector<std::wstring> out;
    if (!zera_isMap(opts)) return out;
    zeraValue filters = ZERA_NULL_VAL;
    if (!zera_mapGetStr(opts, "filters", &filters) || !zera_isArray(filters)) return out;
    int count = zera_arrayLength(filters);
    for (int i = 0; i < count; i++) {
        zeraValue item = zera_arrayGet(filters, i);
        if (!zera_isMap(item)) continue;
        std::string name = wvMapStr(item, "name", "Files");
        std::string spec;
        zeraValue exts = ZERA_NULL_VAL;
        if (zera_mapGetStr(item, "extensions", &exts) && zera_isArray(exts)) {
            int ec = zera_arrayLength(exts);
            for (int j = 0; j < ec; j++) {
                zeraValue ev = zera_arrayGet(exts, j);
                if (!zera_isString(ev)) continue;
                const char* es = zera_asCString(ev);
                if (!es || !*es) continue;
                if (!spec.empty()) spec.push_back(';');
                if (es[0] == '*') spec += es;
                else if (es[0] == '.') spec += std::string("*") + es;
                else spec += std::string("*.") + es;
            }
        }
        if (spec.empty()) spec = "*.*";
        out.push_back(wvUtf8ToWide(name));
        out.push_back(wvUtf8ToWide(spec));
    }
    return out;
}

static HWND resolveOwnerHwnd(zeraValue opts) {
    if (zera_isMap(opts)) {
        zeraValue wv = ZERA_NULL_VAL;
        if (zera_mapGetStr(opts, "window", &wv)) {
            int64_t id = 0;
            if (zera_isHandle(wv, kWinHandleTag)) {
                auto* box = static_cast<WinHandleBox*>(zera_asHandleData(wv));
                id = box ? box->id : 0;
            } else {
                zera_tryAsInt(wv, &id);
            }
            if (WinEntry* e = wvFindWindow(id)) return e->hwnd;
        }
    }
    return nullptr;
}

#endif // _WIN32

// ---------- Public Cleanup Hooks ----------

void wvCleanupAllMenus() {
#ifdef _WIN32
    std::vector<int64_t> ids;
    for (const auto& kv : g_menus) ids.push_back(kv.first);
    for (int64_t id : ids) destroyMenuEntry(id);
    g_menus.clear();
    g_menuCallbacks.clear();
#endif
}

void wvCleanupAllTrays() {
#ifdef _WIN32
    std::vector<int64_t> ids;
    for (const auto& kv : g_trays) ids.push_back(kv.first);
    for (int64_t id : ids) destroyTrayEntry(id);
    g_trays.clear();
#endif
}

bool wvHasActiveTrays() {
#ifdef _WIN32
    for (const auto& kv : g_trays) {
        if (kv.second && kv.second->active) return true;
    }
#endif
    return false;
}

void wvCleanupMutexes() {
#ifdef _WIN32
    for (HANDLE h : g_singleInstanceMutexes) {
        if (h) CloseHandle(h);
    }
    g_singleInstanceMutexes.clear();
#endif
}

// ---------- Dialogs ----------

static bool fnAlert(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "alert expects (title, message[, window]).");
    std::string title, msg;
    if (!wvExpectStrArg(vm, args[0], "alert(title)", title)) return false;
    if (!wvExpectStrArg(vm, args[1], "alert(message)", msg)) return false;
#ifdef _WIN32
    HWND owner = (argc >= 3 && zera_isMap(args[2])) ? resolveOwnerHwnd(args[2]) : nullptr;
    MessageBoxW(owner, wvUtf8ToWide(msg).c_str(), wvUtf8ToWide(title).c_str(), MB_OK | MB_ICONINFORMATION);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnConfirm(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "confirm expects (title, message[, opts]).");
    std::string title, msg;
    if (!wvExpectStrArg(vm, args[0], "confirm(title)", title)) return false;
    if (!wvExpectStrArg(vm, args[1], "confirm(message)", msg)) return false;
    bool res = false;
#ifdef _WIN32
    HWND owner = (argc >= 3) ? resolveOwnerHwnd(args[2]) : nullptr;
    int r = MessageBoxW(owner, wvUtf8ToWide(msg).c_str(), wvUtf8ToWide(title).c_str(), MB_YESNO | MB_ICONQUESTION);
    res = (r == IDYES);
#endif
    *out = zera_valBool(res);
    return true;
}

static bool fnMessageBox(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;
    std::string title   = wvMapStr(opts, "title", "Zera");
    std::string msg     = wvMapStr(opts, "message", "");
    std::string type    = wvMapStr(opts, "type", "info");
    std::string buttons = wvMapStr(opts, "buttons", "ok");

    std::string result = "ok";
#ifdef _WIN32
    UINT flags = 0;
    if      (type == "warning")  flags |= MB_ICONWARNING;
    else if (type == "error")    flags |= MB_ICONERROR;
    else if (type == "question") flags |= MB_ICONQUESTION;
    else                         flags |= MB_ICONINFORMATION;

    if      (buttons == "okCancel")     flags |= MB_OKCANCEL;
    else if (buttons == "yesNo")        flags |= MB_YESNO;
    else if (buttons == "yesNoCancel")  flags |= MB_YESNOCANCEL;
    else if (buttons == "retryCancel")  flags |= MB_RETRYCANCEL;
    else                                flags |= MB_OK;

    int r = MessageBoxW(resolveOwnerHwnd(opts), wvUtf8ToWide(msg).c_str(), wvUtf8ToWide(title).c_str(), flags);
    switch (r) {
        case IDYES:    result = "yes"; break;
        case IDNO:     result = "no"; break;
        case IDCANCEL: result = "cancel"; break;
        case IDRETRY:  result = "retry"; break;
        default:       result = "ok"; break;
    }
#endif
    *out = zera_valString(vm, result.data(), static_cast<int>(result.size()));
    return true;
}

static bool runFileDialog(zeraVM* vm, zeraValue opts, bool saveMode, bool multi, bool folder, zeraValue* out) {
#ifdef _WIN32
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileDialog* dlg = nullptr;
    HRESULT hr = saveMode
        ? CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_ALL, IID_IFileSaveDialog,
                           reinterpret_cast<void**>(&dlg))
        : CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog,
                           reinterpret_cast<void**>(&dlg));
    if (FAILED(hr) || !dlg) {
        *out = multi ? zera_valArray(vm) : ZERA_NULL_VAL;
        return true;
    }

    DWORD fos = 0;
    dlg->GetOptions(&fos);
    if (folder) fos |= FOS_PICKFOLDERS;
    if (multi && !saveMode) fos |= FOS_ALLOWMULTISELECT;
    fos |= FOS_FORCEFILESYSTEM;
    dlg->SetOptions(fos);

    std::string title = wvMapStr(opts, "title", "");
    if (!title.empty()) dlg->SetTitle(wvUtf8ToWide(title).c_str());

    std::string defName = wvMapStr(opts, "defaultName", "");
    if (!defName.empty()) dlg->SetFileName(wvUtf8ToWide(defName).c_str());

    std::string defDir = wvMapStr(opts, "defaultDir", "");
    if (!defDir.empty()) {
        IShellItem* dirItem = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(wvUtf8ToWide(defDir).c_str(), nullptr,
                                                   IID_PPV_ARGS(&dirItem))) && dirItem) {
            dlg->SetFolder(dirItem);
            dirItem->Release();
        }
    }

    std::vector<std::wstring> filterBuf = parseFilterString(opts);
    std::vector<COMDLG_FILTERSPEC> specs;
    for (size_t i = 0; i + 1 < filterBuf.size(); i += 2) {
        specs.push_back(COMDLG_FILTERSPEC{ filterBuf[i].c_str(), filterBuf[i + 1].c_str() });
    }
    if (!specs.empty() && !folder) {
        dlg->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());
    }

    HWND owner = resolveOwnerHwnd(opts);
    hr = dlg->Show(owner);
    if (FAILED(hr)) {
        dlg->Release();
        *out = multi ? zera_valArray(vm) : ZERA_NULL_VAL;
        return true;
    }

    if (multi && !saveMode) {
        zeraValue arr = zera_valArray(vm);
        zera_push(vm, arr);
        auto* openDlg = static_cast<IFileOpenDialog*>(dlg);
        IShellItemArray* items = nullptr;
        if (SUCCEEDED(openDlg->GetResults(&items)) && items) {
            DWORD count = 0;
            items->GetCount(&count);
            for (DWORD i = 0; i < count; i++) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(items->GetItemAt(i, &item)) && item) {
                    PWSTR wp = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wp)) && wp) {
                        std::string p = wvWideToUtf8(wp);
                        zeraValue sv = zera_valString(vm, p.data(), static_cast<int>(p.size()));
                        zera_push(vm, sv);
                        zera_arrayAppend(vm, arr, sv);
                        zera_pop(vm);
                        CoTaskMemFree(wp);
                    }
                    item->Release();
                }
            }
            items->Release();
        }
        zera_pop(vm);
        dlg->Release();
        *out = arr;
        return true;
    }

    IShellItem* item = nullptr;
    if (SUCCEEDED(dlg->GetResult(&item)) && item) {
        PWSTR wp = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wp)) && wp) {
            std::string p = wvWideToUtf8(wp);
            *out = zera_valString(vm, p.data(), static_cast<int>(p.size()));
            CoTaskMemFree(wp);
        } else {
            *out = ZERA_NULL_VAL;
        }
        item->Release();
    } else {
        *out = ZERA_NULL_VAL;
    }
    dlg->Release();
    return true;
#else
    (void)opts; (void)saveMode; (void)folder;
    *out = multi ? zera_valArray(vm) : ZERA_NULL_VAL;
    return true;
#endif
}

static bool fnOpenFile(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;
    return runFileDialog(vm, opts, false, false, false, out);
}

static bool fnOpenFiles(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;
    return runFileDialog(vm, opts, false, true, false, out);
}

static bool fnSaveFile(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;
    return runFileDialog(vm, opts, true, false, false, out);
}

static bool fnPickFolder(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;
    return runFileDialog(vm, opts, false, false, true, out);
}

static bool fnPickColor(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
#ifdef _WIN32
    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;
    static COLORREF custColors[16] = {};
    COLORREF init = RGB(255, 255, 255);
    std::string hex = wvMapStr(opts, "initial", "");
    if (hex.size() >= 7 && hex[0] == '#') {
        unsigned int r = 255, g = 255, b = 255;
        if (std::sscanf(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) == 3) {
            init = RGB(r, g, b);
        }
    }
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = resolveOwnerHwnd(opts);
    cc.rgbResult = init;
    cc.lpCustColors = custColors;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&cc)) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "#%02x%02x%02x",
                      GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult));
        *out = zera_valCString(vm, buf);
        return true;
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

// ---------- Menus ----------

static void menuHandleFinalizer(zeraVM* /*vm*/, void* data) {
    auto* box = static_cast<MenuHandleBox*>(data);
    if (!box) return;
#ifdef _WIN32
    destroyMenuEntry(box->id);
#endif
    delete box;
}

static MenuEntry* requireMenu(zeraVM* vm, zeraValue v, const char* fn) {
    int64_t id = 0;
    if (zera_isHandle(v, kMenuHandleTag)) {
        auto* box = static_cast<MenuHandleBox*>(zera_asHandleData(v));
        id = box ? box->id : 0;
    } else if (!zera_tryAsInt(v, &id)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s expects Menu handle.", fn);
        return nullptr;
    }
    auto it = g_menus.find(id);
    if (it == g_menus.end() || !it->second) {
        zera_throwError(vm, ZERA_ERR_RUNTIME, "%s: menu has been destroyed.", fn);
        return nullptr;
    }
    return it->second.get();
}

static bool fnMenuCreate(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    wvEnsureRuntime(vm);
    auto entry = std::make_unique<MenuEntry>();
    entry->id = rt().nextId++;
    entry->hmenu = CreatePopupMenu();
    int64_t id = entry->id;
    g_menus[id] = std::move(entry);

    auto* box = new MenuHandleBox{ id };
    zeraValue handle = zera_valHandle(vm, box, kMenuHandleTag, menuHandleFinalizer);
    zera_push(vm, handle);
    zeraValue info = zera_valMap(vm);
    zera_push(vm, info);
    zera_mapSetStr(vm, info, "id", zera_valInt(vm, id));
    zera_mapSetStr(vm, info, "handle", handle);
    zera_pop(vm);
    zera_pop(vm);
    *out = info;
    return true;
}

static bool fnMenuAddItem(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3 || !zera_isCallable(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "addItem expects (menu, label, callback).");
    }
    MenuEntry* me = requireMenu(vm, args[0], "addItem");
    if (!me) return false;
    std::string label;
    if (!wvExpectStrArg(vm, args[1], "addItem(label)", label)) return false;

    UINT cmd = g_nextMenuCmd++;
    g_menuCallbacks[cmd] = wvPin(vm, args[2]);
    me->ownedCmdIds.push_back(cmd);
    AppendMenuW(me->hmenu, MF_STRING, cmd, wvUtf8ToWide(label).c_str());
    *out = zera_valInt(vm, static_cast<int64_t>(cmd));
    return true;
}

static bool fnMenuAddCheckItem(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 4 || !zera_isBool(args[2]) || !zera_isCallable(args[3])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "addCheckItem expects (menu, label, checked, callback).");
    }
    MenuEntry* me = requireMenu(vm, args[0], "addCheckItem");
    if (!me) return false;
    std::string label;
    if (!wvExpectStrArg(vm, args[1], "addCheckItem(label)", label)) return false;
    bool checked = zera_asBool(args[2]);

    UINT cmd = g_nextMenuCmd++;
    g_menuCallbacks[cmd] = wvPin(vm, args[3]);
    me->ownedCmdIds.push_back(cmd);
    AppendMenuW(me->hmenu, MF_STRING | (checked ? MF_CHECKED : MF_UNCHECKED),
                cmd, wvUtf8ToWide(label).c_str());
    *out = zera_valInt(vm, static_cast<int64_t>(cmd));
    return true;
}

static bool fnMenuSetChecked(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3 || !zera_isBool(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setChecked expects (menu, itemId, Bool).");
    }
    MenuEntry* me = requireMenu(vm, args[0], "setChecked");
    if (!me) return false;
    int64_t cmd = 0;
    if (!wvExpectIntArg(vm, args[1], "setChecked(itemId)", &cmd)) return false;
    bool checked = zera_asBool(args[2]);
    CheckMenuItem(me->hmenu, static_cast<UINT>(cmd), MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnMenuAddSeparator(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    MenuEntry* me = requireMenu(vm, args[0], "addSeparator");
    if (!me) return false;
    AppendMenuW(me->hmenu, MF_SEPARATOR, 0, nullptr);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnMenuAddSubmenu(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "addSubmenu expects (menu, label, submenu).");
    MenuEntry* parent = requireMenu(vm, args[0], "addSubmenu");
    if (!parent) return false;
    std::string label;
    if (!wvExpectStrArg(vm, args[1], "addSubmenu(label)", label)) return false;
    MenuEntry* child = requireMenu(vm, args[2], "addSubmenu(submenu)");
    if (!child) return false;

    AppendMenuW(parent->hmenu, MF_POPUP, reinterpret_cast<UINT_PTR>(child->hmenu),
                wvUtf8ToWide(label).c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnMenuPopup(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    MenuEntry* me = requireMenu(vm, args[0], "popup");
    if (!me) return false;
    HWND owner = GetActiveWindow();
    if (argc >= 2 && !zera_isNull(args[1])) {
        int64_t wid = 0;
        if (zera_isHandle(args[1], kWinHandleTag)) {
            auto* box = static_cast<WinHandleBox*>(zera_asHandleData(args[1]));
            wid = box ? box->id : 0;
        } else {
            zera_tryAsInt(args[1], &wid);
        }
        if (WinEntry* e = wvFindWindow(wid)) owner = e->hwnd;
    }
    POINT pt{};
    GetCursorPos(&pt);
    if (owner) SetForegroundWindow(owner);
    UINT cmd = static_cast<UINT>(TrackPopupMenu(
        me->hmenu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        pt.x, pt.y, 0, owner ? owner : GetDesktopWindow(), nullptr));
    if (cmd != 0) dispatchMenuCmd(cmd);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnMenuDestroy(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "menuDestroy expects menu.");
    int64_t id = 0;
    if (zera_isHandle(args[0], kMenuHandleTag)) {
        auto* box = static_cast<MenuHandleBox*>(zera_asHandleData(args[0]));
        id = box ? box->id : 0;
    } else if (!wvExpectIntArg(vm, args[0], "menuDestroy", &id)) {
        return false;
    }
    destroyMenuEntry(id);
    *out = ZERA_NULL_VAL;
    return true;
}

// ---------- System Tray ----------

static void trayHandleFinalizer(zeraVM* /*vm*/, void* data) {
    auto* box = static_cast<TrayHandleBox*>(data);
    if (!box) return;
    destroyTrayEntry(box->id);
    delete box;
}

static TrayEntry* requireTray(zeraVM* vm, zeraValue v, const char* fn) {
    int64_t id = 0;
    if (zera_isHandle(v, kTrayHandleTag)) {
        auto* box = static_cast<TrayHandleBox*>(zera_asHandleData(v));
        id = box ? box->id : 0;
    } else if (!zera_tryAsInt(v, &id)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s expects Tray handle.", fn);
        return nullptr;
    }
    auto it = g_trays.find(id);
    if (it == g_trays.end() || !it->second || !it->second->active) {
        zera_throwError(vm, ZERA_ERR_RUNTIME, "%s: tray icon has been destroyed.", fn);
        return nullptr;
    }
    return it->second.get();
}

static bool fnTrayCreate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    wvEnsureRuntime(vm);
    ensureTrayWindowClass();

    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;
    std::string tooltip = wvMapStr(opts, "tooltip", "Zera App");
    std::string iconPath = wvMapStr(opts, "icon", "");

    auto te = std::make_unique<TrayEntry>();
    te->id = rt().nextId++;
    te->tooltip = tooltip;

    te->msgHwnd = CreateWindowExW(
        0, L"ZeraWebViewTrayHost", L"ZeraTray", 0, 0, 0, 0, 0,
        HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(te->msgHwnd, GWLP_USERDATA, static_cast<LONG_PTR>(te->id));

    if (!iconPath.empty()) {
        te->ownedIcon = static_cast<HICON>(LoadImageW(
            nullptr, wvUtf8ToWide(iconPath).c_str(), IMAGE_ICON, 0, 0,
            LR_LOADFROMFILE | LR_DEFAULTSIZE));
        te->hicon = te->ownedIcon;
    }
    if (!te->hicon) {
        te->hicon = LoadIconW(nullptr, IDI_APPLICATION);
    }

    te->nid.cbSize = sizeof(NOTIFYICONDATAW);
    te->nid.hWnd = te->msgHwnd;
    te->nid.uID = kTrayCmdIdBase;
    te->nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    te->nid.uCallbackMessage = kTrayCallbackMsg;
    te->nid.hIcon = te->hicon;
    std::wstring wt = wvUtf8ToWide(tooltip);
    std::wcsncpy(te->nid.szTip, wt.c_str(), _countof(te->nid.szTip) - 1);

    Shell_NotifyIconW(NIM_ADD, &te->nid);
    te->active = true;

    int64_t id = te->id;
    g_trays[id] = std::move(te);

    auto* box = new TrayHandleBox{ id };
    zeraValue handle = zera_valHandle(vm, box, kTrayHandleTag, trayHandleFinalizer);
    zera_push(vm, handle);
    zeraValue info = zera_valMap(vm);
    zera_push(vm, info);
    zera_mapSetStr(vm, info, "id", zera_valInt(vm, id));
    zera_mapSetStr(vm, info, "handle", handle);
    zera_pop(vm);
    zera_pop(vm);
    *out = info;
    return true;
}

static bool fnTraySetIcon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setIcon expects (tray, path).");
    TrayEntry* te = requireTray(vm, args[0], "tray.setIcon");
    if (!te) return false;
    std::string path;
    if (!wvExpectStrArg(vm, args[1], "tray.setIcon", path)) return false;

    HICON hIcon = static_cast<HICON>(LoadImageW(
        nullptr, wvUtf8ToWide(path).c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
    if (!hIcon) return zera_throwError(vm, ZERA_ERR_RUNTIME, "Failed to load tray icon: %s", path.c_str());

    if (te->ownedIcon) DestroyIcon(te->ownedIcon);
    te->ownedIcon = hIcon;
    te->hicon = hIcon;
    te->nid.uFlags = NIF_ICON;
    te->nid.hIcon = hIcon;
    Shell_NotifyIconW(NIM_MODIFY, &te->nid);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnTraySetTooltip(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setTooltip expects (tray, text).");
    TrayEntry* te = requireTray(vm, args[0], "tray.setTooltip");
    if (!te) return false;
    std::string tip;
    if (!wvExpectStrArg(vm, args[1], "tray.setTooltip", tip)) return false;
    te->tooltip = tip;
    te->nid.uFlags = NIF_TIP;
    std::memset(te->nid.szTip, 0, sizeof(te->nid.szTip));
    std::wcsncpy(te->nid.szTip, wvUtf8ToWide(tip).c_str(), _countof(te->nid.szTip) - 1);
    Shell_NotifyIconW(NIM_MODIFY, &te->nid);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnTraySetMenu(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setMenu expects (tray, menuOrNull).");
    TrayEntry* te = requireTray(vm, args[0], "tray.setMenu");
    if (!te) return false;
    if (zera_isNull(args[1])) {
        te->menuId = 0;
    } else {
        MenuEntry* me = requireMenu(vm, args[1], "tray.setMenu");
        if (!me) return false;
        te->menuId = me->id;
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnTrayOnClick(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "onClick expects (tray, fnOrNull).");
    TrayEntry* te = requireTray(vm, args[0], "tray.onClick");
    if (!te) return false;
    if (!zera_isNull(args[1]) && !zera_isCallable(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "onClick expects function or Null.");
    }
    wvReplacePin(vm, te->onClickPin, args[1]);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnTrayNotify(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "tray.notify expects (tray, title, message).");
    TrayEntry* te = requireTray(vm, args[0], "tray.notify");
    if (!te) return false;
    std::string title, msg;
    if (!wvExpectStrArg(vm, args[1], "tray.notify(title)", title)) return false;
    if (!wvExpectStrArg(vm, args[2], "tray.notify(message)", msg)) return false;

    te->nid.uFlags = NIF_INFO;
    std::memset(te->nid.szInfoTitle, 0, sizeof(te->nid.szInfoTitle));
    std::memset(te->nid.szInfo, 0, sizeof(te->nid.szInfo));
    std::wcsncpy(te->nid.szInfoTitle, wvUtf8ToWide(title).c_str(), _countof(te->nid.szInfoTitle) - 1);
    std::wcsncpy(te->nid.szInfo, wvUtf8ToWide(msg).c_str(), _countof(te->nid.szInfo) - 1);
    te->nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &te->nid);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnTrayDestroy(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "tray.destroy expects tray.");
    int64_t id = 0;
    if (zera_isHandle(args[0], kTrayHandleTag)) {
        auto* box = static_cast<TrayHandleBox*>(zera_asHandleData(args[0]));
        id = box ? box->id : 0;
    } else if (!wvExpectIntArg(vm, args[0], "tray.destroy", &id)) {
        return false;
    }
    destroyTrayEntry(id);
    *out = ZERA_NULL_VAL;
    return true;
}

// ---------- Desktop Notification & Single Instance ----------

static bool fnNotify(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "notify expects (title, body).");
    std::string title, body;
    if (!wvExpectStrArg(vm, args[0], "notify(title)", title)) return false;
    if (!wvExpectStrArg(vm, args[1], "notify(body)", body)) return false;

    // If an active tray icon exists, deliver via its Shell_NotifyIcon balloon; else spawn transient notification.
    if (!g_trays.empty()) {
        TrayEntry* te = g_trays.begin()->second.get();
        if (te && te->active) {
            te->nid.uFlags = NIF_INFO;
            std::memset(te->nid.szInfoTitle, 0, sizeof(te->nid.szInfoTitle));
            std::memset(te->nid.szInfo, 0, sizeof(te->nid.szInfo));
            std::wcsncpy(te->nid.szInfoTitle, wvUtf8ToWide(title).c_str(), _countof(te->nid.szInfoTitle) - 1);
            std::wcsncpy(te->nid.szInfo, wvUtf8ToWide(body).c_str(), _countof(te->nid.szInfo) - 1);
            te->nid.dwInfoFlags = NIIF_INFO;
            Shell_NotifyIconW(NIM_MODIFY, &te->nid);
            *out = zera_valBool(true);
            return true;
        }
    }

    ensureTrayWindowClass();
    HWND h = CreateWindowExW(0, L"ZeraWebViewTrayHost", L"ZeraNotify", 0, 0, 0, 0, 0,
                             HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = h;
    nid.uID = 9001;
    nid.uFlags = NIF_ICON | NIF_INFO;
    nid.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    std::wcsncpy(nid.szInfoTitle, wvUtf8ToWide(title).c_str(), _countof(nid.szInfoTitle) - 1);
    std::wcsncpy(nid.szInfo, wvUtf8ToWide(body).c_str(), _countof(nid.szInfo) - 1);
    nid.dwInfoFlags = NIIF_INFO;
    BOOL added = Shell_NotifyIconW(NIM_ADD, &nid);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    if (h) DestroyWindow(h);
    *out = zera_valBool(added != FALSE);
    return true;
}

static bool fnRequestSingleInstance(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "requestSingleInstance expects (appId).");
    std::string appId;
    if (!wvExpectStrArg(vm, args[0], "requestSingleInstance", appId)) return false;

    std::string mutexName = "Local\\ZeraWebView_" + appId;
    HANDLE h = CreateMutexW(nullptr, FALSE, wvUtf8ToWide(mutexName).c_str());
    bool alreadyExists = (h != nullptr && GetLastError() == ERROR_ALREADY_EXISTS);
    if (alreadyExists) {
        if (h) CloseHandle(h);
        *out = zera_valBool(false);
        return true;
    }
    if (h) g_singleInstanceMutexes.push_back(h);
    *out = zera_valBool(true);
    return true;
}

static bool fnFocusWindow(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "focusWindow expects (title).");
    std::string title;
    if (!wvExpectStrArg(vm, args[0], "focusWindow", title)) return false;

    HWND h = FindWindowW(nullptr, wvUtf8ToWide(title).c_str());
    bool found = (h != nullptr);
    if (h) {
        if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
        ShowWindow(h, SW_SHOW);
        SetForegroundWindow(h);
    }
    *out = zera_valBool(found);
    return true;
}

void wvRegisterOsUiFns(std::vector<zeraModuleEntry>& out) {
    auto add = [&](const char* name, zeraBuiltinFn fn, int arity) {
        out.push_back(zeraModuleEntry{ name, arity, fn, false, ZERA_NULL_VAL });
    };
    add("alert",                 fnAlert,                 -1);
    add("confirm",               fnConfirm,               -1);
    add("messageBox",            fnMessageBox,            -1);
    add("openFile",              fnOpenFile,              -1);
    add("openFiles",             fnOpenFiles,             -1);
    add("saveFile",              fnSaveFile,              -1);
    add("pickFolder",            fnPickFolder,            -1);
    add("pickColor",             fnPickColor,             -1);
    add("menuCreate",            fnMenuCreate,             0);
    add("menuAddItem",           fnMenuAddItem,            3);
    add("menuAddCheckItem",      fnMenuAddCheckItem,       4);
    add("menuSetChecked",        fnMenuSetChecked,         3);
    add("menuAddSeparator",      fnMenuAddSeparator,       1);
    add("menuAddSubmenu",        fnMenuAddSubmenu,         3);
    add("menuPopup",             fnMenuPopup,             -1);
    add("menuDestroy",           fnMenuDestroy,            1);
    add("trayCreate",            fnTrayCreate,            -1);
    add("traySetIcon",           fnTraySetIcon,            2);
    add("traySetTooltip",        fnTraySetTooltip,         2);
    add("traySetMenu",           fnTraySetMenu,            2);
    add("trayOnClick",           fnTrayOnClick,            2);
    add("trayNotify",            fnTrayNotify,             3);
    add("trayDestroy",           fnTrayDestroy,            1);
    add("notify",                fnNotify,                 2);
    add("requestSingleInstance", fnRequestSingleInstance,  1);
    add("focusWindow",           fnFocusWindow,            1);
}

} // namespace zwv
