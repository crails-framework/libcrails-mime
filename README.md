# libcrails-mime

C++ library for the encodings used by emails and MIME messages. Provides the following features:

* quoted-printable encoding/decoding (RFC 2045)
* RFC 2047 encoded-words, for subjects and display names (`=?UTF-8?B?...?=`)
* RFC 2231 header parameters, for filenames and boundaries (`filename*0*=UTF-8''...`), through `parse_header_value`
* conversion of text from any charset to UTF-8, and UTF-8 validation
* base64 for MIME: tolerant decoding of line-wrapped data, and 76 columns encoding
* header blocks (`parse_mime_headers`) and address lists (`parse_address_list`, `parse_message_ids`)
* an incremental multipart scanner (`MultipartScanner`), shared by the email parser and by libcrails-multipart-parser
* a message parser (`parse_mime_message`) that builds the tree of parts of an email

All decoders are tolerant: malformed input is kept verbatim instead of raising errors, as real-world
emails are rarely perfect. Encoders refuse to produce anything that could inject a header (line breaks
are always encoded).

## Parsing messages

```c++
#include <crails/mime/message.hpp>

Crails::MimeMessage message = Crails::parse_mime_message(raw_email);
message.subject();                 // RFC 2047 decoded
message.message_id();
message.in_reply_to();             // vector of ids, without angle brackets
message.addresses("From");         // {name, address} pairs
Crails::MimeContent content = message.content();
content.text;                      // text/plain bodies, UTF-8, "\n" line breaks
content.attachments;               // parts with filename, content_type, content_id, body (decoded)
```

HTML is never exposed: in a `multipart/alternative`, only the plain text alternative is read (the files
next to it, such as images pasted by the sender, are still attachments), and `content.html_only` tells you
when there was nothing else than HTML. Parsing is bounded by `MimeLimits` (message and part sizes, nesting
depth, number of parts); oversized parts are reported (`oversized`, `encoded_size`) without being kept,
and what went wrong is listed in `message.problems`. Filenames are display names: never use them to build a path.

`MultipartScanner` is the part that does not know about emails: it reads any multipart body (RFC 2046,
multipart/form-data) chunk by chunk, however the chunks were cut, and reports the parts to a `MultipartHandler`.
It is what libcrails-multipart-parser uses to read HTTP uploads.

## Charsets

UTF-8, US-ASCII, ISO-8859-1, ISO-8859-15 and windows-1252 are handled without any dependency.
ISO-8859-1 is read as windows-1252, as web browsers do. Other charsets are reported as unknown by
`charset_to_utf8`, unless the library is configured with `config.libcrails_mime.with_iconv=true`, in
which case they are converted using iconv(3):

```
bpkg build config.libcrails_mime.with_iconv=true -- libcrails-mime
```

This adds a dependency on the `libiconv` package. On platforms where iconv is part of the C library
(glibc, musl, most BSDs), you can use the system one instead:

```
bpkg build config.libcrails_mime.with_iconv=true config.libcrails_mime.alt_build2_imports=true -- libcrails-mime '?sys:libiconv/*' '?sys:libboost-algorithm/*'
```

(on platforms where iconv lives in a separate library, such as macOS, also pass `config.cc.libs=-liconv`).

## Dependencies

* libcrails-semantics, for the base64 primitives
* libboost-algorithm
* libiconv, only when `config.libcrails_mime.with_iconv=true`

Boost.Algorithm is header-only. To use the one installed on your system instead of the build2 package:

```
bpkg build config.libcrails_mime.alt_build2_imports=true -- libcrails-mime '?sys:libboost-algorithm/*'
```
