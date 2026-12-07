#!/usr/bin/env python3
"""One-shot patcher for IDN H9 and MUT H18, plus analysis dumps.

Every edit is anchor based and must match exactly once. Nothing aborts the
run: each edit records OK / FAIL / MISS into docs/analysis/h-batch/report.txt
so the result is readable from the repository afterwards even when an anchor
has drifted.

The dump section writes the files that are too large to read through the
GitHub contents API into <=9000 character parts under docs/analysis/h-batch/,
so the next pass can work from the real bytes instead of a reconstruction.
"""

import os

report = []


def read(path):
    with open(path, "r", encoding="utf-8") as handle:
        return handle.read()


def write(path, text):
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)


def edit(path, old, new, label):
    try:
        text = read(path)
    except OSError as exc:
        report.append("MISS %s :: %s :: %s" % (label, path, exc))
        return
    hits = text.count(old)
    if hits != 1:
        report.append("FAIL %s :: %s :: matches=%d" % (label, path, hits))
        return
    write(path, text.replace(old, new, 1))
    report.append("OK   %s :: %s" % (label, path))


def insert_before(path, anchor, block, label):
    try:
        text = read(path)
    except OSError as exc:
        report.append("MISS %s :: %s :: %s" % (label, path, exc))
        return
    hits = text.count(anchor)
    if hits != 1:
        report.append("FAIL %s :: %s :: anchor matches=%d" % (label, path, hits))
        return
    write(path, text.replace(anchor, block + anchor, 1))
    report.append("OK   %s :: %s" % (label, path))


# ---------------------------------------------------------------------------
# IDN H9: base64url_decode accepts a malleable tail
# ---------------------------------------------------------------------------
WORKER = "server/identity/include/poko/identity/worker_auth.hpp"

edit(
    WORKER,
    "  return true; // leftover bits < 8 are the canonical unpadded tail",
    "  // IDN H9: a lone trailing character (length % 4 == 1) carries six\n"
    "  // leftover bits, too few for a byte, and is not valid base64url.\n"
    "  if (bits >= 6) return false;\n"
    "  // Canonical unpadded base64url leaves the unused low bits zero.\n"
    "  // Accepting nonzero ones lets two different strings decode to the same\n"
    "  // bytes, so a signed token can be altered and still verify.\n"
    "  if ((acc & ((1u << bits) - 1)) != 0) return false;\n"
    "  return true;",
    "H9 canonical tail",
)

insert_before(
    "server/identity/tests/unit/worker_auth_test.cpp",
    "  if (errors)",
    "  // IDN H9: canonical unpadded base64url only. A nonzero tail or a lone\n"
    "  // trailing character must be refused, so a token cannot be altered and\n"
    "  // still decode to the bytes the signature covers.\n"
    "  {\n"
    "    std::vector<std::uint8_t> h9;\n"
    "    check(base64url_decode(\"QQ\", h9) && h9.size() == 1 && h9[0] == 0x41,\n"
    "          \"canonical two-character tail decodes\");\n"
    "    check(!base64url_decode(\"QR\", h9), \"nonzero trailing bits refused\");\n"
    "    check(!base64url_decode(\"QQQQQ\", h9), \"length % 4 == 1 refused\");\n"
    "  }\n\n",
    "H9 test",
)

# ---------------------------------------------------------------------------
# MUT H18: a frame sampled before a map edit indexes the wrong action
# ---------------------------------------------------------------------------
ACTION_HPP = "mute/include/poko/mute/action_map.hpp"
ACTION_CPP = "mute/src/input/action_map.cpp"

edit(
    ACTION_HPP,
    "  [[nodiscard]] std::span<const ActionDef> actions() const noexcept { return actions_; }",
    "  [[nodiscard]] std::span<const ActionDef> actions() const noexcept { return actions_; }\n\n"
    "  // MUT H18: bumped by every structural or binding change. A frame or\n"
    "  // sampler holding an older revision is indexing an action list that has\n"
    "  // since shifted, so it retires itself instead of reading the wrong\n"
    "  // action or running off the end of a shortened list.\n"
    "  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }",
    "H18 revision accessor",
)

edit(
    ACTION_HPP,
    "  [[nodiscard]] std::size_t find(std::string_view name) const noexcept;\n\n"
    "  std::vector<ActionDef> actions_;\n};",
    "  [[nodiscard]] std::size_t find(std::string_view name) const noexcept;\n\n"
    "  std::vector<ActionDef> actions_;\n"
    "  std::uint32_t revision_{0};\n};",
    "H18 map revision member",
)

edit(
    ACTION_HPP,
    "  friend class ActionSampler;\n"
    "  const ActionMap* map_{nullptr};\n"
    "  std::vector<ActionSample> samples_;\n};",
    "  friend class ActionSampler;\n"
    "  const ActionMap* map_{nullptr};\n"
    "  std::vector<ActionSample> samples_;\n"
    "  std::uint32_t revision_{0};\n};",
    "H18 frame revision member",
)

edit(
    ACTION_HPP,
    "  const ActionMap& map_;\n"
    "  std::vector<std::uint8_t> previous_;\n};",
    "  const ActionMap& map_;\n"
    "  std::vector<std::uint8_t> previous_;\n"
    "  std::uint32_t revision_{0};\n};",
    "H18 sampler revision member",
)

