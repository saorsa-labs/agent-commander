// The keys on Wayland: two shortcuts that the desktop looks after, and that the person allowed there. The desktop decides which
// keys they are, and tells when they go down and up. Nothing else that is pressed gets here.
#include "portal.h"
#include "threads.h"
#include <stdio.h>
#include <stdlib.h>

#ifndef TALK_MOST_MS
#define TALK_MOST_MS 125000
#endif
#ifndef PAUSE_MS
#define PAUSE_MS 30000
#endif

// GNOME tells again and again that a key went down while it is held, as if it were typing. When Ctrl or Alt goes up before the
// other key, it never tells of the release, but it stops saying that. So there, silence is a release. How long it may be silent
// is learned from what it said before. The slowest that somebody can choose is every two seconds.
static const int64_t REPEAT_NS = 2200000000, SLACK_NS = 300000000;
// A session that lasted this long did not fail because of how it began.
static const int64_t LONG_NS = 60 * (int64_t)1000000000;

const Shortcut talk_key_shortcuts[BOTH] = {
    {"talk", "Hold to talk to Fae", "CTRL+ALT+space", KEY_ONE | KEY_TWO, TALK_MOST_MS * (int64_t)1000000},
    {"send", "Send what you said to Fae", "CTRL+ALT+Return", KEY_SEND, 2 * (int64_t)1000000000},
};

static struct {
    Lock lock;
    bool running;
    int64_t looked;
    // `spent`: it is down, but does not count until it was up. `fresh`: nobody has seen it yet, so it counts once even when it is
    // up again. `again`: it went down twice without going up, so first it is up for one look.
    // `told`: how often it was said that it went down.
    struct { bool down, spent, fresh, again; unsigned told; int64_t since, last; } is[BOTH];
    // Whether this desktop says it again while it is held, how long until it begins with that, and how long between. 0 is unknown.
    bool repeats;
    int64_t delay, gap;
    uint32_t stands;
    char names[BOTH][NAME_MOST];
} box = {.lock = LOCK_OPEN};

// GNOME says "Press <Control><Alt>space", in the language of the person, and more behind it when there are two ways. Others say
// it as people do.
void talk_key_portal_readable(char to[NAME_MOST], const char *said) {
    static const char *const signs[][2] = {{"<Control>", "Ctrl+"}, {"<Primary>", "Ctrl+"}, {"<Shift>", "Shift+"}, {"<Alt>", "Alt+"}, {"<Super>", "Super+"}};
    const char *at = strchr(said, '<');
    if (!at || !strchr(at, '>')) {
        put(to, !strncmp(said, "Press ", 6) ? said + 6 : said);
        return;
    }
    char keys[NAME_MOST] = "";
    size_t len = 0;
    while (*at == '<' && strchr(at, '>')) {
        size_t size = (size_t)(strchr(at, '>') - at) + 1;
        const char *as = NULL;
        for (size_t i = 0; i < sizeof signs / sizeof *signs; i++)
            if (!strncmp(at, signs[i][0], size)) as = signs[i][1];
        if (as && len + 8 < sizeof keys) len += (size_t)snprintf(keys + len, sizeof keys - len, "%s", as);
        at += size;
    }
    snprintf(keys + len, sizeof keys - len, "%.*s", (int)strcspn(at, " "), at);
    if (keys[len] >= 'a' && keys[len] <= 'z') keys[len] = (char)(keys[len] - 'a' + 'A');
    put(to, keys);
}

void talk_key_portal_tell(uint32_t stands, const char *hold, const char *send) {
    lock(&box.lock);
    box.stands = stands;
    put(box.names[TALK], hold);
    put(box.names[SEND], send);
    unlock(&box.lock);
}

// How long after the last word that it went down the next one still belongs to the same press.
static int64_t silence(int i) {
    int64_t ns = box.is[i].told > 1 ? 4 * box.gap : box.delay;
    return box.repeats && ns && ns + SLACK_NS < REPEAT_NS ? ns + SLACK_NS : REPEAT_NS;
}

