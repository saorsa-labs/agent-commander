// The keys on X11. It speaks to the server through xcb and not through Xlib, because Xlib has one place for errors in a whole
// program, and ends the program when the server goes away. Here an error is only an answer on a connection of our own.
#include "linux.h"
#include "threads.h"
#include <dlfcn.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/uio.h>

// What we need of <xcb/xcb.h> and <xcb/xcbext.h>, so that nobody needs them to build this.
typedef struct Xcb Xcb;
typedef struct { const char *name; int number; } XcbExtension;
typedef struct { size_t count; XcbExtension *extension; uint8_t opcode, no_answer; } XcbRequest;
typedef struct { uint32_t request; } XcbCookie;
enum { XCB_CHECKED = 1 };

#define XCB_CALLS(X) \
    X(Xcb *, connect, (const char *, int *)) X(void, disconnect, (Xcb *)) X(int, connection_has_error, (Xcb *)) \
    X(int, get_file_descriptor, (Xcb *)) X(const uint8_t *, get_setup, (Xcb *)) X(uint8_t *, poll_for_event, (Xcb *)) \
    X(uint32_t, send_request, (Xcb *, int, struct iovec *, const XcbRequest *)) X(void *, wait_for_reply, (Xcb *, uint32_t, void **)) \
    X(const uint8_t *, get_extension_data, (Xcb *, XcbExtension *))
#define FIELD(back, name, takes) back(*name) takes;
static struct { XCB_CALLS(FIELD) } xcb;

enum { QUERY_POINTER = 38, QUERY_KEYMAP = 44, KEYBOARD_MAPPING = 101 };                // the core protocol
enum { XI_SELECT_EVENTS = 46, XI_QUERY_VERSION = 47, XI_QUERY_DEVICE = 48 };          // XInput 2
enum { MAPPING_NOTIFY = 34, GENERIC_EVENT = 35 };
enum { HIERARCHY_CHANGED = 11, RAW_KEY_PRESS = 13, RAW_KEY_RELEASE = 14, RAW_BUTTON_PRESS = 15, RAW_BUTTON_RELEASE = 16 };
// The wheel counts as buttons 4 and 5 there, and turning it is not pressing.
enum { ALL_DEVICES = 0, ALL_MASTERS = 1, REPEATED = 1 << 16, ALL_BUTTONS = 0x0700 };
// How often what is held is asked for although nothing was pressed, so that nothing sticks when the server told us less than all.
enum { AGAIN_MS = 250 };
static const int64_t TOO_OLD_NS = 1000000000;

static XcbExtension input = {"XInputExtension", 0};
static const char NO_X11[] = "The desktop did not answer, so it cannot tell which keys are held.";
static const char OLD_X11[] = "This desktop does not tell apps which keys are held.";

static struct {
    Lock lock;
    bool running;
    int64_t looked, seen;
    uint64_t held, others;
    const char *trouble;
} box = {.lock = LOCK_OPEN};

// Only for the thread.
static struct {
    Xcb *to;
    uint32_t root;
    uint8_t first, last;
    bool turned;           // the keyboard has another layout now
    uint8_t is[256];       // the bits of each key that is a modifier, or PLAIN
    uint8_t made[256 / 8]; // the devices that programs press keys with
} x;
enum { PLAIN = 0, QUIET = 128 };

