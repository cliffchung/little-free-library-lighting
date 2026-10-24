# Visit times: design

Date: 2026-10-24. Status: approved for build. The owner asked: "Can you also ensure we save
timestamps of openings? That way I can look at popular periods."

## Why and what

The daily history (`lfl_history.h`) counts visits per dawn-to-dawn day, but carries no clock time.
The owner wants to see popular periods: which hours of the day and which weekdays the library gets
used. So every counted visit now also gets a local date and time, to the minute. Each one also
records how long the door stayed open and whether the sky was dark. Phone commands summarize the
times and list them.

The board has no network and no wall clock. The owner sets the clock once from the phone, and the
board keeps it with its 32 kHz crystal (the variant defines `USE_LFXO`; ±20 ppm, about 2 s a day).

### Goals

- Every visit the history counts (the same rule: `DoorTracker::update` returning true) is recorded
  with its local time, duration and dark flag.
- Visits survive restarts in flash, just like the history.
- `when` shows popular hours and weekdays. `visits` lists the timestamps, newest first.
- A visit that happens before the clock is set still gets dated once it is set, provided the board
  has not restarted in between.

### Non-goals and anti-goals

- No network. No pairing, and no BLE Current Time Service: iOS only serves CTS to bonded peers, and
  the firmware refuses pairing by design.
- One local zone, with US daylight-saving rules applied automatically. No zone database.
- No CSV export. Text pages over the UART are enough.
- **Anti-goal:** anything that writes flash during a connection or more often than about once a
  day. All flash writes stay in `service_flash()` (no connection, advertising stopped).
- **Anti-goal:** a reply over `kReplyMax` (800 bytes).

## Time representation

- **`std_s`:** seconds since 2025-01-01 00:00 *local standard time*, as a `uint32_t`. All stored
  and internal times are standard time. Daylight saving is applied only when converting to or from
  what a person reads or types.
- 2025-01-01 was a **Wednesday**.
- **US DST** (since 2007), controlled by `const bool kUsDst = true;` in `lfl_visits.h`:
  - DST starts on the second Sunday of March at 02:00 and ends on the first Sunday of November at
    02:00 local.
  - **Typed time to std:** subtract 3600 when the typed local time falls in
    [2nd Sunday of March 02:00, 1st Sunday of November 02:00). So the repeated 01:00-02:00 hour in
    November reads as daylight time, and the skipped 02:00-03:00 hour in March is also treated as
    daylight time.
  - **std to displayed:** add 3600 when std is in
    [2nd Sunday of March 02:00 std, 1st Sunday of November 01:00 std).
  - Check dates: 2026 runs 03-08 to 11-01, 2027 runs 03-14 to 11-07, 2028 runs 03-12 to 11-05.
- **Valid years:** 2025-2055. The 24-bit minute field below covers about 31.9 years.
- Civil-date math uses Howard Hinnant's days_from_civil / civil_from_days, in integers. No
  `<time.h>`.

## Monotonic time in the Controller

- The Controller's public methods take a `uint32_t now_ms`, which wraps (the sketch builds it from
  64-bit ticks and casts).
- The Controller keeps its own `uint64_t mono_ms_`. At the start of every public method that takes
  `now_ms`, it adds `(uint32_t)(now_ms - last_now_ms_)`:
  - The first call only records `now_ms`.
  - A delta of 0x80000000 or more means time went backwards, and adds 0.
- Visit times are computed from `mono_ms_`, so they stay right across the `now_ms` wrap.

## The clock

- Clock state: `clock_set`, plus the pair (`std_at_set`, `mono_s_at_set`).
- `std_at(mono_s) = std_at_set + (mono_s - mono_s_at_set)`, computed as signed 64-bit. A result
  below 0 is out of range and the visit is dropped (counted as untimed-dropped).
- A restart loses the clock (it lives in RAM). `status` says `clock: not set` until the owner sends
  `time` again.
- Setting the clock again later re-bases only the visits not yet dated. Dated visits keep their
  times.

## A visit record (uint32 "code")

| Bits | Meaning |
|---|---|
| 0-23 | Minutes since the epoch, standard time (`std_s / 60`) |
| 24-30 | Duration in 5 s units, rounded down, clamped to 126. **127 means the door was left open** (it reached `kStuckOpenMs`, 10 min). |
| 31 | Dark: the sky read dark when the visit was counted |

