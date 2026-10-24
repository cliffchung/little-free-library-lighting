// Flash files for the Little Free Library light: /lfl.vis (the visit times) and the whole-file
// saves of /lfl.cfg and /lfl.log. Header-only and templated on a small filesystem adapter, so the
// sketch runs it on InternalFS and the host tests run it on the core's own lfs.c. No Arduino
// includes. C++11.
//
// The core's LittleFS (v1.6) corrupts a file when lfs_file_truncate shrinks it to a size that
// ends exactly on a block of its CTZ list. The truncate, the write and the close all succeed and
// commit a bad head pointer; the next read then asserts (the core builds lfs with asserts on),
// the watchdog resets, and the boot check hits the same assert before Bluetooth starts, forever.
// So nothing here shrinks a file: appends only grow one, and a smaller file replaces the old one
// (remove, then create; or a temp file renamed over it). There is no truncate at all.
//
// The adapter FS provides:
//   FS::File, with operator bool, bool seek(uint32_t), int read(void*, uint16_t),
//     size_t write(const uint8_t*, size_t), uint32_t size() and void close()
//   File open_read(const char* path)    false when the file is missing
//   File open_write(const char* path)   created if missing, positioned at its end
//   bool exists(const char* path), bool remove(const char* path)
//   bool rename(const char* from, const char* to)   replaces `to`
//
// None of this is power-safe: the core's flash layer erases a whole 4 KB page to rewrite any
// 128-byte block, the directory's included, so a power cut mid-save can corrupt the file system.
// If it then fails to mount, InternalFS.begin() erases and reformats it, losing settings and
// history; but a cut can also leave a file whose CTZ list lfs asserts on when load() reads it,
// and the board then resets in a loop until it is reflashed with the flash erased. Saves are rare
// and short to keep that window small.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "lfl_visits.h"

namespace lfl {

const char kVisitPath[] = "/lfl.vis";
const char kVisitTempPath[] = "/lfl.vis.new";  // a compaction is written here, then renamed
const uint32_t kVisitChunk = 64;               // codes staged, compared or read at a time

// Writes a whole file in place (open, seek to 0, write): one LittleFS commit. A longer file is
// removed first, never shrunk (see the top), which costs one more commit.
template <class FS>
bool write_whole_file(FS& fs, const char* path, const void* data, size_t n) {
  typename FS::File old = fs.open_read(path);
  if (old) {
    uint32_t size = old.size();
    old.close();
    if (size > n && !fs.remove(path)) return false;
  }
  typename FS::File f = fs.open_write(path);
  if (!f) return false;
  bool ok = f.seek(0) && f.write((const uint8_t*)data, n) == n && f.size() == n;
  f.close();
  return ok;
}

// Reads a file that must be exactly n bytes long. Right after a save this can be served from the
// flash layer's RAM cache, so a good read-back is not proof the bytes reached the flash.
template <class FS>
bool read_whole_file(FS& fs, const char* path, void* data, size_t n) {
  typename FS::File f = fs.open_read(path);
  if (!f) return false;
  bool ok = f.size() == n && f.read(data, (uint16_t)n) == (int)n;
  f.close();
  return ok;
}

// /lfl.vis as the light sees it, and the timed visits newest first for `visits` and `when`: the
// book's unsaved codes, then the file from its end. Every save is read back before it counts.
template <class FS>
class VisitFile : public VisitSource {
 public:
  VisitFile(FS& fs, const VisitBook& book) : fs_(fs), book_(book) {}

  // At boot (and after a failed save). A missing file or a bad header counts as empty, and the
  // next save writes a fresh one; a partial record at the end (a cut-off write) is ignored, and
  // the next save writes over it.
  void load() {
    records_ = 0;
    size_ = 0;
    header_ok_ = false;
    typename FS::File f = fs_.open_read(kVisitPath);
    if (!f) return;
    VisitFileHeader h;
    size_ = f.size();
    if (size_ >= kVisitHeaderBytes && f.read(&h, sizeof(h)) == (int)sizeof(h) &&
        visit_header_valid(h)) {
      header_ok_ = true;
      if (!clear_pending_) records_ = visit_file_records(size_);
    }
    f.close();
  }
  bool header_ok() const { return header_ok_; }
  uint32_t records() const { return records_; }  // listed; 0 while a clear is pending

  // Writes the book's unsaved codes after the records and reads them back. True once they are
  // safely in the file, with *saved = how many: only then may they leave RAM
  // (Controller::mark_times_saved). On a failure the codes stay for the retry, which writes over
  // any that did land (see visit_records_after_failure). Refused while a clear is pending.
  bool save(uint32_t* saved) {
    *saved = 0;
    if (clear_pending_) return false;
    uint32_t n = book_.unsaved_count();
    if (n == 0) return true;
    VisitSavePlan p = plan_visit_save(header_ok_, records_, size_, n);
    bool ok;
    if (p.compact) ok = compact(p.keep, n);
    else if (p.fresh) ok = write_new(kVisitPath, 0, n) && verify(kVisitPath, true, 0, n);
    else ok = append(p.keep, n) && verify(kVisitPath, false, p.keep, n);
    if (!ok) {
      load();
      records_ = visit_records_after_failure(p, n, header_ok_, records_);
      return false;
    }
    records_ = p.keep + n;
    size_ = kVisitHeaderBytes + records_ * 4u;
    header_ok_ = true;
    *saved = n;
    return true;
  }

