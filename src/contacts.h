#ifndef CONTACTS_H
#define CONTACTS_H

#include <glib.h>

G_BEGIN_DECLS

/*
 * contact_search_key():
 * @text: (nullable) (transfer none): UTF-8 text, or %NULL.
 *
 * Builds the matching key used by the future local-contact autocomplete:
 * Unicode case-folded, NFC-normalised, trimmed, with every run of Unicode
 * whitespace collapsed to a single ASCII space.
 *
 * Accents and punctuation are preserved. This is a *matching* key only: it is
 * never an e-mail address and must never be displayed as one or used to send
 * mail.
 *
 * Return value: (transfer full): a newly allocated UTF-8 string owned by the
 * caller (free it with g_free()), or %NULL if @text is %NULL or is not valid
 * UTF-8. Empty or all-whitespace input yields an allocated empty string.
 */
char *contact_search_key (const char *text);

/*
 * contact_matches():
 * @name: (nullable) (transfer none): contact display name, or %NULL.
 * @email: (nullable) (transfer none): e-mail address, or %NULL.
 * @query: (transfer none): search query.
 *
 * Case-insensitive Unicode substring matching. The query is normalised with
 * contact_search_key() and split on whitespace; every resulting term must
 * occur, in any order, as a substring of the normalised name or of the
 * normalised e-mail. The two fields are searched separately, so a term can
 * never match across the name/e-mail boundary.
 *
 * A %NULL @name or @email is an absent field. The input strings are never
 * modified, and the normalised forms are only used for matching: the original
 * address bytes are preserved by the caller.
 *
 * Return value: %TRUE when every query term matched, %FALSE when a term does
 * not match, when @query is %NULL, empty or whitespace-only, or when any
 * supplied field is not valid UTF-8.
 */
gboolean contact_matches (const char *name, const char *email, const char *query);

G_END_DECLS

#endif /* CONTACTS_H */
