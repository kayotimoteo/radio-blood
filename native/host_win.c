// Windows bridge for Radio Blood: live audio through Media Foundation and HTTPS through WinHTTP.
//
// Both use the operating system's own codecs, TLS stack and proxy settings. Nothing here calls back
// into Blood: the UI thread starts work and polls for the result.
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <winhttp.h>
#include <mfapi.h>
#include <mfplay.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static HWND g_window;

// Rectangles in logical points. Negative x is relative to the right edge.
static float g_caption_height;
static float g_caption_controls[20];

void radio_set_caption_layout(float height, const float *controls, size_t count) {
    if (count != ARRAYSIZE(g_caption_controls)) return;
    memcpy(g_caption_controls, controls, sizeof(g_caption_controls));
    g_caption_height = height;
}

static LRESULT caption_hit(POINT cursor, RECT client, UINT dpi) {
    if (!PtInRect(&client, cursor)) return HTCLIENT;
    float scale = dpi / 96.0f;
    float y = cursor.y / scale;
    if (y >= g_caption_height) return HTCLIENT;
    for (size_t i = 0; i < ARRAYSIZE(g_caption_controls); i += 4) {
        const float *rect = &g_caption_controls[i];
        LONG origin = rect[0] < 0 ? client.right : 0;
        float x = (cursor.x - origin) / scale;
        if (x >= rect[0] && x < rect[0] + rect[2] && y >= rect[1] && y < rect[1] + rect[3])
            return HTCLIENT;
    }
    return HTCAPTION;
}

