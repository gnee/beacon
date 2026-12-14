/* contacts.c
 *
 * Isolated B7 utility experiment.
 *
 * A tiny, self-contained text normalisation/matching helper intended for a
 * future local-contact autocomplete. It deliberately implements nothing else:
 * no address book, no persistence, no synchronisation, no RFC 5322 address
 * validation and no network access. See TASK.md and README.md.
 *
 * The strings produced here are *matching keys*: they are case-folded and
 * normalised, they are never e-mail addresses and must never be shown to a
 * user or used to send mail.
 */

#include "contacts.h"

/* ------------------------------------------------------------------ */
/* Case folding                                                        */
/* ------------------------------------------------------------------ */

/*
 * g_utf8_casefold() applies the full Unicode case folding defined by the
 * linked GLib version, including the multi-character expansions ("ss" for
 * U+00DF/U+1E9E, "fi" for U+FB01, ...) and the preservation of combining
 * marks: U+0130 folds to "i" + U+0307, not to a bare "i". This utility
 * deliberately uses GLib's defined folding instead of a custom table, so it
 * never drops marks or punctuation and its behaviour is documented Unicode
 * behaviour rather than an invented approximation.
 */

/* ------------------------------------------------------------------ */
/* Whitespace                                                          */
/* ------------------------------------------------------------------ */

/*
 * Trims and collapses every run of Unicode whitespace into a single ASCII
 * space. Precondition: @str is valid UTF-8.
 */
static gchar *
collapse_whitespace (const char *str)
{
  GString   *out;
  const char *p;
  gboolean   pending_space = FALSE;

  g_return_val_if_fail (str != NULL, NULL);

  out = g_string_new (NULL);
  for (p = str; *p != '\0'; )
  {
    const char *next = g_utf8_next_char (p);

    if (g_unichar_isspace (g_utf8_get_char (p)))
    {
      /* Leading whitespace is dropped: only a space that follows at least one
       * non-space character can become the single separator. Trailing
       * whitespace is dropped because the loop simply ends. */
      if (out->len > 0)
        pending_space = TRUE;
    }
    else
    {
      if (pending_space)
      {
        g_string_append_c (out, ' ');
        pending_space = FALSE;
      }
      g_string_append_len (out, p, (gssize) (next - p));
    }

    p = next;
  }

  return g_string_free (out, FALSE);
}

/* ------------------------------------------------------------------ */
/* Key building                                                        */
/* ------------------------------------------------------------------ */

/* Precondition: @text is valid UTF-8. */
static gchar *
build_search_key (const char *text)
{
  gchar *decomposed;
  gchar *folded;
  gchar *normalized;
  gchar *key;

  /* Canonical decomposition FIRST: case folding can turn a combining mark
   * into a spacing character (GLib folds U+0345 to a spacing U+03B9), so
   * folding must only ever see canonically ordered input. Folding an
   * unnormalized input can leave marks out of order relative to the folded
   * text, and the later NFC cannot recover the canonical equivalence, so
   * canonically equivalent inputs would produce different keys (see
   * REVIEW.md and the canonical-equivalence test). */
  decomposed = g_utf8_normalize (text, -1, G_NORMALIZE_DEFAULT);
  folded = g_utf8_casefold (decomposed, -1);
  g_free (decomposed);

  /* NFC: a decomposed input ("E" + U+0301) and its composed form ("É")
   * must produce the same key. */
  normalized = g_utf8_normalize (folded, -1, G_NORMALIZE_DEFAULT_COMPOSE);
  g_free (folded);

  key = collapse_whitespace (normalized);
  g_free (normalized);

  return key;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

char *
contact_search_key (const char *text)
{
  if (text == NULL)
    return NULL;

  if (!g_utf8_validate (text, -1, NULL))
    return NULL;

  return build_search_key (text);
}

gboolean
contact_matches (const char *name, const char *email, const char *query)
{
  gchar  *query_key;
  gchar  *name_key;
  gchar  *email_key;
  gchar **terms;
  gboolean all_matched = TRUE;
  guint    i;

  if (query == NULL)
    return FALSE;

  if (name != NULL && !g_utf8_validate (name, -1, NULL))
    return FALSE;

  if (email != NULL && !g_utf8_validate (email, -1, NULL))
    return FALSE;

  query_key = contact_search_key (query);
  if (query_key == NULL) /* defensive: the checks above already exclude this */
    return FALSE;

  /* Empty or whitespace-only query: nothing to match. */
  if (query_key[0] == '\0')
  {
    g_free (query_key);
    return FALSE;
  }

  /* Absent fields become empty keys: no term can ever match them. */
  name_key  = (name  != NULL) ? contact_search_key (name)  : g_strdup ("");
  email_key = (email != NULL) ? contact_search_key (email) : g_strdup ("");

  /* query_key is trimmed and collapsed, so no empty term can appear. */
  terms = g_strsplit (query_key, " ", -1);
  for (i = 0; terms[i] != NULL; i++)
  {
    gboolean matched;

    if (terms[i][0] == '\0')
      continue;

    /* Each field is searched on its own: a term can never span the boundary
     * between the name and the e-mail. */
    matched = (g_strstr_len (name_key, -1, terms[i]) != NULL) ||
              (g_strstr_len (email_key, -1, terms[i]) != NULL);

    if (!matched)
    {
      all_matched = FALSE;
      break;
    }
  }
  g_strfreev (terms);

  g_free (name_key);
  g_free (email_key);
  g_free (query_key);

  return all_matched;
}
