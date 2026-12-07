#include <crails/mime/headers.hpp>
#include <cassert>
#include <iostream>

using namespace std;
using namespace Crails;

int main()
{
  {
    MimeHeaders h = parse_mime_headers(
      "Subject: Hello\r\n"
      "subject: second\r\n"
      "Received: from a\r\n\tby b\r\n  with c\r\n"
      "X-Empty:\r\n"
      "X-Spaced  :  padded value \r\n"
      "garbage line without colon\r\n"
      "bad name: ignored\r\n"
      ": no name\r\n"
      "To: =?UTF-8?B?w6l0w6k=?= <a@b.c>\r\n"
      "\r\n"
      "Body: not a header\r\n");
    assert(h.get("SUBJECT") == "Hello");
    assert(h.find_all("subject").size() == 2 && h.find_all("Subject")[1] == "second");
    assert(h.get("received") == "from a\tby b  with c");
    assert(h.find("x-empty") && h.find("x-empty")->empty());
    assert(h.get("X-Spaced") == "padded value");
    assert(!h.find("bad name") && !h.find("garbage line without colon") && !h.find("Body"));
    assert(h.get("to") == "=?UTF-8?B?w6l0w6k=?= <a@b.c>");
    assert(h.get_decoded("to") == "été <a@b.c>");
    assert(!h.find("missing") && h.get("missing") == "" && h.get_decoded("missing") == "");
    assert(h.all().size() == 6);
  }
  {
    // LF only, and a fold on a first line without a field is dropped
    MimeHeaders h = parse_mime_headers(" orphan fold\nA: 1\n  continued\nB: 2\n");
    assert(h.get("a") == "1  continued" && h.get("b") == "2" && h.all().size() == 2);
    assert(parse_mime_headers("").empty());
  }
  {
    auto s = split_mime_message("A: 1\r\nB: 2\r\n\r\nbody\r\nmore");
    assert(s.header_block == "A: 1\r\nB: 2\r\n" && s.body == "body\r\nmore");
    s = split_mime_message("A: 1\nB: 2\n\nbody");
    assert(s.header_block == "A: 1\nB: 2\n" && s.body == "body");
    s = split_mime_message("\r\nbody only");
    assert(s.header_block.empty() && s.body == "body only");
    s = split_mime_message("A: 1\r\nB: 2");          // no body at all
    assert(s.header_block == "A: 1\r\nB: 2" && s.body.empty());
    s = split_mime_message("A: 1\r\n\r\n");
    assert(s.header_block == "A: 1\r\n" && s.body.empty());
    s = split_mime_message("");
    assert(s.header_block.empty() && s.body.empty());
    s = split_mime_message("A: 1\n\n\nbody");        // only the first blank line separates
    assert(s.body == "\nbody");
  }
  cout << "ok" << endl;
  return 0;
}
