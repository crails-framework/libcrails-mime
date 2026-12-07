#include <crails/mime/rfc2047.hpp>
#include <random>

#undef NDEBUG
#include <cassert>

static void assert_folded(const std::string& header)
{
  using namespace std;
  size_t pos = 0;

  while ((pos = header.find("\r\n", pos)) != string::npos)
  {
    assert(pos + 2 < header.size() && header[pos + 2] == ' ');
    pos += 2;
  }
}

int main()
{
  using namespace std;
  using namespace Crails;

  assert(rfc2047_decode("plain text") == "plain text");
  assert(rfc2047_decode("=?UTF-8?B?w6l0w6k=?=") == "été");
  assert(rfc2047_decode("=?utf-8?q?=C3=A9t=C3=A9?=") == "été");
  assert(rfc2047_decode("=?ISO-8859-1?Q?Fran=E7ois?= Dupont") == "François Dupont");
  assert(rfc2047_decode("Re: =?utf-8?b?w6k=?= x") == "Re: é x");
  assert(rfc2047_decode("=?UTF-8?Q?a_b?=") == "a b");
  assert(rfc2047_decode("=?UTF-8*fr?Q?caf=C3=A9?=") == "café");
  // whitespace between adjacent encoded-words is dropped
  assert(rfc2047_decode("=?UTF-8?Q?a?= =?UTF-8?Q?b?=") == "ab");
  assert(rfc2047_decode("=?UTF-8?Q?a?=\r\n =?UTF-8?Q?b?=") == "ab");
  // ... but not between an encoded-word and plain text
  assert(rfc2047_decode("=?UTF-8?Q?a?= b") == "a b");
  // a character split across two words
  assert(rfc2047_decode("=?UTF-8?B?ww==?= =?UTF-8?B?qQ==?=") == "é");
  // different charsets
  assert(rfc2047_decode("=?ISO-8859-1?Q?=E9?= =?UTF-8?Q?=C3=A9?=") == "éé");
  // malformed or unknown: kept verbatim
  assert(rfc2047_decode("=?bogus") == "=?bogus");
  assert(rfc2047_decode("=?UTF-8?X?abc?=") == "=?UTF-8?X?abc?=");
  assert(rfc2047_decode("=?x-unknown-charset?Q?a?=") == "=?x-unknown-charset?Q?a?=");
  assert(rfc2047_decode("a ?= b =? c") == "a ?= b =? c");

  assert(rfc2047_encode("Hello, world") == "Hello, world");
  string encoded = rfc2047_encode("Réponse à votre demande");
  assert(encoded.rfind("=?UTF-8?B?", 0) == 0);
  assert(rfc2047_decode(encoded) == "Réponse à votre demande");

  // Long, multibyte, split on character boundaries, words of 75 characters at most
  string long_text;
  for (int i = 0 ; i < 120 ; ++i)
    long_text += "é€😀";
  encoded = rfc2047_encode(long_text);
  assert(rfc2047_decode(encoded) == long_text);
  assert_folded(encoded);
  {
    size_t start = 0;
    while (start < encoded.size())
    {
      size_t eol = encoded.find("\r\n ", start);
      if (eol == string::npos) eol = encoded.size();
      assert(eol - start <= 75);
      start = eol + 3;
    }
  }

  // Header injection: a CRLF in user input can never survive
  encoded = rfc2047_encode("Hello\r\nBcc: attacker@example.com");
  assert(encoded.find("\r\n") == string::npos);
  assert(encoded.find('\n') == string::npos);
  assert(rfc2047_decode(encoded) == "Hello\r\nBcc: attacker@example.com");
  // Literal "=?" in user text is encoded so that it cannot be mistaken for an encoded-word
  assert(rfc2047_encode("=?UTF-8?Q?x?=") != "=?UTF-8?Q?x?=");
  assert(rfc2047_decode(rfc2047_encode("=?UTF-8?Q?x?=")) == "=?UTF-8?Q?x?=");

  // Random round trip
  mt19937 random(7);
  const char32_t samples[] = { 'a', ' ', '=', '?', 0xE9, 0x20AC, 0x1F600, 0x4E2D, '\t', '_' };
  for (int round = 0 ; round < 200 ; ++round)
  {
    string input;
    size_t length = random() % 150;

    for (size_t i = 0 ; i < length ; ++i)
    {
        char32_t cp = samples[random() % (sizeof(samples) / sizeof(*samples))];
        if (cp < 0x80) input += static_cast<char>(cp);
        else if (cp < 0x800) { input += static_cast<char>(0xC0 | (cp >> 6)); input += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { input += static_cast<char>(0xE0 | (cp >> 12)); input += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); input += static_cast<char>(0x80 | (cp & 0x3F)); }
        else { input += static_cast<char>(0xF0 | (cp >> 18)); input += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); input += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); input += static_cast<char>(0x80 | (cp & 0x3F)); }
    }
    assert(rfc2047_decode(rfc2047_encode(input)) == input);
  }
  return 0;
}
