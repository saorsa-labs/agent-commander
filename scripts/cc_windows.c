// Stands in for clang when Blood builds on Windows: BLOOD_CC names it.
//
// Blood links against vcruntime140.dll, which not every Windows has, and there the program would not open. This one
// changes that part of the link, so that it goes into the program. ucrtbase.dll stays outside, because it is part of
// Windows. All else goes to clang as it came.
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <windows.h>

static wchar_t *swap(wchar_t *in, const wchar_t *from, const wchar_t *to) {
    size_t n = 1, a = wcslen(from), b = wcslen(to);
    for (wchar_t *p = in; (p = wcsstr(p, from)); p += a) n++;
    wchar_t *out = malloc((wcslen(in) + n * b + 1) * sizeof *out), *w = out;
    if (!out) exit(1);
    for (wchar_t *p; (p = wcsstr(in, from)); in = p + a) {
        wmemcpy(w, in, (size_t)(p - in));
        w += p - in;
        wmemcpy(w, to, b);
        w += b;
    }
    wcscpy(w, in);
    return out;
}

int main(void) {
    // The words as they were written, without the first, which is this program.
    wchar_t *all = GetCommandLineW();
    int quoted = 0;
    while (*all && (quoted || (*all != L' ' && *all != L'\t'))) quoted ^= *all++ == L'"';
    int links = wcsstr(all, L"-fuse-ld=") != NULL && wcsstr(all, L" -c ") == NULL;
    if (links) {
        all = swap(all, L"-fms-runtime-lib=dll", L"-fms-runtime-lib=static");
        all = swap(all, L"/NODEFAULTLIB:libcmt", L"/NODEFAULTLIB:msvcrt");
        all = swap(all, L"-lmsvcrt", L"-llibcmt");
        all = swap(all, L"-lvcruntime", L"-llibvcruntime");
    }
    const wchar_t *more = links ? L" -Wl,/NODEFAULTLIB:msvcrt -Wl,/NODEFAULTLIB:vcruntime -Wl,/NODEFAULTLIB:libucrt"
                                  L" -Wl,/DEFAULTLIB:libcmt -Wl,/DEFAULTLIB:libvcruntime -Wl,/DEFAULTLIB:ucrt" : L"";
    size_t size = wcslen(all) + wcslen(more) + 16;
    wchar_t *line = malloc(size * sizeof *line);
    if (!line) return 1;
    swprintf(line, size, L"clang%ls%ls", all, more);
    const wchar_t *note = _wgetenv(L"CC_WINDOWS_LOG");
    FILE *f = links && note ? _wfopen(note, L"a, ccs=UTF-8") : NULL;
    if (f) { fwprintf(f, L"%ls\n", line); fclose(f); }

    STARTUPINFOW start;
    PROCESS_INFORMATION it;
    GetStartupInfoW(&start);
    if (!CreateProcessW(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &start, &it)) {
        fprintf(stderr, "cc_windows: clang could not be started (%lu)\n", GetLastError());
        return 1;
    }
    DWORD code = 1;
    WaitForSingleObject(it.hProcess, INFINITE);
    GetExitCodeProcess(it.hProcess, &code);
    return (int)code;
}
