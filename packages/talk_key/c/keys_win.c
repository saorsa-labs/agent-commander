// Which keys are held is only ever looked at, at each look, so nothing sticks after a sleep or behind the window of an
// administrator, where Windows tells nothing. Raw Input only says that another key went down. It is no hook: it can slow
// nothing down and keep nothing back. The mouse is looked at too, because Raw Input would tell of its every move.
//
// Keys that programs send have no device. So do those of on-screen keyboards, remote control and remappers, whose owners
// hold our keys that way too, and must be able to cancel with the next one. So such a key counts unless it types nothing,
// which is what dictation programs send to keep a menu shut. What that costs: text that a program types while our keys
// are held cancels, and somebody whose keys are all sent does not cancel with F13 or a media key.
#include "talk_key.h"
#include "threads.h"
#include <stdatomic.h>
#include <string.h>

static const int64_t LEFT_ALONE_NS = 2000000000;
static const char HOLD[] = "Ctrl and left Alt";
static const char DEAF[] = "Windows does not tell this app when other keys are pressed.";

static Lock one = LOCK_OPEN;
// These two need the lock.
static bool runs;
static int64_t looked;

static _Atomic bool hears, refused;
static _Atomic uint64_t presses;

static bool types_nothing(USHORT key) {
    // Modifiers and locks, the keys of input methods, F13 to F24, media and browser keys, gamepads, and what stands for no key.
    static const BYTE none[][2] = {{0x00, 0x07}, {0x0A, 0x0B}, {0x0E, 0x12}, {0x14, 0x1A}, {0x1C, 0x1F}, {0x3A, 0x40},
                                   {0x5B, 0x5C}, {0x5E, 0x5F}, {0x7C, 0xB9}, {0xC3, 0xDA}, {0xE0, 0xE0}, {0xE8, 0xFF}};
    for (size_t i = 0; i < sizeof none / sizeof *none; i++)
        if (key >= none[i][0] && key <= none[i][1]) return true;
    return false;
}

// Whether another key than ours went down. A held key repeats only until the next one goes down, so to know a repeat it is
// enough to keep the last one, and only while it is held.
static bool counts(const RAWINPUT *in, USHORT *last) {
    const RAWKEYBOARD *k = &in->data.keyboard;
    bool extended = k->Flags & RI_KEY_E0;
    // 0xFF and E1 are parts of longer sequences and no keys.
    if (in->header.dwType != RIM_TYPEKEYBOARD || k->VKey >= 0xFF || k->Flags & RI_KEY_E1) return false;
    if (k->Flags & RI_KEY_BREAK) {
        if (k->VKey == *last) *last = 0;
        return false;
    }
    if (!in->header.hDevice) return !types_nothing(k->VKey);
    // Ours. A Shift with E0 is one that the keyboard makes up around the arrows. The others count, because a short press of
    // them can fall between two looks.
    if (k->VKey == VK_CONTROL || (k->VKey == VK_MENU && !extended) || (k->VKey == VK_SHIFT && extended)) return false;
    if (k->VKey == *last) return false;
    *last = k->VKey;
    return true;
}

static bool down(int key) { return GetAsyncKeyState(key) & 0x8000; }

static void hear_one(HRAWINPUT which, USHORT *last) {
    RAWINPUT in;
    UINT size = sizeof in;
    if (GetRawInputData(which, RID_INPUT, &in, &size, sizeof in.header) != (UINT)-1 && counts(&in, last)) atomic_fetch_add(&presses, 1);
    SecureZeroMemory(&in, sizeof in);
}

// The thread that Raw Input tells. It ends when nobody looks any more.
static void hear(void) {
    // A window that is only there to be told. What Windows brings for it is taken from the queue below.
    HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    RAWINPUTDEVICE keyboards = {.usUsagePage = 1, .usUsage = 6, .dwFlags = RIDEV_INPUTSINK, .hwndTarget = window};
    bool well = window && RegisterRawInputDevices(&keyboards, 1, sizeof keyboards), over = false;
    atomic_store(&refused, !well);
    atomic_store(&hears, well);
    USHORT last = 0;
    while (!over) {
        MSG m;
        MsgWaitForMultipleObjectsEx(0, NULL, 250, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_INPUT) hear_one((HRAWINPUT)m.lParam, &last);
            DispatchMessageW(&m);
        }
        // Nobody may have told that it is up again.
        if (last && !down(last)) last = 0;
        lock(&one);
        over = now_ns() - looked > LEFT_ALONE_NS;
        if (over) {
            // With the lock, because a program has only one registration, and the next thread's must not be taken away.
            RAWINPUTDEVICE none = {.usUsagePage = 1, .usUsage = 6, .dwFlags = RIDEV_REMOVE, .hwndTarget = NULL};
            if (well) RegisterRawInputDevices(&none, 1, sizeof none);
            if (window) DestroyWindow(window);
            atomic_store(&hears, false);
            runs = false;
        }
        unlock(&one);
    }
}

// Whether a mouse button is held. Whichever went down since the last look counts as a press.
static bool mouse_held(void) {
    static const int buttons[] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    static bool was[sizeof buttons / sizeof *buttons];
    bool any = false;
    for (size_t i = 0; i < sizeof buttons / sizeof *buttons; i++) {
        // The lowest bit says that it was pressed since somebody last looked. Another program may have looked in between, so
        // it only helps with clicks that are shorter than the time between two looks.
        SHORT now = GetAsyncKeyState(buttons[i]);
        bool held = now & 0x8000;
        if ((held && !was[i]) || now & 1) atomic_fetch_add(&presses, 1);
        was[i] = held;
        any |= held;
    }
    return any;
}

void talk_key_keys(uint64_t *both, size_t len) {
    if (len < 2) return;
    lock(&one);
    looked = now_ns();
    if (!runs) runs = apart(hear);
    bool secret = mouse_held();
    unlock(&one);
    // As long as no other key can cancel, ours are not held either. AltGr comes as left Ctrl and right Alt, so it is wrong.
    bool wrong = down(VK_SHIFT) || down(VK_LWIN) || down(VK_RWIN) || down(VK_RMENU);
    both[0] = !atomic_load(&hears) ? 0 : (down(VK_CONTROL) ? KEY_ONE : 0) | (down(VK_LMENU) ? KEY_TWO : 0) |
                                         (wrong ? KEY_WRONG : 0) | (secret ? KEY_SECRET : 0);
    both[1] = atomic_load(&presses);
}

uint32_t talk_key_names(uint8_t *hold, size_t hold_room, uint8_t *send, size_t send_room) {
    if (hold_room < KEYS_NAME_ROOM || send_room < KEYS_NAME_ROOM) return KEYS_UNKNOWN;
    bool no = atomic_load(&refused);
    memcpy(hold, no ? DEAF : HOLD, no ? sizeof DEAF : sizeof HOLD);
    *send = 0;
    return no ? KEYS_REFUSED : KEYS_READY;
}
