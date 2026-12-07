#include <crails/mime/charset.hpp>
#include <iostream>

#undef NDEBUG
#include <cassert>

int main()
{
  using namespace std;
  using namespace Crails;

  assert(is_valid_utf8("café €"));
  assert(!is_valid_utf8("caf\xE9"));
  assert(!is_valid_utf8("\xC0\x80"));          // overlong
  assert(!is_valid_utf8("\xED\xA0\x80"));      // surrogate
  assert(!is_valid_utf8("\xF4\x90\x80\x80"));  // > U+10FFFF
  assert(sanitize_utf8("a\xE9" "b") == "a\xEF\xBF\xBD" "b");
  assert(sanitize_utf8("café") == "café");

  assert(charset_to_utf8("UTF-8", "caf\xC3\xA9") == "café");
  assert(charset_to_utf8("iso-8859-1", "caf\xE9") == "café");
  assert(charset_to_utf8("Windows-1252", "\x80 5") == "€ 5");
  // Charset names are case-insensitive. Only the built-in table reads Latin-1 as windows-1252:
  // a strict iconv would return U+0080 here, so this fails if the lookup fell through to iconv.
  assert(charset_to_utf8("ISO-8859-1", "\x80") == "€");
  assert(charset_to_utf8("Latin1", "\x80") == "€");
  assert(charset_to_utf8("ISO-8859-15", "\xA4") == "€");
  assert(charset_to_utf8("iso-8859-15", "\xA4 5") == "€ 5");
  assert(charset_to_utf8("us-ascii", "plain") == "plain");
  assert(charset_to_utf8("us-ascii", "caf\xC3\xA9") == "café");   // mislabeled UTF-8 kept
  assert(charset_to_utf8("us-ascii", "caf\xE9") == "café");       // mislabeled latin1 recovered
  assert(!charset_to_utf8("x-not-a-charset", "abc"));
  assert(!charset_to_utf8("evil; rm -rf", "abc"));

  auto latin2 = charset_to_utf8("iso-8859-2", "\xB1");
  if (latin2)
    assert(*latin2 == "ą");
  else
    cerr << "note: iconv unavailable, iso-8859-2 not exercised" << endl;
  return 0;
}
