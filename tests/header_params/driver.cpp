#include <crails/mime/header_params.hpp>

#undef NDEBUG
#include <cassert>

int main()
{
  using namespace std;
  using namespace Crails;

  auto h = parse_header_value("attachment; filename=\"a b.txt\"");
  assert(h.value == "attachment");
  assert(*h.param("filename") == "a b.txt");

  h = parse_header_value("multipart/mixed; boundary=\"a;b\"; charset=utf-8");
  assert(h.value == "multipart/mixed");
  assert(*h.param("boundary") == "a;b");
  assert(*h.param("charset") == "utf-8");
  assert(h.param("missing") == nullptr);

  h = parse_header_value("text/plain; Charset=UTF-8");
  assert(*h.param("charset") == "UTF-8");

  h = parse_header_value("attachment; filename=\"say \\\"hi\\\".txt\"");
  assert(*h.param("filename") == "say \"hi\".txt");

  // RFC 2231 extended
  h = parse_header_value("attachment; filename*=UTF-8''%C3%A9t%C3%A9%20rates.txt");
  assert(*h.param("filename") == "été rates.txt");
  h = parse_header_value("attachment; filename*=iso-8859-1'en'%E9t%E9.txt");
  assert(*h.param("filename") == "été.txt");

  // continuations, even given out of order
  h = parse_header_value("attachment; filename*1*=t%C3%A9.txt; filename*0*=UTF-8''%C3%A9");
  assert(*h.param("filename") == "été.txt");
  h = parse_header_value("attachment; filename*0=\"abc\"; filename*1=\"def.txt\"");
  assert(*h.param("filename") == "abcdef.txt");
  // extended wins over the plain fallback
  h = parse_header_value("attachment; filename=\"fallback.txt\"; filename*=UTF-8''%C3%A9.txt");
  assert(*h.param("filename") == "é.txt");

  // Non-standard but ubiquitous: encoded-word in a quoted parameter, or raw 8-bit
  h = parse_header_value("attachment; filename=\"=?UTF-8?B?w6l0w6kudHh0?=\"");
  assert(*h.param("filename") == "été.txt");
  h = parse_header_value("attachment; filename=\"caf\xE9.txt\"");
  assert(*h.param("filename") == "café.txt");
  h = parse_header_value("attachment; filename=\"caf\xC3\xA9.txt\"");
  assert(*h.param("filename") == "café.txt");

  // garbage does not crash
  h = parse_header_value("; ; =x; a*=; *1=zz; b*99999=1");
  h = parse_header_value("");

  // Encoding
  assert(encode_header_param("filename", "report.pdf") == "filename=report.pdf");
  assert(encode_header_param("filename", "my report.pdf") == "filename=\"my report.pdf\"");
  assert(encode_header_param("filename", "say \"hi\".txt") == "filename=\"say \\\"hi\\\".txt\"");
  assert(encode_header_param("filename", "été.txt") == "filename*=UTF-8''%C3%A9t%C3%A9.txt");
  for (string name : { "été.txt", "plain.txt", "my report.pdf", "say \"hi\".txt", "x\r\nBcc: a@b.c", "semi;colon.txt", "日本語.pdf" })
  {
    string encoded = encode_header_param("filename", name);
    assert(encoded.find('\r') == string::npos && encoded.find('\n') == string::npos);
    h = parse_header_value("attachment; " + encoded);
    assert(*h.param("filename") == name);
  }
  // sanitize_filename: display name only
  assert(sanitize_filename("report.pdf") == "report.pdf");
  assert(sanitize_filename("C:\\Users\\me\\My Doc.docx") == "My Doc.docx");
  assert(sanitize_filename("../../etc/passwd") == "passwd");
  assert(sanitize_filename("dir/") == "");
  assert(sanitize_filename("..") == "" && sanitize_filename(".") == "" && sanitize_filename("  ") == "");
  assert(sanitize_filename(std::string("a\r\nb\0c.txt", 11)) == "abc.txt");
  assert(sanitize_filename("caf\xC3\xA9.txt") == "café.txt");
  assert(sanitize_filename("bad\xE9.txt") == "bad\xEF\xBF\xBD.txt");
  assert(sanitize_filename(std::string(400, 'x')).size() == 255);
  return 0;
}
