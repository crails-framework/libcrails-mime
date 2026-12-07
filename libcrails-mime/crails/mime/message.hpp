#ifndef  CRAILS_MIME_MESSAGE_HPP
# define CRAILS_MIME_MESSAGE_HPP

# include "headers.hpp"
# include "address.hpp"
# include <string>
# include <string_view>
# include <vector>

namespace Crails
{
  struct MimeLimits
  {
    std::size_t max_message_size = 64 * 1024 * 1024; // larger messages are not parsed at all (headers only)
    std::size_t max_part_size    = 32 * 1024 * 1024; // size of a part as received (before decoding)
    std::size_t max_header_size  = 64 * 1024;        // per part
    std::size_t max_depth        = 10;               // nesting of multipart containers
    std::size_t max_parts        = 512;              // in the whole message
  };

  struct MimePart
  {
    MimeHeaders headers;
    std::string content_type = "text/plain";  // lowercase "type/subtype"
    std::string charset;                      // lowercase, from Content-Type
    std::string disposition;                  // lowercase: "attachment", "inline" or ""
    std::string filename;                     // UTF-8 display name, never contains a path (see below)
    std::string content_id;                   // without angle brackets
    std::string body;                         // decoded; text/* parts are converted to UTF-8
    std::size_t encoded_size = 0;             // size as received
    bool        container = false;            // multipart: see `parts`, `body` is empty
    bool        oversized = false;            // too large: `body` was not kept
    bool        charset_unknown = false;      // text part in a charset that could not be converted
    std::vector<MimePart> parts;

    bool is_text() const { return content_type.compare(0, 5, "text/") == 0; }
    /// An explicit attachment, or any part that carries a filename.
    bool is_attachment() const { return disposition == "attachment" || !filename.empty(); }
  };

  /// What a mailbox usually wants from a message
  struct MimeContent
  {
    std::string text;                           // text/plain bodies, joined, with "\n" line breaks
    std::vector<const MimePart*> attachments;   // including inline images
    bool html_only = false;                     // there was an HTML body, but no text one: it is NOT exposed
  };

  struct MimeMessage
  {
    MimePart root;
    std::vector<std::string> problems;  // diagnostics (truncated, too deep, too many parts...)
    bool too_large = false;             // only the headers were parsed

    std::string subject() const { return root.headers.get_decoded("subject"); }
    std::string message_id() const;
    std::vector<std::string> in_reply_to() const;
    std::vector<std::string> references() const;
    std::vector<MailAddress> addresses(std::string_view header_name) const; // all the fields with that name

    /**
     * Extracts the text and the attachments.
     * multipart/alternative: only the plain text alternative is kept, HTML is never exposed
     * (the files found next to it, such as pasted images, are still reported as attachments).
     * Parts having a filename or an attachment disposition, and non-text parts, are attachments.
     */
    MimeContent content() const;
  };

  /**
   * Parses a whole message (headers and body) with the MultipartScanner.
   * Tolerant, and never throws on malformed input: problems are reported in `problems`.
   *
   * Filenames are display names only: directory components and control characters are
   * stripped, but they must still never be used as-is to build a path.
   * message/rfc822 parts are kept as opaque attachments.
   */
  MimeMessage parse_mime_message(std::string_view raw, const MimeLimits& = MimeLimits());
}

#endif
