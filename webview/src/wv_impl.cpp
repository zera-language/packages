// Isolates the heavy header-only webview.h / WebView2 COM implementation into
// its own translation unit so incremental builds of wv_*.cpp stay fast.
#define WEBVIEW_STATIC
#include "vendor/webview.h"
