#include <crails/mime/base64.hpp>
#include <crails/utils/base64.hpp>
#include <string>

#undef NDEBUG
#include <cassert>

int main()
{
  using namespace std;
  string binary;

  for (int i = 0 ; i < 1000 ; ++i)
    binary += static_cast<char>((i * 31 + 7) % 256);

  // Wrapped output, 76 columns, CRLF
  string wrapped = Crails::base64_encode_lines(binary);
  size_t line_start = 0;

  assert(wrapped.size() > 76);
  while (line_start < wrapped.size())
  {
    size_t eol = wrapped.find("\r\n", line_start);

    assert(eol != string::npos);
    assert(eol - line_start <= 76);
    line_start = eol + 2;
  }
  // The historical decoder stops at the first line break; the lenient one must not.
  assert(Crails::base64_decode(wrapped) != binary);
  assert(Crails::base64_decode_lenient(wrapped) == binary);
  // Padding, spaces, tabs and bare LF are tolerated
  assert(Crails::base64_decode_lenient("b24g dmEg\n bWFu\tZ2Vy\r\nIGRl\ncw==") == "on va manger des");
  assert(Crails::base64_decode_lenient("") == "");
  return 0;
}
