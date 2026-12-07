#ifndef  CRAILS_RFC2047_HPP
# define CRAILS_RFC2047_HPP

# include <string>
# include <string_view>

namespace Crails
{
  std::string rfc2047_decode(std::string_view header_value);
  std::string rfc2047_encode(std::string_view utf8, std::string_view separator = "\r\n ");
}

#endif
