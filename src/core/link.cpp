// SPDX-License-Identifier: MPL-2.0
#include "core/link.hpp"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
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

bool Link::open(const char* data_dir) {
  dir_[0] = 0;
  if (!data_dir || data_dir[0] != '/' || strlen(data_dir) >= sizeof(dir_)) return false;
  memcpy(dir_, data_dir, strlen(data_dir) + 1);
  return true;
}

bool Link::path(const char* name, char* out, size_t size) const {
  const int n = snprintf(out, size, "%s/%s", dir_, name);
  return dir_[0] && n > 0 && static_cast<size_t>(n) < size;
}

bool Link::put(const char* name, const Pair& pair) const {
  char to[448], from[448], text[64];
  char temporary[32];
  snprintf(temporary, sizeof(temporary), "%s.next", name);
  if (!path(name, to, sizeof(to)) || !path(temporary, from, sizeof(from))) return false;
  const int n = snprintf(text, sizeof(text), "%llu %llu\n", static_cast<unsigned long long>(pair.id),
                         static_cast<unsigned long long>(pair.value));
  const int fd = ::open(from, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return false;
  const bool ok = write_all(fd, text, static_cast<size_t>(n));
  return !::close(fd) && ok && !rename(from, to);
}

bool Link::get(const char* name, Pair* pair) const {
  char p[448], text[64];
  if (!path(name, p, sizeof(p))) return false;
  const int fd = ::open(p, O_RDONLY);
  if (fd < 0) return false;
  const size_t n = read_some(fd, text, sizeof(text) - 1);
  ::close(fd);
  text[n] = 0;
  unsigned long long id, value;
  if (sscanf(text, "%llu %llu", &id, &value) != 2) return false;
  pair->id = id;
  pair->value = value;
  return true;
}

void Link::halve(const char* journal) const {
  char next[448], text[kJournalMax / 2];
  const size_t n = tail(text, sizeof(text));
  if (!path("journal.next", next, sizeof(next))) return;
  const int fd = ::open(next, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  const bool ok = fd >= 0 && write_all(fd, text, n);
  if (fd < 0 || ::close(fd) || !ok || rename(next, journal)) unlink(journal);  // it must not grow
}

void Link::note(const char* text) const {
  char p[448], line[256];
  if (!path("journal", p, sizeof(p))) return;
  struct stat st;
  if (!stat(p, &st) && static_cast<size_t>(st.st_size) >= kJournalMax) halve(p);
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

size_t Link::tail(char* out, size_t size) const {
  char p[448];
  out[0] = 0;
  if (!path("journal", p, sizeof(p))) return 0;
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

}  // namespace crew
