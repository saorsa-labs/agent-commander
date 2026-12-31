// The real microphone, the one that Windows uses for everything but calls. It is shared, so no other program loses it, and
// it is not opened as a call, so nothing that plays gets quieter.
#define COBJMACROS
#include "mix.h"
#include "threads.h"
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <stdatomic.h>
#include <string.h>
#include <wtsapi32.h>

// Windows gives about 10 ms at a time. `CUSHION` is how late the thread may be, in units of 100 ns.
enum { SLICE = 256, LOOK_EVERY = 5, STILL_FOR = 30, POLL_MS = 10, EVENT_MS = 100, MOVED_MS = 500, ZEROS_FOR = 2 * RATE };
static const REFERENCE_TIME CUSHION = 1600000, POLL_CUSHION = 10000000;

static const char NO_MICROPHONE[] = "There is no microphone.";
static const char NO_ANSWER[] = "The microphone stopped answering, so it was closed.";
static const char LOCKED[] = "The screen is locked, so the microphone is closed.";
static const char SLEPT[] = "The computer went to sleep, so the microphone was closed.";

// Written out, so that no library is needed for them and nobody else's names are met.
static const GUID ENUMERATOR = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID AS_ENUMERATOR = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID AS_CLIENT = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID AS_CAPTURE = {0xC8ADBD64, 0xE71E, 0x48A0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
static const GUID FLOATS = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};

// Not every driver takes the first way. Intel's Smart Sound refuses to call back, and was only seen to work with the
// microphone's own format and a second of room. Some virtual microphones give only zeros in any other format than theirs.
typedef enum { CALLED_BACK, POLLED, AS_IT_COMES, WAYS } Way;

typedef enum { FINE, MOVED, LOST, ONLY_ZEROS } State;

// Only for the thread that hears, and for start() and stop() while there is none.
static struct {
    IMMDeviceEnumerator *all;
    IMMDevice *device;
    LPWSTR name;
    IAudioClient *client;
    IAudioCaptureClient *capture;
    HANDLE sound;
    Way way;
    size_t zeros;
    Mix mix;
    float slice[MIX_MOST(SLICE)];
} is;

static HANDLE thread, quit, ready;
static const char *refusal;
static _Atomic uint32_t beats;
static _Atomic State state;
static uint32_t last_beat;
static int looks, still;
// Once for the life of the program: zeros may also be a switch on the microphone, or a driver that hides all but voices.
static _Atomic bool seen_zeros;

// Permission. Programs that are no packages are never asked for: a switch in the settings lets all of them in, or none.

static bool denied(HKEY whose, const wchar_t *key) {
    wchar_t says[16];
    DWORD size = sizeof says;
    return !RegGetValueW(whose, key, L"Value", RRF_RT_REG_SZ, NULL, says, &size) && !wcscmp(says, L"Deny");
}

static const char *allowed(bool ask) {
#define STORE L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone"
    (void)ask;
    return denied(HKEY_LOCAL_MACHINE, STORE) || denied(HKEY_CURRENT_USER, STORE) || denied(HKEY_CURRENT_USER, STORE L"\\NonPackaged")
               ? talk_key_not_allowed : NULL;
#undef STORE
}

// Sleep and the locked screen.

static ULONG CALLBACK power_changed(void *unused, ULONG what, void *setting) {
    (void)unused, (void)setting;
    if (what == PBT_APMSUSPEND) talk_key_engine_shut(SLEPT);
    return ERROR_SUCCESS;
}

// Once for the life of the program, and never taken back: that would wait for power_changed, which may be waiting for the
// door that whoever stops the microphone holds. Windows waits a little with sleeping until power_changed is done. Not all
// headers know this function, so it is looked up.
static void listen_for_sleep(void) {
    static struct {
        ULONG(CALLBACK *call)(void *, ULONG, void *);
        void *with;
    } whom = {power_changed, NULL};
    static void *told;
    if (told) return;
    HMODULE power = LoadLibraryExW(L"powrprof.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    FARPROC found = power ? GetProcAddress(power, "PowerRegisterSuspendResumeNotification") : NULL;
    DWORD(WINAPI *tell)(DWORD, HANDLE, void **);
    if (!found) return;
    memcpy(&tell, &found, sizeof tell);
    // 2 is DEVICE_NOTIFY_CALLBACK.
    if (tell(2, &whom, &told)) told = NULL;
}

static bool screen_locked(void) {
    WTSINFOEXW *info = NULL;
    DWORD size = 0, flags = (DWORD)WTS_SESSIONSTATE_UNKNOWN;
    bool away = false;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfoEx, (LPWSTR *)&info, &size)) {
        if (info && size >= sizeof *info && info->Level == 1) {
            flags = (DWORD)info->Data.WTSInfoExLevel1.SessionFlags;
            // Another person is at the computer, or nobody.
            away = info->Data.WTSInfoExLevel1.SessionState != WTSActive;
        }
        WTSFreeMemory(info);
    }
    if (away || flags == WTS_SESSIONSTATE_LOCK) return true;
    if (flags == WTS_SESSIONSTATE_UNLOCK) return false;
    // It does not say. The desktop of the locked screen lets nobody in.
    HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (desktop) CloseDesktop(desktop);
    return !desktop;
}

