#pragma once
#include "Config.h"

// The shared board always contains the public scores. Only the fetcher reads
// ahead via latest(). Network freshness and feed tracking stay current even
// while the score, clock, possession, rotation hints and final are held back.
// All calls on the shared board run under the existing global lock.
class BroadcastBuffer {
  struct Unchanged {
    void operator()(GameInfo&) const {}
  };
  struct Update {
    uint32_t at;
    char status[16];
    int16_t away, home, clock, priority;
    uint8_t index, period, possession, flags;

    void capture(const GameInfo& g, uint8_t i, uint32_t now) {
      at = now;
      index = i;
      copyStr(status, sizeof(status), g.statusText);
      away = g.league == L_PGA ? 0 : g.awayScore;
      home = g.league == L_PGA ? 0 : g.homeScore;
      clock = g.clockSec;
      priority = g.priority;
      period = g.period;
      possession = g.possessionSide;
      flags = g.state | (g.isHalftime << 2) | (g.inTimeout << 3) |
              (g.isCrunchTime << 4) | (g.isUpsetAlert << 5) | ((g.league == L_PGA) << 6) |
              ((g.league != L_PGA && g.confirmedTimeout) << 7);
    }

    bool matches(const Update& b) const {
      return away == b.away && home == b.home && clock == b.clock && priority == b.priority &&
             period == b.period && (golf() || possession == b.possession) && flags == b.flags && strEq(status, b.status);
    }

    bool golf() const { return flags & 64; }

    void apply(GameInfo& g, const GolfScores* standings) const {
      copyStr(g.statusText, sizeof(g.statusText), status);
      if (g.league == L_PGA) g.golf.scores = standings ? *standings : GolfScores{};
      else {
        g.awayScore = away;
        g.homeScore = home;
        g.possessionSide = possession;
      }
      g.clockSec = clock;
      g.priority = priority;
      g.period = period;
      g.state = (GameState)(flags & 3);
      g.isHalftime = flags & 4;
      g.inTimeout = flags & 8;
      if (g.league != L_PGA) g.confirmedTimeout = flags & 128;
      g.isCrunchTime = flags & 16;
      g.isUpsetAlert = flags & 32;
    }
  };

  // Four fast games at 4 s for 60 s leave room for 60 slower updates.
  // Use the possession byte as a slot for golf. Up to three tournaments,
  // two observations per minute, within the original 4 KB queue budget.
  static constexpr size_t capacity = 120;
  static constexpr size_t golfCapacity = 6;
  GolfScores leaderboards[golfCapacity];
  Update pending[capacity];
  size_t used = 0;

  const GolfScores* standings(const Update& p) const {
    return p.golf() ? &leaderboards[p.possession] : nullptr;
  }

  bool storeGolf(Update& next, const GolfScores& rows) {
    bool taken[golfCapacity] = {};
    for (size_t i = 0; i < used; ++i)
      if (pending[i].golf()) taken[pending[i].possession] = true;
    for (size_t i = 0; i < golfCapacity; ++i) {
      if (taken[i]) continue;
      next.possession = i;
      leaderboards[i] = rows;
      return true;
    }
    return false; // Never publish early during rapid manual refreshes.
  }

  const Update* newest(size_t index) const {
    for (size_t i = used; i > 0; --i)
      if (pending[i-1].index == index) return &pending[i-1];
    return nullptr;
  }

  void enqueue(const Update& next) {
    if (used == capacity) {
      // Under exceptional churn, drop an intermediate sample. Keep the
      // oldest and newest for every game, and never publish a sample early.
      static_assert(capacity > 2 * HARD_MAX_BOARD_GAMES, "need an intermediate sample");
      uint8_t counts[HARD_MAX_BOARD_GAMES] = {};
      for (const auto& p : pending) ++counts[p.index];
      for (size_t i = used; i > 0; --i) {
        if (counts[pending[i-1].index] < 3) continue;
        const auto owner = pending[i-1].index;
        size_t j = i - 1;
        do { --j; } while (pending[j].index != owner);
        memmove(pending+j, pending+j+1, (used-j-1) * sizeof(Update));
        --used;
        break;
      }
    }
    pending[used++] = next;
  }

