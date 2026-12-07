#include <crails/mime/quoted_printable.hpp>
#include <random>

#undef NDEBUG
#include <cassert>

int main()
{
  using namespace std;
  using namespace Crails;

  assert(quoted_printable_decode("caf=C3=A9") == "café");
  assert(quoted_printable_decode("caf=c3=a9") == "café");
  assert(quoted_printable_decode("a=\r\nb") == "ab");
  assert(quoted_printable_decode("a=\nb") == "ab");
  assert(quoted_printable_decode("a=  \r\nb") == "ab");
  assert(quoted_printable_decode("foo   \r\nbar") == "foo\r\nbar");
  assert(quoted_printable_decode("a_b") == "a_b");
  assert(quoted_printable_decode("a_b", true) == "a b");
  assert(quoted_printable_decode("1 =ZZ 2") == "1 =ZZ 2");   // malformed: kept
  assert(quoted_printable_decode("end=") == "end");

  assert(quoted_printable_encode("café") == "caf=C3=A9");
  assert(quoted_printable_encode("a=b") == "a=3Db");
  assert(quoted_printable_encode("trailing \r\nnext") == "trailing=20\r\nnext");
  assert(quoted_printable_encode("one\ntwo") == "one\r\ntwo");
  assert(quoted_printable_encode("end ") == "end=20");

  // Line length is respected and the output decodes to the input
  string long_text;
  for (int i = 0 ; i < 200 ; ++i)
    long_text += "é x";
  string encoded = quoted_printable_encode(long_text);
  size_t start = 0;

  while (start < encoded.size())
  {
    size_t eol = encoded.find("\r\n", start);
    if (eol == string::npos) eol = encoded.size();
    assert(eol - start <= 76);
    start = eol + 2;
  }
  assert(quoted_printable_decode(encoded) == long_text);

  // Round trip over random bytes (no line breaks, which are normalized)
  mt19937 random(42);
  for (int round = 0 ; round < 300 ; ++round)
  {
    string input;
    size_t length = random() % 400;

    for (size_t i = 0 ; i < length ; ++i)
    {
      char c = static_cast<char>(random() % 256);
      if (c != '\r' && c != '\n')
        input += c;
    }
    string out = quoted_printable_encode(input);
    assert(quoted_printable_decode(out) == input);
    size_t s = 0;
    while (s < out.size())
    {
      size_t eol = out.find("\r\n", s);
      if (eol == string::npos) eol = out.size();
      assert(eol - s <= 76);
      s = eol + 2;
    }
  }
  return 0;
}
