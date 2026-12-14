#include "poko/studio/project_publisher.hpp"

#include "poko/client/control/http_control_client.hpp"
#include "poko/foundation/json.hpp"
#include "poko/net/frame.hpp"

#include <string>

namespace poko::studio {
namespace {

std::string to_hex(const std::vector<std::uint8_t>& bytes) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(bytes.size() * 2);
  for (std::uint8_t b : bytes) {
    out.push_back(kHex[(b >> 4) & 0xF]);
    out.push_back(kHex[b & 0xF]);
  }
  return out;
}

std::string json_escape(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (char c : s) {
    if (c == '"' || c == '\\') out.push_back('\\');
    out.push_back(c);
  }
  return out;
}

}  // namespace

StudioBundle ProjectPublisher::build_bundle(const SceneEditor& scene,
                                            const UiMakerSession& ui,
                                            std::uint64_t pkb_seed) {
  StudioBundle out;
  const ExportResult exp = scene.export_scene(pkb_seed);
  if (exp.error) {
    out.error = exp.error.detail;
    return out;
  }
  if (!ui.has_document()) {
    out.error = "UIMaker has no compiled PKUI document";
    return out;
  }

  out.pkx_bytes = exp.pkx_bytes;
  out.pkb_schema_text = exp.pkb_schema_text;
  const auto ui_span = ui.pkui_bytes();
  out.pkui_bytes.assign(ui_span.begin(), ui_span.end());

  // Hash combined pkx + pkui payload as the deterministic bundle CID.
  std::vector<std::uint8_t> combined = out.pkx_bytes;
  combined.insert(combined.end(), out.pkui_bytes.begin(), out.pkui_bytes.end());
  out.pkx_cid = to_hex(poko::net::Sha256::digest(combined.data(), combined.size()));
  out.pkb_hash = to_hex(poko::net::Sha256::digest(
      reinterpret_cast<const std::uint8_t*>(out.pkb_schema_text.data()),
      out.pkb_schema_text.size()));
  out.ok = true;
  return out;
}

PublishReceipt ProjectPublisher::publish_to_control_plane(
    std::string_view control_host,
    std::uint16_t control_port,
    std::string_view game_id,
    std::string_view developer_id,
    std::string_view word,
    const StudioBundle& bundle) {
  PublishReceipt out;
  if (!bundle.ok || bundle.pkx_cid.size() != 64) {
    out.error = bundle.error.empty() ? "invalid bundle" : bundle.error;
    return out;
  }

  poko::client::control::HttpControlClient client(std::string(control_host), control_port);

  // 1. Upload .pkx + PKUI payload to R2 chunk store.
  std::string payload(reinterpret_cast<const char*>(bundle.pkx_bytes.data()),
                      bundle.pkx_bytes.size());
  payload.append(reinterpret_cast<const char*>(bundle.pkui_bytes.data()),
                 bundle.pkui_bytes.size());
  const auto put_res =
      client.request("PUT", std::string("/v1/chunks/") + bundle.pkx_cid, payload);
  if (!put_res.ok()) {
    out.error = put_res.error.empty() ? put_res.body : put_res.error;
    return out;
  }

  // 2. Publish word-versioned release to D1 registry.
  const std::string pub_body =
      std::string("{\"game_id\":\"") + json_escape(game_id) +
      "\",\"developer_id\":\"" + json_escape(developer_id) +
      "\",\"word\":\"" + json_escape(word) +
      "\",\"manifest_cid\":\"" + bundle.pkx_cid +
      "\",\"pkb_hash\":\"" + bundle.pkb_hash + "\"}";
  const auto pub_res = client.request("POST", "/v1/publish", pub_body);
  if (!pub_res.ok()) {
    out.error = pub_res.error.empty() ? pub_res.body : pub_res.error;
    return out;
  }

  poko::json::Value root;
  std::string parse_err;
  poko::json::Parser parser(pub_res.body.data(), pub_res.body.size());
  if (!parser.parse(&root, &parse_err) || !root.is(poko::json::Value::Type::Object)) {
    out.error = parse_err.empty() ? "invalid publish response JSON" : parse_err;
    return out;
  }

  if (const auto* w = root.get("word"); w && w->is(poko::json::Value::Type::String)) {
    out.word = w->text;
  }
  if (const auto* wk = root.get("word_key"); wk && wk->is(poko::json::Value::Type::String)) {
    out.word_key = wk->text;
  }
  if (const auto* pos = root.get("position"); pos && pos->is(poko::json::Value::Type::Number)) {
    out.position = static_cast<std::uint64_t>(pos->number);
  }
  out.ok = !out.word_key.empty();
  return out;
}

}  // namespace poko::studio
