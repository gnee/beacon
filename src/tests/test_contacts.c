#include "../contacts.h"

/*
 * GLib tests for the isolated B7 contact-search experiment.
 *
 * Covered (see TASK.md): composed vs decomposed accented names, non-Latin
 * scripts, case-fold expansions, combining-mark preservation, canonical
 * equivalence across case folding (U+0345 vs its NFC form), Unicode
 * whitespace, terms spread over the name and the e-mail, absent fields,
 * empty query, invalid UTF-8 and matches that would only succeed across the
 * name/e-mail boundary.
 *
 * Non-ASCII bytes are written as explicit UTF-8 escapes, with the code point
 * documented next to each use, so the expected values stay reviewable.
 *
 * Byte sequences used below:
 *   U+00DF SHARP S                 c3 9f
 *   U+0130 CAPITAL I WITH DOT      c4 b0
 *   U+00C9 LATIN CAPITAL E ACUTE   c3 89
 *   U+00E9 LATIN SMALL E ACUTE     c3 a9
 *   U+00EB LATIN SMALL E DIAERESIS c3 ab
 *   U+00FC LATIN SMALL U DIAERESIS c3 bc
 *   U+0301 COMBINING ACUTE         cc 81
 *   U+00A0 NO-BREAK SPACE          c2 a0
 *   U+2003 EM SPACE                e2 80 83
 *   U+3000 IDEOGRAPHIC SPACE       e3 80 80
 *   U+FB01 SMALL LIGATURE FI       ef ac 81
 *   U+FB03 SMALL LIGATURE FFI      ef ac 83
 *   U+1E9E CAPITAL SHARP S         e1 ba 9e
 *   U+00D6 CAPITAL O DIAERESIS     c3 96
 *   U+00F6 SMALL O DIAERESIS       c3 b6
 *   U+00F1 SMALL N WITH TILDE      c3 b1
 *   U+0307 COMBINING DOT ABOVE     cc 87
 *   U+0308 COMBINING DIAERESIS     cc 88
 *   U+0303 COMBINING TILDE         cc 83
 *   U+0323 COMBINING DOT BELOW     cc a3
 *   U+1E93 Z WITH DOT BELOW        e1 ba 93
 *   U+03B1 GREEK SMALL LETTER ALPHA            ce b1
 *   U+0345 COMBINING GREEK YPOGEGRAMMENI       cd 85
 *   U+03AC GREEK SMALL LETTER ALPHA W/ TONOS   ce ac
 *   U+03B9 GREEK SMALL LETTER IOTA             ce b9
 *   U+03AF GREEK SMALL LETTER IOTA W/ TONOS    ce af
 *   U+1FB4 ALPHA W/ OXIA AND YPOGEGRAMMENI     e1 be b4
 *
 * Note on the escapes: 'a'..'f' and 'A'..'F' are hex digits, so a hex escape
 * must never be immediately followed by such a letter inside the same string
 * literal. Those cases are split into two adjacent literals.
 */

/* Invalid UTF-8 samples. The hex escapes are kept apart from the following
 * letters by explicit concatenation for the same reason. */
static const char *const INVALID_STRAY_BYTE = "\x80" "abc";
static const char *const INVALID_TRUNCATED  = "abc" "\xc3";
static const char *const INVALID_SURROGATE  = "\xed\xa0\x80";
static const char *const INVALID_BAD_TAIL   = "a" "\xc3" "(" "b";

/* ---------------------------------------------------------------------- */

static void
assert_str_eq (const char *actual, const char *expected)
{
  gboolean equal = (g_strcmp0 (actual, expected) == 0);

  if (!equal)
    {
      g_test_message ("expected \"%s\", got \"%s\"",
                      expected != NULL ? expected : "(null)",
                      actual != NULL ? actual : "(null)");
    }

  g_assert_true (equal);
}

static void
check_key (const char *input, const char *expected)
{
  gchar *key = contact_search_key (input);

  g_assert_nonnull (key);
  assert_str_eq (key, expected);
  g_free (key);
}

static void
check_match (const char *name, const char *email, const char *query)
{
  g_assert_true (contact_matches (name, email, query));
}

static void
check_no_match (const char *name, const char *email, const char *query)
{
  g_assert_false (contact_matches (name, email, query));
}

