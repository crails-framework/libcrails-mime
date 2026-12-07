#ifndef  CRAILS_MIME_ADDRESS_HPP
# define CRAILS_MIME_ADDRESS_HPP

# include <string>
# include <string_view>
# include <vector>

namespace Crails
{
  struct MailAddress
  {
    std::string name;    // display name, UTF-8, may be empty
    std::string address; // local@domain
    bool operator==(const MailAddress& other) const { return name == other.name && address == other.address; }
  };

  /**
   * Parses the value of an address header (From, To, Cc, Reply-To...).
   * Understands `Name <a@b>`, `"Quoted, Name" <a@b>`, bare `a@b`, `a@b (comment name)`,
   * RFC 2047 encoded display names and groups (`undisclosed-recipients:;`, `list: a@b, c@d;`).
   * Anything that does not look like local@domain is dropped. Never throws.
   */
  std::vector<MailAddress> parse_address_list(std::string_view header_value);

  /**
   * Extracts the message identifiers of Message-ID, In-Reply-To and References headers.
   * The returned ids have no angle brackets. Bare ids (without brackets) are accepted.
   */
  std::vector<std::string> parse_message_ids(std::string_view header_value);
}

#endif
