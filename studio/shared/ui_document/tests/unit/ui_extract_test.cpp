// LOC-02: extraction from markup and Mute. Asserts that only a whole-value key
// is extracted, that Mute literals report their path and character-based line
// and column while comments, escapes and interpolation are handled, that
// malformed and unterminated input reports the right error code without losing
// later keys, and that unique and missing keys are sorted and deduplicated.

#include "poko/studio/ui_extract.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);     \
      ++failures;                                                      \
    }                                                                  \
  } while (false)

using poko::studio::CompileResult;
using poko::studio::ExtractResult;
using poko::studio::Node;
using poko::studio::NodeType;
using poko::studio::StringCatalog;
using poko::studio::compile_catalog;
using poko::studio::extract_document_keys;
using poko::studio::extract_mute_keys;
using poko::studio::missing_keys;
using poko::studio::unique_keys;

[[nodiscard]] Node make_node(const char* id, NodeType type) {
  Node node;
  node.id = id;
  node.type = type;
  return node;
}

void test_document_hits() {
  Node root = make_node("root", NodeType::Panel);
  Node title = make_node("title", NodeType::Label);
  title.text = "@menu.title";
  Node score = make_node("score", NodeType::Label);
  score.bind = "@hud.score";
  Node hint = make_node("hint", NodeType::Label);
  hint.visible = "@flags.hint";
  Node plain = make_node("plain", NodeType::Label);
  plain.text = "Plain text";
  root.children = {title, score, hint, plain};

  const ExtractResult result = extract_document_keys(root);
  CHECK(result.ok());
  CHECK(result.errors.empty());
  CHECK(result.hits.size() == 3);
  if (result.hits.size() != 3) return;

  CHECK(result.hits[0].key == "menu.title");
  CHECK(result.hits[0].node_id == "title");
  CHECK(result.hits[0].path.empty());
  CHECK(result.hits[0].line == 0);
  CHECK(result.hits[0].column == 0);

  CHECK(result.hits[1].key == "hud.score");
  CHECK(result.hits[1].node_id == "score");

  CHECK(result.hits[2].key == "flags.hint");
  CHECK(result.hits[2].node_id == "hint");
}

void test_mute_hits() {
  const std::string source =
      "// @commented.ignored\n"
      "fn show() {\n"
      "  tr(\"@menu.play\")\n"
      "  label = \"@hud.score\"  // trailing\n"
      "  /* \"@blocked.ignored\" */\n"
      "  note = \"escaped \\\" quote and \\\\ slash\"\n"
      "}\n";

  const ExtractResult result = extract_mute_keys(source, "menu.mute");
  CHECK(result.ok());
  CHECK(result.hits.size() == 2);
  if (result.hits.size() != 2) return;

  CHECK(result.hits[0].key == "menu.play");
  CHECK(result.hits[0].node_id.empty());
  CHECK(result.hits[0].path == "menu.mute");
  CHECK(result.hits[0].line == 3);
  CHECK(result.hits[0].column == 7);

  CHECK(result.hits[1].key == "hud.score");
  CHECK(result.hits[1].path == "menu.mute");
  CHECK(result.hits[1].line == 4);
  CHECK(result.hits[1].column == 12);
}

void test_malformed_mute_keys() {
  const std::string source =
      "tr(\"@menu.\")\n"
      "tr(\"@menu..play\")\n"
      "tr(\"@\")\n"
      "tr(\"@menu.play\")\n";

  const ExtractResult result = extract_mute_keys(source, "bad.mute");
  CHECK(!result.ok());
  CHECK(result.errors.size() == 3);
  if (result.errors.size() == 3) {
    CHECK(result.errors[0].code == "invalid_key");
    CHECK(result.errors[0].line == 1);
    CHECK(result.errors[1].code == "invalid_key");
    CHECK(result.errors[1].line == 2);
    CHECK(result.errors[2].code == "invalid_key");
    CHECK(result.errors[2].line == 3);
  }

  CHECK(result.hits.size() == 1);
  if (result.hits.size() == 1) {
    CHECK(result.hits[0].key == "menu.play");
    CHECK(result.hits[0].line == 4);
    CHECK(result.hits[0].column == 5);
  }
}

void test_bare_and_empty_segment_details() {
  const std::string source =
      "tr(\"@\")\n"
      "tr(\"@.\")\n";

  const ExtractResult result = extract_mute_keys(source, "details.mute");
  CHECK(!result.ok());
  CHECK(result.errors.size() == 2);
  if (result.errors.size() == 2) {
    CHECK(result.errors[0].code == "invalid_key");
    CHECK(result.errors[0].detail == "bare '@' is not a key");
    CHECK(result.errors[1].code == "invalid_key");
    CHECK(result.errors[1].detail == "key has an empty segment");
  }
  CHECK(result.hits.empty());
}

