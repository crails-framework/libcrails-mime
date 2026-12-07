#include "header_params.hpp"
#include "charset.hpp"
#include "rfc2047.hpp"
#include <boost/algorithm/string/case_conv.hpp>
#include <boost/algorithm/string/trim.hpp>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <locale>
#include <vector>

using namespace std;

namespace
{
  string trim(string_view text)
  {
    return boost::algorithm::trim_copy(string(text), locale::classic());
  }

  string lowercase(string_view value)
  {
    return boost::algorithm::to_lower_copy(string(value), locale::classic());
  }

  int hex_value(char c)
  {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  }

  string percent_decode(string_view text)
  {
    string output;

    for (size_t i = 0 ; i < text.size() ; ++i)
    {
      if (text[i] == '%' && i + 2 < text.size() && hex_value(text[i + 1]) >= 0 && hex_value(text[i + 2]) >= 0)
      {
        output += static_cast<char>((hex_value(text[i + 1]) << 4) | hex_value(text[i + 2]));
        i += 2;
      }
      else
        output += text[i];
    }
    return output;
  }

  // Splits on ';' outside of quoted-strings.
  vector<string_view> split_parameters(string_view text)
  {
    vector<string_view> parts;
    size_t start = 0;
    bool   quoted = false;

    for (size_t i = 0 ; i < text.size() ; ++i)
    {
      if (quoted && text[i] == '\\')
        ++i;
      else if (text[i] == '"')
        quoted = !quoted;
      else if (text[i] == ';' && !quoted)
      {
        parts.push_back(text.substr(start, i - start));
        start = i + 1;
      }
    }
    parts.push_back(text.substr(start));
    return parts;
  }

  string unquote(string_view text)
  {
    string output;

    string trimmed = trim(text);

    text = trimmed;
    if (text.empty() || text.front() != '"')
      return string(text);
    for (size_t i = 1 ; i < text.size() ; ++i)
    {
      if (text[i] == '\\' && i + 1 < text.size())
        output += text[++i];
      else if (text[i] == '"')
        break ;
      else
        output += text[i];
    }
    return output;
  }

  struct Segment
  {
    string text;
    bool   extended;
  };

  struct Parameter
  {
    bool                 has_plain = false;
    string               plain;
    map<int, Segment>    segments; // RFC 2231 notation, by index
  };

  string to_utf8_lenient(string_view bytes, const string& charset)
  {
    if (!charset.empty())
    {
      auto converted = Crails::charset_to_utf8(charset, bytes);

      if (converted)
        return *converted;
    }
    if (Crails::is_valid_utf8(bytes))
      return string(bytes);
    return *Crails::charset_to_utf8("windows-1252", bytes);
  }

  string resolve_extended(const Parameter& parameter)
  {
    string bytes, charset;
    bool   first = true;

    for (const auto& entry : parameter.segments)
    {
      string_view text = entry.second.text;

      if (entry.second.extended)
      {
        if (first)
        {
          size_t first_quote = text.find('\'');
          size_t second_quote = first_quote == string_view::npos ? first_quote : text.find('\'', first_quote + 1);

          if (second_quote != string_view::npos)
          {
            charset = lowercase(text.substr(0, first_quote));
            text    = text.substr(second_quote + 1);
          }
        }
        bytes += percent_decode(text);
      }
      else
        bytes += text;
      first = false;
    }
    return to_utf8_lenient(bytes, charset);
  }

  bool is_token_char(unsigned char c)
  {
    return c > 0x20 && c < 0x7F && !strchr("()<>@,;:\\\"/[]?=", c);
  }
}

namespace Crails
{
  HeaderValue parse_header_value(string_view input)
  {
    HeaderValue result;
    auto parts = split_parameters(input);
    map<string, Parameter> parameters;

    result.value = trim(parts[0]);
    for (size_t i = 1 ; i < parts.size() ; ++i)
    {
      string part = trim(parts[i]);
      size_t equal = part.find('=');

      if (equal == string::npos || equal == 0)
        continue ;

      string name  = lowercase(trim(string_view(part).substr(0, equal)));
      string value = unquote(part.substr(equal + 1));
      bool   extended = false;
      int    index = -1;

      if (name.back() == '*')
      {
        extended = true;
        name.pop_back();
      }
      size_t star = name.find('*');
      if (star != string::npos)
      {
        string number = name.substr(star + 1);

        if (number.empty() || !all_of(number.begin(), number.end(), [](unsigned char c) { return isdigit(c); }) || number.size() > 4)
          continue ;
        index = stoi(number);
        name.resize(star);
      }
      Parameter& parameter = parameters[name];
      if (index >= 0 || extended)
        parameter.segments[max(index, 0)] = Segment{value, extended};
      else
      {
        parameter.has_plain = true;
        parameter.plain     = value;
      }
    }
    for (const auto& entry : parameters)
    {
      const Parameter& parameter = entry.second;

      if (!parameter.segments.empty())
        result.params[entry.first] = resolve_extended(parameter);
      else
      {
        string value = parameter.plain;

        // Many clients put RFC 2047 encoded-words in plain quoted parameters. Accept them.
        if (value.find("=?") != string::npos)
          value = rfc2047_decode(value);
        result.params[entry.first] = to_utf8_lenient(value, "");
      }
    }
    return result;
  }

  string encode_header_param(string_view name, string_view value)
  {
    bool printable = all_of(value.begin(), value.end(), [](unsigned char c) { return c >= 0x20 && c < 0x7F; });
    bool token = !value.empty() && all_of(value.begin(), value.end(), is_token_char);
    string output(name);

    if (token)
      return output + '=' + string(value);
    if (printable)
    {
      output += "=\"";
      for (char c : value)
      {
        if (c == '"' || c == '\\')
          output += '\\';
        output += c;
      }
      return output + '"';
    }
    static const char hex[] = "0123456789ABCDEF";

    output += "*=UTF-8''";
    for (unsigned char c : Crails::sanitize_utf8(value))
    {
      if (isalnum(c) || strchr("!#$&+-.^_`|~", c))
        output += static_cast<char>(c);
      else
      {
        output += '%';
        output += hex[c >> 4];
        output += hex[c & 0x0F];
      }
    }
    return output;
  }

  string sanitize_filename(string name)
  {
    size_t slash = name.find_last_of("/\\");

    if (slash != string::npos)
      name.erase(0, slash + 1);
    name.erase(remove_if(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; }), name.end());
    name = trim(name);
    if (name == "." || name == "..")
      return string();
    if (name.size() > 255)
      name.resize(255);
    return sanitize_utf8(name);
  }
}
