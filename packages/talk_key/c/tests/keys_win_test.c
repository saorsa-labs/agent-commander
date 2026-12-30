// Tests of the keys on a real Windows, with keys that this program sends. They reach whatever is in front, so run it only on
// a machine that nobody is using. A program cannot press a key as a keyboard does, so that part is asked with made-up news.
#include "../keys_win.c"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(yes) ((yes) ? (void)0 : (fprintf(stderr, "line %d: %s\n", __LINE__, #yes), exit(1)))
#define COUNT(of) (sizeof(of) / sizeof *(of))

// Sending.

static void send_key(WORD key, bool up) {
    INPUT in = {.type = INPUT_KEYBOARD};
    bool more = key == VK_RCONTROL || key == VK_RMENU || key == VK_LWIN || key == VK_RWIN;
    in.ki.wVk = key;
    in.ki.wScan = (WORD)MapVirtualKeyW(key, MAPVK_VK_TO_VSC);
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (more ? KEYEVENTF_EXTENDEDKEY : 0);
    CHECK(SendInput(1, &in, sizeof in) == 1);
}

static void tap(WORD key) { send_key(key, false), send_key(key, true); }

static void send_button(DWORD flags) {
    INPUT in = {.type = INPUT_MOUSE};
    in.mi.dwFlags = flags;
    CHECK(SendInput(1, &in, sizeof in) == 1);
}

// Also after a check that failed, so that nothing stays held.
static void let_go(void) {
    static const WORD all[] = {VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN};
    for (size_t i = 0; i < COUNT(all); i++)
        if (down(all[i])) send_key(all[i], true);
    if (down(VK_LBUTTON)) send_button(MOUSEEVENTF_LEFTUP);
}

// Looking.

static uint64_t held(void) {
    uint64_t both[2];
    talk_key_keys(both, 2);
    return both[0];
}

static uint64_t number(void) {
    uint64_t both[2];
    talk_key_keys(both, 2);
    return both[1];
}

static bool comes_to(uint64_t bits) {
    for (int i = 0; i < 100 && held() != bits; i++) rest_ms(10);
    if (held() != bits) fprintf(stderr, "held: %llu and not %llu\n", (unsigned long long)held(), (unsigned long long)bits);
    return held() == bits;
}

static bool counts_up_to(uint64_t presses_then) {
    for (int i = 0; i < 100 && number() != presses_then; i++) rest_ms(10);
    return number() == presses_then;
}

static UINT registered(RAWINPUTDEVICE *first) {
    RAWINPUTDEVICE all[4];
    UINT n = COUNT(all);
    UINT got = GetRegisteredRawInputDevices(all, &n, sizeof *all);
    CHECK(got != (UINT)-1);
    if (got && first) *first = all[0];
    return got;
}

// A window with a menu, on a thread of its own because a menu holds its thread up.

static _Atomic(HWND) window;
static _Atomic int menus;

static LRESULT CALLBACK told(HWND of, UINT what, WPARAM w, LPARAM l) {
    if (what == WM_ENTERMENULOOP) atomic_fetch_add(&menus, 1);
    return DefWindowProcW(of, what, w, l);
}

static void show_window(void) {
    WNDCLASSW class = {.lpfnWndProc = told, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"talk_key_test"};
    CHECK(RegisterClassW(&class));
    HMENU bar = CreateMenu(), file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, 1, L"&Nothing");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"&File");
    HWND made = CreateWindowExW(WS_EX_TOPMOST, class.lpszClassName, L"Test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 500, 400, NULL, bar, class.hInstance, NULL);
    CHECK(made);
    SetForegroundWindow(made);
    atomic_store(&window, made);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) TranslateMessage(&m), DispatchMessageW(&m);
}

static void bring_to_front(void) {
    CHECK(apart(show_window));
    for (int i = 0; i < 200 && !atomic_load(&window); i++) rest_ms(10);
    HWND it = atomic_load(&window);
    CHECK(it);
    rest_ms(200);
    // A program may not always put itself in front, but a click may.
    POINT middle = {200, 150};
    ClientToScreen(it, &middle);
    CHECK(SetCursorPos(middle.x, middle.y));
    send_button(MOUSEEVENTF_LEFTDOWN), send_button(MOUSEEVENTF_LEFTUP);
    for (int i = 0; i < 100 && GetForegroundWindow() != it; i++) rest_ms(10);
    CHECK(GetForegroundWindow() == it);
}

static bool in_menu(void) {
    GUITHREADINFO info = {.cbSize = sizeof info};
    CHECK(GetGUIThreadInfo(GetWindowThreadProcessId(atomic_load(&window), NULL), &info));
    return info.flags & (GUI_INMENUMODE | GUI_SYSTEMMENUMODE | GUI_POPUPMENUMODE);
}

// The tests.

