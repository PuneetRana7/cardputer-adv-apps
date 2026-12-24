#include <unity.h>
#include <set>
#include <string>
#include <vector>
#include <deque>
#include <utility>
#include "lights.h"
#include "slide.h"
#include "hanoi.h"
#include "sokoban.h"
#include "codebreaker.h"
#include "echo.h"
#include "maze.h"
#include "safe.h"
#include "nonogram.h"
#include "pipes.h"
#include "mines.h"
#include "finale.h"
#include "progress.h"
using namespace pz;

void setUp() {}
void tearDown() {}

// ---- 1 lights
void test_lights_solvable_by_construction() {
  for (uint32_t s = 1; s <= 200; s++) {
    Rng r; r.seed(s);
    Lights l; l.generate(r);
    TEST_ASSERT_FALSE(l.solved());
    for (int i = 0; i < 25; i++) if (l.solution[i]) l.press(i % 5, i / 5);
    TEST_ASSERT_TRUE(l.solved());
  }
}
void test_lights_press_toggles_cross() {
  Lights l; memset(l.on, 0, sizeof l.on);
  l.press(0, 0);
  TEST_ASSERT_TRUE(l.on[0] && l.on[1] && l.on[5]);
  int n = 0; for (bool b : l.on) n += b;
  TEST_ASSERT_EQUAL(3, n);
  l.press(2, 2);
  n = 0; for (bool b : l.on) n += b;
  TEST_ASSERT_EQUAL(8, n);
}

// ---- 2 slide
void test_slide_generated_solvable_and_not_solved() {
  for (uint32_t s = 1; s <= 200; s++) {
    Rng r; r.seed(s);
    Slide p; p.generate(r);
    TEST_ASSERT_FALSE(p.solved());
    TEST_ASSERT_TRUE(p.solvable());
    int sum = 0; for (int i = 0; i < 16; i++) sum += p.t[i];
    TEST_ASSERT_EQUAL(120, sum);
  }
}
void test_slide_parity_detects_unsolvable() {
  Slide p; p.solvedState();
  TEST_ASSERT_TRUE(p.solvable());
  uint8_t a = p.t[0]; p.t[0] = p.t[1]; p.t[1] = a;  // swap two tiles
  TEST_ASSERT_FALSE(p.solvable());
}
void test_slide_tile_moves() {
  Slide p; p.solvedState();  // blank at bottom right
  TEST_ASSERT_TRUE(p.slideTile(RIGHT));   // tile 15 moves right into the blank
  TEST_ASSERT_EQUAL(0, p.t[14]);
  TEST_ASSERT_EQUAL(15, p.t[15]);
  TEST_ASSERT_EQUAL(1, p.moves);
  TEST_ASSERT_TRUE(p.slideTile(RIGHT));   // tile 14 follows
  TEST_ASSERT_EQUAL(14, p.t[14]);
  TEST_ASSERT_EQUAL(2, p.moves);
  Slide q; q.solvedState();
  TEST_ASSERT_FALSE(q.slideTile(LEFT));   // blank in the right column: nothing to push left
}

// ---- 3 hanoi
static void hanoiRec(Hanoi& h, int n, int f, int t, int v) {
  if (!n) return;
  hanoiRec(h, n - 1, f, v, t);
  TEST_ASSERT_TRUE(h.move(f, t));
  hanoiRec(h, n - 1, v, t, f);
}
void test_hanoi_optimal_solution() {
  Hanoi h; h.reset(4);
  hanoiRec(h, 4, 0, 2, 1);
  TEST_ASSERT_TRUE(h.solved());
  TEST_ASSERT_EQUAL(15, h.moves);
  TEST_ASSERT_EQUAL(h.minMoves(), h.moves);
}
void test_hanoi_rules() {
  Hanoi h; h.reset(4);
  TEST_ASSERT_FALSE(h.move(1, 2));   // empty source
  TEST_ASSERT_TRUE(h.move(0, 1));
  TEST_ASSERT_FALSE(h.move(0, 1));   // bigger on smaller
  TEST_ASSERT_FALSE(h.move(0, 0));
  TEST_ASSERT_EQUAL(1, h.moves);
}

