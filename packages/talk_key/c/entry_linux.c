// The desktop knows an app by the entry in its menus that has the app's name. A program that was only downloaded has none, and
// then the desktop gives it no shortcuts. So one is written, only when they are wanted, and only where there is none.
#include "linux.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

// By this we know our own.
static const char MARK[] = "X-MootStone-Made=true";

static const char *home_of(char *room, size_t size) {
    const char *data = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    int len = data && *data == '/' ? snprintf(room, size, "%s", data) : home && *home ? snprintf(room, size, "%s/.local/share", home) : -1;
    return len > 0 && (size_t)len < size ? room : NULL;
}

static bool shipped(void) {
    const char *dirs = getenv("XDG_DATA_DIRS");
    char path[4096];
    for (const char *at = dirs && *dirs ? dirs : "/usr/local/share:/usr/share"; *at;) {
        int len = (int)strcspn(at, ":");
        int n = snprintf(path, sizeof path, "%.*s/applications/" APP_ID ".desktop", len, at);
        if (len && n < (int)sizeof path && !access(path, F_OK)) return true;
        at += len + (at[len] == ':');
    }
    return false;
}

// This program, quoted twice as the entries want it: once for the command, and once for the text.
static bool command(char *to, size_t room) {
    char path[4096];
    const char *image = getenv("APPIMAGE");
    ssize_t len = image && *image == '/' ? snprintf(path, sizeof path, "%s", image) : readlink("/proc/self/exe", path, sizeof path);
    if (len <= 0 || len >= (ssize_t)sizeof path || room < 8 * (size_t)len + 3) return false;
    *to++ = '"';
    for (ssize_t i = 0; i < len; i++) {
        char c = path[i];
        if ((unsigned char)c < ' ') return false;
        if (c == '"' || c == '`' || c == '$') *to++ = '\\', *to++ = '\\';
        if (c == '\\') *to++ = '\\', *to++ = '\\', *to++ = '\\';
        if (c == '%') *to++ = '%';
        *to++ = c;
    }
    *to++ = '"', *to = 0;
    return true;
}

static bool folders(char *path) {
    for (char *at = path + 1; (at = strchr(at, '/')); at++) {
        *at = 0;
        bool well = !mkdir(path, 0700) || errno == EEXIST;
        *at = '/';
        if (!well) return false;
    }
    return true;
}

// Beside it first, so that nobody ever reads half of it.
static bool write_whole(const char *path, const char *text) {
    char beside[4200];
    snprintf(beside, sizeof beside, "%s.%ld", path, (long)getpid());
    int file = open(beside, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (file < 0) return false;
    size_t len = strlen(text);
    bool well = write(file, text, len) == (ssize_t)len && !fsync(file);
    well = !close(file) && well && !rename(beside, path);
    if (!well) unlink(beside);
    return well;
}

bool talk_key_entry(void) {
    static char exec[8 * 4096 + 4], want[sizeof exec + 512], is[sizeof want];
    char data[4000], path[4100];
    if (!home_of(data, sizeof data)) return shipped();
    snprintf(path, sizeof path, "%s/applications/" APP_ID ".desktop", data);
    int file = open(path, O_RDONLY | O_CLOEXEC);
    ssize_t len = file < 0 ? -1 : read(file, is, sizeof is - 1);
    if (file >= 0) close(file);
    is[len > 0 ? len : 0] = 0;
    // Theirs stays as it is.
    if (file >= 0 && !strstr(is, MARK)) return true;
    if (file < 0 && shipped()) return true;
    if (!command(exec, sizeof exec)) return false;
    // It is not shown in the menus, because nobody asked for that. `Hidden` would mean that there is no such app.
    snprintf(want, sizeof want, "[Desktop Entry]\nType=Application\nName=MootStone\nExec=%s\nTerminal=false\nNoDisplay=true\n%s\n", exec, MARK);
    return !strcmp(is, want) || (folders(path) && write_whole(path, want));
}
