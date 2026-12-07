#ifndef  CRAILS_MULTIPART_SCANNER_HPP
# define CRAILS_MULTIPART_SCANNER_HPP

# include "headers.hpp"
# include <optional>
# include <string>
# include <string_view>

namespace Crails
{
  class MultipartHandler
  {
  public:
    virtual ~MultipartHandler() = default;
    virtual void part_begin(MimeHeaders&&) = 0;
    /// The view is only valid during the call. A part's data may be delivered in any number of calls.
    virtual void part_data(std::string_view) = 0;
    virtual void part_end() = 0;
  };

  struct MultipartLimits
  {
    std::size_t max_header_size = 64 * 1024; // per part
    std::size_t max_parts       = 1024;
  };

  /**
   * Incremental scanner for multipart bodies (RFC 2046, also used by multipart/form-data, RFC 7578).
   * It does no I/O and has no HTTP or email knowledge: feed it the body chunk by chunk, however
   * the chunks were cut, and it reports the parts to a MultipartHandler.
   *
   * - delimiters are only recognized at the start of a line, and only when followed by
   *   optional whitespace and a line break, or by "--": "--boundaryX" is data when the boundary is "boundary"
   * - CRLF and bare LF are both accepted. The line break preceding a delimiter belongs to the delimiter
   * - the preamble and the epilogue are discarded
   * - a delimiter split between two chunks is never reported as part data
   *
   * Memory use does not depend on the size of the body: only headers (bounded by the limits)
   * and a few bytes that might be the beginning of a delimiter are ever kept.
   */
  class MultipartScanner
  {
  public:
    enum class Status { More, Finished, Failed };
    enum class Error  { None, HeadersTooLarge, TooManyParts, Truncated };

    /// Throws std::invalid_argument if the boundary is empty or contains a line break.
    MultipartScanner(std::string_view boundary, MultipartHandler&, MultipartLimits = {});

    /**
     * Extracts the boundary from a Content-Type value ("multipart/form-data; boundary=xyz").
     * Returns nullopt unless it is a multipart type with a usable boundary.
     * Quoted boundaries and RFC 2231 notations are handled.
     */
    static std::optional<std::string> boundary_from_content_type(std::string_view content_type);

    Status feed(std::string_view chunk);

    /**
     * Signals the end of the body. When the closing delimiter was never seen, the open part
     * (if any) is ended with the data received so far, and Error::Truncated is reported:
     * lenient callers (email) may keep the parts, strict ones (uploads) should reject them.
     */
    Status finish();

    Status      status()     const { return status_; }
    Error       error()      const { return error_; }
    std::size_t part_count() const { return parts_; }

  private:
    enum class State { Preamble, Headers, Body, Done };

    bool run_once();
    bool scan_body();
    bool scan_headers();
    void release_safe(std::string_view, bool in_part);
    void emit(std::string_view, bool in_part);
    void fail(Error);
    std::string_view view() const { return std::string_view(buffer_).substr(start_); }

    MultipartHandler& handler_;
    MultipartLimits   limits_;
    std::string       delimiter_;
    std::string       buffer_;
    std::size_t       start_ = 0;
    std::size_t       header_scan_ = 0;
    std::size_t       parts_ = 0;
    State             state_ = State::Preamble;
    Status            status_ = Status::More;
    Error             error_ = Error::None;
  };
}

#endif