// ---- 4 sokoban: BFS solver
static int sokoSolve(const Sokoban& s0) {
  typedef std::pair<int, std::string> Key;
  auto key = [](const Sokoban& s) {
    std::string k; k.push_back((char)s.px); k.push_back((char)s.py);
    for (int i = 0; i < Sokoban::MAXW * Sokoban::MAXH; i++) if (s.box[i]) k.push_back((char)i);
    return k;
  };
  std::set<std::string> seen; std::deque<std::pair<Sokoban, int>> q;
  q.push_back({s0, 0}); seen.insert(key(s0));
  while (!q.empty()) {
    auto cur = q.front(); q.pop_front();
    if (cur.first.solved()) return cur.second;
    for (int d = 0; d < 4; d++) {
      Sokoban n = cur.first;
      if (!n.move((Dir)d)) continue;
      std::string k = key(n);
      if (seen.insert(k).second) q.push_back({n, cur.second + 1});
    }
  }
  return -1;
}
void test_sokoban_level_solvable() {
  Sokoban s; s.load(SOKO_LEVEL, SOKO_ROWS);
  TEST_ASSERT_FALSE(s.solved());
  int n = sokoSolve(s);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_TRUE(n < 100);
}
void test_sokoban_undo_and_walls() {
  Sokoban s; s.load(SOKO_LEVEL, SOKO_ROWS);
  Sokoban orig = s;
  TEST_ASSERT_FALSE(s.move(UP));          // wall above the start
  TEST_ASSERT_TRUE(s.move(RIGHT));        // pushes the box
  TEST_ASSERT_EQUAL(1, s.pushes);
  TEST_ASSERT_TRUE(s.undo());
  TEST_ASSERT_EQUAL(orig.px, s.px);
  TEST_ASSERT_EQUAL(0, memcmp(orig.box, s.box, sizeof s.box));
  TEST_ASSERT_FALSE(s.undo());
}

// ---- 5 codebreaker
void test_codebreaker_score() {
  uint8_t s[4] = {1, 2, 3, 4}; int b, w;
  uint8_t g1[4] = {1, 2, 3, 4}; CodeBreaker::score(s, g1, b, w); TEST_ASSERT_EQUAL(4, b); TEST_ASSERT_EQUAL(0, w);
  uint8_t g2[4] = {4, 3, 2, 1}; CodeBreaker::score(s, g2, b, w); TEST_ASSERT_EQUAL(0, b); TEST_ASSERT_EQUAL(4, w);
  uint8_t g3[4] = {1, 1, 5, 5}; CodeBreaker::score(s, g3, b, w); TEST_ASSERT_EQUAL(1, b); TEST_ASSERT_EQUAL(0, w);
  uint8_t s2[4] = {1, 1, 2, 2}, g4[4] = {2, 1, 1, 3}; CodeBreaker::score(s2, g4, b, w);
  TEST_ASSERT_EQUAL(1, b); TEST_ASSERT_EQUAL(2, w);
}
void test_codebreaker_pipes() {
  Rng r; r.seed(5); CodeBreaker m; m.generate(r);
  uint8_t bad[4] = {0, 1, 1, 1}; TEST_ASSERT_FALSE(m.submit(bad));
  for (int i = 0; i < 7; i++) { uint8_t g[4] = {6, 6, 6, 6}; if (m.secret[0] == 6) g[0] = 5; m.submit(g); }
  TEST_ASSERT_TRUE(!m.won);
  TEST_ASSERT_TRUE(m.submit(m.secret));
  TEST_ASSERT_TRUE(m.won);
  TEST_ASSERT_FALSE(m.submit(m.secret));
}
void test_codebreaker_can_lose() {
  Rng r; r.seed(9); CodeBreaker m; m.generate(r);
  uint8_t g[4] = {1, 1, 1, 1};
  bool same = m.secret[0] == 1 && m.secret[1] == 1 && m.secret[2] == 1 && m.secret[3] == 1;
  if (same) g[0] = 2;
  for (int i = 0; i < 8; i++) m.submit(g);
  TEST_ASSERT_TRUE(m.lost());
}

