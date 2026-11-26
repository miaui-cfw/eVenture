/**
 * @file main.c
 * @brief eVenture Studio: the gamebook creator, in C for Linux, Windows, macOS and the web.
 *        This file opens the window (SDL2 + OpenGL 3 / WebGL 2), starts Dear ImGui (cimgui)
 *        with the dark palette, and runs the frames; ui.c is the window's content.
 *
 * Usage: eventure-studio [book.cyoa]
 */
#include "app.h"

#include "artstudio.h"
#include "picture.h"
#include "platform.h"

#include <SDL.h>
#include <SDL_opengl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cimgui_impl.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

SDL_Window *studio_window;

void ui_init(const char *initial);
void studio_request_quit(void);
void studio_open_path(const char *path);
void studio_picture_path(const char *path);

#ifdef __EMSCRIPTEN__
/**
 * @brief Type text into the field being edited: what the page's hidden textarea received (an
 *        accent composed with a dead key, an IME), which SDL's keypress text never brings.
 * @param text UTF-8 text.
 */
EMSCRIPTEN_KEEPALIVE void studio_type_text(const char *text) { ImGuiIO_AddInputCharactersUTF8(igGetIO_Nil(), text); }

/** @brief The browser's clipboard text as the page's last paste event left it (ImGui's paste reads it). */
static char *web_clip;

/**
 * @brief The page's paste event: keep the browser's clipboard text for ImGui's own Ctrl+V. The
 *        event comes in the same task as the key, before the next frame, so ImGui pastes it with
 *        its own rules (new lines in the multi-line fields, the selection replaced, undo); typed
 *        characters would be dropped, as ImGui ignores them while Ctrl is held.
 * @param text UTF-8 text.
 */
EMSCRIPTEN_KEEPALIVE void studio_clipboard_text(const char *text) {
    free(web_clip);
    web_clip = strdup(text);
}

/* copying out goes to the browser's clipboard; pasting comes in through studio_clipboard_text() */
EM_JS(void, js_copy_text, (const char *text), { navigator.clipboard?.writeText(UTF8ToString(text)).catch(() => {}); });

/** @brief ImGui's copy (Ctrl+C / Ctrl+X in a field): the browser's clipboard, and ours for a paste before the next paste event. */
static void web_set_clipboard(ImGuiContext *ctx, const char *text) {
    (void)ctx;
    js_copy_text(text);
    studio_clipboard_text(text);
}

/** @brief ImGui's paste: the text of the page's last paste event. */
static const char *web_get_clipboard(ImGuiContext *ctx) { (void)ctx; return web_clip ? web_clip : ""; }

/**
 * @brief The text selected in the field being edited, for the page's copy / cut events (they
 *        come before ImGui's own Ctrl+C / Ctrl+X, and only they may fill the browser's clipboard).
 * @return The selection (valid until the next call), or "" when there is none.
 */
EMSCRIPTEN_KEEPALIVE const char *studio_selected_text(void) {
    static char *copy;
    ImGuiID id = igGetActiveID();
    ImGuiInputTextState *st = id ? igGetInputTextState(id) : NULL;
    if (!st || !st->TextSrc || !ImGuiInputTextState_HasSelection(st)) return "";
    int a = ImGuiInputTextState_GetSelectionStart(st), b = ImGuiInputTextState_GetSelectionEnd(st);
    if (a > b) { int t = a; a = b; b = t; }
    if (a < 0 || b > st->TextLen) return "";
    free(copy);
    copy = malloc((size_t)(b - a) + 1);
    if (!copy) return "";
    memcpy(copy, st->TextSrc + a, (size_t)(b - a));
    copy[b - a] = 0;
    return copy;
}
#endif

/**
 * @brief The dark palette (cyoa_creator.py dark_palette(), the user's MateriaYaruDark look):
 *        base #252A33, window #2B2F38, white text, the green accent for what is active.
 */