void talk_key_portal_moved(const char *id, bool down) {
    lock(&box.lock);
    int64_t now = now_ns();
    for (int i = 0; i < BOTH; i++) {
        if (strcmp(id, talk_key_shortcuts[i].id)) continue;
        if (!down) {
            // It was held for long, and nothing was said in between: somebody has switched that off.
            if (box.is[i].down && box.is[i].told == 1 && now - box.is[i].since > REPEAT_NS) box.repeats = false;
            box.is[i].down = false;
            continue;
        }
        int64_t since_last = now - box.is[i].last;
        bool counted = box.is[i].down && !box.is[i].spent;
        bool first = !box.is[i].down || since_last > silence(i);
        // The silence may have been too short to mean anything, so next time it may be longer. After a really long one this is
        // another press.
        if (box.is[i].down && (first || box.is[i].told > 1)) box.gap = since_last < REPEAT_NS ? since_last : box.gap;
        else if (box.is[i].down && since_last > box.delay) box.delay = since_last;
        box.is[i].last = now;
        box.is[i].told = first ? 1 : box.is[i].told + 1;
        if (box.is[i].told > 2) box.repeats = true;
        if (!first) continue;
        // What begins while nobody looks never counts.
        box.is[i].spent = now - box.looked > NOBODY_NS;
        box.is[i].again = counted && !box.is[i].spent;
        box.is[i].fresh = !box.is[i].spent;
        box.is[i].down = true;
        box.is[i].since = now;
    }
    unlock(&box.lock);
}

static void all_up(void) {
    lock(&box.lock);
    memset(box.is, 0, sizeof box.is);
    unlock(&box.lock);
}

bool talk_key_portal_looked_within(int64_t ns) {
    lock(&box.lock);
    bool yes = now_ns() - box.looked < ns;
    unlock(&box.lock);
    return yes;
}

static void look_after(void) {
    const char *desktop = getenv("XDG_CURRENT_DESKTOP");
    lock(&box.lock);
    box.repeats = desktop && strstr(desktop, "GNOME");
    unlock(&box.lock);
    for (int hasty = 0;;) {
        int64_t from = now_ns();
        const char *no = talk_key_portal_live();
        all_up();
        if (no) talk_key_portal_tell(KEYS_REFUSED, no, "");
        // After a no it is only asked again when it was switched off and on. The portal itself may start again at any time, and
        // then we do too, but not in a hurry when that goes on and on.
        hasty = now_ns() - from < LONG_NS ? hasty + 1 : 0;
        int64_t rest = 1000000 * (int64_t)(hasty > 1 ? PAUSE_MS : 500);
        // Somebody who switches it on again right after a no wants to be asked.
        int64_t nobody = no ? NOBODY_NS / 2 : NOBODY_NS;
        for (from = now_ns(); talk_key_portal_looked_within(nobody) && (no || now_ns() - from < rest);) rest_ms(100);
        lock(&box.lock);
        bool over = now_ns() - box.looked >= nobody;
        if (over) box.running = false, box.stands = KEYS_UNKNOWN;
        unlock(&box.lock);
        if (over) return;
    }
}

void talk_key_portal_keys(uint64_t both[2]) {
    bool away = talk_key_away();
    lock(&box.lock);
    int64_t now = now_ns();
    bool none = now - box.looked > NOBODY_NS || away;
    box.looked = now;
    if (!box.running) box.running = apart(look_after);
    for (int i = 0; i < BOTH; i++) {
        if (none) box.is[i].fresh = box.is[i].again = false;
        if (none || now - box.is[i].since > talk_key_shortcuts[i].most) box.is[i].spent = true;
        if (box.repeats && now - box.is[i].last > silence(i)) box.is[i].spent = true;
        if (box.is[i].again) box.is[i].again = false;
        else if ((box.is[i].down && !box.is[i].spent) || box.is[i].fresh) both[0] |= talk_key_shortcuts[i].bits, box.is[i].fresh = false;
    }
    unlock(&box.lock);
}

uint32_t talk_key_portal_names(char *hold, char *send) {
    lock(&box.lock);
    uint32_t stands = box.stands;
    put(hold, box.names[TALK]);
    put(send, box.names[SEND]);
    unlock(&box.lock);
    if (stands == KEYS_UNKNOWN) *hold = *send = 0;
    return stands;
}