// ---- 6 echo
void test_echo_rounds() {
  Rng r; r.seed(3); Echo s; s.start(r);
  for (int round = 1; round <= Echo::ROUNDS; round++) {
    TEST_ASSERT_EQUAL(round, s.len);
    Echo::Result res = Echo::OK;
    for (int i = 0; i < round; i++) res = s.input(s.seq[i]);
    TEST_ASSERT_EQUAL(round == Echo::ROUNDS ? Echo::WIN : Echo::ROUND_DONE, res);
  }
}
void test_echo_wrong_resets_position() {
  Rng r; r.seed(3); Echo s; s.start(r);
  s.input(s.seq[0]); s.input(s.seq[0]);  // round 2 (len 2) partially
  int wrong = (s.seq[0] + 1) & 3;
  TEST_ASSERT_EQUAL(Echo::WRONG, s.input(wrong));
  TEST_ASSERT_EQUAL(0, s.pos);
  TEST_ASSERT_TRUE(Echo::freq(0) < Echo::freq(3));
}

// ---- 7 maze
void test_maze_connected_many_seeds() {
  for (uint32_t sd = 1; sd <= 100; sd++) {
    Rng r; r.seed(sd); Maze m; m.generate(r);
    TEST_ASSERT_TRUE(m.connected());
    TEST_ASSERT_FALSE(m.hits(m.x, m.y));
  }
}
void test_maze_ball_never_escapes_or_enters_walls() {
  Rng r; r.seed(11); Maze m; m.generate(r);
  float dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
  for (int k = 0; k < 400; k++) {
    float* d = dirs[(k / 25) % 4];
    m.step(d[0], d[1], 0.02f);
    TEST_ASSERT_FALSE(m.hits(m.x, m.y));
    TEST_ASSERT_TRUE(m.x >= 0 && m.y >= 0 && m.x < Maze::BW * Maze::BLOCK && m.y < Maze::BH * Maze::BLOCK);
  }
}
void test_maze_follow_solution_reaches_goal() {
  Rng r; r.seed(21); Maze m; m.generate(r);
  // BFS path over blocks from start to goal, then steer a ball along block centres.
  const int W = Maze::BW, H = Maze::BH;
  std::vector<int> prev(W * H, -2); std::deque<int> q; q.push_back(1 * W + 1); prev[1 * W + 1] = -1;
  while (!q.empty()) {
    int c = q.front(); q.pop_front();
    int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; k++) {
      int nx = c % W + ox[k], ny = c / W + oy[k];
      if (m.isWall(nx, ny) || prev[ny * W + nx] != -2) continue;
      prev[ny * W + nx] = c; q.push_back(ny * W + nx);
    }
  }
  std::vector<int> path; for (int c = m.goalY * W + m.goalX; c != -1; c = prev[c]) path.push_back(c);
  size_t idx = path.size() - 1;
  for (int steps = 0; steps < 200000 && !m.reachedGoal(); steps++) {
    int c = path[idx];
    float tx = (c % W) * Maze::BLOCK + Maze::BLOCK / 2.f, ty = (c / W) * Maze::BLOCK + Maze::BLOCK / 2.f;
    float bx = m.x + Maze::BALL / 2.f, by = m.y + Maze::BALL / 2.f;
    if (idx > 0 && fabsf(tx - bx) < 1.5f && fabsf(ty - by) < 1.5f) idx--;
    c = path[idx];
    tx = (c % W) * Maze::BLOCK + Maze::BLOCK / 2.f; ty = (c / W) * Maze::BLOCK + Maze::BLOCK / 2.f;
    // PD controller towards the target block centre
    float ax = (tx - bx) * 0.05f - m.vx * 0.01f, ay = (ty - by) * 0.05f - m.vy * 0.01f;
    if (ax > 1) ax = 1; if (ax < -1) ax = -1; if (ay > 1) ay = 1; if (ay < -1) ay = -1;
    m.step(ax, ay, 0.01f);
  }
  TEST_ASSERT_TRUE(m.reachedGoal());
}

