#include "rfc2047.hpp"
#include "base64.hpp"
#include "charset.hpp"
#include "quoted_printable.hpp"
#include <crails/utils/base64.hpp>
#include <boost/algorithm/string/case_conv.hpp>
#include <boost/algorithm/string/classification.hpp>
#include <boost/algorithm/string/predicate.hpp>
#include <algorithm>
#include <cctype>
#include <locale>

using namespace std;

namespace Crails
{
  static bool is_blank(string_view text)
  {
    return boost::algorithm::all(text, boost::algorithm::is_any_of(" \t\r\n"));
  }

  static string lowercase(string_view value)
  {
    return boost::algorithm::to_lower_copy(string(value), locale::classic());
  }

  struct EncodedWord
  {
    string charset;
    string bytes;
    size_t end; // index following the closing "?="
  };

  static bool read_encoded_word(string_view in, size_t start, EncodedWord& word)
  {
    size_t charset_end = in.find('?', start + 2);
    size_t encoding_end, text_end;

    if (charset_end == string_view::npos || charset_end == start + 2)
      return false;
    encoding_end = in.find('?', charset_end + 1);
    if (encoding_end != charset_end + 2)
      return false;
    text_end = in.find("?=", encoding_end + 1);
    if (text_end == string_view::npos)
      return false;

    string_view charset = in.substr(start + 2, charset_end - start - 2);
    string_view text    = in.substr(encoding_end + 1, text_end - encoding_end - 1);
    char        encoding = tolower(static_cast<unsigned char>(in[charset_end + 1]));

    if (any_of(charset.begin(), charset.end(), [](unsigned char c) { return isspace(c) || c < 0x20; }) ||
        any_of(text.begin(), text.end(), [](unsigned char c) { return isspace(c) || c < 0x20; }))
      return false;
    if (encoding == 'b')
      word.bytes = Crails::base64_decode_lenient(text);
    else if (encoding == 'q')
      word.bytes = Crails::quoted_printable_decode(text, true);
    else
      return false;
    // RFC 2231 allows a language suffix: "utf-8*fr"
    word.charset = lowercase(charset.substr(0, charset.find('*')));
    word.end     = text_end + 2;
    return true;
  }

  string rfc2047_decode(string_view in)
  {
    struct Pending { string charset, bytes, raw; bool active = false; } pending;
    string output;
    size_t pos = 0;

    auto flush = [&]()
    {
      if (pending.active)
      {
        auto converted = charset_to_utf8(pending.charset, pending.bytes);

        output += converted ? *converted : pending.raw;
        pending = Pending();
      }
    };

    while (pos < in.size())
    {
      size_t start = in.find("=?", pos);

      if (start == string_view::npos)
        break ;

      string_view gap = in.substr(pos, start - pos);
      EncodedWord word;

      if (!read_encoded_word(in, start, word))
      {
        flush();
        output += gap;
        output += "=?";
        pos = start + 2;
        continue ;
      }

      string_view raw = in.substr(start, word.end - start);

      if (pending.active && is_blank(gap))
      {
        // Adjacent encoded-words: the blank between them is not part of the text
        if (word.charset == pending.charset)
        {
          pending.bytes += word.bytes;
          pending.raw   += string(gap) + string(raw);
          pos = word.end;
          continue ;
        }
        flush();
      }
      else
      {
        flush();
        output += gap;
      }
      pending = Pending{word.charset, word.bytes, string(raw), true};
      pos = word.end;
    }
    flush();
    output += in.substr(pos);
    return output;
  }

  string rfc2047_encode(string_view in, string_view separator)
  {
    static const size_t max_chunk_bytes = 45; // 45 bytes = 60 base64 characters = 72-character encoded-word
    bool plain = in.find("=?") == string_view::npos &&
      all_of(in.begin(), in.end(), [](unsigned char c) { return c >= 0x20 && c < 0x7F; });

    if (plain)
      return string(in);

    string clean = sanitize_utf8(in);
    string output;
    size_t chunk_start = 0;

    while (chunk_start < clean.size())
    {
      size_t chunk_end = min(chunk_start + max_chunk_bytes, clean.size());

      // Never cut a multibyte sequence: back off to the start of the character
      if (chunk_end < clean.size())
      {
        while (chunk_end > chunk_start && (static_cast<unsigned char>(clean[chunk_end]) & 0xC0) == 0x80)
          --chunk_end;
      }
      if (!output.empty())
        output += separator;
      output += "=?UTF-8?B?";
      output += base64_encode(clean.substr(chunk_start, chunk_end - chunk_start));
      output += "?=";
      chunk_start = chunk_end;
    }
    return output;
  }
}
