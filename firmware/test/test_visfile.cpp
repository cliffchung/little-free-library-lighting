// lfl_visfile.h on the core's own LittleFS (lfs.c v1.6, built with its asserts on, as the core
// builds it) over a RAM flash with InternalFS's geometry. Every scenario is followed by a remount
// and a full check of /lfl.vis, /lfl.log and /lfl.cfg. Cases that could trip an lfs assert run in
// a child process, so an abort fails that case instead of ending the run. run_tests.sh builds
// this only when it finds the lfs source (LFS_SRC, or the Arduino IDE's copy of the core).
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
extern "C" {
#include "lfs.h"
}
#include "check.h"
#include "lfl_logic.h"
#include "lfl_visfile.h"

using namespace lfl;

// lfs_util.h allocates through FreeRTOS; on the host that is malloc.
extern "C" void* pvPortMalloc(size_t n) { return malloc(n); }
extern "C" void vPortFree(void* p) { free(p); }

// InternalFS: 7 flash pages of 4 KB as 224 blocks of 128 bytes, lookahead 128.
static const uint32_t kBlock = 128, kBlocks = 224;
static uint8_t g_flash[kBlock * kBlocks];

static int flash_read(const lfs_config*, lfs_block_t b, lfs_off_t off, void* buf, lfs_size_t n) {
  memcpy(buf, g_flash + b * kBlock + off, n);
  return 0;
}
// NOR flash: programming can only clear bits.
static int flash_prog(const lfs_config*, lfs_block_t b, lfs_off_t off, const void* buf,
                      lfs_size_t n) {
  const uint8_t* p = (const uint8_t*)buf;
  for (lfs_size_t i = 0; i < n; ++i) g_flash[b * kBlock + off + i] &= p[i];
  return 0;
}
static int flash_erase(const lfs_config*, lfs_block_t b) {
  memset(g_flash + b * kBlock, 0xFF, kBlock);
  return 0;
}
static int flash_sync(const lfs_config*) { return 0; }

// The adapter lfl_visfile.h wants, over lfs.c, with faults that can be switched on.
struct HostFs {
  lfs_t lfs;
  lfs_config cfg;
  long write_budget;  // bytes File::write may still write; -1 = no limit
  long flip_read;     // flip a bit in the data of the read this many reads from now; -1 = off
  bool fail_remove, fail_rename, rename_then_fail;

  HostFs() {
    memset(&lfs, 0, sizeof(lfs));
    memset(&cfg, 0, sizeof(cfg));
    cfg.read = flash_read;
    cfg.prog = flash_prog;
    cfg.erase = flash_erase;
    cfg.sync = flash_sync;
    cfg.read_size = kBlock;
    cfg.prog_size = kBlock;
    cfg.block_size = kBlock;
    cfg.block_count = kBlocks;
    cfg.lookahead = 128;
    disarm();
  }
  void disarm() {
    write_budget = -1;
    flip_read = -1;
    fail_remove = fail_rename = rename_then_fail = false;
  }
  void format() {
    memset(g_flash, 0xFF, sizeof(g_flash));
    if (lfs_format(&lfs, &cfg) != 0) abort();
    mount();
  }
  void mount() {
    if (lfs_mount(&lfs, &cfg) != 0) {
      printf("FAIL mount\n");
      abort();
    }
  }
  void remount() {
    lfs_unmount(&lfs);
    mount();
  }