  void accept(GameInfo& fresh, const GameInfo* old, size_t index, const BroadcastSettings& s, uint32_t now,
              bool immediateInitial = false) {
    if (old && strEmpty(fresh.broadcast)) copyStr(fresh.broadcast, sizeof(fresh.broadcast), old->broadcast);
    fresh.syncDelaySec = s.delayFor(fresh);
    fresh.syncing = fresh.finalPending = false;
    if (fresh.state == GS_PRE || (fresh.state == GS_FINAL && (!old || old->state == GS_FINAL))) return;
    const Update* queued = newest(index);
    if (!fresh.syncDelaySec && !queued) return;
    if (immediateInitial && !old && !queued) {
      // Fast boot: display the initial live score right away, then delay subsequent updates.
      fresh.lastScoreChangeMs = 0;
      fresh.scoredSide = 0;
      fresh.wentFinalMs = 0;
      return;
    }

    Update next, shown;
    // Count time already spent finishing a multi-league sweep. Never put a
    // cached correction ahead of an earlier sample for this same event.
    uint32_t at = fresh.observedMs ? fresh.observedMs : now;
    if (queued && (int32_t)(at - queued->at) < 0) at = now;
    next.capture(fresh, index, at);
    const bool waiting = !old || old->state == GS_PRE || old->syncing;
    if (old) shown.capture(*old, index, now);
    bool changed = queued ? !queued->matches(next) : (waiting || !shown.matches(next));
    if (fresh.league == L_PGA) {
      const auto& rows = fresh.golf.scores;
      const GolfScores* previous = queued ? standings(*queued) : old ? &old->golf.scores : nullptr;
      changed = changed || !previous || memcmp(previous, &rows, sizeof(rows)) != 0;
      if (changed) changed = storeGolf(next, rows);
    }
    if (changed) enqueue(next);

    fresh.finalPending = fresh.state == GS_FINAL;
    fresh.lastScoreChangeMs = old ? old->lastScoreChangeMs : 0;
    fresh.scoredSide = old ? old->scoredSide : 0;
    fresh.wentFinalMs = 0;
    if (waiting) {
      // Never use a newly discovered live score as the starting score.
      GameInfo placeholder;
      placeholder.state = GS_LIVE;
      copyStr(placeholder.statusText, sizeof(placeholder.statusText), "SYNCING");
      shown.capture(placeholder, index, now);
      fresh.syncing = true;
    }
    shown.apply(fresh, !waiting && fresh.league == L_PGA ? &old->golf.scores : nullptr);
  }

 public:
  // A timer can expire between polls. Queue only the change to the timeout
  // bit, preserving the newest feed state and its order in the delayed stream.
  void endTimeout(GameInfo& shown, size_t index, uint32_t at, bool lostCoverage) {
    if (lostCoverage) {
      // Return to the last public score without exposing any queued points.
      shown.confirmedTimeout = false;
      for (size_t i = 0; i < used; ++i)
        if (pending[i].index == index) pending[i].flags &= ~128;
      return;
    }
    Update stop;
    if (const Update* p = newest(index)) stop = *p;
    else stop.capture(shown, index, at);
    if (!(stop.flags & 128)) return;
    if ((int32_t)(at - stop.at) > 0) stop.at = at;
    stop.flags &= ~128;
    enqueue(stop);
  }

  GameInfo latest(const GameInfo& visible, size_t index) const {
    GameInfo raw = visible;
    if (const Update* p = newest(index)) p->apply(raw, standings(*p));
    raw.syncing = raw.finalPending = false;
    raw.syncDelaySec = 0;
    return raw;
  }

  void release(std::vector<GameInfo>& board, uint32_t now) {
    size_t keep = 0;
    for (size_t i = 0; i < used; ++i) {
      const Update& p = pending[i];
      GameInfo& g = board[p.index];
      if ((int32_t)(now - p.at) < (int32_t)g.syncDelaySec * 1000) {
        if (keep != i) pending[keep] = p;
        ++keep;
        continue;
      }
      if (g.league != L_PGA && !g.syncing && (p.away > g.awayScore || p.home > g.homeScore)) {
        g.lastScoreChangeMs = now ? now : 1;
        g.scoredSide = p.away > g.awayScore ? 1 : 2;
      }
      p.apply(g, standings(p));
      g.syncing = false;
      if (g.state == GS_FINAL) {
        g.wentFinalMs = now ? now : 1;
        g.finalPending = false;
      }
    }
    used = keep;
  }