// ---- 8 safe
void test_safe_open_with_correct_sequence() {
  Rng r; r.seed(4); Safe s; s.generate(r);
  for (int st = 0; st < 3; st++) {
    float target = (float)s.code[st], d = target - s.pos;
    if (st % 2 == 0 && d < 0) d += Safe::MAXN;      // must arrive turning right
    if (st % 2 == 1 && d > 0) d -= Safe::MAXN;      // must arrive turning left
    s.rotate(d);
    TEST_ASSERT_TRUE(s.onCode());
    TEST_ASSERT_TRUE(s.press());
  }
  TEST_ASSERT_TRUE(s.open);
}
void test_safe_wrong_resets() {
  Rng r; r.seed(4); Safe s; s.generate(r);
  s.rotate((float)s.code[0]); TEST_ASSERT_TRUE(s.press());
  TEST_ASSERT_EQUAL(1, s.stage);
  s.rotate(1.f);                        // off the number
  TEST_ASSERT_FALSE(s.press());
  TEST_ASSERT_EQUAL(0, s.stage);
  TEST_ASSERT_EQUAL(1, s.fails);
}
void test_safe_wrong_direction_fails() {
  Rng r; r.seed(4); Safe s; s.generate(r);
  s.rotate(-(float)(Safe::MAXN - s.code[0]));  // arrive turning left, but stage 0 wants right
  TEST_ASSERT_TRUE(s.onCode());
  TEST_ASSERT_FALSE(s.press());
}
void test_safe_codes_spaced_and_ticks() {
  for (uint32_t sd = 1; sd < 100; sd++) {
    Rng r; r.seed(sd); Safe s; s.generate(r);
    for (int i = 0; i < 3; i++) TEST_ASSERT_TRUE(s.code[i] >= 5 && s.code[i] < 95);
    TEST_ASSERT_TRUE(abs(s.code[1] - s.code[0]) >= 15 && abs(s.code[2] - s.code[1]) >= 15);
  }
  Safe s; s.pos = 0; s.lastWhole = 0;
  TEST_ASSERT_EQUAL(1, s.rotate(1.f));
  TEST_ASSERT_EQUAL(0, s.rotate(0.2f));
}

// ---- 9 nonogram
static int nonoCount(const Nonogram& n, int y, uint8_t* rows, int limit) {
  if (y == 8) {
    Nonogram t; t.load(rows);
    for (int i = 0; i < 8; i++) {
      if (t.colN[i] != n.colN[i] || memcmp(t.colClue[i], n.colClue[i], n.colN[i])) return 0;
    }
    return 1;
  }
  int total = 0;
  for (int m = 0; m < 256 && total < limit; m++) {
    uint8_t line[8], out[5], cn;
    for (int x = 0; x < 8; x++) line[x] = (m >> (7 - x)) & 1;
    Nonogram::clueOf(line, out, cn);
    if (cn != n.rowN[y] || memcmp(out, n.rowClue[y], cn)) continue;
    rows[y] = m;
    total += nonoCount(n, y + 1, rows, limit - total);
  }
  return total;
}
void test_nonogram_unique_and_solved_by_picture() {
  Nonogram n; n.load(NONO_HEART);
  uint8_t rows[8] = {0};
  TEST_ASSERT_EQUAL(1, nonoCount(n, 0, rows, 5));
  TEST_ASSERT_FALSE(n.solved());
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) if ((NONO_HEART[y] >> (7 - x)) & 1) n.toggleFill(x, y);
  TEST_ASSERT_TRUE(n.solved());
  n.toggleFill(0, 0);
  TEST_ASSERT_FALSE(n.solved());
}
void test_nonogram_clues_and_marks() {
  Nonogram n; n.load(NONO_HEART);
  TEST_ASSERT_EQUAL(2, n.rowN[0]); TEST_ASSERT_EQUAL(2, n.rowClue[0][0]);
  TEST_ASSERT_EQUAL(1, n.rowN[7]); TEST_ASSERT_EQUAL(0, n.rowClue[7][0]);
  n.toggleMark(1, 1); TEST_ASSERT_EQUAL(2, n.cell[9]);
  n.toggleFill(1, 1); TEST_ASSERT_EQUAL(1, n.cell[9]);
}