// Opening.

static HRESULT usual(IMMDevice **device, LPWSTR *name) {
    HRESULT no = IMMDeviceEnumerator_GetDefaultAudioEndpoint(is.all, eCapture, eConsole, device);
    if (FAILED(no)) return no;
    no = IMMDevice_GetId(*device, name);
    if (FAILED(no)) IMMDevice_Release(*device), *device = NULL;
    return no;
}

// Somebody put on a headset, or took it off.
static bool has_moved(void) {
    IMMDevice *device = NULL;
    LPWSTR name = NULL;
    HRESULT no = usual(&device, &name);
    if (FAILED(no)) return no == HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    bool other = wcscmp(name, is.name) != 0;
    CoTaskMemFree(name);
    IMMDevice_Release(device);
    return other;
}

static void close_client(void) {
    if (is.client) {
        IAudioClient_Stop(is.client);
        // What Windows still had for us goes. The rest of its buffer is not ours to write to.
        IAudioClient_Reset(is.client);
    }
    if (is.capture) IAudioCaptureClient_Release(is.capture);
    if (is.client) IAudioClient_Release(is.client);
    if (is.sound) CloseHandle(is.sound);
    is.capture = NULL, is.client = NULL, is.sound = NULL;
}

static bool takes_mix(const WAVEFORMATEX *f) {
    bool floats = f->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
    if (f->wFormatTag == WAVE_FORMAT_EXTENSIBLE && f->cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof *f)
        floats = !memcmp(&((const WAVEFORMATEXTENSIBLE *)f)->SubFormat, &FLOATS, sizeof FLOATS);
    return floats && f->wBitsPerSample == 32 && f->nBlockAlign == f->nChannels * sizeof(float) &&
           talk_key_mix_begin(&is.mix, f->nSamplesPerSec, f->nChannels);
}

static HRESULT start_client(Way way) {
    WAVEFORMATEX ours = {WAVE_FORMAT_IEEE_FLOAT, 1, RATE, RATE * 4, 4, 32, 0}, *its = NULL;
    DWORD flags = way == AS_IT_COMES ? 0 : AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if (way == CALLED_BACK) flags |= AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
    is.way = way;
    HRESULT no = IMMDevice_Activate(is.device, &AS_CLIENT, CLSCTX_ALL, NULL, (void **)&is.client);
    if (SUCCEEDED(no) && way == AS_IT_COMES) {
        no = IAudioClient_GetMixFormat(is.client, &its);
        if (SUCCEEDED(no) && !takes_mix(its)) no = AUDCLNT_E_UNSUPPORTED_FORMAT;
    }
    REFERENCE_TIME room = way == CALLED_BACK ? CUSHION : POLL_CUSHION;
    if (SUCCEEDED(no)) no = IAudioClient_Initialize(is.client, AUDCLNT_SHAREMODE_SHARED, flags, room, 0, its ? its : &ours, NULL);
    if (its) CoTaskMemFree(its);
    if (SUCCEEDED(no) && way == CALLED_BACK) {
        is.sound = CreateEventW(NULL, FALSE, FALSE, NULL);
        no = is.sound ? IAudioClient_SetEventHandle(is.client, is.sound) : E_OUTOFMEMORY;
    }
    if (SUCCEEDED(no)) no = IAudioClient_GetService(is.client, &AS_CAPTURE, (void **)&is.capture);
    if (SUCCEEDED(no)) no = IAudioClient_Start(is.client);
    if (FAILED(no)) close_client();
    return no;
}

static const char *open_device(void) {
    if (FAILED(CoCreateInstance(&ENUMERATOR, NULL, CLSCTX_ALL, &AS_ENUMERATOR, (void **)&is.all))) return talk_key_not_started;
    HRESULT no = usual(&is.device, &is.name);
    if (FAILED(no)) return no == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? NO_MICROPHONE : talk_key_not_started;
    // After zeros its own format comes first.
    int first = atomic_load(&seen_zeros) ? AS_IT_COMES : CALLED_BACK;
    for (int i = 0; i < WAYS; i++) {
        no = start_client((Way)((first + i) % WAYS));
        if (SUCCEEDED(no)) return NULL;
        if (no == E_ACCESSDENIED) return talk_key_not_allowed;
    }
    return talk_key_not_started;
}

