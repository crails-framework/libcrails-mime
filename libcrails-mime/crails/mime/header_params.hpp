#ifndef  CRAILS_HEADER_PARAMS_HPP
# define CRAILS_HEADER_PARAMS_HPP

# include <string>
# include <string_view>
# include <map>

namespace Crails
{
  struct HeaderValue
  {
    std::string value;
    std::map<std::string, std::string> params;

    const std::string* param(const std::string& name) const
    {
      auto it = params.find(name);
      return it == params.end() ? nullptr : &it->second;
    }
  };

  HeaderValue parse_header_value(std::string_view header_value);
  std::string encode_header_param(std::string_view name, std::string_view value);

  /**
   * Makes a filename received from the outside fit for display and storage as metadata:
   * directory components (either separator, as some browsers send full Windows paths) and control
   * characters are removed, it is cut to 255 bytes and made valid UTF-8. "." and ".." become "".
   * This does NOT make it safe to build a path from: never use it as one.
   */
  std::string sanitize_filename(std::string filename);
}

#endif