`visit_code_valid(code)` checks only that the minute field is at least 1 (a zero code is never
valid). Reads skip invalid codes.

**When a visit is recorded:**
- A visit opens when `DoorTracker` counts it. The start time is `mono_ms_` at that moment, and the
  dark flag is `dark_.dark()` at that moment.
- It is finalized at the first debounced close after that, or when `door_.stuck()` becomes true
  (duration code 127), whichever comes first.
- A re-open within 3 s that the tracker does not count adds nothing.
- A restart while the door is open loses that visit's time. Its count is already lost too, the same
  as today.

## VisitBook (new pure header `lfl_visits.h`)

The Controller owns one VisitBook. It holds:

- **Untimed buffer:** visits finalized while the clock is not set. Each entry is mono start
  seconds (`uint32_t`), a duration code (`uint8_t`) and dark (`bool`). Capacity
  `kUntimedMax = 512`. When full, the oldest is dropped and `untimed_dropped` (`uint32_t`)
  increments.
- **Unsaved buffer:** dated codes not yet written to flash, oldest first. Capacity
  `kUnsavedMax = 512`. When full, the oldest is dropped and `unsaved_dropped` increments; with the
  save trigger below, this should never happen.
- **Setting the clock** dates every untimed entry in order and appends each to the unsaved buffer.
  It returns how many it dated.
- **Every newly dated code** (from finalize or from setting the clock) also feeds the lifetime
  histogram. See next section.

## Lifetime histogram (in the history file)

- `HistoryLog` gains `uint16_t by_hour[7][24]`: local weekday (Mon = 0 ... Sun = 6) by local hour,
  saturating at 65535.
- `History::on_timed_visit(uint8_t weekday, uint8_t hour)` increments it. The Controller calls it
  for every newly dated code.
- `history clear` zeroes it, since the whole log is memset.
- `kHistoryVersion` becomes **2**. There is no migration, because nothing has been flashed yet. A
  version 1 file fails `history_valid` and the history starts fresh.
- The history file is rewritten daily anyway, so the histogram costs no extra flash writes.
- `history_valid` keeps its existing checks.

## Saving visit times

- `Controller::take_times_save()` is true once when a times save becomes due:
  - when a history save becomes due (dawn rollover, the 30 h fallback, or `history clear`) and
    there are unsaved codes, or
  - when the unsaved buffer reaches 384 (three quarters full).
- `history clear` also empties both RAM buffers. It sets a separate clear-file request that the
  sketch reads with `take_times_clear()`.
- **File `/lfl.vis`:**
  - It begins with an 8-byte header: `uint32 magic 0x4C464C56` ("LFLV"), `uint16 version 1` and
    `uint16 record_size 4`. Codes follow, oldest first.
  - It is append-only.
  - `kVisitFileMax = 2048` records. When an append would go past that, the sketch rewrites the file
    in place with the newest 1024 existing records plus the new ones (open, seek 0, write,
    truncate, like `write_whole_file`). Use a static 4 KB buffer, or work in chunks.
- **At boot:** if the header is bad or missing, the file counts as empty and the next save writes
  a fresh header. If `(size - 8) % 4 != 0`, ignore the partial tail, and the next save truncates it
  away before appending.
- **Verify** each save by reading back the bytes just written and comparing them. On a mismatch
  the save fails and goes through the existing failure, backoff and retry path. `mark_saved(n)`
  removes codes from the unsaved buffer only after a verified write.
- **Clear:**
  - After `history clear`, the file is logically empty at once: the sketch's reader reports 0 file
    records.
  - The physical truncate (to the bare header) happens at the next `service_flash()` and is
    retried like any save.
  - No append happens while a truncate is still pending.
- **Wear:**
  - On days with timed visits, the root directory page is erased twice a day instead of once,
    since each LittleFS commit rewrites page 0 through the core's flash cache. That is about 13
    years at the nRF52840's 10,000 cycles.
  - The compaction rewrite happens once every 1024 or more visits.
- **Space:** InternalFS is 28 KB (7 pages, 128-byte blocks). At most 8 KB of visits plus the
  rewrite headroom fits alongside the ~3.3 KB history and its own rewrite headroom.

## Reading visits for commands (seam)

