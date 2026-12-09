// OPS-05: news/blog publishing (plan 02, "ADD news/blog"). Posts move through
// draft -> scheduled -> published -> withdrawn. Every edit is a revision; a
// publication snapshots the current revision so later edits cannot rewrite
// what readers saw. Withdrawn posts stay addressable for audit.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::ops {

inline constexpr std::size_t kNewsTitleMax = 120;
inline constexpr std::size_t kNewsSummaryMax = 280;
inline constexpr std::size_t kNewsBodyMax = 100'000;

enum class PostKind : std::uint8_t { news, blog };
enum class PostState : std::uint8_t { draft, scheduled, published, withdrawn };

[[nodiscard]] inline std::string_view name(PostKind kind) {
  return kind == PostKind::news ? "news" : "blog";
}
[[nodiscard]] inline std::string_view name(PostState state) {
  switch (state) {
    case PostState::draft: return "draft";
    case PostState::scheduled: return "scheduled";
    case PostState::published: return "published";
    case PostState::withdrawn: return "withdrawn";
  }
  return "unknown";
}

struct PostRevision {
  std::uint32_t number = 0;
  std::string title;
  std::string summary;
  std::string body;
  std::string author;
  std::uint64_t edited_at = 0;
};

struct Post {
  std::string slug;
  PostKind kind = PostKind::news;
  PostState state = PostState::draft;
  std::vector<PostRevision> revisions;
  std::optional<std::uint64_t> scheduled_at;
  std::optional<std::uint64_t> published_at;
  std::optional<std::uint32_t> published_revision;
  std::optional<std::uint64_t> withdrawn_at;

  [[nodiscard]] const PostRevision& current() const { return revisions.back(); }

  [[nodiscard]] const PostRevision* public_revision() const {
    if (!published_revision) return nullptr;
    for (const PostRevision& revision : revisions) {
      if (revision.number == *published_revision) return &revision;
    }
    return nullptr;
  }
};

enum class NewsError : std::uint8_t {
  none,
  invalid_slug,
  empty_title,
  title_too_long,
  summary_too_long,
  empty_body,
  body_too_long,
  empty_author,
  duplicate_slug,
  unknown_post,
  wrong_state,
  schedule_not_future,
  too_early,
};

[[nodiscard]] inline std::string_view name(NewsError error) {
  switch (error) {
    case NewsError::none: return "none";
    case NewsError::invalid_slug: return "invalid_slug";
    case NewsError::empty_title: return "empty_title";
    case NewsError::title_too_long: return "title_too_long";
    case NewsError::summary_too_long: return "summary_too_long";
    case NewsError::empty_body: return "empty_body";
    case NewsError::body_too_long: return "body_too_long";
    case NewsError::empty_author: return "empty_author";
    case NewsError::duplicate_slug: return "duplicate_slug";
    case NewsError::unknown_post: return "unknown_post";
    case NewsError::wrong_state: return "wrong_state";
    case NewsError::schedule_not_future: return "schedule_not_future";
    case NewsError::too_early: return "too_early";
  }
  return "unknown";
}

[[nodiscard]] inline bool valid_news_slug(std::string_view slug) {
  if (slug.empty() || slug.size() > 80 || slug.front() == '-' || slug.back() == '-') {
    return false;
  }
  bool previous_dash = false;
  for (char ch : slug) {
    const bool alnum = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9');
    if (!alnum && ch != '-') return false;
    if (ch == '-' && previous_dash) return false;
    previous_dash = ch == '-';
  }
  return true;
}

[[nodiscard]] inline NewsError validate_revision(const PostRevision& revision) {
  if (revision.title.empty()) return NewsError::empty_title;
  if (revision.title.size() > kNewsTitleMax) return NewsError::title_too_long;
  if (revision.summary.size() > kNewsSummaryMax) return NewsError::summary_too_long;
  if (revision.body.empty()) return NewsError::empty_body;
  if (revision.body.size() > kNewsBodyMax) return NewsError::body_too_long;
  if (revision.author.empty()) return NewsError::empty_author;
  return NewsError::none;
}