static LRESULT CALLBACK window_frame(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
    UINT_PTR id, DWORD_PTR data) {
    switch (message) {
        case WM_NCCALCSIZE:
            if (wparam && IsZoomed(window)) {
                MONITORINFO monitor = { .cbSize = sizeof(monitor) };
                // Keep the maximized client area within the desktop work area.
                if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                    ((NCCALCSIZE_PARAMS *)lparam)->rgrc[0] = monitor.rcWork;
                }
            }
            return 0;
        case WM_NCHITTEST: {
            POINT cursor = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
            ScreenToClient(window, &cursor);
            UINT dpi = GetDpiForWindow(window);
            RECT client;
            GetClientRect(window, &client);
            if (!IsZoomed(window)) {
                int padding = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                int border_x = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + padding;
                int border_y = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + padding;
                bool left = cursor.x < border_x;
                bool right = cursor.x >= client.right - border_x;
                if (cursor.y < border_y) return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
                if (cursor.y >= client.bottom - border_y)
                    return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
                if (left) return HTLEFT;
                if (right) return HTRIGHT;
            }
            return caption_hit(cursor, client, dpi);
        }
        case WM_NCDESTROY:
            g_window = NULL;
            g_caption_height = 0;
            RemoveWindowSubclass(window, window_frame, id);
            break;
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

static BOOL CALLBACK configure_window(HWND window, LPARAM ignored) {
    // The window is still hidden here, so its title tells it apart from helper windows.
    WCHAR title[32];
    if (GetWindow(window, GW_OWNER) || !GetWindowTextW(window, title, ARRAYSIZE(title))
        || wcscmp(title, L"Radio Blood") != 0) return TRUE;
    if (!SetWindowSubclass(window, window_frame, 1, 0)) return TRUE;
    g_window = window;
    SetWindowPos(window, NULL, 0, 0, 0, 0,
        SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    HINSTANCE module = GetModuleHandleW(NULL);
    // The build embeds the ICO as resource group 101. LR_SHARED keeps it alive for the window.
    LPCWSTR icon = MAKEINTRESOURCEW(101);
    HICON large_icon = LoadImageW(module, icon, IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    HICON small_icon = LoadImageW(module, icon, IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (large_icon) SendMessageW(window, WM_SETICON, ICON_BIG, (LPARAM)large_icon);
    if (small_icon) SendMessageW(window, WM_SETICON, ICON_SMALL, (LPARAM)small_icon);
    return FALSE;
}

int32_t radio_configure_window(void) {
    EnumThreadWindows(GetCurrentThreadId(), configure_window, 0);
    return g_window != NULL;
}

int32_t radio_window_maximized(void) {
    return g_window && IsZoomed(g_window);
}

void radio_window_action(int32_t action) {
    if (!g_window) return;
    switch (action) {
        case 1: PostMessageW(g_window, WM_SYSCOMMAND, SC_MINIMIZE, 0); break;
        case 2: PostMessageW(g_window, WM_SYSCOMMAND, IsZoomed(g_window) ? SC_RESTORE : SC_MAXIMIZE, 0); break;
        case 3: PostMessageW(g_window, WM_CLOSE, 0, 0); break;
    }
}

// 0 while minimized, 1 when the user turned animations off in Windows, 2 otherwise.
uint32_t radio_motion(void) {
    if (g_window && IsIconic(g_window)) return 0;
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    return animate ? 2 : 1;
}

// ---------------------------------------------------------------------------------------------
// HTTP: a fixed table of one-shot GET requests, each on its own thread.
// ---------------------------------------------------------------------------------------------

#define HTTP_SLOTS 16
#define HTTP_MAX_BYTES (8u * 1024u * 1024u)
#define URL_CAP 2048

enum { JOB_FREE, JOB_PENDING, JOB_DONE, JOB_FAILED };

typedef struct {
    _Atomic int state;
    WCHAR url[URL_CAP];
    uint8_t *data;
    size_t len;
} HttpJob;

static HttpJob g_jobs[HTTP_SLOTS];

static bool widen(const uint8_t *s, size_t n, WCHAR *out, int cap) {
    if (n == 0 || n >= (size_t)cap) return false;
    int w = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)s, (int)n, out, cap - 1);
    if (w <= 0) return false;
    out[w] = 0;
    return true;
}

static bool http_read_all(HINTERNET req, HttpJob *job) {
    size_t cap = 0;
    for (;;) {
        DWORD avail = 0, got = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) return false;
        if (avail == 0) return true;
        if (job->len + avail > HTTP_MAX_BYTES) return false;
        if (job->len + avail > cap) {
            cap = (job->len + avail) * 2;
            uint8_t *grown = realloc(job->data, cap);
            if (!grown) return false;
            job->data = grown;
        }
        if (!WinHttpReadData(req, job->data + job->len, avail, &got)) return false;
        if (got == 0) return true;
        job->len += got;
    }
}

static bool http_get(HttpJob *job) {
    WCHAR host[256], path[URL_CAP];
    URL_COMPONENTS u = {
        .dwStructSize = sizeof u,
        .lpszHostName = host, .dwHostNameLength = ARRAYSIZE(host),
        .lpszUrlPath = path, .dwUrlPathLength = ARRAYSIZE(path),
    };
    if (!WinHttpCrackUrl(job->url, 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return false;

    bool ok = false;
    HINTERNET ses = WinHttpOpen(L"RadioBlood/0.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    HINTERNET con = ses ? WinHttpConnect(ses, host, u.nPort, 0) : NULL;
    HINTERNET req = con ? WinHttpOpenRequest(con, L"GET", path, NULL, NULL, NULL, WINHTTP_FLAG_SECURE) : NULL;
    if (req) {
        WinHttpSetTimeouts(req, 8000, 8000, 8000, 10000);
        DWORD status = 0, size = sizeof status;
        ok = WinHttpSendRequest(req, NULL, 0, NULL, 0, 0, 0)
            && WinHttpReceiveResponse(req, NULL)
            && WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &size, NULL)
            && status == 200
            && http_read_all(req, job);
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    if (ses) WinHttpCloseHandle(ses);
    return ok;
}

static DWORD WINAPI http_thread(void *arg) {
    HttpJob *job = arg;
    atomic_store(&job->state, http_get(job) ? JOB_DONE : JOB_FAILED);
    return 0;
}

// Starts a GET. Returns a slot, or -1 when the URL is invalid or every slot is busy.
int32_t radio_http_begin(const uint8_t *url, size_t url_len) {
    for (int32_t i = 0; i < HTTP_SLOTS; i++) {
        HttpJob *job = &g_jobs[i];
        if (atomic_load(&job->state) != JOB_FREE) continue;
        if (!widen(url, url_len, job->url, URL_CAP)) return -1;
        job->data = NULL;
        job->len = 0;
        atomic_store(&job->state, JOB_PENDING);
        HANDLE t = CreateThread(NULL, 0, http_thread, job, 0, NULL);
        if (!t) {
            atomic_store(&job->state, JOB_FREE);
            return -1;
        }
        CloseHandle(t);
        return i;
    }
    return -1;
}

// -1 while pending, -2 after a failure, otherwise the body length.
int64_t radio_http_poll(int32_t slot) {
    if (slot < 0 || slot >= HTTP_SLOTS) return -2;
    switch (atomic_load(&g_jobs[slot].state)) {
    case JOB_PENDING: return -1;
    case JOB_DONE: return (int64_t)g_jobs[slot].len;
    default: return -2;
    }
}

// Copies the body into `out` and frees the slot. Call it once after a poll that isn't pending.
size_t radio_http_take(int32_t slot, uint8_t *out, size_t cap) {
    if (slot < 0 || slot >= HTTP_SLOTS) return 0;
    HttpJob *job = &g_jobs[slot];
    int state = atomic_load(&job->state);
    if (state != JOB_DONE && state != JOB_FAILED) return 0;
    size_t n = state == JOB_DONE ? (job->len < cap ? job->len : cap) : 0;
    if (n) memcpy(out, job->data, n);
    free(job->data);
    job->data = NULL;
    job->len = 0;
    atomic_store(&job->state, JOB_FREE);
    return n;
}

// ---------------------------------------------------------------------------------------------
// Audio: one live stream at a time, each owned by its own thread.
//
// Media Foundation can block for many seconds when the network stalls, even while closing a stream.
// The UI thread therefore never calls it: it only sets flags here and reads the state back.
// ---------------------------------------------------------------------------------------------

enum { AUDIO_STOPPED, AUDIO_CONNECTING, AUDIO_PLAYING, AUDIO_FAILED, AUDIO_BUFFERING };

// Silence this long is reported as buffering, and then as a dropped connection.
#define STALL_MS 1500
#define DROPPED_MS 6000

typedef struct {
    IMFPMediaPlayerCallback iface;
    // Held by the UI thread, the stream's thread and the player. The last one out frees it.
    _Atomic long refs;
    _Atomic uint32_t state;
    // When the playback position last moved, in GetTickCount64 time.
    _Atomic uint64_t moved_at;
    _Atomic float volume;
    _Atomic bool stop;
    // Results of the asynchronous open, on their way from the callback to the stream's thread.
    _Atomic(IMFPMediaItem *) opened;
    _Atomic bool ready;
    HANDLE wake;
    WCHAR url[URL_CAP];
} Stream;

static Stream *g_stream;

static HRESULT STDMETHODCALLTYPE ev_query(IMFPMediaPlayerCallback *self, REFIID iid, void **out) {
    if (IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IMFPMediaPlayerCallback)) {
        *out = self;
        self->lpVtbl->AddRef(self);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE ev_addref(IMFPMediaPlayerCallback *self) {
    return (ULONG)(atomic_fetch_add(&((Stream *)self)->refs, 1) + 1);
}

static ULONG STDMETHODCALLTYPE ev_release(IMFPMediaPlayerCallback *self) {
    Stream *st = (Stream *)self;
    long left = atomic_fetch_sub(&st->refs, 1) - 1;
    if (left == 0) {
        IMFPMediaItem *item = atomic_load(&st->opened);
        if (item) IMFPMediaItem_Release(item);
        CloseHandle(st->wake);
        free(st);
    }
    return (ULONG)left;
}

static void STDMETHODCALLTYPE ev_event(IMFPMediaPlayerCallback *self, MFP_EVENT_HEADER *e) {
    Stream *st = (Stream *)self;
    if (FAILED(e->hrEvent) || e->eEventType == MFP_EVENT_TYPE_ERROR || e->eEventType == MFP_EVENT_TYPE_PLAYBACK_ENDED) {
        // A live stream never ends by itself, so "ended" is a dropped connection.
        atomic_store(&st->state, AUDIO_FAILED);
    } else if (e->eEventType == MFP_EVENT_TYPE_MEDIAITEM_CREATED) {
        IMFPMediaItem *item = ((MFP_MEDIAITEM_CREATED_EVENT *)e)->pMediaItem;
        if (item) {
            IMFPMediaItem_AddRef(item);
            item = atomic_exchange(&st->opened, item);
            if (item) IMFPMediaItem_Release(item);
        }
    } else if (e->eEventType == MFP_EVENT_TYPE_MEDIAITEM_SET) {
        atomic_store(&st->ready, true);
    }
    SetEvent(st->wake);
}

static IMFPMediaPlayerCallbackVtbl g_events_vtbl = { ev_query, ev_addref, ev_release, ev_event };

static HRESULT stream_run(Stream *st, IMFPMediaPlayer *player) {
    HRESULT hr = IMFPMediaPlayer_CreateMediaItemFromURL(player, st->url, FALSE, 0, NULL);
    float volume = -1.0f;
    int64_t position = 0;
    bool started = false;
    while (SUCCEEDED(hr) && !atomic_load(&st->stop) && atomic_load(&st->state) != AUDIO_FAILED) {
        IMFPMediaItem *item = atomic_exchange(&st->opened, NULL);
        if (item) {
            hr = IMFPMediaPlayer_SetMediaItem(player, item);
            IMFPMediaItem_Release(item);
        }
        if (SUCCEEDED(hr) && atomic_exchange(&st->ready, false)) {
            hr = IMFPMediaPlayer_Play(player);
            started = true;
        }
        if (SUCCEEDED(hr) && started) {
            float wanted = atomic_load(&st->volume);
            if (wanted != volume && SUCCEEDED(IMFPMediaPlayer_SetVolume(player, wanted))) volume = wanted;
            // Only a moving position proves there is sound.
            PROPVARIANT at;
            PropVariantInit(&at);
            if (SUCCEEDED(IMFPMediaPlayer_GetPosition(player, &MFP_POSITIONTYPE_100NS, &at))
                && (int64_t)at.uhVal.QuadPart != position) {
                position = (int64_t)at.uhVal.QuadPart;
                atomic_store(&st->moved_at, GetTickCount64());
                uint32_t connecting = AUDIO_CONNECTING;
                atomic_compare_exchange_strong(&st->state, &connecting, AUDIO_PLAYING);
            }
            PropVariantClear(&at);
        }
        if (SUCCEEDED(hr)) WaitForSingleObject(st->wake, 200);
    }
    return hr;
}

static DWORD WINAPI stream_thread(void *arg) {
    Stream *st = arg;
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMFPMediaPlayer *player = NULL;
    HRESULT hr = MFPCreateMediaPlayer(NULL, FALSE, MFP_OPTION_FREE_THREADED_CALLBACK, &st->iface, NULL, &player);
    if (SUCCEEDED(hr)) hr = stream_run(st, player);
    if (FAILED(hr)) atomic_store(&st->state, AUDIO_FAILED);
    if (player) {
        IMFPMediaPlayer_Shutdown(player);
        IMFPMediaPlayer_Release(player);
    }
    if (SUCCEEDED(com)) CoUninitialize();
    st->iface.lpVtbl->Release(&st->iface);
    return 0;
}

// Tells the stream to close and forgets it. Its thread cleans up, however long that takes.
void radio_audio_stop(void) {
    Stream *st = g_stream;
    if (!st) return;
    g_stream = NULL;
    atomic_store(&st->stop, true);
    SetEvent(st->wake);
    st->iface.lpVtbl->Release(&st->iface);
}

void radio_audio_set_volume(float volume) {
    if (!g_stream) return;
    atomic_store(&g_stream->volume, volume);
    SetEvent(g_stream->wake);
}

// Starts opening `url` at the live edge, replacing any stream already open. Returns 0 on success.
int32_t radio_audio_play(const uint8_t *url, size_t url_len, float volume) {
    radio_audio_stop();
    Stream *st = calloc(1, sizeof *st);
    if (!st) return -1;
    st->iface.lpVtbl = &g_events_vtbl;
    atomic_store(&st->refs, 1);
    atomic_store(&st->state, AUDIO_CONNECTING);
    atomic_store(&st->volume, volume);
    st->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_stream = st;
    if (st->wake && widen(url, url_len, st->url, URL_CAP)) {
        st->iface.lpVtbl->AddRef(&st->iface);
        HANDLE t = CreateThread(NULL, 0, stream_thread, st, 0, NULL);
        if (t) {
            CloseHandle(t);
            return 0;
        }
        st->iface.lpVtbl->Release(&st->iface);
    }
    atomic_store(&st->state, AUDIO_FAILED);
    return -1;
}

// Judges silence from this side, so it is noticed even when the stream's own thread is stuck.
uint32_t radio_audio_state(void) {
    if (!g_stream) return AUDIO_STOPPED;
    uint32_t state = atomic_load(&g_stream->state);
    if (state != AUDIO_PLAYING) return state;
    uint64_t moved_at = atomic_load(&g_stream->moved_at), now = GetTickCount64();
    uint64_t silent = now > moved_at ? now - moved_at : 0;
    return silent > DROPPED_MS ? AUDIO_FAILED : silent > STALL_MS ? AUDIO_BUFFERING : AUDIO_PLAYING;
}

// ---------------------------------------------------------------------------------------------

// Writes the directory of the running .exe as UTF-8, without a trailing separator.
size_t radio_exe_dir(uint8_t *out, size_t cap) {
    WCHAR path[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (n == 0 || n >= ARRAYSIZE(path)) return 0;
    while (n > 0 && path[n - 1] != L'\\') n--;
    if (n > 0) n--;
    int w = WideCharToMultiByte(CP_UTF8, 0, path, (int)n, (char *)out, (int)cap, NULL, NULL);
    return w > 0 ? (size_t)w : 0;
}
