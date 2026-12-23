// SPDX-License-Identifier: MPL-2.0
/* The screen and the background service are two processes that share the
 * application's data folder. Three small files join them, written only when
 * something happens (the folder is on the head unit's flash):
 *   request  the screen's last wish: "<id> <when>", when 0: only answer
 *   answer   the service's reply: "<id> <when the service started>"
 *   journal  what happened, a line each: "<seconds since 1970> <text>"
 * Times but the journal's are CLOCK_MONOTONIC ms, the same in both. */
#ifndef CREW_CORE_LINK_HPP
#define CREW_CORE_LINK_HPP

#include <stddef.h>
#include <stdint.h>

namespace crew {

struct Pair {
  uint64_t id, value;
};

class Link {
 public:
  static const size_t kJournalMax = 32 * 1024;
  Link() { dir_[0] = 0; }
  bool open(const char* data_dir);
  bool put(const char* name, const Pair& pair) const;
  bool get(const char* name, Pair* pair) const;
  /* Adds a line; a full journal keeps its newer half. */
  void note(const char* text) const;
  /* The journal's last bytes, whole lines, NUL terminated; its length. */
  size_t tail(char* out, size_t size) const;

 private:
  void halve(const char* journal) const;
  bool path(const char* name, char* out, size_t size) const;
  char dir_[384];
};

}  // namespace crew

#endif
