// SPDX-License-Identifier: MPL-2.0
/* The screen and the background service are two processes that share the
 * application's data folder. Small files join them, each written by one of the
 * two only, and only when something happens (the folder is on the head unit's
 * flash):
 *   request         the screen's last wish: "<id> <when> <Wish>"
 *   answer          the service's reply: "<id> <when it started> <1: quiet>"
 *   words           the line the service says: "<since when> <cue> <line>",
 *                   or "0 0 0" when it is done
 *   words-screen    the same of the screen
 *   drives          the numbers of the last drives (Memory), of the service
 *   turns           the last line said of each cue, of the service
 *   journal         what the service saw and said, a line each:
 *                   "<seconds since 1970> <text>"
 *   journal-screen  the same of the screen
 * Times but the journals' are CLOCK_MONOTONIC ms, the same in both. */
#ifndef CREW_CORE_LINK_HPP
#define CREW_CORE_LINK_HPP

#include <stddef.h>
#include <stdint.h>

#include "core/memory.hpp"

namespace crew {

struct Pair {
  uint64_t id, value;
  unsigned extra;
};
enum Wish { kWishAnswer, kWishTalk, kWishQuiet, kWishNoQuiet };  // kWishTalk: at `value`

class Link {
 public:
  static const size_t kJournalMax = 32 * 1024;
  Link() : journal_("journal") { dir_[0] = 0; }
  /* `screen`: this is the screen's process, not the service. */
  bool open(const char* data_dir, bool screen);
  bool put(const char* name, const Pair& pair) const;
  bool get(const char* name, Pair* pair) const;
  bool put_turns(const size_t* turns, size_t count) const;
  /* False, and all 0, without a file for as many. */
  bool get_turns(size_t* turns, size_t count) const;
  bool put_memory(const Memory& memory) const;
  bool get_memory(Memory* memory) const;
  /* After get_memory() failed: renames a file that is there to drives.unread,
   * so that the next drive does not write over it. True when it did. */
  bool set_aside_drives() const;
  /* Adds a line to this process's journal; a full one keeps its newer half. */
  void note(const char* text) const;
  /* The last lines of both journals, by time, NUL terminated; their length. */
  size_t tail(char* out, size_t size) const;

 private:
  bool halve(const char* journal) const;
  bool write_whole(const char* name, const char* text, size_t size) const;
  size_t tail_of(const char* name, char* out, size_t size) const;
  bool path(const char* name, char* out, size_t size) const;
  const char* journal_;
  char dir_[384];
};

}  // namespace crew

#endif
