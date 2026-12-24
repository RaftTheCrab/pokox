#include "poko/ops/news.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "OPS-05 failed: " << message << '\n';
    std::exit(1);
  }
}

poko::ops::PostRevision rev(std::string title, std::uint64_t at = 1) {
  poko::ops::PostRevision r;
  r.title = std::move(title);
  r.summary = "Short summary";
  r.body = "Body in plain text.";
  r.author = "ops";
  r.edited_at = at;
  return r;
}
}  // namespace

int main() {
  using namespace poko::ops;
  NewsBook book;

  check(valid_news_slug("season-1-results"), "valid slug refused");
  for (std::string_view bad : {"", "-bad", "bad-", "Bad", "two--dash", "has space"}) {
    check(!valid_news_slug(bad), "invalid slug accepted");
  }
  check(book.create("Bad", PostKind::news, rev("Title")) == NewsError::invalid_slug,
        "invalid slug stored");

  auto bad = rev("");
  check(book.create("empty-title", PostKind::news, bad) == NewsError::empty_title,
        "empty title accepted");
  bad = rev(std::string(kNewsTitleMax + 1, 't'));
  check(book.create("long-title", PostKind::news, bad) == NewsError::title_too_long,
        "long title accepted");
  bad = rev("Title"); bad.summary.assign(kNewsSummaryMax + 1, 's');
  check(book.create("long-summary", PostKind::news, bad) == NewsError::summary_too_long,
        "long summary accepted");
  bad = rev("Title"); bad.body.clear();
  check(book.create("empty-body", PostKind::news, bad) == NewsError::empty_body,
        "empty body accepted");
  bad = rev("Title"); bad.author.clear();
  check(book.create("empty-author", PostKind::news, bad) == NewsError::empty_author,
        "empty author accepted");
  check(book.size() == 0, "a refused post was stored");

  check(book.create("launch", PostKind::news, rev("Launch", 10)) == NewsError::none,
        "draft refused");
  check(book.create("launch", PostKind::blog, rev("Copy")) == NewsError::duplicate_slug,
        "duplicate slug accepted");
  check(book.find("launch") && book.find("launch")->state == PostState::draft,
        "draft state wrong");
  check(book.find("launch")->current().number == 1, "first revision is not one");

  check(book.schedule("nothing", 200, 100) == NewsError::unknown_post,
        "unknown schedule accepted");
  check(book.schedule("launch", 100, 100) == NewsError::schedule_not_future,
        "non-future schedule accepted");
  check(book.schedule("launch", 200, 100) == NewsError::none, "future schedule refused");
  check(book.find("launch")->state == PostState::scheduled, "state is not scheduled");
  check(book.publish("launch", 199) == NewsError::too_early, "published early");

  check(book.edit("launch", rev("Launch updated", 150)) == NewsError::none,
        "scheduled edit refused");
  check(book.find("launch")->revisions.size() == 2 &&
            book.find("launch")->current().number == 2,
        "revision was not appended");
  check(book.tick(199).empty(), "tick published early");
  const auto due = book.tick(200);
  check(due.size() == 1 && due[0] == "launch", "due post not published");
  const Post* launch = book.find("launch");
  check(launch->state == PostState::published && launch->published_at == 200,
        "publication state/time wrong");
  check(launch->published_revision == 2u &&
            launch->public_revision() && launch->public_revision()->title == "Launch updated",
        "publication did not snapshot revision two");
  check(book.edit("launch", rev("Rewrite", 201)) == NewsError::wrong_state,
        "published post was rewritten");
  check(book.publish("launch", 201) == NewsError::wrong_state,
        "published post republished");

  check(book.create("devlog", PostKind::blog, rev("Dev log", 20)) == NewsError::none,
        "blog refused");
  check(book.publish("devlog", 210) == NewsError::none, "draft publish refused");
  check(book.create("patch", PostKind::news, rev("Patch", 30)) == NewsError::none,
        "second news refused");
  check(book.publish("patch", 210) == NewsError::none, "second news publish refused");

  const std::vector<std::string> feed = book.live_feed();
  check(feed.size() == 3 && feed[0] == "devlog" && feed[1] == "patch" && feed[2] == "launch",
        "feed is not newest-first with slug tie-break");
  const std::vector<std::string> news = book.live_feed(PostKind::news);
  check(news.size() == 2 && news[0] == "patch" && news[1] == "launch",
        "news filter wrong");
  const std::vector<std::string> blog = book.live_feed(PostKind::blog);
  check(blog.size() == 1 && blog[0] == "devlog", "blog filter wrong");

  check(book.withdraw("devlog", 220) == NewsError::none, "withdraw refused");
  check(book.find("devlog")->state == PostState::withdrawn &&
            book.find("devlog")->withdrawn_at == 220,
        "withdrawal not recorded");
  check(book.live_feed(PostKind::blog).empty(), "withdrawn post remains live");
  check(book.publish("devlog", 230) == NewsError::wrong_state,
        "withdrawn post republished");
  check(book.withdraw("devlog", 230) == NewsError::wrong_state,
        "withdrawn post withdrawn twice");
  check(book.find("devlog")->public_revision()->title == "Dev log",
        "withdrawal erased the public snapshot");

  check(name(PostKind::blog) == "blog" && name(PostState::withdrawn) == "withdrawn",
        "enum names wrong");
  check(name(NewsError::too_early) == "too_early", "error names wrong");

  std::cout << "OPS-05 news and blog publishing passed\n";
}