  struct File {
    HostFs* fs;
    lfs_file_t* f;  // on the heap, as in the core: lfs links its open files by address
    File() : fs(NULL), f(NULL) {}
    operator bool() const { return f != NULL; }
    bool seek(uint32_t pos) { return lfs_file_seek(&fs->lfs, f, (lfs_soff_t)pos, LFS_SEEK_SET) >= 0; }
    int read(void* buf, uint16_t n) {
      int r = lfs_file_read(&fs->lfs, f, buf, n);
      if (r > 0 && fs->flip_read >= 0 && fs->flip_read-- == 0) ((uint8_t*)buf)[r / 2] ^= 0x10;
      return r;
    }
    size_t write(const uint8_t* buf, size_t n) {
      size_t m = n;
      if (fs->write_budget >= 0) {
        if ((long)m > fs->write_budget) m = (size_t)fs->write_budget;
        fs->write_budget -= (long)m;
      }
      if (m == 0) return 0;
      lfs_ssize_t r = lfs_file_write(&fs->lfs, f, buf, (lfs_size_t)m);
      return r < 0 ? 0 : (size_t)r;
    }
    uint32_t size() { return (uint32_t)lfs_file_size(&fs->lfs, f); }
    void close() {
      if (f == NULL) return;
      lfs_file_close(&fs->lfs, f);
      free(f);
      f = NULL;
    }
  };
  File open(const char* path, int flags) {
    File x;
    x.fs = this;
    x.f = (lfs_file_t*)malloc(sizeof(lfs_file_t));
    if (lfs_file_open(&lfs, x.f, path, flags) != 0) {
      free(x.f);
      x.f = NULL;
    }
    return x;
  }
  File open_read(const char* path) { return open(path, LFS_O_RDONLY); }
  File open_write(const char* path) {  // like the core's FILE_O_WRITE: created, at the end
    File x = open(path, LFS_O_RDWR | LFS_O_CREAT);
    if (x) lfs_file_seek(&lfs, x.f, 0, LFS_SEEK_END);
    return x;
  }
  bool exists(const char* path) {
    lfs_info info;
    return lfs_stat(&lfs, path, &info) == 0;
  }
  bool remove(const char* path) { return !fail_remove && lfs_remove(&lfs, path) == 0; }
  bool rename(const char* from, const char* to) {
    if (fail_rename) return false;
    return lfs_rename(&lfs, from, to) == 0 && !rename_then_fail;
  }
};

static const uint32_t kS = 57177720u;  // Sat 2026-10-24 19:42
static const char kLogPath[] = "/lfl.log";
static const char kCfgPath[] = "/lfl.cfg";

// One light: its flash, its RAM (the book and the VisitFile) and what each file must hold.
struct World {
  HostFs fs;
  VisitBook book;
  VisitFile<HostFs>* vis;
  std::vector<uint32_t> file;     // what /lfl.vis holds, oldest first
  std::vector<uint8_t> log, cfg;  // what /lfl.log and /lfl.cfg hold
  bool clear_pending;
  bool clear_unsure;              // a clear failed part way: the file is the old one, or empty
  std::vector<uint32_t> tried;    // codes failed saves tried to write since the last good one
  uint32_t next;                  // the next visit, in minutes after kS

  World() : vis(NULL), clear_pending(false), clear_unsure(false), next(1) {
    fs.format();
    book.set_clock(kS, 0);
    vis = new VisitFile<HostFs>(fs, book);
    vis->load();
    save_log(1, sizeof(HistoryStored));
    save_cfg(2, sizeof(Stored));
  }
  ~World() { delete vis; }

  void add(uint32_t k) {
    for (uint32_t i = 0; i < k; ++i, ++next) {
      book.add(next * 60u, (uint8_t)(next % 128u), next % 3u == 0);
    }
  }
  // A save of the unsaved codes, mirrored in the model when it succeeds.
  bool save() {
    uint32_t n = book.unsaved_count(), saved = 99999;
    if (!vis->save(&saved)) {
      for (uint32_t i = 0; i < n; ++i) tried.push_back(book.unsaved_oldest(i));
      return false;
    }
    tried.clear();
    CHECK(saved == n);
    if (file.size() + n > kVisitFileMax) file.erase(file.begin(), file.end() - kVisitFileKeep);
    for (uint32_t i = 0; i < n; ++i) file.push_back(book.unsaved_oldest(i));
    book.mark_saved(n);
    return true;
  }
  // `history clear`: the RAM codes go at once, the file at finish_clear.
  void clear() {
    book.clear();
    vis->begin_clear();
    clear_pending = true;
  }
  bool finish_clear() {
    if (!vis->finish_clear()) {
      clear_unsure = true;
      return false;
    }
    file.clear();
    tried.clear();
    clear_pending = clear_unsure = false;
    return true;
  }
  void save_log(uint32_t seed, size_t n) { save_whole(kLogPath, &log, seed, n); }
  void save_cfg(uint32_t seed, size_t n) { save_whole(kCfgPath, &cfg, seed, n); }
  void save_whole(const char* path, std::vector<uint8_t>* model, uint32_t seed, size_t n) {
    model->resize(n);
    for (size_t i = 0; i < n; ++i) (*model)[i] = (uint8_t)(seed * 31u + i * 7u + (i >> 8));
    CHECK(write_whole_file(fs, path, model->data(), n));
  }
  // A restart: RAM is lost (the unsaved codes, a pending clear). After a failure the file holds
  // one of the outcomes on_flash_ok allows, and the model takes it from there.
  void reboot() {
    fs.remount();
    book.clear();
    book.set_clock(kS, 0);
    delete vis;
    vis = new VisitFile<HostFs>(fs, book);
    vis->load();
    if (clear_unsure || !tried.empty()) {
      std::vector<uint32_t> got;
      CHECK(read_all(*vis, &got) && on_flash_ok(got));
      file = got;
    }
    tried.clear();
    clear_pending = clear_unsure = false;
  }

