#ifndef  CRAILS_MIME_BASE64_HPP
# define CRAILS_MIME_BASE64_HPP

# include <string>
# include <string_view>

namespace Crails
{
  // Like Crails::base64_decode but skips whitespace and line breaks
  std::string base64_decode_lenient(std::string_view str_to_decode);

  // Base64 encoding wrapped in lines of line_length characters (76 for MIME)
  std::string base64_encode_lines(std::string_view data, std::size_t line_length = 76, std::string_view eol = "\r\n");
}

#endif