/* ---------------------------------------------------------------------- */
/* contact_search_key()                                                   */
/* ---------------------------------------------------------------------- */

static void
test_search_key_null_and_invalid_utf8 (void)
{
  g_assert_null (contact_search_key (NULL));
  g_assert_null (contact_search_key (INVALID_STRAY_BYTE));
  g_assert_null (contact_search_key (INVALID_TRUNCATED));
  g_assert_null (contact_search_key (INVALID_SURROGATE));
  g_assert_null (contact_search_key (INVALID_BAD_TAIL));
}

static void
test_search_key_empty_and_whitespace_only (void)
{
  gchar *key;

  key = contact_search_key ("");
  g_assert_nonnull (key);
  assert_str_eq (key, "");
  g_free (key);

  key = contact_search_key (" \t\n\r ");
  g_assert_nonnull (key);
  assert_str_eq (key, "");
  g_free (key);

  /* NO-BREAK SPACE + EM SPACE + IDEOGRAPHIC SPACE. */
  key = contact_search_key ("\xc2\xa0\xe2\x80\x83\xe3\x80\x80");
  g_assert_nonnull (key);
  assert_str_eq (key, "");
  g_free (key);
}

static void
test_search_key_trim_and_collapse (void)
{
  check_key ("  Jean   Dupont  ", "jean dupont");
  check_key ("\tJean\n\nDupont\r\n", "jean dupont");
  check_key ("Jean   Dupont", "jean dupont");
}

static void
test_search_key_case_and_accents (void)
{
  check_key ("Jean Dupont", "jean dupont");
  check_key ("JEAN DUPONT", "jean dupont");
  /* E-ACUTE (composed) folds to e-acute. */
  check_key ("\xc3\x89" "lodie", "\xc3\xa9" "lodie");
}

static void
test_search_key_composed_vs_decomposed (void)
{
  /* U+00C9 composed ... */
  gchar *composed = contact_search_key ("\xc3\x89" "lodie");
  /* ... versus E + U+0301 decomposed. */
  gchar *decomposed = contact_search_key ("E" "\xcc\x81" "lodie");

  g_assert_nonnull (composed);
  g_assert_nonnull (decomposed);

  assert_str_eq (composed, "\xc3\xa9" "lodie");
  assert_str_eq (decomposed, composed);

  g_free (composed);
  g_free (decomposed);

  /* Same property with U+00D6 / O + U+0308: the key must be the NFC form,
   * so a decomposition-only normalisation (NFD) would fail this test. */
  {
    gchar *composed_o   = contact_search_key ("\xc3\x96" "tze");
    gchar *decomposed_o = contact_search_key ("O" "\xcc\x88" "tze");

    g_assert_nonnull (composed_o);
    g_assert_nonnull (decomposed_o);

    assert_str_eq (composed_o, "\xc3\xb6" "tze");
    assert_str_eq (decomposed_o, composed_o);

    g_free (composed_o);
    g_free (decomposed_o);
  }
}

static void
test_search_key_preserves_accents_and_punctuation (void)
{
  /* Accents are kept, not stripped: "zoe" must not become the key. */
  check_key ("Zo\xc3\xab ZOO", "zo\xc3\xab zoo");
  check_key ("Jean-Luc O'Brien-Smith", "jean-luc o'brien-smith");
  check_key ("M\xc3\xbc" "ller", "m\xc3\xbc" "ller");
  check_key ("3.14 (v2)!", "3.14 (v2)!");
}

static void
test_search_key_preserves_combining_marks (void)
{
  /* GLib's full case folding maps U+0130 to "i" + U+0307. There is no
   * precomposed lowercase "i with dot above", so NFC keeps the mark
   * decomposed. A folding table that drops the dot would fail here. */
  check_key ("\xc4\xb0" "stanbul", "i\xcc\x87" "stanbul");

  /* Combining marks survive normalisation; when a precomposed form exists,
   * NFC composes the base letter + mark into it. */
  check_key ("n\xcc\x83" "o", "\xc3\xb1" "o");       /* n + U+0303 -> ñ   */
  check_key ("e\xcc\x81" "cole", "\xc3\xa9" "cole"); /* e + U+0301 -> é   */
  check_key ("z\xcc\xa3", "\xe1\xba\x93");           /* z + U+0323 -> U+1E93 */
}

