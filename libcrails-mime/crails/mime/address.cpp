#include "address.hpp"
#include "rfc2047.hpp"
#include "charset.hpp"
#include <algorithm>

using namespace std;

namespace Crails
{
  namespace
  {
    string trim(const string& text)
    {
      size_t b = text.find_first_not_of(" \t\r\n");
      if (b == string::npos)
        return string();
      return text.substr(b, text.find_last_not_of(" \t\r\n") - b + 1);
    }

    bool is_plausible_address(const string& a)
    {
      size_t at = a.rfind('@');

      if (at == string::npos || at == 0 || at + 1 >= a.size())
        return false;
      for (unsigned char c : a)
        if (c <= ' ' || c == 0x7f || c == '<' || c == '>')
          return false;
      return true;
    }

    struct Segment
    {
      string display;  // quoted strings and atoms that precede an angle address
      string atoms;    // atoms outside of any bracket
      string address;  // content of <...>
      string comment;
      bool   has_angle = false;

      void clear() { *this = Segment(); }

      void flush(vector<MailAddress>& output)
      {
        string addr, name;

        if (has_angle)
        {
          addr = trim(address);
          name = trim(display);
          // route-addr: <@a,@b:user@host>
          if (!addr.empty() && addr[0] == '@')
          {
            size_t colon = addr.find(':');
            if (colon != string::npos)
              addr = trim(addr.substr(colon + 1));
          }
        }
        else
        {
          addr = trim(atoms);
          name = trim(comment);
        }
        if (is_plausible_address(addr))
        {
          name = rfc2047_decode(name);
          output.push_back({sanitize_utf8(name), addr});
        }
        clear();
      }
    };
  }

  vector<MailAddress> parse_address_list(string_view text)
  {
    vector<MailAddress> output;
    Segment segment;
    size_t  i = 0;

    auto add_text = [&](char c)
    {
      // collapse whitespace
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
      {
        if (!segment.atoms.empty() && segment.atoms.back() != ' ')
          segment.atoms += ' ';
        if (!segment.display.empty() && segment.display.back() != ' ')
          segment.display += ' ';
      }
      else
      {
        segment.atoms += c;
        segment.display += c;
      }
    };

    while (i < text.size())
    {
      char c = text[i];

      if (c == '"') // quoted-string: kept in the display name, and in the atoms (quoted local parts)
      {
        string quoted;
        ++i;
        while (i < text.size() && text[i] != '"')
        {
          if (text[i] == '\\' && i + 1 < text.size())
            ++i;
          quoted += text[i++];
        }
        ++i; // closing quote (or end of input)
        segment.display += quoted;
        segment.atoms += '"' + quoted + '"';
      }
      else if (c == '(') // comment, possibly nested
      {
        int depth = 1;
        string comment;
        ++i;
        while (i < text.size() && depth > 0)
        {
          if (text[i] == '\\' && i + 1 < text.size())
            comment += text[++i];
          else if (text[i] == '(')
            { ++depth; comment += '('; }
          else if (text[i] == ')')
          {
            if (--depth > 0)
              comment += ')';
          }
          else
            comment += text[i];
          ++i;
        }
        if (segment.comment.empty())
          segment.comment = comment;
      }
      else if (c == '<')
      {
        size_t end = text.find('>', i);
        string inner(text.substr(i + 1, end == string_view::npos ? string_view::npos : end - i - 1));
        if (!segment.has_angle)
        {
          segment.address = inner;
          segment.has_angle = true;
        }
        i = end == string_view::npos ? text.size() : end + 1;
      }
      else if (c == ',' || c == ';')
      {
        segment.flush(output);
        ++i;
      }
      else if (c == ':') // group: what precedes is the group name, not an address
      {
        segment.clear();
        ++i;
      }
      else
      {
        add_text(c);
        ++i;
      }
    }
    segment.flush(output);
    return output;
  }

  vector<string> parse_message_ids(string_view text)
  {
    vector<string> ids;
    size_t i = 0;

    while ((i = text.find('<', i)) != string_view::npos)
    {
      size_t end = text.find('>', i);

      if (end == string_view::npos)
        break ;
      string id;
      for (char c : text.substr(i + 1, end - i - 1))
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
          id += c;
      if (!id.empty())
        ids.push_back(id);
      i = end + 1;
    }
    if (ids.empty() && text.find('<') == string_view::npos)
    {
      size_t start = 0;
      while (start < text.size())
      {
        size_t end = text.find_first_of(" \t\r\n,", start);
        string token(text.substr(start, end == string_view::npos ? string_view::npos : end - start));
        if (token.find('@') != string::npos)
          ids.push_back(token);
        if (end == string_view::npos)
          break ;
        start = end + 1;
      }
    }
    return ids;
  }
}
