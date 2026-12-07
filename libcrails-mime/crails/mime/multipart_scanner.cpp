#include "multipart_scanner.hpp"
#include "header_params.hpp"
#include <boost/algorithm/string/predicate.hpp>
#include <algorithm>
#include <locale>
#include <stdexcept>

using namespace std;

namespace Crails
{
  static const size_t max_transport_padding = 256;

  MultipartScanner::MultipartScanner(string_view boundary, MultipartHandler& handler, MultipartLimits limits)
    : handler_(handler), limits_(limits)
  {
    if (boundary.empty() || boundary.find_first_of("\r\n") != string_view::npos)
      throw invalid_argument("MultipartScanner: invalid boundary");
    delimiter_ = "\n--" + string(boundary);
    // A virtual line break lets the first delimiter be found when the body starts with it
    buffer_ = "\n";
  }

  optional<string> MultipartScanner::boundary_from_content_type(string_view content_type)
  {
    HeaderValue header = parse_header_value(content_type);

    if (!boost::algorithm::istarts_with(header.value, "multipart/", locale::classic()))
      return nullopt;
    const string* boundary = header.param("boundary");
    if (!boundary || boundary->empty() || boundary->size() > 200 ||
        boundary->find_first_of(string("\r\n\0", 3)) != string::npos)
      return nullopt;
    return *boundary;
  }

  void MultipartScanner::fail(Error error)
  {
    status_ = Status::Failed;
    error_  = error;
    state_  = State::Done;
  }

  void MultipartScanner::emit(string_view data, bool in_part)
  {
    if (in_part && !data.empty())
      handler_.part_data(data);
  }

  MultipartScanner::Status MultipartScanner::feed(string_view chunk)
  {
    if (status_ != Status::More)
      return status_;
    buffer_.append(chunk);
    while (status_ == Status::More && run_once());
    buffer_.erase(0, min(start_, buffer_.size()));
    start_ = 0;
    return status_;
  }

  bool MultipartScanner::run_once()
  {
    switch (state_)
    {
    case State::Preamble:
    case State::Body:
      return scan_body();
    case State::Headers:
      return scan_headers();
    case State::Done:
      break ;
    }
    return false;
  }

  // Sends the data that cannot be the beginning of a delimiter, keeps the rest.
  void MultipartScanner::release_safe(string_view v, bool in_part)
  {
    size_t keep = 0;

    for (size_t n = min(v.size(), delimiter_.size() - 1) ; n > 0 ; --n)
    {
      if (v.compare(v.size() - n, n, delimiter_, 0, n) == 0)
      {
        keep = n;
        break ;
      }
    }
    if (keep == 0)
    {
      if (!v.empty() && v.back() == '\r')
        keep = 1;
    }
    else if (v.size() > keep && v[v.size() - keep - 1] == '\r')
      ++keep;
    emit(v.substr(0, v.size() - keep), in_part);
    start_ += v.size() - keep;
  }

  bool MultipartScanner::scan_body()
  {
    const bool in_part = state_ == State::Body;

    for (;;)
    {
      string_view v = view();
      size_t pos = v.find(delimiter_);

      if (pos == string_view::npos)
      {
        release_safe(v, in_part);
        return false;
      }
      // The line break before the delimiter is part of the delimiter, not of the data
      size_t data_end = (pos > 0 && v[pos - 1] == '\r') ? pos - 1 : pos;
      emit(v.substr(0, data_end), in_part);
      start_ += data_end;
      v = view();
      pos -= data_end; // 0, or 1 when the line break was CRLF

      size_t after = pos + delimiter_.size();
      if (v.size() < after + 2)
        return false; // cannot tell yet whether this is a delimiter
      if (v[after] == '-' && v[after + 1] == '-')
      {
        if (in_part)
          handler_.part_end();
        buffer_.clear();
        start_ = 0;
        state_ = State::Done;
        status_ = Status::Finished;
        return false;
      }
      size_t j = after;
      while (j < v.size() && (v[j] == ' ' || v[j] == '\t') && j - after <= max_transport_padding)
        ++j;
      if (j >= v.size())
        return false;
      bool is_delimiter = false;
      if (v[j] == '\r')
      {
        if (j + 1 >= v.size())
          return false;
        if (v[j + 1] == '\n')
        {
          ++j;
          is_delimiter = true;
        }
      }
      else if (v[j] == '\n')
        is_delimiter = true;

      if (!is_delimiter) // "--boundaryX": plain data, resume the search after its line break
      {
        emit(v.substr(0, pos + 1), in_part);
        start_ += pos + 1;
        continue ;
      }
      if (in_part)
        handler_.part_end();
      start_ += j + 1;
      header_scan_ = 0;
      state_ = State::Headers;
      if (++parts_ > limits_.max_parts)
        fail(Error::TooManyParts);
      return true;
    }
  }

  bool MultipartScanner::scan_headers()
  {
    string_view v = view();
    size_t i = header_scan_;

    for (;;)
    {
      size_t nl = v.find('\n', i);

      if (nl == string_view::npos)
        break ;
      if (nl == i || (nl == i + 1 && v[i] == '\r')) // blank line: end of the headers
      {
        if (i > limits_.max_header_size)
        {
          fail(Error::HeadersTooLarge);
          return false;
        }
        MimeHeaders headers = parse_mime_headers(v.substr(0, i));
        start_ += nl + 1;
        state_ = State::Body;
        handler_.part_begin(std::move(headers));
        return true;
      }
      i = nl + 1;
    }
    header_scan_ = i;
    if (v.size() > limits_.max_header_size)
      fail(Error::HeadersTooLarge);
    return false;
  }

  MultipartScanner::Status MultipartScanner::finish()
  {
    if (status_ != Status::More)
      return status_;
    if (state_ == State::Body)
    {
      string_view v = view();
      size_t pos = v.find(delimiter_);

      if (pos != string_view::npos) // an incomplete delimiter line: drop it
        emit(v.substr(0, (pos > 0 && v[pos - 1] == '\r') ? pos - 1 : pos), true);
      else
        release_safe(v, true);
      handler_.part_end();
    }
    buffer_.clear();
    start_ = 0;
    fail(Error::Truncated);
    return status_;
  }
}
