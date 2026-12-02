/**
 * @file platform.c
 * @brief eVenture Studio's system layer (platform.h) for Linux, macOS, Windows and the web.
 *
 * Paths are UTF-8 everywhere; on Windows the program's manifest sets the UTF-8 code page, so
 * the C library (and NekoReader's loader) open them as they are.
 */
#include "platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#include <commdlg.h>
#define getpid GetCurrentProcessId
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

/* ------------------------------------------------------------------ */
/* files                                                                */
/* ------------------------------------------------------------------ */

unsigned char *plat_read(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return NULL; }
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *d = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    if (d) {
        d[n] = '\0';
        if (size) *size = (size_t)n;
    }
    return d;
}

int plat_write(const char *path, const void *data, size_t size) {
    char tmp[1200];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    int ok = fwrite(data, 1, size, f) == size;
    ok &= fclose(f) == 0;
    if (!ok) { remove(tmp); return -1; }
    if (rename(tmp, path)) { /* Windows: rename() doesn't replace */
        remove(path);
        if (rename(tmp, path)) { remove(tmp); return -1; }
    }
    return 0;
}

int plat_copy(const char *from, const char *to) {
    size_t n = 0;
    unsigned char *d = plat_read(from, &n);
    if (!d) return -1;
    int r = plat_write(to, d, n);
    free(d);
    return r;
}

int plat_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL || plat_is_dir(path);
}