  void configure(std::vector<GameInfo>& board, const BroadcastSettings& s, uint32_t now) {
    for (auto& g : board) g.syncDelaySec = s.delayFor(g);
    release(board, now);
  }

  template <typename Prepare = Unchanged>
  void focus(std::vector<GameInfo>& board, size_t i, GameInfo fresh, const BroadcastSettings& s, uint32_t now,
             Prepare prepare = Prepare()) {
    prepare(fresh);
    accept(fresh, &board[i], i, s, now);
    board[i] = fresh;
    release(board, now);
  }

  // Add one newly discovered game to the preallocated board. Existing delayed
  // samples keep their indices until publish() merges the completed sweep.
  bool appendNew(std::vector<GameInfo>& board, const GameInfo& fresh, const BroadcastSettings& s, uint32_t now,
                 bool immediateInitial = false) {
    if (board.size() >= HARD_MAX_BOARD_GAMES || board.size() == board.capacity()) return false;
    for (const auto& game : board)
      if (strEq(game.key, fresh.key)) return false;
    board.push_back(fresh);
    accept(board.back(), nullptr, board.size() - 1, s, now, immediateInitial);
    release(board, now);
    return true;
  }

  // Focus polls and interrupted sweeps may update a score, never membership
  // or order. A fast poll may have overtaken the sweep for the same game.
  // Run feed tracking only on observations that pass the same freshness gate.
  template <typename Prepare = Unchanged>
  bool refreshLive(std::vector<GameInfo>& board, const std::vector<GameInfo>& samples,
                   const BroadcastSettings& s, uint32_t now, Prepare prepare = Prepare()) {
    bool refreshed = false;
    for (const auto& fresh : samples) {
      if (fresh.state == GS_PRE) continue;
      for (size_t i = 0; i < board.size(); ++i) {
        const auto& old = board[i];
        if (!strEq(old.key, fresh.key)) continue;
        if ((old.state == GS_LIVE || old.state == GS_BREAK) && !old.finalPending &&
            (int32_t)(fresh.observedMs - old.observedMs) > 0) {
          focus(board, i, fresh, s, now, prepare);
          refreshed = true;
        }
        break;
      }
    }
    return refreshed;
  }

  void publish(std::vector<GameInfo>& board, std::vector<GameInfo>& incoming,
               const BroadcastSettings& s, uint32_t now, bool immediateInitial = false) {
    // Full sweeps may reorder or remove games. Rebind pending samples by
    // event key before reusing the incoming vector as the public board.
    if (incoming.size() > HARD_MAX_BOARD_GAMES) incoming.resize(HARD_MAX_BOARD_GAMES);
    int8_t previous[HARD_MAX_BOARD_GAMES], destination[HARD_MAX_BOARD_GAMES];
    memset(previous, -1, sizeof(previous));
    memset(destination, -1, sizeof(destination));
    for (size_t i = 0; i < incoming.size(); ++i) {
      for (size_t j = 0; j < board.size(); ++j) {
        if (!strEq(incoming[i].key, board[j].key)) continue;
        previous[i] = j;
        destination[j] = i;
        break;
      }
    }
    size_t keep = 0;
    for (size_t i = 0; i < used; ++i) {
      int dest = destination[pending[i].index];
      if (dest < 0) continue;
      pending[i].index = dest;
      pending[keep++] = pending[i];
    }
    used = keep;
    for (size_t i = 0; i < incoming.size(); ++i)
      accept(incoming[i], previous[i] < 0 ? nullptr : &board[previous[i]], i, s, now, immediateInitial);
    board = incoming;
    release(board, now);
    // The caller still needs feed state for boot polling and scheduling.
    for (size_t i = 0; i < incoming.size(); ++i) incoming[i] = latest(board[i], i);
  }
};
static_assert(sizeof(BroadcastBuffer) <= 4120, "broadcast queue RAM budget");
