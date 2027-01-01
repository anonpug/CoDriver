// SPDX-License-Identifier: MPL-2.0
/* The page in the NBT Manager phone app: the last drive, and what he said.
 * Read only. The background service writes it. */
#ifndef CREW_APP_PHONE_HPP
#define CREW_APP_PHONE_HPP

#include "core/journal.hpp"
#include "core/link.hpp"
#include "core/memory.hpp"
#include "nbt/app/companion.hpp"

namespace crew {

class Phone {
 public:
  Phone() : due_(true), tried_at_(0), ahead_(kOwnClock) {}
  /* False when NBT Manager gives no page. */
  bool start() { return page_.init(); }
  /* Something on it has changed. */
  void renew() { due_ = true; }
  /* Writes the page when it is due; one that failed again after five seconds.
   * `ahead`: the car's clock, see read_journal(). */
  void update(const Memory& memory, const Link& link, const char* state, long long ahead, uint64_t now);
  /* The page as the program ends, whenever it was last written. */
  void last(const Memory& memory, const Link& link, const char* state) {
    due_ = true;
    tried_at_ = 0;
    update(memory, link, state, ahead_, 0);
  }

 private:
  void last_drive(const Memory& memory);
  void said(const Link& link);
  nbt::app::Companion page_;
  Journal journal_;
  bool due_;
  uint64_t tried_at_;
  long long ahead_;
};

}  // namespace crew

#endif
