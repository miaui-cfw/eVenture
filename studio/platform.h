/**
 * @file platform.h
 * @brief What eVenture Studio needs from the system, the same on Linux, Windows, macOS and
 *        the web: files, a temp folder, settings, the clipboard's text, file dialogs.
 *
 * File dialogs are the system's own on the desktop (Windows' common dialogs, macOS'
 * osascript, zenity / kdialog on Linux) and the browser's on the web; their answer arrives
 * through a callback (at once on the desktop, later on the web).
 */
#ifndef STUDIO_PLATFORM_H
#define STUDIO_PLATFORM_H

#include <stddef.h>

/* files */
unsigned char *plat_read(const char *path, size_t *size);           /**< malloc'd, NUL-terminated; NULL on failure. */
int plat_write(const char *path, const void *data, size_t size);     /**< Through a .tmp and a rename. @return 0 on success. */
int plat_copy(const char *from, const char *to);                     /**< @return 0 on success. */
int plat_exists(const char *path);
int plat_is_dir(const char *path);
int plat_mkdirs(const char *dir);                                    /**< mkdir -p. @return 0 on success. */
const char *plat_temp_dir(void);                                     /**< This session's folder (removed by plat_cleanup()). */
void plat_cleanup(void);

/* settings (the desktop: a file in the user's config folder; the web: localStorage) */
const char *plat_setting(const char *key, const char *fallback);
void plat_set_setting(const char *key, const char *value);
int plat_setting_int(const char *key, int fallback);
void plat_set_setting_int(const char *key, int value);

/** @brief The tools' interface language (tool_i18n.py): EVENTURE_UI_LANG, else ~/.config/MiaUI/eventure-tools.json, else "en". */
const char *plat_ui_language(void);
void plat_set_ui_language(const char *lang);

/* dialogs */
typedef void (*PlatFileFn)(const char *path, void *user); /**< path NULL: cancelled. */
void plat_open_dialog(const char *title, const char *start_dir, const char *filter_name, const char *patterns,
                      PlatFileFn done, void *user);         /**< patterns: "*.cyoa *.json". */
void plat_save_dialog(const char *title, const char *suggested, const char *filter_name, const char *patterns,
                      PlatFileFn done, void *user);
/** Returned by plat_clipboard_picture() on the web: the browser answers later (studio_picture_path()). */
#define PLAT_LATER ((unsigned char *)1)

/**
 * @brief The picture in the clipboard, as a file (PNG, or BMP from Windows' DIB).
 * @return malloc'd bytes, NULL when there is none, or PLAT_LATER (the web).
 */
unsigned char *plat_clipboard_picture(size_t *size);

/** @brief After a save: the web offers the file as a download (the desktop wrote it in place already). */
void plat_saved(const char *path);

#endif /* STUDIO_PLATFORM_H */