static bool news(USHORT key, USHORT flags, bool device, USHORT *last) {
    RAWINPUT in = {.header = {.dwType = RIM_TYPEKEYBOARD, .hDevice = device ? (HANDLE)(uintptr_t)1 : NULL}};
    in.data.keyboard.VKey = key, in.data.keyboard.Flags = flags;
    return counts(&in, last);
}

static void what_counts(void) {
    USHORT last = 0;
    // A person holds a key: it counts once, and once more after it was up.
    CHECK(news('A', 0, true, &last) && !news('A', 0, true, &last) && !news('A', 0, true, &last));
    CHECK(!news('A', RI_KEY_BREAK, true, &last) && !last && news('A', 0, true, &last));
    // Another one goes down while the first is held.
    CHECK(news('B', 0, true, &last) && !news('B', 0, true, &last) && !news('A', RI_KEY_BREAK, true, &last) && !news('B', 0, true, &last));
    CHECK(!news('B', RI_KEY_BREAK, true, &last) && !last);
    // Ours do not, and those that spoil ours do.
    CHECK(!news(VK_CONTROL, 0, true, &last) && !news(VK_CONTROL, RI_KEY_E0, true, &last) && !news(VK_MENU, 0, true, &last));
    CHECK(news(VK_MENU, RI_KEY_E0, true, &last) && news(VK_SHIFT, 0, true, &last) && news(VK_LWIN, RI_KEY_E0, true, &last));
    // Parts of sequences.
    CHECK(!news(VK_SHIFT, RI_KEY_E0, true, &last) && !news(0xFF, 0, true, &last) && !news(0xFF, RI_KEY_E0, false, &last));
    CHECK(!news(VK_PAUSE, RI_KEY_E1, true, &last));
    // What programs send to keep a menu shut, to stop music, or to hold and let go of modifiers.
    static const USHORT nothing[] = {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_LCONTROL, VK_RMENU, VK_CAPITAL, VK_F13, VK_F24, VK_MEDIA_PLAY_PAUSE, VK_VOLUME_MUTE, 0x07, 0xE8, 0xFC};
    for (size_t i = 0; i < COUNT(nothing); i++) CHECK(!news(nothing[i], 0, false, &last));
    // What somebody types with an on-screen keyboard or from afar.
    static const USHORT something[] = {'A', '0', VK_SPACE, VK_RETURN, VK_TAB, VK_BACK, VK_DELETE, VK_LEFT, VK_F1, VK_F12, VK_NUMPAD5, VK_OEM_1, VK_OEM_102, VK_PACKET};
    for (size_t i = 0; i < COUNT(something); i++) CHECK(news(something[i], 0, false, &last) && !news(something[i], RI_KEY_BREAK, false, &last));
}

static void names(void) {
    uint8_t hold[256], send[256];
    CHECK(talk_key_names(hold, sizeof hold, send, sizeof send) == KEYS_READY && !strcmp((char *)hold, "Ctrl and left Alt") && !*send);
}

static void what_is_held(void) {
    static const struct {
        WORD key;
        uint64_t bits;
    } all[] = {{VK_LCONTROL, KEY_ONE}, {VK_RCONTROL, KEY_ONE}, {VK_LMENU, KEY_TWO}, {VK_RMENU, KEY_WRONG},
               {VK_LSHIFT, KEY_WRONG}, {VK_RSHIFT, KEY_WRONG}, {VK_LWIN, KEY_WRONG}, {VK_RWIN, KEY_WRONG}};
    uint64_t before = number();
    for (size_t i = 0; i < COUNT(all); i++) {
        send_key(all[i].key, false);
        CHECK(comes_to(all[i].bits));
        // So that neither a menu nor the start menu opens.
        tap(0xE8);
        send_key(all[i].key, true);
        CHECK(comes_to(0));
    }
    send_key(VK_LCONTROL, false), send_key(VK_LMENU, false);
    CHECK(comes_to(KEY_ONE | KEY_TWO));
    send_key(VK_LSHIFT, false);
    CHECK(comes_to(KEY_ONE | KEY_TWO | KEY_WRONG));
    send_key(VK_LSHIFT, true), tap(0xE8), tap(VK_F13);
    CHECK(comes_to(KEY_ONE | KEY_TWO));
    // Another program sends an Alt of its own, as dictation programs do: ours is up with it, and nothing is counted.
    send_key(VK_LMENU, true);
    CHECK(comes_to(KEY_ONE));
    send_key(VK_LCONTROL, true);
    CHECK(comes_to(0));
    rest_ms(200);
    CHECK(number() == before);
    // That was no deafness: a key that types something counts, although no keyboard sent it.
    tap('T');
    CHECK(counts_up_to(before + 1));
}

