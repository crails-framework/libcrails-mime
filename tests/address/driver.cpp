#include <crails/mime/address.hpp>
#include <cassert>
#include <iostream>

using namespace std;
using namespace Crails;
using V = vector<MailAddress>;

int main()
{
  assert(parse_address_list("a@b.c") == (V{{"", "a@b.c"}}));
  assert(parse_address_list("  <a@b.c>  ") == (V{{"", "a@b.c"}}));
  assert(parse_address_list("John Doe <john@example.com>") == (V{{"John Doe", "john@example.com"}}));
  assert(parse_address_list("\"Doe, John\" <john@example.com>, jane@example.com") ==
         (V{{"Doe, John", "john@example.com"}, {"", "jane@example.com"}}));
  assert(parse_address_list("\"Quote \\\"inside\\\"\" <q@example.com>") == (V{{"Quote \"inside\"", "q@example.com"}}));
  assert(parse_address_list("=?UTF-8?B?w4lsw6h2ZQ==?= <e@example.com>") == (V{{"Élève", "e@example.com"}}));
  assert(parse_address_list("=?iso-8859-1?Q?Fran=E7ois?= Dupont <f@example.com>") == (V{{"François Dupont", "f@example.com"}}));
  assert(parse_address_list("john@example.com (John Doe)") == (V{{"John Doe", "john@example.com"}}));
  assert(parse_address_list("john@example.com (John (JD) Doe)") == (V{{"John (JD) Doe", "john@example.com"}}));
  assert(parse_address_list("john@example.com <john@example.com>") == (V{{"john@example.com", "john@example.com"}}));
  // The reply-to token addresses used by the mailbox
  assert(parse_address_list("Support <thread+42.AbC-_9@reply.example.com>") == (V{{"Support", "thread+42.AbC-_9@reply.example.com"}}));
  // Groups
  assert(parse_address_list("undisclosed-recipients:;").empty());
  assert(parse_address_list("Team: a@x.org, B <b@x.org>; c@x.org") == (V{{"", "a@x.org"}, {"B", "b@x.org"}, {"", "c@x.org"}}));
  // Obsolete route
  assert(parse_address_list("<@relay.example,@other.example:user@example.com>") == (V{{"", "user@example.com"}}));
  // Multiple lines folded
  assert(parse_address_list("a@x.org,\r\n b@x.org,\r\n\t C <c@x.org>").size() == 3);
  // Junk is dropped, never thrown on
  assert(parse_address_list("").empty());
  assert(parse_address_list("not an address").empty());
  assert(parse_address_list("<>").empty());
  assert(parse_address_list("@nolocal.org, nodomain@").empty());
  assert(parse_address_list("Name <a@b.c") == (V{{"Name", "a@b.c"}}));          // missing '>' tolerated
  assert(parse_address_list("a@b.c <broken").empty());                           // the angle part wins, and is invalid
  assert(parse_address_list("\"unterminated <a@b.c>").empty());                  // swallowed by the open quote
  assert(parse_address_list("a@b.c, \"x\" <>") == (V{{"", "a@b.c"}}));
  assert(parse_address_list("a b@c.d").empty());   // whitespace in an address
  // header values never contain line breaks (they are unfolded), but if one did, "Bcc:" reads as a group name
  assert(parse_address_list("x@y.z\r\nBcc: injected@evil.org") == (V{{"", "injected@evil.org"}}));

  // Message ids
  using I = vector<string>;
  assert(parse_message_ids("<a@b>") == (I{"a@b"}));
  assert(parse_message_ids("  <a@b> \r\n <c.d@e> <f@g>") == (I{"a@b", "c.d@e", "f@g"}));
  assert(parse_message_ids("<a@b (comment)> <x y@z>") == (I{"a@b(comment)", "xy@z"}));
  assert(parse_message_ids("bare@id other@id") == (I{"bare@id", "other@id"}));
  assert(parse_message_ids("").empty());
  assert(parse_message_ids("<unterminated@id").empty());
  assert(parse_message_ids("<>").empty());
  cout << "ok" << endl;
  return 0;
}
