#include "headers.hpp"
#include "rfc2047.hpp"
#include <boost/algorithm/string/predicate.hpp>
#include <locale>

using namespace std;

namespace Crails
{
  static string_view trim_view(string_view text)
  {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
      text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r'))
      text.remove_suffix(1);
    return text;
  }

  static bool is_valid_field_name(string_view name)
  {
    if (name.empty())
      return false;
    for (unsigned char c : name)
      if (c < 33 || c > 126)
        return false;
    return true;
  }

  void MimeHeaders::add(string name, string value)
  {
    fields.push_back({std::move(name), std::move(value)});
  }

  const string* MimeHeaders::find(string_view name) const
  {
    for (const MimeHeader& field : fields)
    {
      if (boost::algorithm::iequals(field.name, name, locale::classic()))
        return &field.value;
    }
    return nullptr;
  }

  vector<string> MimeHeaders::find_all(string_view name) const
  {
    vector<string> values;

    for (const MimeHeader& field : fields)
    {
      if (boost::algorithm::iequals(field.name, name, locale::classic()))
        values.push_back(field.value);
    }
    return values;
  }

  string MimeHeaders::get(string_view name) const
  {
    const string* value = find(name);
    return value ? *value : string();
  }

  string MimeHeaders::get_decoded(string_view name) const
  {
    const string* value = find(name);
    return value ? rfc2047_decode(*value) : string();
  }

  MimeHeaders parse_mime_headers(string_view block)
  {
    MimeHeaders headers;
    vector<MimeHeader> fields;
    size_t i = 0;

    while (i < block.size())
    {
      size_t nl = block.find('\n', i);
      string_view line = block.substr(i, (nl == string_view::npos ? block.size() : nl) - i);

      i = nl == string_view::npos ? block.size() : nl + 1;
      if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
      if (line.empty())
        break ;
      if (line[0] == ' ' || line[0] == '\t')
      {
        if (!fields.empty()) // folded line: unfolding only removes the line break
          fields.back().value += line;
        continue ;
      }
      size_t colon = line.find(':');
      if (colon == string_view::npos)
        continue ;
      string_view name = line.substr(0, colon);
      while (!name.empty() && (name.back() == ' ' || name.back() == '\t'))
        name.remove_suffix(1);
      if (!is_valid_field_name(name))
        continue ;
      fields.push_back({string(name), string(line.substr(colon + 1))});
    }
    for (MimeHeader& field : fields)
      headers.add(std::move(field.name), string(trim_view(field.value)));
    return headers;
  }

  MimeSplit split_mime_message(string_view message)
  {
    size_t i = 0;

    while (i < message.size())
    {
      size_t nl = message.find('\n', i);
      string_view line = message.substr(i, (nl == string_view::npos ? message.size() : nl) - i);

      if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
      if (line.empty())
        return {message.substr(0, i), nl == string_view::npos ? string_view() : message.substr(nl + 1)};
      if (nl == string_view::npos)
        break ;
      i = nl + 1;
    }
    return {message, string_view()};
  }
}