static void the_mouse(void) {
    number();
    uint64_t before = number();
    send_button(MOUSEEVENTF_LEFTDOWN);
    CHECK(comes_to(KEY_SECRET) && number() == before + 1);
    rest_ms(50);
    CHECK(held() == KEY_SECRET && number() == before + 1);
    send_button(MOUSEEVENTF_LEFTUP);
    CHECK(comes_to(0) && number() == before + 1);
    send_button(MOUSEEVENTF_LEFTDOWN), send_button(MOUSEEVENTF_LEFTUP);
    rest_ms(50);
    printf("a click between two looks is %s\n", number() == before + 2 ? "noticed" : "missed");
}

static void ends_by_itself(void) {
    RAWINPUTDEVICE first;
    uint64_t before = number();
    CHECK(registered(&first) == 1 && first.usUsage == 6 && first.dwFlags & RIDEV_INPUTSINK && IsWindow(first.hwndTarget));
    rest_ms(1500);
    CHECK(registered(NULL) == 1);
    rest_ms(1500);
    CHECK(registered(NULL) == 0 && !IsWindow(first.hwndTarget));
    lock(&one);
    bool still = runs;
    unlock(&one);
    CHECK(!still);
    // Not heard by anybody.
    tap('T');
    rest_ms(100);
    CHECK(number() == before);
    for (int i = 0; i < 100 && !registered(NULL); i++) rest_ms(10);
    CHECK(registered(NULL) == 1);
    before = number();
    tap('T');
    CHECK(counts_up_to(before + 1));
}

// The open question: after our two keys went down and up with nothing else, does the window in front open its menu?

typedef enum { BARE, REPEATED, MASKED, MASKED_EARLY, HOWS } How;

static bool opens(bool ctrl_first, bool ctrl_last, How how) {
    WORD first = ctrl_first ? VK_LCONTROL : VK_LMENU, second = ctrl_first ? VK_LMENU : VK_LCONTROL;
    WORD sooner = ctrl_last ? VK_LMENU : VK_LCONTROL, later = ctrl_last ? VK_LCONTROL : VK_LMENU;
    int before = atomic_load(&menus);
    send_key(first, false);
    rest_ms(30);
    send_key(second, false);
    if (how == MASKED_EARLY) tap(0xE8);
    // A keyboard goes on sending the one that went down last, also after the other is up.
    for (int i = 0; i < 4; i++) {
        rest_ms(30);
        if (how != BARE) send_key(second, false);
    }
    if (how == MASKED) tap(0xE8);
    send_key(sooner, true);
    rest_ms(30);
    if (how != BARE && second == later) send_key(second, false), rest_ms(30);
    send_key(later, true);
    bool open = false;
    for (int i = 0; i < 20 && !open; i++) rest_ms(10), open = in_menu();
    open |= atomic_load(&menus) != before;
    for (int i = 0; i < 100 && in_menu(); i++) SendMessageTimeoutW(atomic_load(&window), WM_CANCELMODE, 0, 0, SMTO_ABORTIFHUNG, 200, NULL), rest_ms(10);
    CHECK(!in_menu());
    return open;
}

static void menu_question(void) {
    static const char *const hows[HOWS] = {"pressed only", "with repeats", "0xE8 before the release", "0xE8 at the start"};
    // First that this way of asking would see a menu, and that the other way of keeping it shut works at all.
    send_key(VK_LMENU, false), rest_ms(30), send_key(VK_LMENU, true);
    bool alone = false;
    for (int i = 0; i < 50 && !alone; i++) rest_ms(10), alone = in_menu();
    CHECK(alone);
    SendMessageTimeoutW(atomic_load(&window), WM_CANCELMODE, 0, 0, SMTO_ABORTIFHUNG, 200, NULL);
    for (int i = 0; i < 100 && in_menu(); i++) rest_ms(10);
    CHECK(!in_menu());
    puts("menu after Alt alone: opens");
    for (int order = 0; order < 4; order++)
        for (int how = 0; how < HOWS; how++) {
            bool ctrl_first = !(order & 1), ctrl_last = order & 2;
            printf("menu after %s down first, %s up last, %s: %s\n", ctrl_first ? "Ctrl" : "Alt", ctrl_last ? "Ctrl" : "Alt", hows[how],
                   opens(ctrl_first, ctrl_last, (How)how) ? "OPENS" : "stays shut");
        }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    what_counts();
    puts("what counts: well");
    CHECK(registered(NULL) == 0);
    atexit(let_go);
    bring_to_front();
    CHECK(comes_to(0));
    for (int i = 0; i < 100 && !registered(NULL); i++) rest_ms(10);
    names();
    what_is_held();
    puts("what is held: well");
    the_mouse();
    puts("the mouse: well");
    ends_by_itself();
    puts("ends by itself: well");
    menu_question();
    puts("keys: well");
    return 0;
}
