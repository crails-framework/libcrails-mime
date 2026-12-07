#include "quoted_printable.hpp"

using namespace std;

static int hex_value(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

namespace Crails
{
  string quoted_printable_decode(string_view in, bool header_mode)
  {
    string output;
    size_t n = in.size();

    output.reserve(n);
    for (size_t i = 0 ; i < n ; ++i)
    {
      char c = in[i];

      if (c == '=')
      {
        int high = i + 2 < n ? hex_value(in[i + 1]) : -1;
        int low  = i + 2 < n ? hex_value(in[i + 2]) : -1;

        if (high >= 0 && low >= 0)
        {
          output += static_cast<char>((high << 4) | low);
          i += 2;
        }
        else
        {
          // Soft line break, tolerating whitespace between '=' and the line break
          size_t j = i + 1;

          while (j < n && (in[j] == ' ' || in[j] == '\t'))
            ++j;
          if (j < n && in[j] == '\r' && j + 1 < n && in[j + 1] == '\n')
            i = j + 1;
          else if (j < n && in[j] == '\n')
            i = j;
          else if (j >= n && i + 1 >= n)
            ; // dangling '=' at the very end of the input: drop it
          else
            output += c;
        }
      }
      else if (header_mode && c == '_')
        output += ' ';
      else if (!header_mode && (c == ' ' || c == '\t'))
      {
        size_t j = i;

        while (j < n && (in[j] == ' ' || in[j] == '\t'))
          ++j;
        if (j < n && (in[j] == '\r' || in[j] == '\n'))
          i = j - 1; // trailing whitespace is dropped
        else
          output += c;
      }
      else
        output += c;
    }
    return output;
  }

  string quoted_printable_encode(string_view in, size_t max_line_length)
  {
    static const char hex[] = "0123456789ABCDEF";
    string output;
    size_t column = 0;
    size_t n = in.size();

    if (max_line_length < 4)
      max_line_length = 4;
    output.reserve(n + n / 3);
    for (size_t i = 0 ; i < n ; ++i)
    {
      unsigned char c = in[i];
      bool          crlf = (c == '\r' && i + 1 < n && in[i + 1] == '\n');

      if (crlf || c == '\n')
      {
        output += "\r\n";
        column = 0;
        if (crlf)
          ++i;
        continue ;
      }

      bool last_on_line = (i + 1 >= n || in[i + 1] == '\n' || (in[i + 1] == '\r' && i + 2 < n && in[i + 2] == '\n'));
      bool literal = (c >= 33 && c <= 126 && c != '=') || ((c == ' ' || c == '\t') && !last_on_line);
      size_t width = literal ? 1 : 3;

      // Keep room for the '=' of a soft line break, unless this token ends the line anyway
      if (column + width > max_line_length - 1 && !(last_on_line && column + width <= max_line_length))
      {
        output += "=\r\n";
        column = 0;
      }
      if (literal)
        output += static_cast<char>(c);
      else
      {
        output += '=';
        output += hex[c >> 4];
        output += hex[c & 0x0F];
      }
      column += width;
    }
    return output;
  }
}
