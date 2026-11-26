/**
 * @file i18n.h
 * @brief eVenture Studio's interface language (the tools' setting, tool_i18n.py): English,
 *        or Spanish from i18n_es.inc. Book-language text (the console's labels) is not here.
 */
#ifndef STUDIO_I18N_H
#define STUDIO_I18N_H

/** @brief Read the language chosen (plat_ui_language()). */
void i18n_init(void);
/** @brief "en" or "es". */
const char *i18n_lang(void);
/** @brief The interface text for an English string (itself when Spanish has none). */
const char *tr(const char *en);
/**
 * @brief tr() with its {fields} filled: trf("§ {name} created", "name", n, NULL).
 * @return Text valid until the 8th call after this one.
 */
const char *trf(const char *en, ...);

#endif /* STUDIO_I18N_H */
