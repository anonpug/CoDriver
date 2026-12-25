// SPDX-License-Identifier: MPL-2.0
#include "core/link.hpp"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace crew {

namespace {
bool write_all(int fd, const char* data, size_t size) {
  while (size) {
    const ssize_t n = ::write(fd, data, size);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    data += n;
    size -= static_cast<size_t>(n);
  }
  return true;
}

size_t read_some(int fd, char* out, size_t room) {
  size_t have = 0;
  while (have < room) {
    const ssize_t n = ::read(fd, out + have, room - have);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    have += static_cast<size_t>(n);
  }
  return have;
}
}  // namespace

bool Link::open(const char* data_dir, bool screen) {
  journal_ = screen ? "journal-screen" : "journal";
  dir_[0] = 0;
  if (!data_dir || data_dir[0] != '/' || strlen(data_dir) >= sizeof(dir_)) return false;
  memcpy(dir_, data_dir, strlen(data_dir) + 1);
  return true;
}

bool Link::path(const char* name, char* out, size_t size) const {
  const int n = snprintf(out, size, "%s/%s", dir_, name);
  return dir_[0] && n > 0 && static_cast<size_t>(n) < size;
}

/* All of it or, when anything fails, what was there before. */
bool Link::write_whole(const char* name, const char* text, size_t size) const {
  char to[448], from[448], temporary[32];
  snprintf(temporary, sizeof(temporary), "%s.next", name);
  if (!path(name, to, sizeof(to)) || !path(temporary, from, sizeof(from))) return false;
  const int fd = ::open(from, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return false;
  const bool ok = write_all(fd, text, size);
  if (!::close(fd) && ok && !rename(from, to)) return true;
  unlink(from);
  return false;
}

bool Link::put(const char* name, const Pair& pair) const {
  char text[80];
  const int n = snprintf(text, sizeof(text), "%llu %llu %u\n", static_cast<unsigned long long>(pair.id),
                         static_cast<unsigned long long>(pair.value), pair.extra);
  return write_whole(name, text, static_cast<size_t>(n));
}

bool Link::put_turns(const size_t* turns, size_t count) const {
  char text[1024];
  size_t used = static_cast<size_t>(snprintf(text, sizeof(text), "turns1 %u", static_cast<unsigned>(count)));
  for (size_t i = 0; i < count && used < sizeof(text); ++i)
    used += static_cast<size_t>(snprintf(text + used, sizeof(text) - used, " %u", static_cast<unsigned>(turns[i])));
  if (used < sizeof(text)) used += static_cast<size_t>(snprintf(text + used, sizeof(text) - used, " end\n"));
  return used < sizeof(text) && write_whole("turns", text, used);
}

bool Link::get_turns(size_t* turns, size_t count) const {
  for (size_t i = 0; i < count; ++i) turns[i] = 0;
  char p[448], text[1024];
  if (!path("turns", p, sizeof(p))) return false;
  const int fd = ::open(p, O_RDONLY);
  if (fd < 0) return false;
  text[read_some(fd, text, sizeof(text) - 1)] = 0;
  ::close(fd);
  unsigned had;
  int at = 0;
  if (sscanf(text, "turns1 %u%n", &had, &at) != 1 || had != count || !strstr(text, " end\n")) return false;
  char* next = text + at;
  for (size_t i = 0; i < count; ++i) turns[i] = strtoul(next, &next, 10) % 1000;
  return true;
}

bool Link::put_memory(const Memory& memory) const {
  char text[4096];
  const size_t n = write_memory(memory, text, sizeof(text));
  return n && write_whole("drives", text, n);
}

bool Link::get_memory(Memory* memory) const {
  char p[448], text[4096];
  if (!path("drives", p, sizeof(p))) return false;
  const int fd = ::open(p, O_RDONLY);
  if (fd < 0) return false;
  text[read_some(fd, text, sizeof(text) - 1)] = 0;
  ::close(fd);
  return read_memory(text, memory);
}

bool Link::set_aside_drives() const {
  char from[448], to[448];
  return path("drives", from, sizeof(from)) && path("drives.unread", to, sizeof(to)) && !rename(from, to);
}

bool Link::get(const char* name, Pair* pair) const {
  char p[448], text[80];
  if (!path(name, p, sizeof(p))) return false;
  const int fd = ::open(p, O_RDONLY);
  if (fd < 0) return false;
  const size_t n = read_some(fd, text, sizeof(text) - 1);
  ::close(fd);
  text[n] = 0;
  unsigned long long id, value;
  unsigned extra;
  if (sscanf(text, "%llu %llu %u", &id, &value, &extra) != 3) return false;
  pair->id = id;
  pair->value = value;
  pair->extra = extra;
  return true;
}

bool Link::halve(const char* journal) const {
  char text[kJournalMax / 2];
  return write_whole(journal, text, tail_of(journal, text, sizeof(text)));
}

void Link::note(const char* text) const {
  char p[448], line[256];
  if (!path(journal_, p, sizeof(p))) return;
  struct stat st;
  if (!stat(p, &st) && static_cast<size_t>(st.st_size) >= kJournalMax && !halve(journal_)) return;  // it must not grow
  const int fd = ::open(p, O_WRONLY | O_CREAT | O_APPEND, 0600);
  if (fd < 0) return;
  int n = snprintf(line, sizeof(line), "%lld %s\n", static_cast<long long>(time(NULL)), text);
  if (n >= static_cast<int>(sizeof(line))) {
    n = sizeof(line) - 1;
    line[n - 1] = '\n';
  }
  (void)write_all(fd, line, static_cast<size_t>(n));  // one write: lines do not mix
  ::close(fd);
}

size_t Link::tail_of(const char* name, char* out, size_t size) const {
  char p[448];
  out[0] = 0;
  if (!path(name, p, sizeof(p))) return 0;
  const int fd = ::open(p, O_RDONLY);
  if (fd < 0) return 0;
  struct stat st;
  const bool cut = !fstat(fd, &st) && static_cast<size_t>(st.st_size) > size - 1;
  if (cut) (void)lseek(fd, st.st_size - static_cast<off_t>(size - 1), SEEK_SET);
  size_t n = read_some(fd, out, size - 1);
  ::close(fd);
  out[n] = 0;
  if (cut) {  // from the first whole line
    const char* first = strchr(out, '\n');
    const size_t skip = first ? static_cast<size_t>(first + 1 - out) : n;
    memmove(out, out + skip, n - skip + 1);
    n -= skip;
  }
  return n;
}

size_t Link::tail(char* out, size_t size) const {
  char text[2][4096];
  const char* at[2] = {text[0], text[1]};
  const size_t room = size / 2 < sizeof(text[0]) ? size / 2 : sizeof(text[0]);
  (void)tail_of("journal", text[0], room);
  (void)tail_of("journal-screen", text[1], room);
  size_t n = 0;
  while (*at[0] || *at[1]) {  // each is in order: the earlier line first
    const int k = !*at[0] ? 1 : !*at[1] ? 0 : strtoll(at[1], NULL, 10) < strtoll(at[0], NULL, 10);
    const char* stop = strchr(at[k], '\n');
    const size_t length = stop ? static_cast<size_t>(stop + 1 - at[k]) : strlen(at[k]);
    memcpy(out + n, at[k], length);
    n += length;
    at[k] += length;
  }
  out[n] = 0;
  return n;
}

}  // namespace crew
