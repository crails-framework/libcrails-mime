#include "base64.hpp"
#include <crails/utils/base64.hpp>

using namespace std;

namespace Crails
{
  string base64_decode_lenient(string_view input)
  {
    string cleaned;

    cleaned.reserve(input.size());
    for (char c : input)
    {
      if (c == '=')
        break ;
      if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/')
        cleaned += c;
    }
    return base64_decode(cleaned);
  }

  string base64_encode_lines(string_view data, size_t line_length, string_view eol)
  {
    string encoded = base64_encode(reinterpret_cast<unsigned char const*>(data.data()), data.size());
    string output;

    if (line_length == 0)
      return encoded;
    for (size_t i = 0 ; i < encoded.size() ; i += line_length)
    {
      output.append(encoded, i, line_length);
      output.append(eol);
    }
    return output;
  }
}
