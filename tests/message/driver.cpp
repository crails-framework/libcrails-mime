#include <crails/mime/message.hpp>
#include <crails/mime/base64.hpp>
#include <cassert>
#include <iostream>
#include <random>

using namespace std;
using namespace Crails;

static string crlf(string text)
{
  string out;
  for (char c : text)
  {
    if (c == '\n') out += "\r\n"; else out += c;
  }
  return out;
}

// A typical reply as sent by a desktop mail client: text + html alternatives, an inline image,
// and two attachments, one of them with a hostile and non-ASCII filename.
static string pdf_base64() { return base64_encode_lines("%PDF-1.4 fake\r\n\x01\x02\xff"); }

static string reply_fixture()
{
  return crlf(
    "Return-Path: <client@example.org>\n"
    "Received: from mail.example.org\n\tby mx.example.com\n"
    "From: =?UTF-8?Q?Fran=C3=A7ois_Client?= <client@example.org>\n"
    "To: Support <thread+42.sig@reply.example.com>\n"
    "Cc: a@x.org, \"B, B\" <b@x.org>\n"
    "Subject: =?UTF-8?B?UmU6IELDqWLDqSBhIGZhaW0=?=\n"
    "Message-ID: <reply-1@example.org>\n"
    "In-Reply-To: <orig-1@example.com>\n"
    "References: <root@example.com>\n <orig-1@example.com>\n"
    "MIME-Version: 1.0\n"
    "Content-Type: multipart/mixed; boundary=\"MIXED\"\n"
    "\n"
    "This is a multi-part message in MIME format.\n"
    "--MIXED\n"
    "Content-Type: multipart/alternative; boundary=\"ALT\"\n"
    "\n"
    "--ALT\n"
    "Content-Type: text/plain; charset=iso-8859-1\n"
    "Content-Transfer-Encoding: quoted-printable\n"
    "\n"
    "Merci pour votre r=E9ponse,=\n"
    " tr=E8s utile.\n"
    "\n"
    "> quoted line\n"
    "--ALT\n"
    "Content-Type: multipart/related; boundary=\"REL\"\n"
    "\n"
    "--REL\n"
    "Content-Type: text/html; charset=utf-8\n"
    "\n"
    "<p>Merci <script>alert(1)</script></p><img src=\"cid:logo\">\n"
    "--REL\n"
    "Content-Type: image/png; name=\"logo.png\"\n"
    "Content-Disposition: inline; filename=\"logo.png\"\n"
    "Content-ID: <logo@example.org>\n"
    "Content-Transfer-Encoding: base64\n"
    "\n"
    "iVBORw0KGgo=\n"
    "--REL--\n"
    "--ALT--\n"
    "--MIXED\n"
    "Content-Type: application/pdf; name=\"report.pdf\"\n"
    "Content-Disposition: attachment; filename=\"..\\..\\etc/pass\x01wd.pdf\"\n"
    "Content-Transfer-Encoding: base64\n"
    "\n" + pdf_base64() + "\n"
    "--MIXED\n"
    "Content-Type: application/octet-stream\n"
    "Content-Disposition: attachment;\n filename*0*=UTF-8''r%C3%A9sum%C3%A9;\n filename*1*=%20final.txt\n"
    "\n"
    "raw bytes, no encoding\n"
    "--MIXED--\n"
    "\n"
    "epilogue\n");
}

