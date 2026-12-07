#include <crails/mime/multipart_scanner.hpp>
#include <cassert>
#include <iostream>
#include <vector>

using namespace std;
using namespace Crails;

struct Recorder : MultipartHandler
{
  struct Part { vector<pair<string,string>> headers; string data; };
  vector<Part> parts;
  bool open = false;

  void part_begin(MimeHeaders&& h) override
  {
    assert(!open);
    open = true;
    parts.emplace_back();
    for (const auto& f : h.all())
      parts.back().headers.emplace_back(f.name, f.value);
  }
  void part_data(string_view d) override { assert(open); assert(!d.empty()); parts.back().data += d; }
  void part_end() override { assert(open); open = false; }

  bool operator==(const Recorder& o) const
  {
    if (parts.size() != o.parts.size()) return false;
    for (size_t i = 0 ; i < parts.size() ; ++i)
      if (parts[i].headers != o.parts[i].headers || parts[i].data != o.parts[i].data) return false;
    return open == o.open;
  }
};

struct Run { Recorder rec; MultipartScanner::Status status; MultipartScanner::Error error; size_t count; };

// Feeds `body` cut into chunks of the given sizes (cycled); 0 = whole.
static Run scan(const string& boundary, const string& body, size_t chunk, MultipartLimits limits = {})
{
  Run run;
  MultipartScanner scanner(boundary, run.rec, limits);
  if (chunk == 0) chunk = body.size() ? body.size() : 1;
  for (size_t i = 0 ; i < body.size() ; i += chunk)
    scanner.feed(string_view(body).substr(i, chunk));
  run.status = scanner.finish();
  run.error = scanner.error();
  run.count = scanner.part_count();
  return run;
}

// All the ways of cutting the body must give the same result as feeding it whole
static Run scan_everywhere(const string& boundary, const string& body, MultipartLimits limits = {})
{
  Run whole = scan(boundary, body, 0, limits);
  for (size_t chunk = 1 ; chunk <= 7 ; ++chunk)
  {
    Run r = scan(boundary, body, chunk, limits);
    assert(r.rec == whole.rec);
    assert(r.status == whole.status && r.error == whole.error);
  }
  for (size_t cut = 0 ; cut <= body.size() ; ++cut)
  {
    Run run;
    MultipartScanner scanner(boundary, run.rec, limits);
    scanner.feed(string_view(body).substr(0, cut));
    scanner.feed(string_view(body).substr(cut));
    auto status = scanner.finish();
    assert(run.rec == whole.rec);
    assert(status == whole.status && scanner.error() == whole.error);
  }
  return whole;
}