class NewsBook {
 public:
  NewsError create(std::string_view slug, PostKind kind, PostRevision revision) {
    if (!valid_news_slug(slug)) return NewsError::invalid_slug;
    const NewsError valid = validate_revision(revision);
    if (valid != NewsError::none) return valid;
    if (posts_.count(std::string(slug)) != 0) return NewsError::duplicate_slug;
    revision.number = 1;
    Post post;
    post.slug.assign(slug);
    post.kind = kind;
    post.revisions.push_back(std::move(revision));
    posts_.emplace(post.slug, std::move(post));
    return NewsError::none;
  }

  // Draft and scheduled posts may be edited. Published text is immutable:
  // edit first requires a new post/slug, rather than rewriting a public URL.
  NewsError edit(std::string_view slug, PostRevision revision) {
    Post* post = find_mut(slug);
    if (post == nullptr) return NewsError::unknown_post;
    if (post->state != PostState::draft && post->state != PostState::scheduled) {
      return NewsError::wrong_state;
    }
    const NewsError valid = validate_revision(revision);
    if (valid != NewsError::none) return valid;
    revision.number = post->revisions.back().number + 1;
    post->revisions.push_back(std::move(revision));
    return NewsError::none;
  }

  NewsError schedule(std::string_view slug, std::uint64_t publish_at,
                     std::uint64_t now) {
    Post* post = find_mut(slug);
    if (post == nullptr) return NewsError::unknown_post;
    if (post->state != PostState::draft && post->state != PostState::scheduled) {
      return NewsError::wrong_state;
    }
    if (publish_at <= now) return NewsError::schedule_not_future;
    post->state = PostState::scheduled;
    post->scheduled_at = publish_at;
    return NewsError::none;
  }

  // A draft can publish now; a scheduled post only at/after its scheduled time.
  NewsError publish(std::string_view slug, std::uint64_t now) {
    Post* post = find_mut(slug);
    if (post == nullptr) return NewsError::unknown_post;
    if (post->state == PostState::scheduled &&
        post->scheduled_at && now < *post->scheduled_at) {
      return NewsError::too_early;
    }
    if (post->state != PostState::draft && post->state != PostState::scheduled) {
      return NewsError::wrong_state;
    }
    post->state = PostState::published;
    post->published_at = now;
    post->published_revision = post->current().number;
    return NewsError::none;
  }

  NewsError withdraw(std::string_view slug, std::uint64_t now) {
    Post* post = find_mut(slug);
    if (post == nullptr) return NewsError::unknown_post;
    if (post->state != PostState::published) return NewsError::wrong_state;
    post->state = PostState::withdrawn;
    post->withdrawn_at = now;
    return NewsError::none;
  }

  // Publishes every due scheduled post. Slug order makes the result stable.
  [[nodiscard]] std::vector<std::string> tick(std::uint64_t now) {
    std::vector<std::string> published;
    for (auto& entry : posts_) {
      Post& post = entry.second;
      if (post.state != PostState::scheduled || !post.scheduled_at ||
          now < *post.scheduled_at) {
        continue;
      }
      (void)publish(post.slug, now);
      published.push_back(post.slug);
    }
    return published;
  }

  [[nodiscard]] const Post* find(std::string_view slug) const {
    const auto it = posts_.find(std::string(slug));
    return it == posts_.end() ? nullptr : &it->second;
  }

  // Published posts only, newest first. Withdrawn posts are addressable through
  // find() for audit but absent from the live feed.
  [[nodiscard]] std::vector<std::string> live_feed(
      std::optional<PostKind> kind = std::nullopt) const {
    std::vector<const Post*> live;
    for (const auto& entry : posts_) {
      const Post& post = entry.second;
      if (post.state == PostState::published && (!kind || post.kind == *kind)) {
        live.push_back(&post);
      }
    }
    std::stable_sort(live.begin(), live.end(), [](const Post* a, const Post* b) {
      if (a->published_at != b->published_at) return a->published_at > b->published_at;
      return a->slug < b->slug;
    });
    std::vector<std::string> slugs;
    slugs.reserve(live.size());
    for (const Post* post : live) slugs.push_back(post->slug);
    return slugs;
  }

  [[nodiscard]] std::size_t size() const { return posts_.size(); }

 private:
  Post* find_mut(std::string_view slug) {
    const auto it = posts_.find(std::string(slug));
    return it == posts_.end() ? nullptr : &it->second;
  }

  std::map<std::string, Post> posts_;
};

}  // namespace poko::ops
