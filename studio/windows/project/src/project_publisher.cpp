#include "poko/studio/project_publisher.hpp"

#include "ed25519_verify.h"
#include "poko/client/control/http_control_client.hpp"
#include "poko/foundation/json.hpp"
#include "poko/net/frame.hpp"
#include "poko_release_anchor.h"

#include <array>
#include <algorithm>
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

namespace {

std::vector<std::uint8_t> from_hex(std::string_view hex) {
  std::vector<std::uint8_t> out;
  out.reserve(hex.size() / 2);
  auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
    const int hi = nibble(hex[i]);
    const int lo = nibble(hex[i + 1]);
    if (hi < 0 || lo < 0) return {};
    out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
  }
  return out;
}

std::string hmac_hex(const std::string& key, const std::vector<std::uint8_t>& data) {
  const auto mac = poko::net::hmac_sha256(
      std::vector<std::uint8_t>(key.begin(), key.end()), data.data(), data.size());
  return to_hex(mac);
}

}  // namespace

PublishReceipt ProjectPublisher::publish_bundle(
    std::string_view control_host,
    std::uint16_t control_port,
    std::string_view game_id,
    std::string_view developer_id,
    std::string_view word,
    const StudioBundle& bundle,
    const PublishOptions& options) {
  PublishReceipt out;
  if (!bundle.ok || bundle.pkx_cid.size() != 64) {
    out.error = bundle.error.empty() ? "invalid bundle" : bundle.error;
    return out;
  }
  if (options.ticket_secret.empty()) {
    out.error = "missing operator ticket secret (publish is operator-token only)";
    return out;
  }

  poko::client::control::HttpControlClient client(std::string(control_host), control_port);
  // Same derivation as the control plane's deriveServiceToken — the operator
  // config carries the shared secret, never a flag default.
  const std::string service_token =
      hmac_hex(options.ticket_secret,
               {'p','o','k','o','x','-','c','o','n','t','r','o','l','-','p','l','a','n','e',' ','v','1'});
  const std::vector<std::pair<std::string, std::string>> auth = {
      {"x-pokox-service-token", service_token}};

  // 1. Upload each mesh asset's PMES bytes, building the asset manifest as
  // the CIDs come back hash-verified.
  std::string manifest_json;
  for (const PublishAsset& asset : options.assets) {
    const auto cid = to_hex(poko::net::Sha256::digest(asset.pmes_bytes.data(), asset.pmes_bytes.size()));
    const auto put_res = client.request(
        "PUT", std::string("/v1/chunks/") + cid,
        std::string(reinterpret_cast<const char*>(asset.pmes_bytes.data()), asset.pmes_bytes.size()),
        /*timeout_ms=*/10000, auth);
    if (!put_res.ok()) {
      out.error = put_res.error.empty() ? put_res.body : put_res.error;
      return out;
    }
    if (!manifest_json.empty()) manifest_json += ",";
    manifest_json += "\"" + json_escape(asset.key) + "\":\"" + cid + "\"";
  }

  // 2. Upload the scene bytes as their own chunk — manifest_cid names the
  // raw `.pkx`, so the served asset_url is exactly the document the client
  // parses. The PKUI ships beside it as its own content-addressed chunk.
  const std::string bundle_cid =
      to_hex(poko::net::Sha256::digest(bundle.pkx_bytes.data(), bundle.pkx_bytes.size()));
  const auto put_res = client.request(
      "PUT", std::string("/v1/chunks/") + bundle_cid,
      std::string(reinterpret_cast<const char*>(bundle.pkx_bytes.data()), bundle.pkx_bytes.size()),
      /*timeout_ms=*/10000, auth);
  if (!put_res.ok()) {
    out.error = put_res.error.empty() ? put_res.body : put_res.error;
    return out;
  }
  if (!bundle.pkui_bytes.empty()) {
    const std::string ui_cid =
        to_hex(poko::net::Sha256::digest(bundle.pkui_bytes.data(), bundle.pkui_bytes.size()));
    const auto ui_put = client.request(
        "PUT", std::string("/v1/chunks/") + ui_cid,
        std::string(reinterpret_cast<const char*>(bundle.pkui_bytes.data()), bundle.pkui_bytes.size()),
        /*timeout_ms=*/10000, auth);
    if (!ui_put.ok()) {
      out.error = ui_put.error.empty() ? ui_put.body : ui_put.error;
      return out;
    }
  }

  // 3. Publish the word-versioned release with its asset manifest.
  std::string pub_body =
      std::string("{\"game_id\":\"") + json_escape(game_id) +
      "\",\"developer_id\":\"" + json_escape(developer_id) +
      "\",\"word\":\"" + json_escape(word) +
      "\",\"manifest_cid\":\"" + bundle_cid +
      "\",\"pkb_hash\":\"" + bundle.pkb_hash + "\"";
  if (!options.assets.empty()) {
    pub_body += ",\"asset_manifest\":{" + manifest_json + "}";
  }
  pub_body += "}";
  const auto pub_res = client.request("POST", "/v1/publish", pub_body,
                                      /*timeout_ms=*/10000, auth);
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
  const auto* w = root.get("word");
  const auto* wk = root.get("word_key");
  const auto* sig = root.get("developer_sig");
  if (!wk || !wk->is(poko::json::Value::Type::String) ||
      !sig || !sig->is(poko::json::Value::Type::String)) {
    out.error = "publish receipt is missing the release record fields";
    return out;
  }

  // 4. Verify the receipt's release-record signature over
  // word_key + manifest_cid — derived exactly as the server's
  // releaseSigningKey — before trusting the receipt.
  const std::vector<std::uint8_t> word_key = from_hex(wk->text);
  std::vector<std::uint8_t> signed_text = word_key;
  const std::string domain = "man:";
  signed_text.insert(signed_text.end(), domain.begin(), domain.end());
  signed_text.insert(signed_text.end(), bundle_cid.begin(), bundle_cid.end());
  const std::string release_key = hmac_hex(options.ticket_secret,
      {'p','o','k','o','x','-','r','e','l','e','a','s','e','-','r','e','c','o','r','d',' ','v','1'});
  const auto expected = poko::net::hmac_sha256(
      std::vector<std::uint8_t>(release_key.begin(), release_key.end()),
      signed_text.data(), signed_text.size());
  const auto presented = from_hex(sig->text);
  if (presented.size() != expected.size() ||
      !poko::net::constant_time_equal(presented.data(), expected.data(), expected.size())) {
    out.error = "release record signature failed verification";
    return out;
  }

  if (w && w->is(poko::json::Value::Type::String)) out.word = w->text;
  out.word_key = wk->text;
  if (const auto* pos = root.get("position"); pos && pos->is(poko::json::Value::Type::Number)) {
    out.position = static_cast<std::uint64_t>(pos->number);
  }
  out.ok = !out.word_key.empty();
  return out;
}

}  // namespace poko::studio