static void close_device(void) {
    close_client();
    if (is.name) CoTaskMemFree(is.name);
    if (is.device) IMMDevice_Release(is.device);
    if (is.all) IMMDeviceEnumerator_Release(is.all);
    SecureZeroMemory(&is, sizeof is);
}

// Hearing.

static void hand_on(uint32_t ticket, const float *samples, size_t n) {
    for (size_t i = 0; i < n; i++) is.zeros = samples[i] == 0 ? is.zeros + 1 : 0;
    talk_key_engine_record(ticket, samples, n);
}

static void take_packet(uint32_t ticket, const float *from, size_t frames) {
    static const float silence[SLICE];
    bool mixed = is.way == AS_IT_COMES;
    size_t channels = mixed ? is.mix.channels : 1, most = SLICE / channels;
    while (frames) {
        size_t n = frames < most ? frames : most;
        const float *in = from ? from : silence;
        if (mixed) hand_on(ticket, is.slice, talk_key_mix_turn(&is.mix, in, n, is.slice));
        else hand_on(ticket, in, n);
        if (from) from += n * channels;
        frames -= n;
    }
}

// All that is waiting. False when the device is gone.
static bool take_all(uint32_t ticket) {
    for (;;) {
        BYTE *data = NULL;
        UINT32 frames = 0;
        DWORD flags = 0;
        HRESULT no = IAudioCaptureClient_GetBuffer(is.capture, &data, &frames, &flags, NULL, NULL);
        if (no == AUDCLNT_S_BUFFER_EMPTY) return true;
        if (FAILED(no)) return false;
        if (frames) atomic_fetch_add_explicit(&beats, 1, memory_order_relaxed);
        take_packet(ticket, flags & AUDCLNT_BUFFERFLAGS_SILENT ? NULL : (const float *)(const void *)data, frames);
        if (FAILED(IAudioCaptureClient_ReleaseBuffer(is.capture, frames))) return false;
    }
}

static State hear(uint32_t ticket) {
    HANDLE both[] = {quit, is.sound};
    int64_t looked = now_ns();
    // A driver that took the first way and then never calls is asked all the same.
    while (WaitForMultipleObjects(is.sound ? 2 : 1, both, FALSE, is.sound ? EVENT_MS : POLL_MS) != WAIT_OBJECT_0) {
        if (!take_all(ticket)) return LOST;
        if (is.zeros >= ZEROS_FOR && !atomic_exchange(&seen_zeros, true)) return ONLY_ZEROS;
        if (now_ns() - looked < MOVED_MS * INT64_C(1000000)) continue;
        looked = now_ns();
        if (has_moved()) return MOVED;
    }
    return FINE;
}

// All that has to do with the device happens in here, so everything of it is gone when this has ended.
static DWORD WINAPI hearing(void *ticket) {
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    refusal = FAILED(com) ? talk_key_not_started : open_device();
    bool open = !refusal;
    SetEvent(ready);
    if (open) atomic_store(&state, hear((uint32_t)(uintptr_t)ticket));
    close_device();
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

static void stop(void) {
    if (!thread) return;
    SetEvent(quit);
    // It takes the desk but never the door, which whoever stops it holds. There is no limit to the wait, because only the end
    // of it is sure.
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    thread = NULL;
}

static const char *start(uint32_t ticket) {
    if (screen_locked()) return LOCKED;
    listen_for_sleep();
    if (!quit) quit = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ready) ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!quit || !ready) return talk_key_not_started;
    ResetEvent(quit);
    ResetEvent(ready);
    atomic_store(&state, FINE);
    last_beat = atomic_load(&beats);
    looks = still = 0;
    thread = CreateThread(NULL, 0, hearing, (void *)(uintptr_t)ticket, 0, NULL);
    if (!thread) return talk_key_not_started;
    SetThreadPriority(thread, THREAD_PRIORITY_HIGHEST);
    WaitForSingleObject(ready, INFINITE);
    return refusal;
}

static Health check(const char **why) {
    uint32_t beat = atomic_load(&beats);
    State now = atomic_load(&state);
    still = beat == last_beat ? still + 1 : 0;
    last_beat = beat;
    if (now == LOST || (now == FINE && still > STILL_FOR)) {
        *why = NO_ANSWER;
        return START_AGAIN;
    }
    if (now != FINE) return START_AGAIN;
    if (++looks % LOOK_EVERY || !screen_locked()) return ALL_WELL;
    *why = LOCKED;
    return GIVE_UP;
}

const Device talk_key_real_device = {allowed, start, stop, check};