# Bump the revision in every ActionMap mutator. Rather than matching six
# separate bodies, operate on the slice of the file between define_action and
# encode: every top-level `return ActionError::ok;` in that slice belongs to a
# mutating ActionMap member. Free functions such as validate_binding sit above
# define_action, and decode sits below encode, so neither is touched.
try:
    cpp = read(ACTION_CPP)
    start = cpp.find("ActionMap::define_action")
    end = cpp.find("ActionMap::encode")
    if start < 0 or end < 0 or end <= start:
        report.append(
            "FAIL H18 revision bumps :: %s :: define_action=%d encode=%d"
            % (ACTION_CPP, start, end)
        )
    else:
        head, body, tail = cpp[:start], cpp[start:end], cpp[end:]
        needle = "\n  return ActionError::ok;"
        count = body.count(needle)
        if count == 0:
            report.append("FAIL H18 revision bumps :: %s :: no returns found" % ACTION_CPP)
        else:
            body = body.replace(needle, "\n  ++revision_;\n  return ActionError::ok;")
            write(ACTION_CPP, head + body + tail)
            report.append(
                "OK   H18 revision bumps :: %s :: %d mutators" % (ACTION_CPP, count)
            )
except OSError as exc:
    report.append("MISS H18 revision bumps :: %s :: %s" % (ACTION_CPP, exc))

edit(
    ACTION_CPP,
    "const ActionSample* ActionFrame::find(std::string_view name) const noexcept {\n"
    "  if (map_ == nullptr) return nullptr;\n"
    "  for (std::size_t i = 0; i < samples_.size(); ++i)\n"
    "    if (map_->actions()[i].name == name) return &samples_[i];",
    "const ActionSample* ActionFrame::find(std::string_view name) const noexcept {\n"
    "  // MUT H18: samples_ is indexed by position in the map this frame was\n"
    "  // sampled from. If that map has been edited since, those positions name\n"
    "  // different actions, and samples_ can be longer than actions_, which\n"
    "  // reads past the end of the span. A stale frame reports nothing.\n"
    "  if (map_ == nullptr || map_->revision() != revision_) return nullptr;\n"
    "  const auto defs = map_->actions();\n"
    "  if (defs.size() != samples_.size()) return nullptr;\n"
    "  for (std::size_t i = 0; i < samples_.size(); ++i)\n"
    "    if (defs[i].name == name) return &samples_[i];",
    "H18 frame find guard",
)

edit(
    ACTION_CPP,
    "  if (map_ == nullptr) return 0;",
    "  if (map_ == nullptr || map_->revision() != revision_) return 0;\n"
    "  const auto defs = map_->actions();\n"
    "  if (defs.size() != samples_.size()) return 0;",
    "H18 hash guard",
)

edit(
    ACTION_CPP,
    "    const auto& action = map_->actions()[i];",
    "    const auto& action = defs[i];",
    "H18 hash uses defs",
)

edit(
    ACTION_CPP,
    "  const auto count = map_.action_count();\n"
    "  if (previous_.size() != count) previous_.assign(count, 0);",
    "  const auto count = map_.action_count();\n"
    "  // MUT H18: removing one action and defining another keeps the count\n"
    "  // while shifting every index after the removal, so a size check alone\n"
    "  // would compare this tick's held bit against a different action's\n"
    "  // previous bit and fabricate pressed/released edges.\n"
    "  if (previous_.size() != count || revision_ != map_.revision()) {\n"
    "    previous_.assign(count, 0);\n"
    "    revision_ = map_.revision();\n"
    "  }",
    "H18 sampler reset",
)

edit(
    ACTION_CPP,
    "  ActionFrame frame;\n  frame.map_ = &map_;",
    "  ActionFrame frame;\n  frame.map_ = &map_;\n  frame.revision_ = revision_;",
    "H18 frame stamp",
)

# ---------------------------------------------------------------------------
# Dumps: files too large to read through the contents API, split into parts.
# ---------------------------------------------------------------------------
OUT = "docs/analysis/h-batch"
os.makedirs(OUT, exist_ok=True)

DUMP = [
    (ACTION_CPP, "action_map_cpp"),
    ("mute/tests/unit/action_map_test.cpp", "action_map_test_cpp"),
    (WORKER, "worker_auth_hpp"),
    ("mute/src/net/frame.hpp", "frame_hpp"),
    ("engine/net/include/poko/net/frame.hpp", "net_frame_hpp"),
]

for path, stem in DUMP:
    try:
        text = read(path)
    except OSError as exc:
        report.append("DUMP MISS %s :: %s" % (path, exc))
        continue
    chunk = 9000
    parts = [text[i:i + chunk] for i in range(0, len(text), chunk)] or [""]
    for index, part in enumerate(parts, start=1):
        write(os.path.join(OUT, "%s.part%d.txt" % (stem, index)), part)
    report.append("DUMP OK   %s :: %d bytes :: %d parts" % (path, len(text), len(parts)))

write(os.path.join(OUT, "report.txt"), "\n".join(report) + "\n")
print("\n".join(report))