static void dark_style(void) {
    ImGuiStyle *st = igGetStyle();
    igStyleColorsDark(st);
    ImVec4 *c = st->Colors;
#define HEX(i, h) (c[i] = (ImVec4){ ((h) >> 16 & 255) / 255.0f, ((h) >> 8 & 255) / 255.0f, ((h) & 255) / 255.0f, 1 })
    HEX(ImGuiCol_WindowBg, 0x2B2F38);
    HEX(ImGuiCol_ChildBg, 0x2B2F38);
    HEX(ImGuiCol_PopupBg, 0x252A33);
    HEX(ImGuiCol_MenuBarBg, 0x252A33);
    HEX(ImGuiCol_FrameBg, 0x252A33);
    HEX(ImGuiCol_FrameBgHovered, 0x313744);
    HEX(ImGuiCol_FrameBgActive, 0x363D4B);
    HEX(ImGuiCol_Button, 0x353A45);
    HEX(ImGuiCol_ButtonHovered, 0x414857);
    HEX(ImGuiCol_ButtonActive, 0x4B5366);
    HEX(ImGuiCol_Header, 0x3E4A5E);
    HEX(ImGuiCol_HeaderHovered, 0x4A5870);
    HEX(ImGuiCol_HeaderActive, 0x56657F);
    HEX(ImGuiCol_Text, 0xFFFFFF);
    HEX(ImGuiCol_TextDisabled, 0x9AA0AA);
    HEX(ImGuiCol_Border, 0x4A5263);
    HEX(ImGuiCol_Separator, 0x4A5263);
    HEX(ImGuiCol_CheckMark, 0x88D498);
    HEX(ImGuiCol_SliderGrab, 0x88D498);
    HEX(ImGuiCol_TableHeaderBg, 0x353A45);
    HEX(ImGuiCol_TableRowBg, 0x252A33);
    HEX(ImGuiCol_TableRowBgAlt, 0x2B3039);
    HEX(ImGuiCol_TitleBg, 0x252A33);
    HEX(ImGuiCol_TitleBgActive, 0x353A45);
    HEX(ImGuiCol_NavCursor, 0x88D498);
#undef HEX
    c[ImGuiCol_ModalWindowDimBg] = (ImVec4){ 0, 0, 0, 0.55f };
    c[ImGuiCol_TextSelectedBg] = (ImVec4){ 0.53f, 0.83f, 0.60f, 0.35f };
    st->FrameRounding = 3;
    st->FrameBorderSize = 1; /* fields stand out from the window, as Qt draws them */
    st->PopupRounding = 3;
    st->WindowPadding = (ImVec2){ 8, 8 };
}

/** @brief The interface font (Atkinson Hyperlegible Next) with Literata for the symbols it lacks; a monospaced one. */
static void fonts(void) {
    ImGuiIO *io = igGetIO_Nil();
    size_t n = 0;
    const unsigned char *ui = mw_resource("fonts/AtkinsonHyperlegibleNext-Regular.ttf", &n);
    ImFontConfig *cfg = ImFontConfig_ImFontConfig();
    cfg->FontDataOwnedByAtlas = false; /* built into the program */
    if (ui) ImFontAtlas_AddFontFromMemoryTTF(io->Fonts, (void *)ui, (int)n, 17, cfg, NULL);
    const unsigned char *sym = mw_resource("fonts/Literata-Regular.ttf", &n);
    if (ui && sym) {
        cfg->MergeMode = true; /* ■ ◆ ↑ ↓ ← → */
        ImFontAtlas_AddFontFromMemoryTTF(io->Fonts, (void *)sym, (int)n, 17, cfg, NULL);
    }
    ImFontConfig_destroy(cfg);
    app.mono = ImFontAtlas_AddFontDefault(io->Fonts, NULL);
    if (!ui) io->FontDefault = app.mono;
}

static int running = 1;

#ifdef __EMSCRIPTEN__
EM_JS(int, js_window_w, (void), { return window.innerWidth; });
EM_JS(int, js_window_h, (void), { return window.innerHeight; });

/** @brief The canvas follows the browser window. */
static void fit_canvas(void) {
    int w = js_window_w(), h = js_window_h(), cw = 0, ch = 0;
    SDL_GetWindowSize(studio_window, &cw, &ch);
    if (w > 0 && h > 0 && (w != cw || h != ch)) SDL_SetWindowSize(studio_window, w, h);
}
#endif

/**
 * @brief Tests: with EVENTURE_STUDIO_SHOT=file.ppm the window is saved there after a few frames
 *        and Studio quits (EVENTURE_STUDIO_GOTO=node opens a node first).
 */
static void test_shot(void) {
    static int frames;
    const char *path = getenv("EVENTURE_STUDIO_SHOT");
    if (!path || ++frames < 12) return;
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(studio_window, &w, &h);
    unsigned char *px = malloc((size_t)w * (size_t)h * 4);
    FILE *f = px ? fopen(path, "wb") : NULL;
    if (f) {
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int y = h - 1; y >= 0; y--)
            for (int x = 0; x < w; x++) fwrite(px + ((size_t)y * w + x) * 4, 1, 3, f);
        fclose(f);
    }
    free(px);
    running = 0;
}

