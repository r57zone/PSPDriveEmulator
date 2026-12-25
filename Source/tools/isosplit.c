/* isosplit: teilt grosse ISO-Images fuer PSPDVD in .001, .002, ... */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <wchar.h>

#define PART_SIZE 4000000000ULL             /* = 1953125 ganze Sektoren */
#define BUF_SIZE  (4 * 1024 * 1024)
#define MAX_PARTS 32
#define PATH_LEN  1024

static void say(const wchar_t *text)
{
    DWORD n, mode;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    char utf8[4096];

    if (GetConsoleMode(out, &mode)) {
        WriteConsoleW(out, text, (DWORD)wcslen(text), &n, NULL);
    } else {
        int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8), NULL, NULL);
        if (len > 1)
            WriteFile(out, utf8, len - 1, &n, NULL);
    }
}

static void part_name(wchar_t *out, const wchar_t *src, int index)
{
    _snwprintf(out, PATH_LEN - 1, L"%ls.%03d", src, index);
    out[PATH_LEN - 1] = 0;
}

static int split(const wchar_t *src, unsigned long long part_size)
{
    static unsigned char buf[BUF_SIZE];
    wchar_t name[PATH_LEN], line[PATH_LEN + 128];
    LARGE_INTEGER size;
    ULARGE_INTEGER avail;
    unsigned long long left, done = 0;
    int parts, i, created = 0, percent = -1;
    HANDLE in, out = INVALID_HANDLE_VALUE;

    in = CreateFileW(src, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
            FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (in == INVALID_HANDLE_VALUE || !GetFileSizeEx(in, &size)) {
        say(L"Cannot open the file.\n");
        return 1;
    }
    if ((unsigned long long)size.QuadPart <= part_size) {
        say(L"No split needed: copy the .iso as it is.\n");
        CloseHandle(in);
        return 0;
    }
    parts = (int)((size.QuadPart + part_size - 1) / part_size);
    if (parts > MAX_PARTS || wcslen(src) > PATH_LEN - 8) {
        say(L"Image too large or path too long.\n");
        goto fail;
    }
    /* nichts ueberschreiben, auch keine uebrig gebliebenen Teile */
    for (i = 1; i <= MAX_PARTS; i++) {
        part_name(name, src, i);
        if (GetFileAttributesW(name) != INVALID_FILE_ATTRIBUTES) {
            _snwprintf(line, PATH_LEN + 127, L"Already exists: %ls\n", name);
            say(line);
            goto fail;
        }
    }
    {
        wchar_t dir[PATH_LEN], *file;
        if (GetFullPathNameW(src, PATH_LEN, dir, &file) && file) {
            *file = 0;
            if (GetDiskFreeSpaceExW(dir, &avail, NULL, NULL)
                    && avail.QuadPart < (unsigned long long)size.QuadPart) {
                say(L"Not enough free disk space.\n");
                goto fail;
            }
        }
    }

    for (i = 1; i <= parts; i++) {
        part_name(name, src, i);
        out = CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
        if (out == INVALID_HANDLE_VALUE)
            goto io_error;
        created = i;
        left = (unsigned long long)size.QuadPart - done;
        if (left > part_size)
            left = part_size;
        while (left) {
            DWORD want = left > BUF_SIZE ? BUF_SIZE : (DWORD)left, got, put;
            if (!ReadFile(in, buf, want, &got, NULL) || got != want
                    || !WriteFile(out, buf, got, &put, NULL) || put != got)
                goto io_error;
            left -= got;
            done += got;
            if ((int)(done * 100 / size.QuadPart) != percent) {
                percent = (int)(done * 100 / size.QuadPart);
                _snwprintf(line, 127, L"\r%d/%d  %d %%   ", i, parts, percent);
                say(line);
            }
        }
        if (!CloseHandle(out)) {
            out = INVALID_HANDLE_VALUE;
            goto io_error;
        }
        out = INVALID_HANDLE_VALUE;
    }
    CloseHandle(in);
    say(L"\nDone. Copy all parts to ISO_IMAGES.\n");
    return 0;

io_error:
    say(L"\nRead or write error.\n");
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    for (i = 1; i <= created; i++) {
        part_name(name, src, i);
        DeleteFileW(name);
    }
fail:
    CloseHandle(in);
    return 1;
}

int wmain(int argc, wchar_t **argv)
{
    wchar_t chosen[PATH_LEN] = L"";
    const wchar_t *src = argc > 1 ? argv[1] : NULL;
    unsigned long long part_size = PART_SIZE;
    int ret, interactive = argc < 2;
    DWORD list[2];

    /* zweiter Parameter: Teilgroesse in MiB (hoechstens 4095) */
    if (argc > 2) {
        unsigned long mib = wcstoul(argv[2], NULL, 10);
        if (!mib || mib > 4095) {
            say(L"Usage: isosplit image.iso [part size in MiB, 1-4095]\n");
            return 1;
        }
        part_size = mib * 1024ULL * 1024;
    }
    if (!src) {
        OPENFILENAMEW of = { 0 };
        of.lStructSize = sizeof(of);
        of.lpstrFilter = L"ISO images\0*.iso\0";
        of.lpstrFile = chosen;
        of.nMaxFile = PATH_LEN;
        of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
        if (!GetOpenFileNameW(&of))
            return 0;
        src = chosen;
    }
    ret = split(src, part_size);
    /* Fenster offen halten bei Doppelklick oder Drag and Drop */
    if (interactive || GetConsoleProcessList(list, 2) == 1) {
        say(L"Press Enter ...");
        getwchar();
    }
    return ret;
}