// ---- 10 pipes: DFS solver (records the path of every colour)
typedef std::vector<int> Seq;
static bool pipesDfs(Pipes& f, Seq* p, int c, int cur) {
  if (c == Pipes::COLORS) {
    for (int i = 0; i < Pipes::CELLS; i++) if (f.owner[i] < 0) return false;
    return true;
  }
  int target = f.ends[c][1];
  int cx = cur % Pipes::N, cy = cur / Pipes::N;
  int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
  if (p[c].empty()) p[c].push_back(cur);
  for (int k = 0; k < 4; k++) {
    int x = cx + ox[k], y = cy + oy[k];
    if (x < 0 || y < 0 || x >= Pipes::N || y >= Pipes::N) continue;
    int t = y * Pipes::N + x;
    if (t == target) {
      p[c].push_back(t);
      if (pipesDfs(f, p, c + 1, c + 1 < Pipes::COLORS ? f.ends[c + 1][0] : 0)) return true;
      p[c].pop_back(); continue;
    }
    if (f.owner[t] >= 0) continue;
    f.owner[t] = c; p[c].push_back(t);
    if (pipesDfs(f, p, c, t)) return true;
    f.owner[t] = -1; p[c].pop_back();
  }
  if (p[c].size() == 1) p[c].clear();
  return false;
}
void test_pipes_level_solvable() {
  Pipes f; f.load(PIPES_LEVEL); Seq p[5];
  TEST_ASSERT_TRUE(pipesDfs(f, p, 0, f.ends[0][0]));
}
void test_pipes_drawing_rules() {
  Pipes f; f.load(PIPES_LEVEL);
  f.cursor = f.ends[3][0];  // colour 3 at 32 (2,5); other end 26 (2,4)
  f.press();
  TEST_ASSERT_EQUAL(3, f.active);
  TEST_ASSERT_TRUE(f.move(UP));
  TEST_ASSERT_TRUE(f.complete[3]);
  TEST_ASSERT_EQUAL(-1, f.active);
  // cannot walk onto another colour's endpoint
  f.cursor = f.ends[4][0]; f.press();       // 20 (2,3), colour 4
  TEST_ASSERT_FALSE(f.move(DOWN));          // 26 is colour 3's endpoint
  // step back erases
  TEST_ASSERT_TRUE(f.move(UP));
  TEST_ASSERT_EQUAL(2, f.plen[4]);
  TEST_ASSERT_TRUE(f.move(DOWN));
  TEST_ASSERT_EQUAL(1, f.plen[4]);
  TEST_ASSERT_EQUAL(-1, f.owner[14]);
}
void test_pipes_crossing_cuts_other_path() {
  Pipes f; f.load(PIPES_LEVEL);
  f.cursor = 20; f.press();                  // colour 4 from (2,3)
  f.move(LEFT); f.move(LEFT);                // 19, 18
  TEST_ASSERT_EQUAL(3, f.plen[4]);
  f.press();                                 // release
  f.cursor = f.ends[0][0]; f.press();        // colour 0 at 6 (0,1)
  f.move(DOWN); f.move(DOWN);                // 12, 18 -> cuts colour 4 at 18
  TEST_ASSERT_EQUAL(0, f.owner[18] == 0 ? 0 : 1);
  TEST_ASSERT_EQUAL(2, f.plen[4]);
}
void test_pipes_solution_via_ui_is_detected() {
  Pipes s; s.load(PIPES_LEVEL); Seq p[5];
  TEST_ASSERT_TRUE(pipesDfs(s, p, 0, s.ends[0][0]));
  Pipes f; f.load(PIPES_LEVEL);
  for (int c = 0; c < Pipes::COLORS; c++) {
    f.cursor = p[c][0]; f.press();
    TEST_ASSERT_EQUAL(c, f.active);
    for (size_t i = 1; i < p[c].size(); i++) {
      int cur = f.cursor, t = p[c][i], d = -1;
      for (int k = 0; k < 4; k++) if (cur % 6 + dx((Dir)k) == t % 6 && cur / 6 + dy((Dir)k) == t / 6) d = k;
      TEST_ASSERT_TRUE(d >= 0);
      TEST_ASSERT_TRUE(f.move((Dir)d));
    }
    TEST_ASSERT_TRUE(f.complete[c]);
  }
  TEST_ASSERT_TRUE(f.solved());
}