  // What /lfl.vis may hold while a failure is unresolved: nothing, after a clear that failed
  // part way; else the model, or its newest kVisitFileKeep (a compaction that was renamed in),
  // followed only by codes that a failed save tried to write. Never anything else.
  bool on_flash_ok(const std::vector<uint32_t>& got) const {
    if (clear_unsure && got.empty()) return true;
    for (int compacted = 0; compacted < 2; ++compacted) {
      std::vector<uint32_t> base = file;
      if (compacted) {
        if (file.size() <= kVisitFileKeep) break;
        base.assign(file.end() - kVisitFileKeep, file.end());
      }
      if (got.size() < base.size() || !std::equal(base.begin(), base.end(), got.begin())) continue;
      bool extras_ok = true;
      for (size_t i = base.size(); i < got.size(); ++i) {
        if (std::find(tried.begin(), tried.end(), got[i]) == tried.end()) extras_ok = false;
      }
      if (extras_ok) return true;
    }
    return false;
  }

  // Everything a file holds, read the way the boot check and the commands read it.
  bool read_all(VisitFile<HostFs>& v, std::vector<uint32_t>* out) {
    out->resize(v.records());
    for (uint32_t i = 0; i < v.records(); i += kVisitFileKeep) {
      uint32_t m = v.records() - i < kVisitFileKeep ? v.records() - i : kVisitFileKeep;
      if (!v.read_records(i, &(*out)[i], m)) return false;
    }
    return true;
  }

  // Remount (a restart, as far as the flash can tell) and check all three files, plus the live
  // reader's newest-first view.
  bool check(const char* what, long step) {
    fs.remount();
    int before = g_failures;
    VisitBook none;
    VisitFile<HostFs> boot(fs, none);
    boot.load();
    std::vector<uint32_t> got;
    CHECK(read_all(boot, &got));
    if (clear_unsure || !tried.empty()) {
      CHECK(on_flash_ok(got));
    } else {
      CHECK(file.empty() || boot.header_ok());
      CHECK(boot.records() == file.size());
      CHECK(got == file);
      CHECK(clear_pending || vis->records() == file.size());
    }
    // The live reader lists the RAM codes, then the records it knows good, which must be there.
    uint32_t ram = book.unsaved_count();
    uint32_t listed = vis->records();
    CHECK(listed <= got.size());
    if (listed > got.size()) listed = (uint32_t)got.size();
    uint32_t total = ram + listed;
    CHECK(vis->count() == total);
    bool same = true;
    uint32_t chunk[kVisitChunk];
    for (uint32_t i = 0; i < total; i += kVisitChunk) {
      uint32_t want = total - i < kVisitChunk ? total - i : kVisitChunk;
      if (vis->read(i, chunk, want) != want) same = false;
      for (uint32_t k = 0; same && k < want; ++k) {
        uint32_t j = i + k;
        uint32_t expect = j < ram ? book.unsaved_newest(j) : got[listed - 1u - (j - ram)];
        if (chunk[k] != expect) same = false;
      }
      if (!same) break;
    }
    CHECK(same);
    std::vector<uint8_t> back(log.size());
    CHECK(read_whole_file(fs, kLogPath, back.data(), back.size()) && back == log);
    back.resize(cfg.size());
    CHECK(read_whole_file(fs, kCfgPath, back.data(), back.size()) && back == cfg);
    if (g_failures != before) printf("  ... after %s, step %ld\n", what, step);
    return g_failures == before;
  }
};