/*
 * Regression for the REVIEW.md finding: GLib's full case folding maps the
 * combining U+0345 to a SPACING U+03B9 (iota), so folding must only ever
 * see canonically ordered input. Folding before canonical decomposition
 * leaves the marks unreordered relative to the folded text, and the later
 * NFC cannot recover the equivalence: U+03B1 U+0345 U+0301 then folds to
 * U+03B1 U+03AF while its NFC form U+1FB4 folds to U+03AC U+03B9.
 */
static void
test_search_key_canonical_equivalence (void)
{
  const char *decomposed = "\xce\xb1\xcd\x85\xcc\x81"; /* U+03B1 U+0345 U+0301 */
  const char *composed   = "\xe1\xbe\xb4";             /* U+1FB4 (its NFC form) */

  /* Pin the canonical equivalence itself on this GLib version. */
  gchar *nfc = g_utf8_normalize (decomposed, -1, G_NORMALIZE_DEFAULT_COMPOSE);
  g_assert_nonnull (nfc);
  assert_str_eq (nfc, composed);

  gchar *key_d = contact_search_key (decomposed);
  gchar *key_c = contact_search_key (composed);

  g_assert_nonnull (key_d);
  g_assert_nonnull (key_c);

  /* The two canonically equivalent inputs must produce the very same key. */
  assert_str_eq (key_d, key_c);

  /* Pin the observed key (GLib 2.90.2): U+0345 folds to a spacing U+03B9,
   * and after canonical reordering U+0301 composes with alpha into U+03AC. */
  assert_str_eq (key_d, "\xce\xac\xce\xb9");

  g_free (key_d);
  g_free (key_c);
  g_free (nfc);
}

static void
test_search_key_non_latin (void)
{
  /* Cyrillic: "Анна Петрова" -> "анна петрова". */
  check_key ("\xd0\x90\xd0\xbd\xd0\xbd\xd0\xb0 "
             "\xd0\x9f\xd0\xb5\xd1\x82\xd1\x80\xd0\xbe\xd0\xb2\xd0\xb0",
             "\xd0\xb0\xd0\xbd\xd0\xbd\xd0\xb0 "
             "\xd0\xbf\xd0\xb5\xd1\x82\xd1\x80\xd0\xbe\xd0\xb2\xd0\xb0");

  /* Greek: "ΣΩΚΡΑΤΗΣ" -> "σωκρατης". */
  check_key ("\xce\xa3\xce\xa9\xce\x9a\xce\xa1\xce\x91\xce\xa4\xce\x97\xce\xa3",
             "\xcf\x83\xcf\x89\xce\xba\xcf\x81\xce\xb1\xcf\x84\xce\xb7\xcf\x83");

  /* Japanese: no case, no composition change. */
  check_key ("\xe7\x94\xb0\xe4\xb8\xad " "\xe5\xa4\xaa\xe9\x83\x8e",
             "\xe7\x94\xb0\xe4\xb8\xad " "\xe5\xa4\xaa\xe9\x83\x8e");
}

static void
test_search_key_casefold_expansions (void)
{
  check_key ("\xc3\x9f", "ss");
  check_key ("Stra\xc3\x9f" "e", "strasse");
  /* U+1E9E (capital sharp s) folds like U+00DF. */
  check_key ("\xe1\xba\x9e", "ss");
  check_key ("\xef\xac\x81" "le", "file");
  check_key ("\xef\xac\x83" "x", "ffix");
  /* U+0130 folds to "i" + U+0307: the dot survives as a combining mark
   * (see test_search_key_preserves_combining_marks). */
  check_key ("\xc4\xb0" "stanbul", "i\xcc\x87" "stanbul");
}

static void
test_search_key_unicode_whitespace (void)
{
  /* NO-BREAK SPACE ('D' is a hex digit, so the literal is split) */
  check_key ("Jean\xc2\xa0" "Dupont", "jean dupont");
  /* EM SPACE, leading and trailing ('C' is a hex digit, literal split) */
  check_key ("\xe2\x80\x83" "Marie\xe2\x80\x83" "Curie", "marie curie");
  /* IDEOGRAPHIC SPACE */
  check_key ("\xe3\x80\x80" "Ada\xe3\x80\x80" "Lovelace", "ada lovelace");
  /* several kinds of whitespace in a row collapse to one ASCII space */
  check_key ("a\xc2\xa0 \t\xe2\x80\x83" "b", "a b");
}

