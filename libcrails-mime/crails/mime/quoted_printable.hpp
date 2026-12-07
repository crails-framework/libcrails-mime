#ifndef  CRAILS_QUOTED_PRINTABLE_HPP
# define CRAILS_QUOTED_PRINTABLE_HPP

# include <string>
# include <string_view>

namespace Crails
{
  // RFC 2045 Quoted Printable support
  std::string quoted_printable_decode(std::string_view input, bool header_mode = false);
  std::string quoted_printable_encode(std::string_view input, std::size_t max_line_length = 76);
}

#endif
