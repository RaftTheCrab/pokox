// P2: connection-string parsing. Pure tests, no server involved.
#include "poko/identity/pg_connection.hpp"

#include <iostream>
#include <stdexcept>

using poko::identity::parse_pg_connection_string;

int main() {
  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };
  auto throws = [&](const char* text, const char* what) {
    bool threw = false;
    try { (void)parse_pg_connection_string(text); } catch (const std::invalid_argument&) { threw = true; }
    check(threw, what);
  };

  // URI form, defaults.
  const auto uri = parse_pg_connection_string("postgresql://abby:s3cret@db.example.com:5433/pokox");
  check(uri.host == "db.example.com", "uri host");
  check(uri.port == 5433, "uri port");
  check(uri.user == "abby", "uri user");
  check(uri.password == "s3cret", "uri password");
  check(uri.database == "pokox", "uri database");
  check(uri.sslmode == "require", "uri sslmode default is require");

  // Short scheme, defaults, no userinfo, percent-decoding.
  const auto bare = parse_pg_connection_string("postgres://host/db");
  check(bare.port == 5432, "default port");
  check(bare.user.empty() && bare.password.empty(), "no userinfo");
  check(bare.database == "db", "bare database");
  const auto enc = parse_pg_connection_string("postgres://u%40x:p%3Aw@h.example/db%201");
  check(enc.user == "u@x", "percent-decoded user");
  check(enc.password == "p:w", "percent-decoded password with colon");
  check(enc.database == "db 1", "percent-decoded database");

  // Keyword form, quoted value with escapes.
  const auto kv = parse_pg_connection_string(
      "host=h.example port=5434 user=abby password='a\\'b c' dbname=pokox sslmode=disable");
  check(kv.host == "h.example", "kv host");
  check(kv.port == 5434, "kv port");
  check(kv.user == "abby", "kv user");
  check(kv.password == "a'b c", "kv quoted password escape");
  check(kv.database == "pokox", "kv dbname");
  check(kv.sslmode == "disable", "kv sslmode");

  // OD-7 P2: the libpq `options` parameter passes through in both forms —
  // the host's search_path pin rides on it. Percent-decoding applies.
  const auto opt = parse_pg_connection_string(
      "postgres://u:p@h.example/db?sslmode=require&options=-c%20search_path%3Dportal");
  check(opt.options == "-c search_path=portal", "uri options percent-decoded");
  check(opt.sslmode == "require", "uri options keeps sslmode");
  const auto optkv = parse_pg_connection_string(
      "host=h.example user=u password=p dbname=db options='-c search_path=portal'");
  check(optkv.options == "-c search_path=portal", "kv options quoted value");
  check(parse_pg_connection_string("postgres://h/db").options.empty(),
        "options empty by default");

  // Rejections.
  throws("", "empty string rejected");
  throws("mysql://x/y", "foreign scheme rejected");
  throws("postgres:///db", "missing host rejected");
  throws("postgres://h:notaport/db", "non-numeric port rejected");
  throws("postgres://h:70000/db", "out-of-range port rejected");
  throws("postgres://h/db?connect_timeout=5", "unknown query parameter rejected");
  throws("host=h secret=s", "unknown keyword rejected");
  throws("host=h sslmode=nope", "unknown sslmode rejected");

  if (errors) { std::cerr << errors << " failure(s)\n"; return 1; }
  std::cout << "identity pg_connection tests passed\n";
  return 0;
}