/** @brief One frame: events, the window, the drawing. */
static void frame(void) {
    SDL_Event e;
    int any = 0;
#ifndef __EMSCRIPTEN__
    if (!app.animating && !app.ed.edit_at && !app.map.rebuild_at) { /* idle: wait for something to happen */
        if (SDL_WaitEventTimeout(&e, 250)) { any = 1; goto handle; }
    }
#endif
    while (SDL_PollEvent(&e)) {
        any = 1;
#ifndef __EMSCRIPTEN__
    handle:
#endif
        ImGui_ImplSDL2_ProcessEvent(&e);
        if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)) studio_request_quit();
        if (e.type == SDL_DROPFILE) { /* a book opens; a picture goes to the node shown */
            const char *dot = strrchr(e.drop.file, '.');
            static const char *const pics[] = { ".png", ".jpg", ".jpeg", ".webp", ".bmp", ".gif", ".PNG", ".JPG", ".JPEG" };
            int picture = 0;
            for (size_t i = 0; dot && i < sizeof(pics) / sizeof(pics[0]); i++) picture |= !strcmp(dot, pics[i]);
            if (picture && app.open) studio_picture_path(e.drop.file);
            else studio_open_path(e.drop.file);
            SDL_free(e.drop.file);
        }
    }
    (void)any;
#ifdef __EMSCRIPTEN__
    fit_canvas();
#endif
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    igNewFrame();
    ui_frame();
    igRender();
    ImGuiIO *io = igGetIO_Nil();
    glViewport(0, 0, (int)(io->DisplaySize.x * io->DisplayFramebufferScale.x), (int)(io->DisplaySize.y * io->DisplayFramebufferScale.y));
    glClearColor(0.17f, 0.18f, 0.22f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(igGetDrawData());
    test_shot();
    SDL_GL_SwapWindow(studio_window);
    if (app.quit) running = 0;
#ifdef __EMSCRIPTEN__
    if (!running) emscripten_cancel_main_loop();
#endif
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
#ifdef __EMSCRIPTEN__
    const char *glsl = "#version 300 es";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#elif defined(__APPLE__)
    const char *glsl = "#version 150";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#else
    const char *glsl = "#version 130";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    studio_window = SDL_CreateWindow("eVenture Studio", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 960,
                                     SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_GLContext gl = studio_window ? SDL_GL_CreateContext(studio_window) : NULL;
    if (!gl) {
        fprintf(stderr, "OpenGL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_MakeCurrent(studio_window, gl);
    SDL_GL_SetSwapInterval(1);
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

    igCreateContext(NULL);
    ImGuiIO *io = igGetIO_Nil();
    io->IniFilename = NULL; /* Studio keeps its own settings (platform.c) */
    io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    dark_style();
    fonts();
    ImGui_ImplSDL2_InitForOpenGL(studio_window, gl);
    ImGui_ImplOpenGL3_Init(glsl);
#ifdef __EMSCRIPTEN__
    igGetPlatformIO_Nil()->Platform_SetClipboardTextFn = web_set_clipboard;
    igGetPlatformIO_Nil()->Platform_GetClipboardTextFn = web_get_clipboard;
#endif

    ui_init(argc > 1 ? argv[1] : NULL);
    if (getenv("EVENTURE_STUDIO_GOTO")) goto_node(getenv("EVENTURE_STUDIO_GOTO"), 1);
    if (getenv("EVENTURE_STUDIO_PRESS")) { void studio_test_press(const char *); studio_test_press(getenv("EVENTURE_STUDIO_PRESS")); }
    const char *pic = getenv("EVENTURE_STUDIO_PICTURE"), *art = getenv("EVENTURE_STUDIO_ART");
    if ((pic || art) && app.open) { /* tests: add a picture to the node shown / open Art Studio on it */
        size_t n = 0;
        unsigned char *d = plat_read(pic ? pic : art, &n);
        if (d && pic) add_picture(app.shown, d, n, is_jpeg(d, n));
        if (d && art) artstudio_open(app.shown, d, n, !is_jpeg(d, n), getenv("EVENTURE_STUDIO_EVENT") != NULL);
        free(d);
    }
    if (getenv("EVENTURE_STUDIO_REAPPLY") && app.open) { /* tests: every node through the editor, unchanged */
        Jv *nodes = bf_nodes(&app.file);
        for (int i = 0; i < nodes->count; i++) {
            char name[96];
            snprintf(name, sizeof(name), "%s", nodes->keys[i]);
            editor_load(name);
            editor_apply();
        }
        char *text = jv_dump(app.file.book, 2);
        FILE *f = fopen(getenv("EVENTURE_STUDIO_REAPPLY"), "wb");
        if (f && text) fputs(text, f);
        if (f) fclose(f);
        free(text);
        return 0;
    }
#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop(frame, 0, 1);
#else
    while (running) frame();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    igDestroyContext(NULL);
    SDL_GL_DeleteContext(gl);
    SDL_DestroyWindow(studio_window);
    plat_cleanup();
    SDL_Quit();
#endif
    return 0;
}
