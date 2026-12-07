#ifndef  CRAILS_CHARSET_HPP
# define CRAILS_CHARSET_HPP

# include <string>
# include <string_view>
# include <optional>

namespace Crails
{
  bool is_valid_utf8(std::string_view bytes);
  std::string sanitize_utf8(std::string_view bytes, const char* filler = "\xEF\xBF\xBD");

  /// Appends the UTF-8 encoding of `codepoint` to `output`.
  void append_utf8(std::string& output, char32_t codepoint);

  /**
   * Converts text from the named charset to UTF-8.
   *
   * Charsets handled without any external dependency:
   *  - utf-8
   *  - us-ascii (mislabeled 8-bit content is accepted: valid UTF-8 is kept as is,
   *    anything else is read as windows-1252)
   *  - iso-8859-1 and windows-1252 (both read as windows-1252, as web browsers do:
   *    the C1 control range is never intended in real-world mail)
   *  - iso-8859-15
   *
   * Other charsets are delegated to iconv(3) when the library was configured with
   * config.libcrails_mime.with_iconv=true. Returns std::nullopt when the charset is
   * unknown. Byte sequences that are invalid in a known charset become U+FFFD.
   */
  std::optional<std::string> charset_to_utf8(std::string_view charset, std::string_view bytes);
}

#endif
