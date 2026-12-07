#ifndef  CRAILS_MIME_HEADERS_HPP
# define CRAILS_MIME_HEADERS_HPP

# include <string>
# include <string_view>
# include <vector>

namespace Crails
{
  struct MimeHeader
  {
    std::string name;   // as received
    std::string value;  // unfolded and trimmed, RFC 2047 words are NOT decoded
  };

  // RFC 5322 Header Fields support
  class MimeHeaders
  {
  public:
    void add(std::string name, std::string value);

    const std::string*       find(std::string_view name) const;     // first match, or nullptr
    std::vector<std::string> find_all(std::string_view name) const;
    std::string              get(std::string_view name) const;      // first match, or ""
    std::string              get_decoded(std::string_view name) const; // first match with RFC 2047 decoded, or ""

    const std::vector<MimeHeader>& all() const { return fields; }
    bool empty() const { return fields.empty(); }

  private:
    std::vector<MimeHeader> fields;
  };

  MimeHeaders parse_mime_headers(std::string_view block);

  struct MimeSplit
  {
    std::string_view header_block; // including the last line break
    std::string_view body;
  };

  // Splits a message (or a part) at its first blank line. Accepts CRLF and LF.
  MimeSplit split_mime_message(std::string_view message);
}

#endif