// ---- 11 mines
void test_mines_first_click_safe_and_counts() {
  for (uint32_t sd = 1; sd <= 300; sd++) {
    Mines m; m.reset(sd);
    int x = sd % 8, y = (sd / 8) % 8;
    m.reveal(x, y);
    TEST_ASSERT_FALSE(m.dead);
    int mc = 0; for (uint8_t v : m.mine) mc += v;
    TEST_ASSERT_EQUAL(Mines::MINES, mc);
    TEST_ASSERT_EQUAL(0, m.adj[y * 8 + x]);  // neighbours cleared, so zero and flood-filled
  }
}
void test_mines_win_and_lose() {
  Mines m; m.reset(7); m.reveal(0, 0);
  for (int i = 0; i < 64; i++) if (!m.mine[i]) m.reveal(i % 8, i / 8);
  TEST_ASSERT_TRUE(m.won());
  Mines d; d.reset(7); d.reveal(0, 0);
  for (int i = 0; i < 64; i++) if (d.mine[i]) { d.reveal(i % 8, i / 8); break; }
  TEST_ASSERT_TRUE(d.dead);
  TEST_ASSERT_FALSE(d.won());
}
void test_mines_flag_blocks_reveal() {
  Mines m; m.reset(3); m.reveal(4, 4);
  int fx = -1, fy = -1;
  for (int i = 0; i < 64; i++) if (!m.rev[i]) { fx = i % 8; fy = i / 8; break; }
  m.toggleFlag(fx, fy); m.reveal(fx, fy);
  TEST_ASSERT_EQUAL(0, m.rev[fy * 8 + fx]);
  TEST_ASSERT_EQUAL(1, m.flags());
  m.toggleFlag(fx, fy); TEST_ASSERT_EQUAL(0, m.flags());
}

// ---- 12 finale
void test_finale_morse() {
  auto enc = [](const char* w) { std::string s; for (const char* p = w; *p; p++) { s += morseOf(*p); s += ' '; } return s; };
  TEST_ASSERT_EQUAL_STRING(".--. .-. .. -- . ", enc("PRIME").c_str());
  TEST_ASSERT_EQUAL_STRING("....- ", enc("4").c_str());
  TEST_ASSERT_EQUAL_STRING("--... ", enc("7").c_str());
  TEST_ASSERT_EQUAL_STRING("", morseOf('!'));
}
void test_finale_answers() {
  TEST_ASSERT_TRUE(wordMatches("prime")); TEST_ASSERT_TRUE(wordMatches("PRIME"));
  TEST_ASSERT_FALSE(wordMatches("prim")); TEST_ASSERT_FALSE(wordMatches("prize"));
  TEST_ASSERT_TRUE(codeMatches("2 3 5 7 11 13"));
  TEST_ASSERT_TRUE(codeMatches("2,3,5,7,11,13"));
  TEST_ASSERT_FALSE(codeMatches("2 3 5 7 13 11"));
  TEST_ASSERT_FALSE(codeMatches("2 3 5 7 11"));
  TEST_ASSERT_FALSE(codeMatches("2 3 5 7 11 13 1"));
  TEST_ASSERT_FALSE(codeMatches(""));
}