```cpp
// Timed visits, newest first: index 0 is the newest. Implemented by the sketch (RAM unsaved
// codes newest-first, then /lfl.vis newest-first, read in chunks) and by an array in the tests.
class VisitSource {
 public:
  virtual ~VisitSource() {}
  virtual uint32_t count() const = 0;
  // Copies up to n codes starting at index first into out; returns how many.
  virtual uint32_t read(uint32_t first, uint32_t* out, uint32_t n) const = 0;
};
```

`StatusView` gains these fields:
- `const VisitSource* visits_src` (NULL makes the commands reply `no visit times`)
- `bool clock_set`
- `uint32_t clock_std_s` (now, when the clock is set)
- `uint32_t untimed` (visits waiting for the clock)
- `bool times_unsaved` (a times save or clear is pending, for the `unsaved:` line)

## Commands

### Clock commands

**`time` (no PIN):**
- Replies `clock: Sat 2026-10-24 19:42`.
- Or `clock not set - send: time YYYY-MM-DD HH:MM`.

**`time YYYY-MM-DD HH:MM` (needs the PIN):**
- Takes two tokens. The handler today treats more than one argument as malformed; `time` is the
  exception.
- Parsing: a 4-digit year; 1-2 digit month, day and hour; a 2-digit minute.
- Validation:
  - year 2025-2055
  - month 1-12
  - a real day of that month, with leap years
  - hour 0-23
  - minute 0-59
- Error reply: `time YYYY-MM-DD HH:MM (24-hour)`.
- Seconds are taken as :00.
- Success reply: `clock set: Sat 2026-10-24 19:42`. Add `, dated N earlier visit(s)` when N > 0.
- Returns `Effect::SetClock`. The parsed `std_s` comes back through a new trailing out-parameter,
  `uint32_t* clock_std_s = NULL`, on both `handle_command` and `handle_line`, so existing calls and
  tests stay unchanged.
- The "dated N" count is known only after the sketch applies it. So the sketch builds the success
  reply after calling `set_clock`, or the handler gets the untimed count from `StatusView.untimed`.
  Implementer's choice, as long as the reply is right.

### `visits [page]` (no PIN)

20 visits a page, newest first. Example:

```
visits 1-20 of 312, newest first:
Sat 10-24 19:42 2m10s dark
Sat 10-24 16:05 45s
Fri 10-23 21:30 10m+ dark
...
3 visits wait for the clock - send time
```

- Duration: under 60 s prints as `45s`, otherwise as `2m10s`; 127 prints as `10m+`.
- A dark visit adds ` dark` at the end.
- The last line appears only when `untimed > 0`.
- With no timed visits, the reply is `no timed visits yet`, plus ` - set the clock: time
  YYYY-MM-DD HH:MM` when the clock is not set.
- A page past the end replies `only N page(s)`.
- `page` is 1-9999.

### `when [days|all]` (no PIN)

Popular periods.
- The default is the last 30 days. `when <1-365>` picks another window.
- The window is the visits whose minute field is at least now minus days × 1440.
- `when all` uses the lifetime histogram instead.

Example:

```
when, last 30 days: 212 visits
 0                  0
...
 7 ##               4
...
19 ############     23
...
Mo 12 Tu 9 We 14 Th 11 Fr 20 Sa 31 Su 28
busiest: 19-20h, Sat
typical stay 40s
```

- **Hour lines:** all 24 hours, formatted as `%2u %-12s %u`. The bar has
  `round(12 * count / max)` `#` characters, with at least 1 when count > 0.
- **Weekday line:** one line in the order Mo Tu We Th Fr Sa Su.
- **`busiest:`** the top hour and the top weekday. Ties go to the earliest.
- **`typical stay`:** the median duration of the visits in the window, excluding code 127, and
  formatted like `visits`. It is omitted for `when all`, and when no visit in the window has a
  duration.
- **Header:**
  - `when, last N days: V visits`, or `when, all time: V visits`.
  - If the oldest available record is newer than the window start, append
    ` (timed visits start D days ago)`, where D = whole days rounded up.
- `when` with a number needs the clock. If it is not set, reply `clock not set - send: time
  YYYY-MM-DD HH:MM`. `when all` works without the clock.
- With no visits in the window: `no timed visits in the last N days`, or `no timed visits yet` for
  `all`.