int plat_is_dir(const char *path) {
#ifdef _WIN32
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

int plat_mkdirs(const char *dir) {
    char p[1200];
    snprintf(p, sizeof(p), "%s", dir);
    size_t n = strlen(p);
    while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\')) p[--n] = '\0';
    for (char *s = p + 1; *s; s++) {
        if (*s != '/' && *s != '\\') continue;
        char c = *s;
        *s = '\0';
        if (!plat_is_dir(p)) {
#ifdef _WIN32
            _mkdir(p);
#else
            mkdir(p, 0755);
#endif
        }
        *s = c;
    }
    if (plat_is_dir(p)) return 0;
#ifdef _WIN32
    return _mkdir(p);
#else
    return mkdir(p, 0755);
#endif
}

static char temp_dir[1024];

const char *plat_temp_dir(void) {
    if (temp_dir[0]) return temp_dir;
#ifdef __EMSCRIPTEN__
    snprintf(temp_dir, sizeof(temp_dir), "/tmp/studio");
#elif defined(_WIN32)
    char base[MAX_PATH];
    DWORD n = GetTempPathA(sizeof(base), base);
    snprintf(temp_dir, sizeof(temp_dir), "%seventure-studio-%lu", n ? base : ".\\", (unsigned long)getpid());
#else
    const char *base = getenv("TMPDIR");
    snprintf(temp_dir, sizeof(temp_dir), "%s/eventure-studio-%lu", base && *base ? base : "/tmp", (unsigned long)getpid());
#endif
    plat_mkdirs(temp_dir);
    return temp_dir;
}

/** @brief Remove a folder and everything in it. */
static void remove_tree(const char *dir) {
#ifdef _WIN32
    char pattern[1200], path[1200];
    snprintf(pattern, sizeof(pattern), "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
            snprintf(path, sizeof(path), "%s\\%s", dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_tree(path);
            else DeleteFileA(path);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(dir);
#else
    DIR *d = opendir(dir);
    struct dirent *e;
    char path[1200];
    while (d && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (plat_is_dir(path)) remove_tree(path);
        else remove(path);
    }
    if (d) closedir(d);
    rmdir(dir);
#endif
}

void plat_cleanup(void) {
    if (temp_dir[0]) remove_tree(temp_dir);
    temp_dir[0] = '\0';
}

/* ------------------------------------------------------------------ */
/* settings                                                             */
/* ------------------------------------------------------------------ */

#define MAX_SETTINGS 128
static struct { char key[64]; char value[512]; } settings[MAX_SETTINGS];
static int setting_count, settings_loaded;

#ifdef __EMSCRIPTEN__
EM_JS(char *, js_settings_load, (void), {
    var s = localStorage.getItem("eventure.studio") || "";
    var n = lengthBytesUTF8(s) + 1, p = _malloc(n);
    stringToUTF8(s, p, n);
    return p;
});
EM_JS(void, js_settings_store, (const char *text), { localStorage.setItem("eventure.studio", UTF8ToString(text)); });
#else
/** @brief The settings file: SDL's per-user folder for the program. */
static const char *settings_path(void) {
    static char path[1200];
    if (!path[0]) {
        char *dir = SDL_GetPrefPath("MiaUI", "eVenture Studio");
        snprintf(path, sizeof(path), "%ssettings.ini", dir ? dir : "");
        SDL_free(dir);
    }
    return path;
}
#endif

/** @brief Read the key=value lines once. */
static void settings_load(void) {
    if (settings_loaded) return;
    settings_loaded = 1;
#ifdef __EMSCRIPTEN__
    char *text = js_settings_load();
#else
    char *text = (char *)plat_read(settings_path(), NULL);
#endif
    for (char *line = text ? strtok(text, "\r\n") : NULL; line && setting_count < MAX_SETTINGS; line = strtok(NULL, "\r\n")) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        snprintf(settings[setting_count].key, sizeof(settings[0].key), "%s", line);
        snprintf(settings[setting_count].value, sizeof(settings[0].value), "%s", eq + 1);
        setting_count++;
    }
    free(text);
}

/** @brief Write them all back. */
static void settings_store(void) {
    char text[MAX_SETTINGS * 600];
    size_t n = 0;
    for (int i = 0; i < setting_count; i++)
        n += (size_t)snprintf(text + n, sizeof(text) - n, "%s=%s\n", settings[i].key, settings[i].value);
#ifdef __EMSCRIPTEN__
    js_settings_store(text);
#else
    plat_write(settings_path(), text, n);
#endif
}

const char *plat_setting(const char *key, const char *fallback) {
    settings_load();
    for (int i = 0; i < setting_count; i++)
        if (!strcmp(settings[i].key, key)) return settings[i].value;
    return fallback;
}

void plat_set_setting(const char *key, const char *value) {
    settings_load();
    int i = 0;
    while (i < setting_count && strcmp(settings[i].key, key)) i++;
    if (i == setting_count) {
        if (setting_count == MAX_SETTINGS) return;
        snprintf(settings[setting_count++].key, sizeof(settings[0].key), "%s", key);
    } else if (!strcmp(settings[i].value, value)) {
        return;
    }
    snprintf(settings[i].value, sizeof(settings[0].value), "%s", value);
    settings_store();
}

int plat_setting_int(const char *key, int fallback) {
    const char *v = plat_setting(key, NULL);
    return v && *v ? atoi(v) : fallback;
}

void plat_set_setting_int(const char *key, int value) {
    char v[24];
    snprintf(v, sizeof(v), "%d", value);
    plat_set_setting(key, v);
}

/* ------------------------------------------------------------------ */
/* the tools' interface language (tool_i18n.py)                         */
/* ------------------------------------------------------------------ */

#ifndef __EMSCRIPTEN__
/** @brief ~/.config/MiaUI/eventure-tools.json (XDG_CONFIG_HOME respected), as tool_i18n.py finds it. */
static const char *tools_config(void) {
    static char path[1200];
    const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
#ifdef _WIN32
    if (!home || !*home) home = getenv("USERPROFILE");
#endif
    if (xdg && *xdg) snprintf(path, sizeof(path), "%s/MiaUI/eventure-tools.json", xdg);
    else snprintf(path, sizeof(path), "%s/.config/MiaUI/eventure-tools.json", home ? home : ".");
    return path;
}
#endif

const char *plat_ui_language(void) {
    const char *env = getenv("EVENTURE_UI_LANG");
    if (env && (!strcmp(env, "en") || !strcmp(env, "es"))) return env;
#ifdef __EMSCRIPTEN__
    return !strcmp(plat_setting("ui_lang", "en"), "es") ? "es" : "en";
#else
    char *text = (char *)plat_read(tools_config(), NULL);
    const char *lang = "en";
    const char *k = text ? strstr(text, "\"ui_lang\"") : NULL;
    if (k && (k = strchr(k + 9, '"')) && !strncmp(k, "\"es\"", 4)) lang = "es";
    free(text);
    return lang;
#endif
}

void plat_set_ui_language(const char *lang) {
#ifdef __EMSCRIPTEN__
    plat_set_setting("ui_lang", lang);
#else
    const char *path = tools_config();
    char dir[1200], text[256];
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash) *slash = '\0';
    plat_mkdirs(dir);
    snprintf(text, sizeof(text), "{\"ui_lang\": \"%s\"}", lang); /* the file only holds this key today */
    plat_write(path, text, strlen(text));
#endif
}

/* ------------------------------------------------------------------ */
/* file dialogs                                                         */
/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */
/* the clipboard's picture                                              */
/* ------------------------------------------------------------------ */

#ifdef __EMSCRIPTEN__
EM_JS(void, js_paste_picture, (void), { Module.pastePicture(); });

unsigned char *plat_clipboard_picture(size_t *size) {
    (void)size;
    js_paste_picture();
    return PLAT_LATER;
}
#elif defined(_WIN32)
unsigned char *plat_clipboard_picture(size_t *size) {
    unsigned char *out = NULL;
    if (!OpenClipboard(NULL)) return NULL;
    UINT png = RegisterClipboardFormatA("PNG");
    HANDLE h = IsClipboardFormatAvailable(png) ? GetClipboardData(png) : NULL;
    if (h) { /* browsers and most programs put a PNG there */
        SIZE_T n = GlobalSize(h);
        void *src = GlobalLock(h);
        if (src && (out = malloc(n))) { memcpy(out, src, n); *size = n; }
        if (src) GlobalUnlock(h);
    } else if ((h = GetClipboardData(CF_DIB))) { /* else a DIB: a BMP file once it has its header */
        SIZE_T n = GlobalSize(h);
        BITMAPINFOHEADER *bi = GlobalLock(h);
        if (bi) {
            DWORD colors = bi->biClrUsed ? bi->biClrUsed : bi->biBitCount <= 8 ? 1u << bi->biBitCount : 0;
            DWORD masks = bi->biCompression == BI_BITFIELDS ? 12 : 0;
            DWORD off = 14 + bi->biSize + masks + colors * 4;
            if ((out = malloc(14 + n))) {
                out[0] = 'B'; out[1] = 'M';
                DWORD total = (DWORD)(14 + n);
                memcpy(out + 2, &total, 4);
                memset(out + 6, 0, 4);
                memcpy(out + 10, &off, 4);
                memcpy(out + 14, bi, n);
                *size = 14 + n;
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}
#else
/** @brief Everything a command prints (binary). @return malloc'd, or NULL when it printed nothing / failed. */
static unsigned char *run_bytes(const char *cmd, size_t *size) {
    FILE *p = popen(cmd, "r");
    if (!p) return NULL;
    size_t n = 0, cap = 1 << 16;
    unsigned char *d = malloc(cap);
    size_t got;
    while (d && (got = fread(d + n, 1, cap - n, p)) > 0) {
        n += got;
        if (n == cap) {
            unsigned char *d2 = realloc(d, cap *= 2);
            if (!d2) { free(d); d = NULL; }
            else d = d2;
        }
    }
    int status = pclose(p);
    if (!d || !n || status) { free(d); return NULL; }
    *size = n;
    return d;
}

unsigned char *plat_clipboard_picture(size_t *size) {
#ifdef __APPLE__
    /* «data PNGf89504E47...»: the clipboard as PNG, in hex */
    size_t n = 0;
    unsigned char *t = run_bytes("osascript -e 'the clipboard as «class PNGf»' 2>/dev/null", &n);
    if (!t) return NULL;
    const char *hex = strstr((const char *)t, "PNGf");
    unsigned char *out = hex ? malloc(n / 2 + 1) : NULL;
    size_t k = 0;
    for (const char *p = hex ? hex + 4 : ""; out && p[0] && p[1] && p[0] != '\xC2'; p += 2) {
        int hi = p[0] <= '9' ? p[0] - '0' : (p[0] | 32) - 'a' + 10, lo = p[1] <= '9' ? p[1] - '0' : (p[1] | 32) - 'a' + 10;
        if (hi < 0 || hi > 15 || lo < 0 || lo > 15) break;
        out[k++] = (unsigned char)(hi << 4 | lo);
    }
    free(t);
    if (!k) { free(out); return NULL; }
    *size = k;
    return out;
#else
    unsigned char *d = getenv("WAYLAND_DISPLAY") ? run_bytes("wl-paste --no-newline --type image/png 2>/dev/null", size) : NULL;
    if (!d) d = run_bytes("xclip -selection clipboard -t image/png -o 2>/dev/null", size);
    return d;
#endif
}
#endif

#ifdef __EMSCRIPTEN__
static PlatFileFn web_done;
static void *web_user;

/** @brief app.js / studio-page.js: the file the reader picked, written into the virtual file system (NULL = none). */
EMSCRIPTEN_KEEPALIVE void plat_web_picked(const char *path) {
    PlatFileFn done = web_done;
    web_done = NULL;
    if (done) done(path && *path ? path : NULL, web_user);
}

EM_JS(void, js_pick, (const char *accept), { Module.pickFile(UTF8ToString(accept)); });
EM_JS(void, js_download, (const char *path), { Module.downloadFile(UTF8ToString(path)); });

void plat_open_dialog(const char *title, const char *start_dir, const char *filter_name, const char *patterns,
                      PlatFileFn done, void *user) {
    char accept[256] = "";
    size_t n = 0;
    for (const char *p = patterns; *p;) { /* "*.cyoa *.json" -> ".cyoa,.json" */
        while (*p == ' ') p++;
        if (*p == '*') p++;
        const char *e = strchr(p, ' ');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len) n += (size_t)snprintf(accept + n, sizeof(accept) - n, "%s%.*s", n ? "," : "", (int)len, p);
        p += len;
    }
    web_done = done;
    web_user = user;
    js_pick(accept);
}

void plat_save_dialog(const char *title, const char *suggested, const char *filter_name, const char *patterns,
                      PlatFileFn done, void *user) {
    char path[600]; /* the browser asks where when the file is downloaded: only the name counts */
    const char *name = suggested && *suggested ? suggested : "book.cyoa", *slash = strrchr(name, '/');
    if (slash && slash[1]) name = slash + 1;
    plat_mkdirs("/books");
    snprintf(path, sizeof(path), "/books/%s", name);
    done(path, user);
}

void plat_saved(const char *path) { js_download(path); }

#else /* desktop */

void plat_saved(const char *path) { (void)path; }

#ifdef _WIN32
/**
 * @brief Windows' common Open / Save dialog (UTF-8 in and out).
 * @return 1 when a file was chosen (into out).
 */
static int win_dialog(int save, const char *title, const char *start, const char *filter_name, const char *patterns,
                      char *out, size_t out_size) {
    wchar_t file[1024] = L"", wtitle[256], wstart[1024], filter[512];
    MultiByteToWideChar(CP_UTF8, 0, title, -1, wtitle, 256);
    MultiByteToWideChar(CP_UTF8, 0, start ? start : "", -1, wstart, 1024);
    char f8[512], pats[256];
    snprintf(pats, sizeof(pats), "%s", patterns);
    for (char *p = pats; *p; p++)
        if (*p == ' ') *p = ';';
    int n = snprintf(f8, sizeof(f8), "%s (%s)", filter_name, patterns);
    f8[n++] = '\0';
    n += snprintf(f8 + n, sizeof(f8) - (size_t)n, "%s", pats);
    f8[n++] = '\0';
    f8[n++] = '\0';
    MultiByteToWideChar(CP_UTF8, 0, f8, n, filter, 512);
    OPENFILENAMEW of;
    memset(&of, 0, sizeof(of));
    of.lStructSize = sizeof(of);
    of.lpstrFilter = filter;
    of.lpstrFile = file;
    of.nMaxFile = 1024;
    of.lpstrTitle = wtitle;
    if (save) {
        wcsncpy(file, wstart, 1023); /* the name offered */
        of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    } else {
        of.lpstrInitialDir = wstart;
        of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    }
    if (!(save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of))) return 0;
    WideCharToMultiByte(CP_UTF8, 0, file, -1, out, (int)out_size, NULL, NULL);
    return 1;
}
#else
/** @brief Quote a string for the shell (single quotes). */
static void sh_quote(const char *s, char *out, size_t size) {
    size_t n = 0;
    out[n++] = '\'';
    for (; *s && n + 5 < size; s++) {
        if (*s == '\'') { memcpy(out + n, "'\\''", 4); n += 4; }
        else out[n++] = *s;
    }
    out[n++] = '\'';
    out[n] = '\0';
}

/** @brief Run a command and take the first line it prints. @return 1 when it printed a path. */
static int run_dialog(const char *cmd, char *out, size_t out_size) {
    FILE *p = popen(cmd, "r");
    if (!p) return 0;
    out[0] = '\0';
    if (!fgets(out, (int)out_size, p)) out[0] = '\0';
    int status = pclose(p);
    out[strcspn(out, "\r\n")] = '\0';
    return status == 0 && out[0] != '\0';
}

/** @brief Is a program on the PATH? */
static int have(const char *prog) {
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "command -v %s >/dev/null 2>&1", prog);
    return system(cmd) == 0;
}

/**
 * @brief The system's file dialog: osascript on macOS, zenity or kdialog on Linux.
 * @return 1 when a file was chosen (into out).
 */
static int unix_dialog(int save, const char *title, const char *start, const char *filter_name, const char *patterns,
                       char *out, size_t out_size) {
    char qt[600], qs[2400], cmd[4096];
    sh_quote(title, qt, sizeof(qt));
    sh_quote(start ? start : "", qs, sizeof(qs));
#ifdef __APPLE__
    char script[3000];
    if (save) {
        const char *name = strrchr(start ? start : "", '/');
        snprintf(script, sizeof(script), "POSIX path of (choose file name with prompt \"%s\" default name \"%s\")", title,
                 name ? name + 1 : (start ? start : ""));
    } else {
        snprintf(script, sizeof(script), "POSIX path of (choose file with prompt \"%s\")", title);
    }
    char qscript[3100];
    sh_quote(script, qscript, sizeof(qscript));
    snprintf(cmd, sizeof(cmd), "osascript -e %s 2>/dev/null", qscript);
    (void)filter_name; (void)patterns; (void)qs; (void)qt;
    return run_dialog(cmd, out, out_size);
#else
    char filter[600], qf[700];
    if (have("zenity")) {
        snprintf(filter, sizeof(filter), "%s | %s", filter_name, patterns);
        sh_quote(filter, qf, sizeof(qf));
        snprintf(cmd, sizeof(cmd), "zenity --file-selection --modal %s --title=%s --filename=%s --file-filter=%s 2>/dev/null",
                 save ? "--save --confirm-overwrite" : "", qt, qs, qf);
        return run_dialog(cmd, out, out_size);
    }
    if (have("kdialog")) {
        snprintf(filter, sizeof(filter), "%s|%s", patterns, filter_name);
        sh_quote(filter, qf, sizeof(qf));
        snprintf(cmd, sizeof(cmd), "kdialog --title %s %s %s %s 2>/dev/null", qt,
                 save ? "--getsavefilename" : "--getopenfilename", qs, qf);
        return run_dialog(cmd, out, out_size);
    }
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, "No file dialog found: install zenity or kdialog.", NULL);
    return 0;
#endif
}
#endif

void plat_open_dialog(const char *title, const char *start_dir, const char *filter_name, const char *patterns,
                      PlatFileFn done, void *user) {
    char out[1024];
#ifdef _WIN32
    int ok = win_dialog(0, title, start_dir, filter_name, patterns, out, sizeof(out));
#else
    char start[1100];
    snprintf(start, sizeof(start), "%s%s", start_dir ? start_dir : "", start_dir && *start_dir && start_dir[strlen(start_dir) - 1] != '/' ? "/" : "");
    int ok = unix_dialog(0, title, start, filter_name, patterns, out, sizeof(out));
#endif
    done(ok ? out : NULL, user);
}

void plat_save_dialog(const char *title, const char *suggested, const char *filter_name, const char *patterns,
                      PlatFileFn done, void *user) {
    char out[1024];
#ifdef _WIN32
    int ok = win_dialog(1, title, suggested, filter_name, patterns, out, sizeof(out));
#else
    int ok = unix_dialog(1, title, suggested, filter_name, patterns, out, sizeof(out));
#endif
    done(ok ? out : NULL, user);
}
#endif