int main()
{
  const string crlf = "\r\n";

  // A regular form: preamble, two parts, epilogue
  {
    string body = "this is the preamble" + crlf +
      "--XyZ" + crlf +
      "Content-Disposition: form-data; name=\"a\"" + crlf + crlf +
      "value a" + crlf +
      "--XyZ" + crlf +
      "Content-Disposition: form-data; name=\"f\"; filename=\"x.bin\"" + crlf +
      "Content-Type: application/octet-stream" + crlf + crlf +
      string("bin\0ary\r\nwith \r lines\n\r\n", 24) + crlf +
      "--XyZ--" + crlf + "epilogue --XyZ not a delimiter";
    Run r = scan_everywhere("XyZ", body);
    assert(r.status == MultipartScanner::Status::Finished);
    assert(r.rec.parts.size() == 2 && r.count == 2);
    assert(r.rec.parts[0].data == "value a");
    assert(r.rec.parts[0].headers.at(0).first == "Content-Disposition");
    assert(r.rec.parts[1].data == string("bin\0ary\r\nwith \r lines\n\r\n", 24));
    assert(r.rec.parts[1].headers.size() == 2);
  }

  // The first delimiter at the very start of the body, LF only line breaks, transport padding
  {
    string body = "--b  \t\nX: 1\n\nline1\nline2\n--b\n\n\nempty headers\n--b--";
    Run r = scan_everywhere("b", body);
    assert(r.status == MultipartScanner::Status::Finished);
    assert(r.rec.parts.size() == 2);
    assert(r.rec.parts[0].data == "line1\nline2");
    assert(r.rec.parts[1].headers.empty());
    assert(r.rec.parts[1].data == "\nempty headers"); // 1st blank line ends the (empty) headers
  }

  // Things that look like delimiters but are not
  {
    string body = "--bound" + crlf + "H: v" + crlf + crlf +
      "--boundary is longer" + crlf +          // boundary is a prefix of this line
      "x--bound" + crlf +                      // not at the start of a line
      "--bound-" + crlf +                      // a single dash is not the end
      "--bound\rX" + crlf +                    // CR not followed by LF
      "last" + crlf + "--bound--";
    Run r = scan_everywhere("bound", body);
    assert(r.status == MultipartScanner::Status::Finished);
    assert(r.rec.parts.size() == 1);
    assert(r.rec.parts[0].data ==
      "--boundary is longer" + crlf + "x--bound" + crlf + "--bound-" + crlf + "--bound\rX" + crlf + "last");
  }

  // A part ending with a CR or something that looks like a delimiter prefix
  {
    string body = "--b" + crlf + crlf + "data\r" + crlf + "--b" + crlf + crlf + "x\r\n-" + crlf + "--b--";
    Run r = scan_everywhere("b", body);
    assert(r.rec.parts.size() == 2);
    assert(r.rec.parts[0].data == "data\r");
    assert(r.rec.parts[1].data == "x\r\n-");
  }

  // Closing delimiter without a line break, and a body made of the delimiter only
  {
    Run r = scan_everywhere("b", "--b\r\n\r\nx\r\n--b--");
    assert(r.status == MultipartScanner::Status::Finished && r.rec.parts.size() == 1 && r.rec.parts[0].data == "x");
    Run empty = scan_everywhere("b", "--b--");
    assert(empty.status == MultipartScanner::Status::Finished && empty.rec.parts.empty());
  }

  // Truncated bodies: the open part is ended with what was received, never with the partial delimiter
  {
    Run r = scan("b", "--b\r\n\r\nabc\r\n--", 0);
    assert(r.status == MultipartScanner::Status::Failed && r.error == MultipartScanner::Error::Truncated);
    assert(r.rec.parts.size() == 1 && r.rec.parts[0].data == "abc" && !r.rec.open);
    Run cut = scan("b", "--b\r\n\r\nabc\r\n--b", 0);
    assert(cut.rec.parts[0].data == "abc" && !cut.rec.open);
    Run none = scan("b", "no multipart here", 0);
    assert(none.error == MultipartScanner::Error::Truncated && none.rec.parts.empty());
    Run mid = scan("b", "--b\r\nHeader: unfinished", 0);
    assert(mid.error == MultipartScanner::Error::Truncated && mid.rec.parts.empty());
  }

  // Limits
  {
    MultipartLimits limits;
    limits.max_header_size = 64;
    string big = "--b\r\n" + string(200, 'a') + ": v\r\n\r\ndata\r\n--b--";
    Run r = scan_everywhere("b", big, limits);
    assert(r.status == MultipartScanner::Status::Failed && r.error == MultipartScanner::Error::HeadersTooLarge);
    assert(r.rec.parts.empty());

    string endless = "--b\r\n" + string(100000, 'a');   // no line break at all: must not grow without bound
    Run e = scan("b", endless, 1000, limits);
    assert(e.error == MultipartScanner::Error::HeadersTooLarge);

    limits = MultipartLimits();
    limits.max_parts = 2;
    string many = "--b\r\n\r\n1\r\n--b\r\n\r\n2\r\n--b\r\n\r\n3\r\n--b--";
    Run m = scan_everywhere("b", many, limits);
    assert(m.error == MultipartScanner::Error::TooManyParts && m.status == MultipartScanner::Status::Failed);
  }

  // Memory: a huge part is streamed, the scanner keeps nothing
  {
    struct Counter : MultipartHandler
    {
      size_t total = 0, biggest_chunk = 0;
      void part_begin(MimeHeaders&&) override {}
      void part_data(string_view d) override { total += d.size(); biggest_chunk = max(biggest_chunk, d.size()); }
      void part_end() override {}
    } counter;
    MultipartScanner scanner("b", counter);
    scanner.feed("--b\r\n\r\n");
    string chunk(4096, 'z');
    for (int i = 0 ; i < 1000 ; ++i)
      scanner.feed(chunk);
    scanner.feed("\r\n--b--");
    assert(scanner.status() == MultipartScanner::Status::Finished);
    assert(counter.total == 4096u * 1000);
    assert(counter.biggest_chunk <= 4096 + 8);
  }

  // Many parts in one buffer must stay fast (no quadratic erasing)
  {
    string body;
    for (int i = 0 ; i < 20000 ; ++i)
      body += "--b\r\nN: " + to_string(i) + "\r\n\r\nvalue\r\n";
    body += "--b--";
    Run r = scan("b", body, 0, MultipartLimits{64 * 1024, 100000});
    assert(r.status == MultipartScanner::Status::Finished && r.rec.parts.size() == 20000);
  }

  // Boundary extraction
  {
    using S = MultipartScanner;
    assert(S::boundary_from_content_type("multipart/form-data; boundary=abc") == "abc");
    assert(S::boundary_from_content_type("Multipart/Mixed; charset=x; BOUNDARY=\"a b;c\"") == "a b;c");
    assert(S::boundary_from_content_type("multipart/related; boundary=\"----=_Part_1.2+3\"; type=\"text/html\"") == "----=_Part_1.2+3");
    assert(!S::boundary_from_content_type("text/plain; boundary=abc"));
    assert(!S::boundary_from_content_type("multipart/mixed"));
    assert(!S::boundary_from_content_type("multipart/mixed; boundary="));
    assert(!S::boundary_from_content_type(""));
  }
  {
    Recorder rec;
    bool threw = false;
    try { MultipartScanner s("", rec); } catch (const invalid_argument&) { threw = true; }
    assert(threw);
    threw = false;
    try { MultipartScanner s("a\r\nb", rec); } catch (const invalid_argument&) { threw = true; }
    assert(threw);
  }
  cout << "ok" << endl;
  return 0;
}