static void
test_search_key_fresh_allocation (void)
{
  char *a = contact_search_key ("Alice");
  char *b = contact_search_key ("Alice");

  g_assert_nonnull (a);
  g_assert_nonnull (b);
  g_assert_true (a != b);
  assert_str_eq (a, b);

  g_free (a);
  g_free (b);
}

/* ---------------------------------------------------------------------- */
/* contact_matches()                                                      */
/* ---------------------------------------------------------------------- */

static void
test_matches_basic (void)
{
  check_match ("Jean Dupont", "jean.dupont@example.com", "jean");
  check_match ("Jean Dupont", "jean.dupont@example.com", "Jean");
  check_match ("Jean Dupont", "jean.dupont@example.com", "jean dupont");
  check_match ("Jean Dupont", "jean.dupont@example.com", "dupont jean");
  check_no_match ("Jean Dupont", "jean.dupont@example.com", "marie");
}

static void
test_matches_term_order_and_substrings (void)
{
  check_match ("Jean Dupont", "jean.dupont@example.com", "ean");
  check_match ("Jean Dupont", "jean.dupont@example.com", "exa");
  check_match ("Jean Dupont", "jean.dupont@example.com", "example.com");
  check_match ("Jean Dupont", "jean.dupont@example.com", "dupont@example");
  check_no_match ("Jean Dupont", "jean.dupont@example.com", "jean marie");
  check_no_match ("Jean Dupont", "jean.dupont@example.com", "jean zz");
}

static void
test_matches_mixed_name_and_email_terms (void)
{
  check_match ("Marie Curie", "marie@curie.fr", "curie marie");
  check_match ("Marie Curie", "marie@curie.fr", "marie curie.fr");
  check_match ("Bob", "robert@example.com", "bob robert");
  check_no_match ("Bob", "robert@example.com", "bob marie");
}

static void
test_matches_absent_fields (void)
{
  check_match (NULL, "a@b.org", "a@b");
  check_no_match (NULL, "a@b.org", "alice");
  check_match ("Alice", NULL, "alice");
  check_no_match ("Alice", NULL, "alice@");
  check_no_match (NULL, NULL, "anything");
  check_no_match (NULL, NULL, "");
}

static void
test_matches_empty_or_null_query (void)
{
  check_no_match ("Alice", "alice@example.com", "");
  check_no_match ("Alice", "alice@example.com", "   ");
  /* NO-BREAK SPACE + EM SPACE */
  check_no_match ("Alice", "alice@example.com", "\xc2\xa0\xe2\x80\x83");
  check_no_match ("Alice", "alice@example.com", NULL);
  check_no_match (NULL, NULL, NULL);
}

static void
test_matches_invalid_utf8 (void)
{
  check_no_match (INVALID_STRAY_BYTE, "a@b.c", "a");
  check_no_match ("Alice", INVALID_TRUNCATED, "alice");
  check_no_match ("Alice", "a@b.c", INVALID_BAD_TAIL);
  check_no_match ("Ali" "\x80" "ce", "a@b.c", "ali");
  check_no_match ("Alice", "a@b.c", INVALID_SURROGATE);
}

static void
test_matches_never_crosses_field_boundary (void)
{
  /* Separate query terms may match different fields: "ean" matches the name
   * "Jean", "d" matches the e-mail "dupont@example.com". The concatenated
   * string "jean dupont@example.com" is never searched, but each term is,
   * so this query matches. */
  check_match ("Jean", "dupont@example.com", "ean d");
  check_match ("Jean", "dupont@example.com", "n d");
  /* A SINGLE term, however, can never span the boundary: "obro" only occurs
   * in "bob" concatenated with "robert", and matches neither field alone. */
  check_no_match ("Bob", "robert@example.com", "obro");
  check_no_match ("An", "na@example.com", "anna"); /* only in "an"+"na" */
  /* Positive control: one term per field, in any order. */
  check_match ("Bob", "robert@example.com", "robert bob");
}