// ---- menu / progress
void test_progress_unlock_and_best() {
  Progress p;
  TEST_ASSERT_TRUE(p.unlocked(0)); TEST_ASSERT_FALSE(p.unlocked(1));
  TEST_ASSERT_TRUE(p.complete(0, 5000));
  TEST_ASSERT_TRUE(p.unlocked(1)); TEST_ASSERT_FALSE(p.unlocked(2));
  TEST_ASSERT_FALSE(p.complete(0, 9000));
  TEST_ASSERT_EQUAL(5000, p.best[0]);
  TEST_ASSERT_TRUE(p.complete(0, 4000));
  TEST_ASSERT_EQUAL(1, p.completed());
  p.cheat = true; TEST_ASSERT_TRUE(p.unlocked(11)); TEST_ASSERT_FALSE(p.unlocked(12));
}
void test_progress_pack_roundtrip() {
  Progress p; p.complete(0, 1234); p.complete(1, 99);
  Saved s = pack(p); Progress q;
  TEST_ASSERT_TRUE(unpack(s, q));
  TEST_ASSERT_EQUAL(p.done, q.done); TEST_ASSERT_EQUAL(1234, q.best[0]);
  TEST_ASSERT_FALSE(q.cheat);
  s.ver = 7; TEST_ASSERT_FALSE(unpack(s, q));
  s.ver = 1; s.done = 0xFFFF; TEST_ASSERT_FALSE(unpack(s, q));
}
void test_cheat_code() {
  CheatMatcher c; bool hit = false;
  for (const char* p = "xxopopen"; *p; p++) hit = c.feed(*p) || hit;
  TEST_ASSERT_TRUE(hit);
  CheatMatcher d; hit = false;
  for (const char* p = "oepn"; *p; p++) hit = d.feed(*p) || hit;
  TEST_ASSERT_FALSE(hit);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_lights_solvable_by_construction); RUN_TEST(test_lights_press_toggles_cross);
  RUN_TEST(test_slide_generated_solvable_and_not_solved); RUN_TEST(test_slide_parity_detects_unsolvable); RUN_TEST(test_slide_tile_moves);
  RUN_TEST(test_hanoi_optimal_solution); RUN_TEST(test_hanoi_rules);
  RUN_TEST(test_sokoban_level_solvable); RUN_TEST(test_sokoban_undo_and_walls);
  RUN_TEST(test_codebreaker_score); RUN_TEST(test_codebreaker_pipes); RUN_TEST(test_codebreaker_can_lose);
  RUN_TEST(test_echo_rounds); RUN_TEST(test_echo_wrong_resets_position);
  RUN_TEST(test_maze_connected_many_seeds); RUN_TEST(test_maze_ball_never_escapes_or_enters_walls); RUN_TEST(test_maze_follow_solution_reaches_goal);
  RUN_TEST(test_safe_open_with_correct_sequence); RUN_TEST(test_safe_wrong_resets); RUN_TEST(test_safe_wrong_direction_fails); RUN_TEST(test_safe_codes_spaced_and_ticks);
  RUN_TEST(test_nonogram_unique_and_solved_by_picture); RUN_TEST(test_nonogram_clues_and_marks);
  RUN_TEST(test_pipes_level_solvable); RUN_TEST(test_pipes_drawing_rules); RUN_TEST(test_pipes_crossing_cuts_other_path); RUN_TEST(test_pipes_solution_via_ui_is_detected);
  RUN_TEST(test_mines_first_click_safe_and_counts); RUN_TEST(test_mines_win_and_lose); RUN_TEST(test_mines_flag_blocks_reveal);
  RUN_TEST(test_finale_morse); RUN_TEST(test_finale_answers);
  RUN_TEST(test_progress_unlock_and_best); RUN_TEST(test_progress_pack_roundtrip); RUN_TEST(test_cheat_code);
  return UNITY_END();
}