void test_malformed_document_keys() {
  Node root = make_node("root", NodeType::Panel);
  Node bad = make_node("bad", NodeType::Label);
  bad.text = "@menu..title";
  Node good = make_node("good", NodeType::Label);
  good.text = "@menu.play";
  root.children = {bad, good};

  const ExtractResult result = extract_document_keys(root);
  CHECK(!result.ok());
  CHECK(result.hits.size() == 1);
  if (result.hits.size() == 1) {
    CHECK(result.hits[0].key == "menu.play");
    CHECK(result.hits[0].node_id == "good");
  }
  CHECK(result.errors.size() == 1);
  if (result.errors.size() == 1) {
    CHECK(result.errors[0].code == "invalid_key");
    CHECK(result.errors[0].line == 0);
  }
}

void test_trailing_junk_is_not_a_key() {
  Node root = make_node("root", NodeType::Panel);
  Node bang = make_node("bang", NodeType::Label);
  bang.text = "@menu.play!";
  Node state = make_node("state", NodeType::Label);
  state.bind = "@state var score";
  Node spaced = make_node("spaced", NodeType::Label);
  spaced.text = "@menu.title ";
  root.children = {bang, state, spaced};

  const ExtractResult document = extract_document_keys(root);
  CHECK(document.ok());
  CHECK(document.hits.empty());
  CHECK(document.errors.empty());

  const std::string source =
      "tr(\"@menu.play extra\")\n"
      "label = \"prefix @hud.score\"\n"
      "tr(\"@menu.play!\")\n";
  const ExtractResult mute = extract_mute_keys(source, "junk.mute");
  CHECK(mute.ok());
  CHECK(mute.hits.empty());
  CHECK(mute.errors.empty());
}

void test_escape_and_multiline_comment_recovery() {
  const std::string source =
      "/* first line\n"
      "   second line\n"
      "   third line */\n"
      "note = \"escaped \\\" quote and \\\\ slash\"\n"
      "tr(\"@after.escape\")\n";

  const ExtractResult result = extract_mute_keys(source, "recover.mute");
  CHECK(result.ok());
  CHECK(result.hits.size() == 1);
  if (result.hits.size() == 1) {
    CHECK(result.hits[0].key == "after.escape");
    CHECK(result.hits[0].line == 5);
    CHECK(result.hits[0].column == 5);
  }
}

void test_crlf_line_numbers() {
  const std::string source =
      "// first\r\n"
      "// second\r\n"
      "tr(\"@crlf.key\")\r\n";

  const ExtractResult result = extract_mute_keys(source, "crlf.mute");
  CHECK(result.ok());
  CHECK(result.hits.size() == 1);
  if (result.hits.size() == 1) {
    CHECK(result.hits[0].key == "crlf.key");
    CHECK(result.hits[0].line == 3);
    CHECK(result.hits[0].column == 5);
  }
}

void test_utf8_columns() {
  const std::string source = "/* \xE6\x97\xA5\xE6\x9C\xAC */ tr(\"@utf8.key\")\n";

  const ExtractResult result = extract_mute_keys(source, "utf8.mute");
  CHECK(result.ok());
  CHECK(result.hits.size() == 1);
  if (result.hits.size() == 1) {
    CHECK(result.hits[0].key == "utf8.key");
    CHECK(result.hits[0].line == 1);
    CHECK(result.hits[0].column == 14);
  }
}

void test_interpolation_keys() {
  const std::string source =
      "tr(\"total: {fmt(\"@hud.total\")}\")\n"
      "tr(\"@after.interp\")\n";

  const ExtractResult result = extract_mute_keys(source, "interp.mute");
  CHECK(result.ok());
  CHECK(result.errors.empty());
  CHECK(result.hits.size() == 2);
  if (result.hits.size() != 2) return;

  CHECK(result.hits[0].key == "hud.total");
  CHECK(result.hits[0].line == 1);
  CHECK(result.hits[0].column == 18);

  CHECK(result.hits[1].key == "after.interp");
  CHECK(result.hits[1].line == 2);
  CHECK(result.hits[1].column == 5);
}

