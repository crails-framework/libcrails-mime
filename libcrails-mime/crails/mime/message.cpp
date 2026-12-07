#include "message.hpp"
#include "multipart_scanner.hpp"
#include "header_params.hpp"
#include "charset.hpp"
#include "base64.hpp"
#include "quoted_printable.hpp"
#include "rfc2047.hpp"
#include <boost/algorithm/string/case_conv.hpp>
#include <boost/algorithm/string/trim.hpp>
#include <algorithm>
#include <locale>

using namespace std;

namespace Crails
{
  namespace
  {
    string lowercase(string_view value)
    {
      return boost::algorithm::to_lower_copy(string(value), locale::classic());
    }

    string strip_angle_brackets(string value)
    {
      boost::algorithm::trim(value, locale::classic());
      if (value.size() >= 2 && value.front() == '<' && value.back() == '>')
        value = value.substr(1, value.size() - 2);
      return value;
    }

    struct Context
    {
      const MimeLimits& limits;
      MimeMessage&      message;
      size_t            part_count = 1;
    };

    // Fills the metadata of a part from its headers.
    void configure(MimePart& part)
    {
      HeaderValue type = parse_header_value(part.headers.get("content-type"));
      HeaderValue disposition = parse_header_value(part.headers.get("content-disposition"));
      string media = lowercase(type.value);

      if (media.empty())
        media = "text/plain";
      else if (media.find('/') == string::npos || media.find('/') == 0 || media.back() == '/')
        media = "application/octet-stream";
      part.content_type = media;
      if (const string* charset = type.param("charset"))
        part.charset = lowercase(*charset);
      part.disposition = lowercase(disposition.value);
      if (const string* filename = disposition.param("filename"))
        part.filename = sanitize_filename(*filename);
      if (part.filename.empty())
      {
        if (const string* name = type.param("name"))
          part.filename = sanitize_filename(*name);
      }
      part.content_id = strip_angle_brackets(part.headers.get("content-id"));
    }

    void decode_leaf(MimePart& part, string_view raw)
    {
      string encoding = lowercase(part.headers.get("content-transfer-encoding"));
      boost::algorithm::trim(encoding, locale::classic());
      string decoded;

      if (encoding == "base64")
        decoded = base64_decode_lenient(raw);
      else if (encoding == "quoted-printable")
        decoded = quoted_printable_decode(raw);
      else
        decoded = string(raw);
      if (part.is_text())
      {
        auto converted = charset_to_utf8(part.charset.empty() ? "us-ascii" : part.charset, decoded);

        if (converted)
          part.body = std::move(*converted);
        else
        {
          part.body = sanitize_utf8(decoded);
          part.charset_unknown = true;
        }
      }
      else
        part.body = std::move(decoded);
    }

    void parse_body(Context&, MimePart&, string_view, size_t depth);

    struct Collector : MultipartHandler
    {
      Context&     context;
      MimePart&    parent;
      size_t       depth;
      MimePart*    current = nullptr;
      string       raw;
      size_t       seen = 0;
      size_t       limit = 0;
      bool         over = false;
      bool         skipped = false;
      bool         reported_count = false;

      Collector(Context& c, MimePart& p, size_t d) : context(c), parent(p), depth(d) {}

      void part_begin(MimeHeaders&& headers) override
      {
        raw.clear();
        seen = 0;
        over = false;
        current = nullptr;
        skipped = context.part_count >= context.limits.max_parts;
        if (skipped)
        {
          if (!reported_count)
            context.message.problems.push_back("too many parts: the remaining ones were ignored");
          reported_count = true;
          return ;
        }
        ++context.part_count;
        parent.parts.emplace_back();
        current = &parent.parts.back();
        current->headers = std::move(headers);
        configure(*current);
        limit = current->content_type.compare(0, 10, "multipart/") == 0
          ? context.limits.max_message_size : context.limits.max_part_size;
      }

      void part_data(string_view data) override
      {
        if (!current)
          return ;
        seen += data.size();
        if (over)
          return ;
        if (raw.size() + data.size() > limit)
        {
          over = true;
          raw = string();
          return ;
        }
        raw.append(data);
      }

      void part_end() override
      {
        if (!current)
          return ;
        current->encoded_size = seen;
        if (over)
          current->oversized = true;
        else
          parse_body(context, *current, raw, depth + 1);
        raw = string();
        current = nullptr;
      }
    };

