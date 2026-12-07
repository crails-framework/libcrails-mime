#include "charset.hpp"
#include <boost/algorithm/string/case_conv.hpp>
#include <algorithm>
#include <cctype>
#include <locale>

// CRAILS_HAS_ICONV is defined by the build system when config.libcrails_mime.with_iconv is enabled
#ifdef CRAILS_HAS_ICONV
# include <iconv.h>
# include <cerrno>
#endif

using namespace std;

namespace Crails
{
  void append_utf8(string& output, char32_t cp)
  {
    if (cp < 0x80)
      output += static_cast<char>(cp);
    else if (cp < 0x800)
    {
      output += static_cast<char>(0xC0 | (cp >> 6));
      output += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000)
    {
      output += static_cast<char>(0xE0 | (cp >> 12));
      output += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      output += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else
    {
      output += static_cast<char>(0xF0 | (cp >> 18));
      output += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
      output += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      output += static_cast<char>(0x80 | (cp & 0x3F));
    }
  }

  // Returns the length of the well-formed sequence starting at `i`, or 0.
  static size_t utf8_sequence_length(string_view s, size_t i)
  {
    const auto byte = [&](size_t n) { return static_cast<unsigned char>(s[n]); };
    unsigned char c = byte(i);
    size_t        remaining = s.size() - i;

    if (c < 0x80)
      return 1;
    if (c >= 0xC2 && c <= 0xDF)
      return (remaining >= 2 && (byte(i + 1) & 0xC0) == 0x80) ? 2 : 0;
    if (c >= 0xE0 && c <= 0xEF)
    {
      if (remaining < 3 || (byte(i + 1) & 0xC0) != 0x80 || (byte(i + 2) & 0xC0) != 0x80)
        return 0;
      if (c == 0xE0 && byte(i + 1) < 0xA0) return 0; // overlong
      if (c == 0xED && byte(i + 1) > 0x9F) return 0; // surrogates
      return 3;
    }
    if (c >= 0xF0 && c <= 0xF4)
    {
      if (remaining < 4 || (byte(i + 1) & 0xC0) != 0x80 || (byte(i + 2) & 0xC0) != 0x80 || (byte(i + 3) & 0xC0) != 0x80)
        return 0;
      if (c == 0xF0 && byte(i + 1) < 0x90) return 0; // overlong
      if (c == 0xF4 && byte(i + 1) > 0x8F) return 0; // above U+10FFFF
      return 4;
    }
    return 0;
  }

  bool is_valid_utf8(string_view bytes)
  {
    for (size_t i = 0 ; i < bytes.size() ;)
    {
      size_t length = utf8_sequence_length(bytes, i);

      if (length == 0)
        return false;
      i += length;
    }
    return true;
  }

  string sanitize_utf8(string_view bytes, const char* filler)
  {
    string output;

    output.reserve(bytes.size());
    for (size_t i = 0 ; i < bytes.size() ;)
    {
      size_t length = utf8_sequence_length(bytes, i);

      if (length == 0)
      {
        output += filler;
        ++i;
      }
      else
      {
        output.append(bytes.substr(i, length));
        i += length;
      }
    }
    return output;
  }

  static const char32_t windows_1252_c1[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
  };

  static string from_windows_1252(string_view bytes)
  {
    string output;

    output.reserve(bytes.size() + bytes.size() / 4);
    for (unsigned char c : bytes)
    {
      if (c >= 0x80 && c <= 0x9F)
        append_utf8(output, windows_1252_c1[c - 0x80]);
      else
        append_utf8(output, c);
    }
    return output;
  }

  static string from_iso_8859_15(string_view bytes)
  {
    string output;

    output.reserve(bytes.size() + bytes.size() / 4);
    for (unsigned char c : bytes)
    {
      switch (c)
      {
      case 0xA4: append_utf8(output, 0x20AC); break ; // €
      case 0xA6: append_utf8(output, 0x0160); break ; // Š
      case 0xA8: append_utf8(output, 0x0161); break ; // š
      case 0xB4: append_utf8(output, 0x017D); break ; // Ž
      case 0xB8: append_utf8(output, 0x017E); break ; // ž
      case 0xBC: append_utf8(output, 0x0152); break ; // Œ
      case 0xBD: append_utf8(output, 0x0153); break ; // œ
      case 0xBE: append_utf8(output, 0x0178); break ; // Ÿ
      default:   append_utf8(output, c);
      }
    }
    return output;
  }

#ifdef CRAILS_HAS_ICONV
  static optional<string> from_iconv(const string& charset, string_view bytes)
  {
    iconv_t converter = iconv_open("UTF-8", charset.c_str());

    if (converter == reinterpret_cast<iconv_t>(-1))
      return nullopt;

    string output;
    char*  input = const_cast<char*>(bytes.data());
    size_t input_left = bytes.size();
    char   buffer[4096];

    while (input_left > 0)
    {
      char*  out = buffer;
      size_t out_left = sizeof(buffer);
      size_t result = iconv(converter, &input, &input_left, &out, &out_left);

      output.append(buffer, sizeof(buffer) - out_left);
      if (result == static_cast<size_t>(-1))
      {
        if (errno == E2BIG)
          continue ;
        else if (errno == EILSEQ || errno == EINVAL)
        {
          output += "\xEF\xBF\xBD";
          if (input_left == 0)
            break ;
          ++input;
          --input_left;
        }
        else
          break ;
      }
    }
    iconv(converter, nullptr, nullptr, nullptr, nullptr);
    iconv_close(converter);
    return output;
  }

  static bool is_safe_charset_name(const string& name)
  {
    if (name.empty() || name.size() > 40)
      return false;
    return all_of(name.begin(), name.end(), [](unsigned char c)
    {
      return isalnum(c) || c == '-' || c == '_' || c == '.' || c == ':';
    });
  }
#endif

  optional<string> charset_to_utf8(string_view charset_name, string_view bytes)
  {
    // Charset names are ASCII: always lowercase them with the classic locale, never the process-wide one
    string charset = boost::algorithm::to_lower_copy(string(charset_name), locale::classic());

    if (charset == "utf-8" || charset == "utf8")
      return sanitize_utf8(bytes);
    if (charset == "us-ascii" || charset == "ascii" || charset == "ansi_x3.4-1968")
      return is_valid_utf8(bytes) ? string(bytes) : from_windows_1252(bytes);
    if (charset == "iso-8859-1" || charset == "iso8859-1" || charset == "latin1" || charset == "l1" ||
        charset == "windows-1252" || charset == "cp1252")
      return from_windows_1252(bytes);
    if (charset == "iso-8859-15" || charset == "iso8859-15" || charset == "latin-9" || charset == "latin9")
      return from_iso_8859_15(bytes);
#ifdef CRAILS_HAS_ICONV
    if (is_safe_charset_name(charset))
      return from_iconv(charset, bytes);
#endif
    return nullopt;
  }
}