- **Size:** worst case (every count 65535, six-digit weekday sums) must stay under `kReplyMax - 1`.
  Test it.

### Other commands

- **`status`:**
  - Add a line `clock: Sat 10-24 19:42` or `clock: not set`, just before the temp line.
  - The `unsaved:` list gains `visit times` when `times_unsaved`.
- **`history clear`:** unchanged reply. It now also clears visit times and the histogram, through
  the existing `Effect::ClearHistory` path.
- **`help`:** add `time [YYYY-MM-DD HH:MM]`, `visits [N]` and `when [days|all]`.

## Sketch duties

- `process_line`: on `Effect::SetClock`, call `g_controller.set_clock(std_s)`.
- `loop`:
  - When `g_controller.take_times_save()` is true, set `g_times_dirty`.
  - When `take_times_clear()` is true, set `g_times_clear_pending` and make the reader's file count
    0.
- **`service_flash`:**
  - Handles the times clear first, then the append, alongside the settings and history.
  - Each one counts toward `ok` and the failure backoff like the others.
  - `save_held_up`'s dirty check includes the times flags.
- **Boot:** open `/lfl.vis` and validate it as above, then set the reader's record count.
- **The reader (`VisitSource`):** lists RAM unsaved codes newest-first, then file records
  newest-first. Read the file in chunks of about 64 codes; the `when` command may scan all 2048
  plus up to 512 in RAM.
- **`make_status`:** fills the new fields.
- **RAM:** about 6 KB for the buffers, a 4 KB compaction buffer, and the HistoryLog growth.
  Fine: RAM is about 22 KB used of 256 KB.

## Tests (host, `firmware/test/test_visits.cpp` plus additions to the existing test files)

**Time math:**
- Civil-date round trips. 2025-01-01 is a Wednesday. 2028-02-29 is valid; 2026-02-29 and 2027-02-29
  are not.
- DST boundaries for 2026, 2027 and 2028:
  - the minute before and the minute after each change, both ways
  - the ambiguous November hour reads as DST
  - local to std to local round trips over every hour of 2026

**Visit codes:**
- Encode and decode, the duration clamp to 126, and the 127 stuck code.

**Controller:**
- A counted visit is finalized on close with the right duration.
- A stuck-open door gives code 127.
- The dark flag is recorded.
- Visits are untimed until `set_clock`, then dated with the right times, including visits from
  before the set.
- Times stay correct across a `now_ms` wrap: feed `now_ms` values that pass through 2^32.
- A backwards `now_ms` adds 0.
- The histogram increments at the right local weekday and hour, across a DST change.
- The times-save flag is set at rollover with unsaved codes, not set at rollover without them, and
  set at 384.
- `clear_history` empties the buffers and raises `take_times_clear`.

**Commands:**
- `time` parsing:
  - valid input
  - Feb 30, year 2024, year 2056, 24:00, a missing minute, a single-digit minute, extra tokens
  - the PIN is required to set but not to read
  - the reply text
- `visits`: pages, formatting, the end-of-list reply, the untimed footer, NULL source.
- `when`: exact output for a fixture, `when 7`, `when all`, the start note, no clock, the
  empty-window reply, the worst-case size.
- `help` lists the new verbs. `status` shows the clock line and `unsaved: ... visit times`.

**Storage:**
- A version 2 HistoryStored round-trips, and a version 1 file is rejected.

**All existing tests keep passing.** Run `firmware/run_tests.sh`. Both boards must compile with
`firmware/build.sh`, plus the Sense FQBN `Seeeduino:nrf52:xiaonRF52840Sense`, with no new warnings
beyond the known newlib ones.

## Docs

- **README:**
  - Add the commands to the table.
  - Add a "Visit times" section covering:
    - setting the clock
    - automatic DST, and how to turn it off with `kUsDst`
    - a restart loses the clock, and `status` shows it
    - what each record holds
    - retention (the newest 1024-2048 visits, plus the lifetime hour and weekday counts)
    - `when all`
    - the wear note
  - Update the Visit history sentence that says the light has no calendar: the day records still
    carry no dates, but `visits` and `when` do.
  - Bench checklist: set the clock as the last step before sealing (after `history clear`), and
    set it again after any restart.
- **Do not edit `docs/build-guide.html`.** The controller updates it after merging another branch.