void test_unterminated_string() {
  const std::string source =
      "tr(\"@menu.play)\n"
      "tr(\"@still.found\")\n";

  const ExtractResult result = extract_mute_keys(source, "unterminated.mute");
  CHECK(!result.ok());
  CHECK(result.errors.size() == 1);
  if (result.errors.size() == 1) {
    CHECK(result.errors[0].code == "unterminated_string");
    CHECK(result.errors[0].line == 1);
  }
  CHECK(result.hits.size() == 1);
  if (result.hits.size() == 1) {
    CHECK(result.hits[0].key == "still.found");
    CHECK(result.hits[0].line == 2);
    CHECK(result.hits[0].column == 5);
  }
}

void test_unterminated_comment() {
  const std::string source =
      "/* open\n"
      "tr(\"@inside.comment\")\n";

  const ExtractResult result = extract_mute_keys(source, "comment.mute");
  CHECK(!result.ok());
  CHECK(result.errors.size() == 1);
  if (result.errors.size() == 1) {
    CHECK(result.errors[0].code == "unterminated_comment");
    CHECK(result.errors[0].line == 1);
  }
  CHECK(result.hits.empty());
}

void test_bare_key_at_end_of_buffer() {
  const std::string source = "tr(\"@\")";

  const ExtractResult result = extract_mute_keys(source, "eof.mute");
  CHECK(!result.ok());
  CHECK(result.errors.size() == 1);
  if (result.errors.size() == 1) {
    CHECK(result.errors[0].code == "invalid_key");
    CHECK(result.errors[0].detail == "bare '@' is not a key");
    CHECK(result.errors[0].line == 1);
  }
  CHECK(result.hits.empty());
}

void test_unique_keys() {
  Node root = make_node("root", NodeType::Panel);
  Node zeta = make_node("zeta", NodeType::Label);
  zeta.text = "@zeta.key";
  Node alpha = make_node("alpha", NodeType::Label);
  alpha.text = "@alpha.key";
  Node zeta_again = make_node("zeta_again", NodeType::Label);
  zeta_again.text = "@zeta.key";
  root.children = {zeta, alpha, zeta_again};

  const ExtractResult result = extract_document_keys(root);
  CHECK(result.hits.size() == 3);

  const std::vector<std::string> keys = unique_keys(result);
  CHECK(keys.size() == 2);
  if (keys.size() == 2) {
    CHECK(keys[0] == "alpha.key");
    CHECK(keys[1] == "zeta.key");
  }
}

void test_missing_keys() {
  const CompileResult compiled = compile_catalog("menu.play = Play\nhud.score = Score\n", "en");
  CHECK(compiled.ok());
  if (!compiled.catalog.has_value()) return;
  const StringCatalog& catalog = *compiled.catalog;

  Node root = make_node("root", NodeType::Panel);
  Node play = make_node("play", NodeType::Label);
  play.text = "@menu.play";
  Node score = make_node("score", NodeType::Label);
  score.text = "@hud.score";
  Node zzz = make_node("zzz", NodeType::Label);
  zzz.text = "@zzz.missing";
  Node aaa = make_node("aaa", NodeType::Label);
  aaa.text = "@aaa.missing";
  root.children = {play, score, zzz, aaa};

  const ExtractResult result = extract_document_keys(root);
  CHECK(result.ok());

  const std::vector<std::string> missing = missing_keys(result, catalog);
  CHECK(missing.size() == 2);
  if (missing.size() == 2) {
    CHECK(missing[0] == "aaa.missing");
    CHECK(missing[1] == "zzz.missing");
  }
}

}  // namespace

void test_quoted_key_inside_comment_is_ignored() {
  const std::string source =
      "// tr(\"@fake.line\")\n"
      "/* tr(\"@fake.block\") */\n"
      "tr(\"@real.key\")\n";
  const ExtractResult result = extract_mute_keys(source, "quoted.mute");
  CHECK(result.errors.empty());
  CHECK(result.hits.size() == 1);
  if (result.hits.size() == 1) {
    CHECK(result.hits[0].key == "real.key");
    CHECK(result.hits[0].line == 3);
    CHECK(result.hits[0].column == 5);
  }
}

int main() {
  test_document_hits();
  test_mute_hits();
  test_malformed_mute_keys();
  test_bare_and_empty_segment_details();
  test_malformed_document_keys();
  test_trailing_junk_is_not_a_key();
  test_escape_and_multiline_comment_recovery();
  test_crlf_line_numbers();
  test_utf8_columns();
  test_interpolation_keys();
  test_unterminated_string();
  test_unterminated_comment();
  test_bare_key_at_end_of_buffer();
  test_unique_keys();
  test_missing_keys();
  test_quoted_key_inside_comment_is_ignored();

  if (failures != 0) {
    std::fprintf(stderr, "ui_extract_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_extract_test: all checks passed\n");
  return 0;
}