    void parse_body(Context& context, MimePart& part, string_view body, size_t depth)
    {
      if (part.content_type.compare(0, 10, "multipart/") == 0)
      {
        auto boundary = MultipartScanner::boundary_from_content_type(part.headers.get("content-type"));

        if (!boundary)
          context.message.problems.push_back("multipart part without a usable boundary: kept as an opaque part");
        else if (depth >= context.limits.max_depth)
          context.message.problems.push_back("multipart parts nested too deeply: kept as an opaque part");
        else
        {
          Collector collector(context, part, depth);
          MultipartLimits limits;

          limits.max_header_size = context.limits.max_header_size;
          limits.max_parts       = context.limits.max_parts;
          MultipartScanner scanner(*boundary, collector, limits);
          part.container = true;
          scanner.feed(body);
          scanner.finish();
          if (scanner.error() == MultipartScanner::Error::Truncated)
            context.message.problems.push_back("multipart body without a closing delimiter");
          else if (scanner.error() != MultipartScanner::Error::None)
            context.message.problems.push_back("multipart body rejected by the scanner: limits exceeded");
          return ;
        }
      }
      part.encoded_size = body.size();
      decode_leaf(part, body);
    }

    bool has_plain_text(const MimePart& part)
    {
      if (part.container)
        return any_of(part.parts.begin(), part.parts.end(), has_plain_text);
      return part.content_type == "text/plain" && !part.is_attachment();
    }

    string normalize_newlines(const string& text)
    {
      string output;

      output.reserve(text.size());
      for (size_t i = 0 ; i < text.size() ; ++i)
      {
        if (text[i] == '\r')
        {
          output += '\n';
          if (i + 1 < text.size() && text[i + 1] == '\n')
            ++i;
        }
        else
          output += text[i];
      }
      return output;
    }

    // With `attachments_only`, the text bodies are skipped (we are in an alternative we do not use),
    // but the files it carries are kept: pasted images, for instance, only live in the HTML branch.
    void collect(const MimePart& part, MimeContent& content, bool& saw_html, bool attachments_only = false)
    {
      if (part.container)
      {
        bool alternative = part.content_type == "multipart/alternative";
        bool plain_available = alternative && has_plain_text(part);

        for (const MimePart& child : part.parts)
          collect(child, content, saw_html, attachments_only || (plain_available && !has_plain_text(child)));
      }
      else if (part.oversized || part.is_attachment())
        content.attachments.push_back(&part);
      else if (part.content_type == "text/plain")
      {
        if (attachments_only)
          return ;
        if (!content.text.empty())
          content.text += '\n';
        content.text += normalize_newlines(part.body);
      }
      else if (part.content_type == "text/html")
      {
        if (!attachments_only)
          saw_html = true;
      }
      else if (!(attachments_only && part.is_text())) // text/x-amp-html, text/calendar...: other forms of the text
        content.attachments.push_back(&part);
    }
  }

  string MimeMessage::message_id() const
  {
    auto ids = parse_message_ids(root.headers.get("message-id"));
    return ids.empty() ? string() : ids.front();
  }

  vector<string> MimeMessage::in_reply_to() const
  {
    vector<string> ids;
    for (const string& value : root.headers.find_all("in-reply-to"))
      for (string& id : parse_message_ids(value))
        ids.push_back(std::move(id));
    return ids;
  }

  vector<string> MimeMessage::references() const
  {
    vector<string> ids;
    for (const string& value : root.headers.find_all("references"))
      for (string& id : parse_message_ids(value))
        ids.push_back(std::move(id));
    return ids;
  }

  vector<MailAddress> MimeMessage::addresses(string_view header_name) const
  {
    vector<MailAddress> list;
    for (const string& value : root.headers.find_all(header_name))
      for (MailAddress& address : parse_address_list(value))
        list.push_back(std::move(address));
    return list;
  }

  MimeContent MimeMessage::content() const
  {
    MimeContent content;
    bool saw_html = false;

    collect(root, content, saw_html);
    content.html_only = content.text.empty() && saw_html;
    return content;
  }

  MimeMessage parse_mime_message(string_view raw, const MimeLimits& limits)
  {
    MimeMessage message;
    Context context{limits, message};
    MimeSplit split = split_mime_message(raw);

    message.root.headers = parse_mime_headers(split.header_block);
    configure(message.root);
    if (raw.size() > limits.max_message_size)
    {
      message.too_large = true;
      message.problems.push_back("message too large: only its headers were parsed");
      return message;
    }
    parse_body(context, message.root, split.body, 0);
    return message;
  }
}