int main()
{
  {
    MimeMessage m = parse_mime_message(reply_fixture());
    assert(m.problems.empty());
    assert(!m.too_large);
    assert(m.subject() == "Re: Bébé a faim");
    assert(m.message_id() == "reply-1@example.org");
    assert(m.in_reply_to() == vector<string>{"orig-1@example.com"});
    assert((m.references() == vector<string>{"root@example.com", "orig-1@example.com"}));
    auto from = m.addresses("From");
    assert(from.size() == 1 && from[0].name == "François Client" && from[0].address == "client@example.org");
    auto to = m.addresses("to");
    assert(to.size() == 1 && to[0].address == "thread+42.sig@reply.example.com");
    assert(m.addresses("Cc").size() == 2 && m.addresses("Cc")[1].name == "B, B");
    assert(m.addresses("Bcc").empty());

    assert(m.root.container && m.root.content_type == "multipart/mixed" && m.root.parts.size() == 3);
    MimeContent c = m.content();
    // QP soft break joined, latin1 converted, quoted line kept, CRLF normalized
    assert(c.text == "Merci pour votre réponse, très utile.\n\n> quoted line");
    assert(!c.html_only);
    assert(c.text.find("script") == string::npos);   // HTML is never exposed
    assert(c.attachments.size() == 3);
    // the inline image lives in the HTML alternative: the HTML is dropped, the image is not
    assert(c.attachments[0]->filename == "logo.png" && c.attachments[0]->content_id == "logo@example.org");
    assert(c.attachments[0]->disposition == "inline" && c.attachments[0]->body == "\x89PNG\r\n\x1a\n");
    assert(c.attachments[1]->content_type == "application/pdf");
    assert(c.attachments[1]->filename == "pass" "wd.pdf");  // path and control char stripped
    assert(c.attachments[1]->body == "%PDF-1.4 fake\r\n\x01\x02\xff");
    assert(c.attachments[2]->filename == "résumé final.txt");
    assert(c.attachments[2]->body == "raw bytes, no encoding");
    assert(c.attachments[2]->disposition == "attachment");
    assert(c.attachments[2]->content_type == "application/octet-stream");
  }

  // When there is no plain text alternative, the HTML is reported but not exposed
  {
    MimeMessage m = parse_mime_message(crlf(
      "Content-Type: multipart/alternative; boundary=b\n\n--b\nContent-Type: text/html\n\n<p>only html</p>\n--b--\n"));
    MimeContent c = m.content();
    assert(c.text.empty() && c.html_only && c.attachments.empty());
    MimeMessage plain_html = parse_mime_message("Content-Type: text/html\r\n\r\n<b>x</b>");
    assert(plain_html.content().html_only && plain_html.content().text.empty());
  }

  // Alternatives of the text (AMP, calendar...) are not attachments, files next to them are
  {
    MimeMessage m = parse_mime_message(crlf(
      "Content-Type: multipart/alternative; boundary=b\n\n"
      "--b\nContent-Type: text/plain\n\nthe text\n"
      "--b\nContent-Type: text/x-amp-html\n\n<amp>\n"
      "--b\nContent-Type: text/html\n\n<p>html</p>\n"
      "--b\nContent-Type: image/png; name=pasted.png\nContent-Transfer-Encoding: base64\n\niVBORw0KGgo=\n"
      "--b--\n"));
    MimeContent c = m.content();
    assert(c.text == "the text" && !c.html_only);
    assert(c.attachments.size() == 1 && c.attachments[0]->filename == "pasted.png");
  }

  // Single part messages, default content type, 8bit and charsets
  {
    MimeMessage m = parse_mime_message("Subject: hi\r\n\r\nplain body\r\nline 2");
    assert(m.root.content_type == "text/plain" && !m.root.container);
    assert(m.content().text == "plain body\nline 2");
    MimeMessage u = parse_mime_message("Content-Type: text/plain; charset=\"UTF-8\"\r\nContent-Transfer-Encoding: base64\r\n\r\n"
                                       "w6l0w6kgw6AgbCdlbnZlcnM=\r\n");
    assert(u.content().text == "été à l'envers");
    MimeMessage weird = parse_mime_message("Content-Type: text/plain; charset=x-no-such-charset\r\n\r\nabc\xE9");
    assert(weird.root.charset_unknown && weird.content().text == "abc\xEF\xBF\xBD");
    MimeMessage l1 = parse_mime_message("Content-Type: text/plain; charset=windows-1252\r\n\r\ncaf\xE9 \x80");
    assert(l1.content().text == "café €");
    MimeMessage none = parse_mime_message("");
    assert(none.content().text.empty() && none.content().attachments.empty() && none.problems.empty());
    MimeMessage junk = parse_mime_message("Content-Type: ///\r\n\r\nx");
    assert(junk.root.content_type == "application/octet-stream" && junk.content().attachments.size() == 1);
  }

  // Multiple text parts are joined; a non-text part without filename is still an attachment
  {
    MimeMessage m = parse_mime_message(crlf(
      "Content-Type: multipart/mixed; boundary=\"q\"\n\n"
      "--q\nContent-Type: text/plain\n\nfirst\n"
      "--q\nContent-Type: image/gif\nContent-Transfer-Encoding: base64\n\nR0lGODlh\n"
      "--q\nContent-Type: text/plain\n\nsecond\n"
      "--q\nContent-Type: text/plain; name=notes.txt\nContent-Disposition: attachment\n\nnotes\n"
      "--q\nContent-Type: message/rfc822\n\nSubject: forwarded\n\nContent-Type: multipart/mixed; boundary=\"q\"\n"
      "--q--\n"));
    MimeContent c = m.content();
    assert(c.text == "first\nsecond");
    assert(c.attachments.size() == 3);
    assert(c.attachments[0]->content_type == "image/gif" && c.attachments[0]->body == "GIF89a");
    assert(c.attachments[1]->filename == "notes.txt" && c.attachments[1]->body == "notes");
    assert(c.attachments[2]->content_type == "message/rfc822");
  }

  // Limits and problems
  {
    MimeLimits limits;
    limits.max_part_size = 10;
    MimeMessage m = parse_mime_message(crlf("Content-Type: multipart/mixed; boundary=b\n\n--b\nContent-Type: text/plain\n\n"
      "this one is way too long\n--b\nContent-Type: text/plain\n\nshort\n--b--\n"), limits);
    assert(m.root.parts.size() == 2 && m.root.parts[0].oversized && m.root.parts[0].body.empty());
    assert(m.root.parts[0].encoded_size == string("this one is way too long").size());
    assert(m.content().text == "short");
    assert(m.content().attachments.size() == 1 && m.content().attachments[0]->oversized);

    limits = MimeLimits();
    limits.max_message_size = 20;
    MimeMessage big = parse_mime_message("Subject: big\r\n\r\n" + string(100, 'x'), limits);
    assert(big.too_large && big.subject() == "big" && big.content().text.empty() && !big.problems.empty());

    limits = MimeLimits();
    limits.max_depth = 2;
    string nested = "Content-Type: multipart/mixed; boundary=a\r\n\r\n--a\r\nContent-Type: multipart/mixed; boundary=b\r\n\r\n"
      "--b\r\nContent-Type: multipart/mixed; boundary=c\r\n\r\n--c\r\nContent-Type: text/plain\r\n\r\ndeep\r\n--c--\r\n--b--\r\n--a--\r\n";
    MimeMessage d = parse_mime_message(nested, limits);
    assert(!d.problems.empty());
    assert(d.content().attachments.size() == 1 && d.content().attachments[0]->content_type == "multipart/mixed");
    assert(d.content().text.empty());
    assert(parse_mime_message(nested).content().text == "deep");   // default depth is enough

    limits = MimeLimits();
    limits.max_parts = 3;
    string many = "Content-Type: multipart/mixed; boundary=b\r\n\r\n";
    for (int i = 0 ; i < 10 ; ++i) many += "--b\r\nContent-Type: text/plain\r\n\r\npart" + to_string(i) + "\r\n";
    many += "--b--\r\n";
    MimeMessage p = parse_mime_message(many, limits);
    assert(p.root.parts.size() == 2);    // the root counts as one
    assert(!p.problems.empty());

    MimeMessage truncated = parse_mime_message("Content-Type: multipart/mixed; boundary=b\r\n\r\n--b\r\n\r\ncut off he");
    assert(truncated.content().text == "cut off he" && !truncated.problems.empty());

    MimeMessage noboundary = parse_mime_message("Content-Type: multipart/mixed\r\n\r\nbody");
    assert(!noboundary.problems.empty() && !noboundary.root.container);
  }

  // Robustness: truncating at every offset and corrupting random bytes never crashes (run under ASan/UBSan)
  {
    string fixture = reply_fixture();
    for (size_t i = 0 ; i <= fixture.size() ; ++i)
    {
      MimeMessage m = parse_mime_message(string_view(fixture).substr(0, i));
      m.content();
      m.subject(); m.message_id(); m.references(); m.addresses("from");
    }
    mt19937 rng(1234);
    for (int round = 0 ; round < 3000 ; ++round)
    {
      string copy = fixture;
      for (int k = 0 ; k < 1 + (int)(rng() % 8) ; ++k)
        copy[rng() % copy.size()] = static_cast<char>(rng() % 256);
      MimeLimits limits;
      limits.max_depth = 1 + rng() % 4;
      limits.max_parts = 1 + rng() % 8;
      MimeMessage m = parse_mime_message(copy, limits);
      m.content();
    }
  }
  cout << "ok" << endl;
  return 0;
}