  // `history clear`: the file reads as empty at once (begin_clear) and is replaced by a bare
  // header at the next quiet moment (finish_clear, retried like any save). No save runs between.
  void begin_clear() {
    clear_pending_ = true;
    records_ = 0;
  }
  bool clear_pending() const { return clear_pending_; }
  bool finish_clear() {
    if (fs_.exists(kVisitTempPath)) fs_.remove(kVisitTempPath);  // a cut-off compaction's space
    if (!write_new(kVisitPath, 0, 0) || !verify(kVisitPath, true, 0, 0)) return false;
    clear_pending_ = false;
    records_ = 0;
    size_ = kVisitHeaderBytes;
    header_ok_ = true;
    return true;
  }

  uint32_t count() const { return book_.unsaved_count() + records_; }
  uint32_t read(uint32_t first, uint32_t* out, uint32_t n) const {
    uint32_t ram = book_.unsaved_count();
    uint32_t got = 0;
    for (; got < n && first + got < ram; ++got) out[got] = book_.unsaved_newest(first + got);
    uint32_t back = first + got - ram;  // file records to skip, counted from the newest
    if (got == n || back >= records_) return got;
    uint32_t m = n - got;
    if (m > records_ - back) m = records_ - back;
    // The m records before those, oldest first in the file, then reversed to newest first.
    if (!read_records(records_ - back - m, out + got, m)) return got;
    for (uint32_t i = got, j = got + m - 1u; i < j; ++i, --j) {
      uint32_t t = out[i];
      out[i] = out[j];
      out[j] = t;
    }
    return got + m;
  }

  // n records from record `first` (0 = the oldest), in file order. n <= kVisitFileKeep.
  bool read_records(uint32_t first, uint32_t* out, uint32_t n) const {
    if (n == 0) return true;
    typename FS::File f = fs_.open_read(kVisitPath);
    if (!f) return false;
    uint32_t bytes = n * 4u;
    bool ok = f.seek(kVisitHeaderBytes + first * 4u) && f.read(out, (uint16_t)bytes) == (int)bytes;
    f.close();
    return ok;
  }

 private:
  // After the `keep` records known good (and over a partial record, if any). The plan makes sure
  // this only grows the file; a file of any other size fails and is re-learned.
  bool append(uint32_t keep, uint32_t n) {
    typename FS::File f = fs_.open_write(kVisitPath);
    if (!f) return false;
    uint32_t at = kVisitHeaderBytes + keep * 4u;
    uint32_t size = f.size();
    bool ok = size >= at && size <= at + n * 4u && f.seek(at) && write_unsaved(f, n);
    f.close();
    return ok;
  }

  // The newest `keep` records and the new codes go to the temp file, which is checked, then
  // renamed over /lfl.vis: the old data stays whole until the new file is complete.
  bool compact(uint32_t keep, uint32_t n) {
    return read_records(records_ - keep, keep_, keep) && write_new(kVisitTempPath, keep, n) &&
           verify(kVisitTempPath, true, keep, n) && fs_.rename(kVisitTempPath, kVisitPath) &&
           verify(kVisitPath, true, keep, n);
  }

  // path from nothing: removed first if it exists, then the header, keep_[0..keep) and n new
  // codes, so it only ever grows.
  bool write_new(const char* path, uint32_t keep, uint32_t n) {
    if (fs_.exists(path) && !fs_.remove(path)) return false;
    typename FS::File f = fs_.open_write(path);
    if (!f) return false;
    VisitFileHeader h = visit_file_header();
    bool ok = f.size() == 0 && f.write((const uint8_t*)&h, sizeof(h)) == sizeof(h) &&
              f.write((const uint8_t*)keep_, keep * 4u) == keep * 4u && write_unsaved(f, n);
    f.close();
    return ok;
  }

  // The n oldest unsaved codes, oldest first, a chunk at a time.
  bool write_unsaved(typename FS::File& f, uint32_t n) {
    for (uint32_t i = 0; i < n; i += kVisitChunk) {
      uint32_t m = n - i < kVisitChunk ? n - i : kVisitChunk;
      for (uint32_t k = 0; k < m; ++k) chunk_[k] = book_.unsaved_oldest(i + k);
      if (f.write((const uint8_t*)chunk_, m * 4u) != m * 4u) return false;
    }
    return true;
  }

  // path holds exactly keep + n records. With `whole` (a file written from nothing) the header
  // and every record are compared: keep_[0..keep), then the n unsaved codes; otherwise only the
  // n new ones after the `keep` that were already there.
  bool verify(const char* path, bool whole, uint32_t keep, uint32_t n) {
    typename FS::File f = fs_.open_read(path);
    if (!f) return false;
    uint32_t total = keep + n;
    bool ok = f.size() == kVisitHeaderBytes + total * 4u;
    if (ok && whole) {
      VisitFileHeader h;
      ok = f.read(&h, sizeof(h)) == (int)sizeof(h) && visit_header_valid(h);
    }
    uint32_t first = whole ? 0 : keep;
    ok = ok && f.seek(kVisitHeaderBytes + first * 4u);
    for (uint32_t j = first; ok && j < total; j += kVisitChunk) {
      uint32_t m = total - j < kVisitChunk ? total - j : kVisitChunk;
      ok = f.read(chunk_, (uint16_t)(m * 4u)) == (int)(m * 4u);
      for (uint32_t k = 0; ok && k < m; ++k) {
        uint32_t i = j + k;
        ok = chunk_[k] == (i < keep ? keep_[i] : book_.unsaved_oldest(i - keep));
      }
    }
    f.close();
    return ok;
  }

  FS& fs_;
  const VisitBook& book_;
  uint32_t records_ = 0;     // whole records listed (0 at once after begin_clear)
  uint32_t size_ = 0;        // the file's size in bytes, as last seen
  bool header_ok_ = false;   // false: missing or bad header, the next save writes it anew
  bool clear_pending_ = false;
  uint32_t keep_[kVisitFileKeep];  // 4 KB: the records a compaction keeps
  uint32_t chunk_[kVisitChunk];    // codes staged for a write or read back
};

}  // namespace lfl