static bool load(void) {
    static Lock one = LOCK_OPEN;
    static int stands;
    lock(&one);
    if (!stands) {
        void *lib = dlopen("libxcb.so.1", RTLD_NOW | RTLD_LOCAL);
        stands = lib ? 1 : -1;
#define FIND(back, name, takes) \
    if (lib && !(*(void **)&xcb.name = dlsym(lib, "xcb_" #name))) stands = -1;
        XCB_CALLS(FIND)
    }
    unlock(&one);
    return stands > 0;
}

bool talk_key_x11_there(void) { return load(); }

static uint16_t u16(const uint8_t *at) { uint16_t n; memcpy(&n, at, 2); return n; }
static uint32_t u32(const uint8_t *at) { uint32_t n; memcpy(&n, at, 4); return n; }

// One request and its answer, which the caller frees. NULL when the server says no or is gone.
static uint8_t *ask(XcbExtension *extension, uint8_t opcode, void *request, size_t len) {
    // xcb writes its head into the two before.
    struct iovec parts[4] = {[2] = {request, len}};
    XcbRequest what = {1, extension, opcode, 0};
    void *no = NULL, *answer = xcb.wait_for_reply(x.to, xcb.send_request(x.to, XCB_CHECKED, parts + 2, &what), &no);
    free(no);
    return answer;
}

// What a key does, from what stands on it. Which letter it is does not matter, so letters are not even told apart.
static uint8_t meaning(uint32_t sign) {
    switch (sign) {
        case 0xFFE3: case 0xFFE4: return KEY_ONE;            // Control_L, Control_R
        case 0xFFE9: return KEY_TWO;                         // Alt_L
        case 0xFFE1: case 0xFFE2: return KEY_WRONG;          // Shift
        case 0xFFE5: case 0xFFE6: case 0xFF7F: return QUIET; // locks
        case 0xFF7E: case 0xFE03: case 0xFE11: return KEY_WRONG; // what AltGr is on most keyboards
    }
    if (sign >= 0xFFE7 && sign <= 0xFFEE) return KEY_WRONG;  // Meta, Alt_R, Super, Hyper
    return sign >= 0xFE01 && sign <= 0xFE13 ? QUIET : PLAIN; // changes the layout
}

static bool learn_keys(void) {
    uint8_t request[8] = {[4] = x.first, [5] = (uint8_t)(x.last - x.first + 1)};
    uint8_t *answer = ask(NULL, KEYBOARD_MAPPING, request, sizeof request);
    if (!answer) return false;
    size_t each = answer[1], keys = each ? u32(answer + 4) / each : 0;
    memset(x.is, 0, sizeof x.is);
    for (size_t key = 0; key < keys && x.first + key < 256; key++)
        for (size_t i = 0; i < each; i++) {
            uint32_t sign = u32(answer + 32 + (key * each + i) * 4);
            if (!sign) continue;
            x.is[x.first + key] = meaning(sign);
            break;
        }
    free(answer);
    x.turned = false;
    return true;
}

// Programs press keys through a device that the server names after XTEST. Dictation programs do, so that no menu opens.
static bool learn_devices(void) {
    uint8_t request[8] = {[4] = ALL_DEVICES};
    uint8_t *answer = ask(&input, XI_QUERY_DEVICE, request, sizeof request);
    if (!answer) return false;
    memset(x.made, 0, sizeof x.made);
    const uint8_t *at = answer + 32, *end = at + (size_t)u32(answer + 4) * 4;
    for (int n = u16(answer + 8); n > 0 && end - at >= 12; n--) {
        uint16_t id = u16(at), classes = u16(at + 6), len = u16(at + 8);
        const uint8_t *name = at + 12;
        if (len > end - name) break;
#ifndef XTEST_COUNTS
        if (id < 256 && memmem(name, len, "XTEST", 5)) x.made[id / 8] |= (uint8_t)(1 << id % 8);
#else
        (void)id;
#endif
        at = name + (len + 3) / 4 * 4;
        for (; classes && end - at >= 4 && u16(at + 2); classes--) {
            size_t size = (size_t)u16(at + 2) * 4;
            if (size > (size_t)(end - at)) break;
            at += size;
        }
        if (classes) break;
    }
    free(answer);
    return true;
}

static bool select_events(void) {
    struct { uint8_t head[4]; uint32_t window; uint16_t masks, pad; uint16_t all, all_len; uint32_t all_mask; uint16_t masters, masters_len; uint32_t masters_mask; } want = {
        .window = x.root, .masks = 2, .all = ALL_DEVICES, .all_len = 1, .all_mask = 1 << HIERARCHY_CHANGED, .masters = ALL_MASTERS, .masters_len = 1,
        .masters_mask = 1 << RAW_KEY_PRESS | 1 << RAW_KEY_RELEASE | 1 << RAW_BUTTON_PRESS | 1 << RAW_BUTTON_RELEASE};
    struct iovec parts[4] = {[2] = {&want, sizeof want}};
    XcbRequest what = {1, &input, XI_SELECT_EVENTS, 1};
    xcb.send_request(x.to, 0, parts + 2, &what);
    return !xcb.connection_has_error(x.to);
}

static const char *join(void) {
    x.to = xcb.connect(NULL, NULL);
    if (!x.to || xcb.connection_has_error(x.to)) return NO_X11;
    const uint8_t *setup = xcb.get_setup(x.to), *extension = xcb.get_extension_data(x.to, &input);
    // The screens stand behind the name of the maker and the formats, eight bytes for each.
    x.root = u32(setup + 40 + (u16(setup + 24) + 3) / 4 * 4 + setup[29] * 8);
    x.first = setup[34], x.last = setup[35];
    if (!extension || !extension[8]) return OLD_X11;
    // With 2.0 nothing would be told while another program holds the keyboard, as every open menu does.
    uint8_t version[8] = {[4] = 2, [6] = 2};
    uint8_t *answer = ask(&input, XI_QUERY_VERSION, version, sizeof version);
    bool old = !answer || u16(answer + 8) < 2 || (u16(answer + 8) == 2 && u16(answer + 10) < 1);
    free(answer);
    if (old) return OLD_X11;
    return learn_keys() && select_events() && learn_devices() ? NULL : NO_X11;
}

// 1 when a person pressed something. Nothing of the event outlives this.
static uint64_t hear(const uint8_t *event) {
    uint8_t kind = event[0] & 0x7F;
    if (kind == MAPPING_NOTIFY) x.turned = true;
    if (kind != GENERIC_EVENT) return 0;
    uint16_t what = u16(event + 8), from = u16(event + 20);
    uint32_t which = u32(event + 16);
    if (what == HIERARCHY_CHANGED) learn_devices();
    if (from < 256 && x.made[from / 8] >> from % 8 & 1) return 0;
    if (what == RAW_KEY_PRESS) return which < 256 && x.is[which] == PLAIN && !(u32(event + 24) & REPEATED);
    // 4 to 7 are the wheel.
    return what == RAW_BUTTON_PRESS && (which < 4 || which > 7);
}

// What the server itself says is held, whoever pressed it.
static bool held_now(uint64_t *held) {
    uint8_t empty[4] = {0};
    struct { uint8_t head[4]; uint32_t window; } pointer = {.window = x.root};
    uint8_t *keys = ask(NULL, QUERY_KEYMAP, empty, sizeof empty), *mouse = ask(NULL, QUERY_POINTER, &pointer, sizeof pointer);
    *held = 0;
    if (keys)
        for (int key = 0; key < 256; key++)
            if (keys[8 + key / 8] >> key % 8 & 1) *held |= x.is[key] & (KEY_ONE | KEY_TWO | KEY_WRONG);
    if (mouse && u16(mouse + 24) & ALL_BUTTONS) *held |= KEY_SECRET;
    bool well = keys && mouse;
    if (keys) memset(keys, 0, 40);
    free(keys);
    free(mouse);
    return well;
}

// False when nobody looks any more.
static bool tell(uint64_t held, uint64_t pressed) {
    lock(&box.lock);
    int64_t now = now_ns();
    bool go_on = now - box.looked < NOBODY_NS;
    box.held = held, box.others += pressed, box.seen = now;
    unlock(&box.lock);
    return go_on;
}

static void listen(void) {
    const char *no = join();
    uint8_t *event = NULL;
    lock(&box.lock);
    box.trouble = no;
    unlock(&box.lock);
    while (!no) {
        uint64_t held = 0, pressed = 0;
        for (; event || (event = xcb.poll_for_event(x.to)); event = NULL) {
            pressed += hear(event);
            memset(event, 0, 32);
            free(event);
        }
        if ((x.turned && !learn_keys()) || !held_now(&held)) no = NO_X11;
        else if (!tell(held, pressed)) break;
        // The answers may have brought events with them, and those no longer wait at the door.
        else if (!(event = xcb.poll_for_event(x.to))) poll(&(struct pollfd){.fd = xcb.get_file_descriptor(x.to), .events = POLLIN}, 1, AGAIN_MS);
    }
    if (x.to) xcb.disconnect(x.to);
    x.to = NULL;
    if (no) {
        lock(&box.lock);
        box.trouble = no;
        unlock(&box.lock);
        // It stays so until nobody has looked for a while, and is tried afresh with the next look.
        while (tell(0, 0)) rest_ms(500);
    }
    // Only now, because the next one uses the same connection and tables.
    lock(&box.lock);
    box.running = false;
    unlock(&box.lock);
}

void talk_key_x11_keys(uint64_t both[2]) {
    if (!load()) return;
    // So that it is already known whether the screen is locked when somebody begins to speak.
    talk_key_away();
    lock(&box.lock);
    int64_t now = now_ns();
    box.looked = now;
    if (!box.running) {
        box.held = 0;
        box.running = apart(listen);
    }
    // When the server does not answer, nobody knows what is held.
    both[0] = now - box.seen < TOO_OLD_NS ? box.held : 0;
    both[1] = box.others;
    unlock(&box.lock);
}

uint32_t talk_key_x11_names(char *hold, char *send) {
    lock(&box.lock);
    const char *trouble = load() ? box.trouble : NO_X11;
    unlock(&box.lock);
    put(hold, trouble ? trouble : "Ctrl and left Alt");
    put(send, "");
    return trouble ? KEYS_REFUSED : KEYS_READY;
}