static void
test_matches_does_not_mutate_inputs (void)
{
  const char *name  = "\xc3\x89" "lodie \t Dupont";
  const char *email = "Elodie.Dupont@Example.COM";
  const char *query = "\xc3\x89" "LODIE dupont";

  gchar *name_copy  = g_strdup (name);
  gchar *email_copy = g_strdup (email);
  gchar *query_copy = g_strdup (query);

  g_assert_true (contact_matches (name, email, query));

  g_assert_true (g_strcmp0 (name, name_copy) == 0);
  g_assert_true (g_strcmp0 (email, email_copy) == 0);
  g_assert_true (g_strcmp0 (query, query_copy) == 0);

  g_free (name_copy);
  g_free (email_copy);
  g_free (query_copy);
}

static void
test_matches_case_insensitive_unicode (void)
{
  check_match ("\xc3\x89" "lodie Dupont", "elodie@example.com",
               "\xc3\x89" "LODIE");
  check_match ("\xc3\x89" "lodie Dupont", "elodie@example.com", "elodie");
  check_match ("\xd0\x90\xd0\x9d\xd0\xbd\xd0\xb0", "anna@example.com",
               "\xd0\x90\xd0\x9d\xd0\x9d\xd0\x90");
  check_match ("Stra\xc3\x9f", NULL, "stras");
  check_match ("Stra\xc3\x9f", NULL, "STRASS");
}

static void
test_matches_canonical_equivalent_representations (void)
{
  /* A contact stored in one canonical representation must be found by a
   * query written in the other representation, in both directions
   * (regression for the REVIEW.md finding). */
  const char *decomposed = "\xce\xb1\xcd\x85\xcc\x81"; /* U+03B1 U+0345 U+0301 */
  const char *composed   = "\xe1\xbe\xb4";             /* U+1FB4 (its NFC form) */

  check_match (composed,   NULL, decomposed);
  check_match (decomposed, NULL, composed);
  check_match (NULL, composed,   decomposed);
  check_match (NULL, decomposed, composed);
}

/* ---------------------------------------------------------------------- */

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/contacts/search-key/null-and-invalid-utf8",
                   test_search_key_null_and_invalid_utf8);
  g_test_add_func ("/contacts/search-key/empty-and-whitespace-only",
                   test_search_key_empty_and_whitespace_only);
  g_test_add_func ("/contacts/search-key/trim-and-collapse",
                   test_search_key_trim_and_collapse);
  g_test_add_func ("/contacts/search-key/case-and-accents",
                   test_search_key_case_and_accents);
  g_test_add_func ("/contacts/search-key/composed-vs-decomposed",
                   test_search_key_composed_vs_decomposed);
  g_test_add_func ("/contacts/search-key/preserves-accents-and-punctuation",
                   test_search_key_preserves_accents_and_punctuation);
  g_test_add_func ("/contacts/search-key/preserves-combining-marks",
                   test_search_key_preserves_combining_marks);
  g_test_add_func ("/contacts/search-key/canonical-equivalence",
                   test_search_key_canonical_equivalence);
  g_test_add_func ("/contacts/search-key/non-latin",
                   test_search_key_non_latin);
  g_test_add_func ("/contacts/search-key/casefold-expansions",
                   test_search_key_casefold_expansions);
  g_test_add_func ("/contacts/search-key/unicode-whitespace",
                   test_search_key_unicode_whitespace);
  g_test_add_func ("/contacts/search-key/fresh-allocation",
                   test_search_key_fresh_allocation);

  g_test_add_func ("/contacts/matches/basic", test_matches_basic);
  g_test_add_func ("/contacts/matches/term-order-and-substrings",
                   test_matches_term_order_and_substrings);
  g_test_add_func ("/contacts/matches/mixed-name-and-email",
                   test_matches_mixed_name_and_email_terms);
  g_test_add_func ("/contacts/matches/absent-fields",
                   test_matches_absent_fields);
  g_test_add_func ("/contacts/matches/empty-or-null-query",
                   test_matches_empty_or_null_query);
  g_test_add_func ("/contacts/matches/invalid-utf8",
                   test_matches_invalid_utf8);
  g_test_add_func ("/contacts/matches/no-cross-field-boundary",
                   test_matches_never_crosses_field_boundary);
  g_test_add_func ("/contacts/matches/does-not-mutate-inputs",
                   test_matches_does_not_mutate_inputs);
  g_test_add_func ("/contacts/matches/case-insensitive-unicode",
                   test_matches_case_insensitive_unicode);
  g_test_add_func ("/contacts/matches/canonical-equivalent-representations",
                   test_matches_canonical_equivalent_representations);

  return g_test_run ();
}