// Runs fn in a child process: false if it fails a check, returns false or dies (an lfs assert).
// `quiet` hides the child's stderr, for asserts that are expected.
template <class Fn>
static bool isolated(Fn fn, bool quiet = false) {
  fflush(stdout);
  pid_t pid = fork();
  if (pid == 0) {
    if (quiet && freopen("/dev/null", "w", stderr) == NULL) _exit(2);
    int before = g_failures;
    bool ok = fn();
    fflush(stdout);
    _exit(ok && g_failures == before ? 0 : 1);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

// The reason for all of this: on this lfs the old way of compacting (rewrite in place, then
// truncate to the smaller size) corrupts the file for some sizes. If this ever stops failing,
// the core's lfs has changed.
static void test_in_place_shrink_corrupts() {
  int bad = 0;
  for (uint32_t n = 1; n <= kUnsavedMax; ++n) {
    bool ok = isolated([n]() {
      HostFs fs;
      fs.format();
      static uint8_t data[kVisitHeaderBytes + kVisitFileMax * 4];
      memset(data, 0x5A, sizeof(data));
      HostFs::File f = fs.open_write("/x");
      f.write(data, sizeof(data));
      f.close();
      size_t smaller = kVisitHeaderBytes + (kVisitFileKeep + n) * 4u;
      f = fs.open_write("/x");
      bool done = f.seek(0) && f.write(data, smaller) == smaller &&
                  lfs_file_truncate(&fs.lfs, f.f, (lfs_off_t)smaller) == 0;
      f.close();
      fs.remount();
      static uint8_t back[sizeof(data)];
      f = fs.open_read("/x");
      bool same = f && f.size() == smaller && f.read(back, (uint16_t)smaller) == (int)smaller &&
                  memcmp(back, data, smaller) == 0;
      f.close();
      return done && same;
    }, true);
    if (!ok) ++bad;
  }
  printf("in-place shrink to keep + n records corrupts %d of %u sizes (expected: some)\n", bad,
         (unsigned)kUnsavedMax);
  CHECK(bad > 0);
}

static bool compaction_case(uint32_t n) {
  World w;
  while (w.file.size() < kVisitFileMax) {
    w.add(kUnsavedMax);
    if (!w.save()) return false;
  }
  if (!w.check("fill", 0)) return false;
  w.add(n);
  if (!w.save()) {
    printf("FAIL compaction of %u: save failed\n", (unsigned)n);
    return false;
  }
  if (w.file.size() != kVisitFileKeep + n || !w.check("compaction", n)) return false;
  w.save_log(3, sizeof(HistoryStored));  // the history save that follows it
  if (!w.check("history save", n)) return false;
  w.add(10);
  return w.save() && w.check("append after compaction", n);
}

static void test_compaction_every_size() {
  int bad = 0;
  for (uint32_t n = 1; n <= kUnsavedMax; ++n) {
    bool ok = isolated([n]() { return compaction_case(n); });
    if (!ok && ++bad <= 5) printf("FAIL compaction of %u codes onto %u records\n", (unsigned)n,
                                  (unsigned)kVisitFileMax);
    CHECK(ok);
  }
}

// Every size the file passes through one record at a time (so every block boundary), then
// batches of 1-64 through several compactions.
static void test_append_boundaries() {
  CHECK(isolated([]() {
    World w;
    for (uint32_t i = 0; i < kVisitFileMax + 5; ++i) {
      w.add(1);
      if (!w.save() || !w.check("append of 1", i)) return false;
    }
    return true;
  }));
  CHECK(isolated([]() {
    World w;
    for (uint32_t i = 0; i < 400; ++i) {
      w.add(i % 64u + 1u);
      if (!w.save() || !w.check("append of 1-64", i)) return false;
    }
    return true;
  }));
}

static bool clear_case(uint32_t size) {
  World w;
  while (w.file.size() < size) {
    uint32_t left = size - (uint32_t)w.file.size();
    w.add(left < kUnsavedMax ? left : kUnsavedMax);
    if (!w.save()) return false;
  }
  w.add(5);  // unsaved codes go with the clear too
  w.clear();
  if (!w.check("clear pending", size)) return false;
  if (!w.finish_clear() || !w.check("clear", size)) return false;
  w.add(3);
  return w.save() && w.check("append after clear", size);
}

static void test_clear_from_every_size() {
  for (uint32_t size = 0; size <= kVisitFileMax; size += 32) {
    bool ok = isolated([size]() {
      for (uint32_t s = size; s < size + 32 && s <= kVisitFileMax; ++s) {
        if (!clear_case(s)) {
          printf("FAIL clear from %u records\n", (unsigned)s);
          return false;
        }
      }
      return true;
    });
    CHECK(ok);
  }
  // No file at all yet.
  CHECK(isolated([]() {
    World w;
    w.clear();
    return w.finish_clear() && w.check("clear with no file", 0);
  }));
}

// A /lfl.vis with no good header, of every size up to a full file: removed and written anew,
// with fewer bytes than it had.
static void test_bad_header_rewrite() {
  for (uint32_t base = 1; base <= kVisitHeaderBytes + kVisitFileMax * 4u; base += 256) {
    bool ok = isolated([base]() {
      for (uint32_t size = base; size < base + 256; ++size) {
        World w;
        std::vector<uint8_t> junk(size, 0xA5);
        if (size >= 8) memcpy(junk.data(), "LFLV", 4);  // the right magic, a wrong version
        HostFs::File f = w.fs.open_write(kVisitPath);
        f.write(junk.data(), junk.size());
        f.close();
        w.vis->load();
        CHECK(!w.vis->header_ok() && w.vis->records() == 0 && w.vis->count() == 0);
        w.add(size % 300u + 1u);
        if (!w.save() || !w.check("bad header", size)) return false;
        w.add(7);
        if (!w.save() || !w.check("append after rewrite", size)) return false;
      }
      return true;
    });
    if (!ok) printf("FAIL bad-header rewrite from %u-%u bytes\n", (unsigned)base,
                    (unsigned)(base + 255));
    CHECK(ok);
  }
}

// write_whole_file never shrinks a file in place: every size down from 4200 bytes and back up.
static void test_whole_file_shrink() {
  CHECK(isolated([]() {
    World w;
    for (size_t n = 4200; n >= 1; --n) {
      w.save_log((uint32_t)n, n);
      if (!w.check("log shrink", (long)n)) return false;
    }
    for (size_t n = 1; n <= 4200; n += 37) {
      w.save_log((uint32_t)n + 1u, n);
      if (!w.check("log grow", (long)n)) return false;
    }
    for (size_t n = 300; n >= 1; --n) {
      w.save_cfg((uint32_t)n, n);
      if (!w.check("cfg shrink", (long)n)) return false;
    }
    return true;
  }));
}

// Appends, compactions, clears, history and settings saves and restarts at random, with faults
// in about one save in five: a short write, a bad read-back, a failed remove or rename, or a
// rename that happened but reported failure. A failed save is retried later (RAM keeps the
// codes) or followed by a restart.
static void test_fuzz() {
  CHECK(isolated([]() {
    World w;
    uint32_t seed = 20261024u;
    long saves = 0, faults = 0, compactions = 0;
    for (long step = 0; step < 4000; ++step) {
      seed = seed * 1103515245u + 12345u;
      uint32_t r = seed >> 8;
      uint32_t op = r % 100u;
      if (op < 40) {
        w.add(r / 100u % 120u);
      } else if (op < 78) {
        uint32_t n = w.book.unsaved_count();
        bool compacting = !w.clear_pending && w.file.size() + n > kVisitFileMax;
        bool fault = (r / 100u) % 5u == 0;
        if (fault) {
          ++faults;
          switch ((r / 500u) % 5u) {
            case 0: w.fs.write_budget = (long)((r / 2500u) % (n * 4u + 20u)); break;
            case 1: if (!compacting) w.fs.flip_read = (long)((r / 2500u) % 3u); break;
            case 2: w.fs.fail_remove = true; break;
            case 3: w.fs.fail_rename = true; break;
            default: w.fs.rename_then_fail = true; break;
          }
        }
        bool armed = w.fs.write_budget >= 0 || w.fs.flip_read >= 0 || w.fs.fail_remove ||
                     w.fs.fail_rename || w.fs.rename_then_fail;
        bool ok = w.clear_pending ? w.finish_clear() : w.save();
        w.fs.disarm();
        if (ok) {
          ++saves;
          if (compacting && n > 0) ++compactions;
          if (!w.check("save", step)) return false;
        } else if (!armed) {
          printf("FAIL fuzz step %ld: a save failed with no fault\n", step);
          return false;
        } else if ((r / 12500u) % 3u == 0) {  // a restart before the retry
          w.reboot();
          if (!w.check("restart after a failure", step)) return false;
        }
      } else if (op < 79) {
        w.clear();
      } else if (op < 90) {
        size_t n = (r / 100u) % 4u == 0 ? 3000u + (r / 400u) % 400u : sizeof(HistoryStored);
        w.save_log(r, n);
        if (!w.check("history save", step)) return false;
      } else if (op < 94) {
        w.save_cfg(r, sizeof(Stored));
        if (!w.check("settings save", step)) return false;
      } else {
        w.reboot();
        if (!w.check("restart", step)) return false;
      }
    }
    printf("fuzz: %ld good saves (%ld compactions), %ld with a fault\n", saves, compactions,
           faults);
    return saves > 1000 && compactions > 10;
  }));
}

int main() {
  test_in_place_shrink_corrupts();
  test_compaction_every_size();
  test_append_boundaries();
  test_clear_from_every_size();
  test_bad_header_rewrite();
  test_whole_file_shrink();
  test_fuzz();
  return check_report();
}
