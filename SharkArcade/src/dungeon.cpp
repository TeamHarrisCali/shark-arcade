// DUNGEON - a tiny turn-based roguelike.
// L / R turn, tap S = step forward (or attack what's in front). Find the stairs to go deeper.
#include "game.h"

using namespace disp;

namespace {

const int MW = 32, MH = 24;      // map size in tiles
const int VW = 16, VH = 10;      // visible tiles (4 px each), view starts at y = 8
enum Tile : uint8_t { WALL = 0, FLOOR, STAIRS, POTION, GOLD };

struct Mob { int8_t x, y; int8_t hp; uint8_t type; bool alive; };
struct MobType { const char* name; int8_t hp, atk, xp; };
const MobType TYPES[] = {{"RAT", 3, 1, 2}, {"BAT", 4, 2, 3}, {"GOBLIN", 6, 2, 5}, {"ORC", 9, 3, 8}, {"TROLL", 14, 4, 14}};

uint8_t map_[MH][MW];
bool seen[MH][MW];
Mob mobs[16];
int nMobs;
int px, py, pdir;  // dir: 0 right, 1 down, 2 left, 3 up
int hp, maxHp, atk, lvl, xp, gold, floorNo, kills;
char msg[24];
uint32_t msgUntil;
const int DX[] = {1, 0, -1, 0}, DY[] = {0, 1, 0, -1};

void say(const char* m) {
  strncpy(msg, m, sizeof(msg) - 1);
  msg[sizeof(msg) - 1] = 0;
  msgUntil = millis() + 1500;
}

bool walkable(int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH && map_[y][x] != WALL; }

int mobAt(int x, int y) {
  for (int i = 0; i < nMobs; i++)
    if (mobs[i].alive && mobs[i].x == x && mobs[i].y == y) return i;
  return -1;
}

void carve(int x0, int y0, int x1, int y1) {
  for (int x = min(x0, x1); x <= max(x0, x1); x++) map_[y0][x] = FLOOR;
  for (int y = min(y0, y1); y <= max(y0, y1); y++) map_[y][x1] = FLOOR;
}

void genFloor() {
  struct Room { int x, y, w, h; } rooms[8];
  int n = 0;
  memset(seen, 0, sizeof(seen));
  nMobs = 0;
  while (n < 3) {  // retry until the floor has at least 3 rooms
  memset(map_, WALL, sizeof(map_));
  n = 0;
  for (int tries = 0; tries < 200 && n < 8; tries++) {
    Room r = {rndRange(1, MW - 9), rndRange(1, MH - 7), rndRange(4, 8), rndRange(3, 5)};
    bool ok = true;
    for (int i = 0; i < n && ok; i++)
      if (r.x < rooms[i].x + rooms[i].w + 1 && r.x + r.w + 1 > rooms[i].x && r.y < rooms[i].y + rooms[i].h + 1 &&
          r.y + r.h + 1 > rooms[i].y)
        ok = false;
    if (!ok) continue;
    for (int y = r.y; y < r.y + r.h; y++)
      for (int x = r.x; x < r.x + r.w; x++) map_[y][x] = FLOOR;
    if (n > 0) {
      Room& p = rooms[n - 1];
      carve(p.x + p.w / 2, p.y + p.h / 2, r.x + r.w / 2, r.y + r.h / 2);
    }
    rooms[n++] = r;
  }
  }
  px = rooms[0].x + rooms[0].w / 2;
  py = rooms[0].y + rooms[0].h / 2;
  pdir = 0;
  Room& last = rooms[n - 1];
  map_[last.y + last.h / 2][last.x + last.w / 2] = STAIRS;

  auto randomFloorIn = [&](int roomFrom, int& x, int& y) {
    for (int t = 0; t < 50; t++) {
      Room& r = rooms[rndRange(roomFrom, n - 1)];
      x = rndRange(r.x, r.x + r.w - 1);
      y = rndRange(r.y, r.y + r.h - 1);
      if (map_[y][x] == FLOOR && !(x == px && y == py) && mobAt(x, y) < 0) return true;
    }
    return false;
  };
  nMobs = 0;
  int want = min(16, 3 + floorNo);
  for (int i = 0; i < want; i++) {
    int x, y;
    if (!randomFloorIn(1, x, y)) continue;
    int maxType = min(4, (floorNo + 1) / 2);
    uint8_t t = rndRange(0, maxType);
    mobs[nMobs++] = {(int8_t)x, (int8_t)y, (int8_t)(TYPES[t].hp + floorNo / 3), t, true};
  }
  for (int i = 0; i < 2; i++) {
    int x, y;
    if (randomFloorIn(0, x, y)) map_[y][x] = POTION;
  }
  for (int i = 0; i < 4; i++) {
    int x, y;
    if (randomFloorIn(0, x, y)) map_[y][x] = GOLD;
  }
}

void reveal() {
  for (int y = py - 4; y <= py + 4; y++)
    for (int x = px - 5; x <= px + 5; x++)
      if (x >= 0 && y >= 0 && x < MW && y < MH) seen[y][x] = true;
}

void mobsTurn() {
  for (int i = 0; i < nMobs; i++) {
    Mob& m = mobs[i];
    if (!m.alive) continue;
    int dx = px - m.x, dy = py - m.y;
    int dist = abs(dx) + abs(dy);
    if (dist == 1) {
      if (rnd() % 100 < 75) {
        int d = rndRange(1, TYPES[m.type].atk + floorNo / 4);
        hp -= d;
        char b[24];
        snprintf(b, sizeof(b), "%s HITS %d", TYPES[m.type].name, d);
        say(b);
      }
      continue;
    }
    if (dist > 7) continue;
    // step toward the player, trying the longer axis first
    int sx = dx > 0 ? 1 : dx < 0 ? -1 : 0, sy = dy > 0 ? 1 : dy < 0 ? -1 : 0;
    int tries[2][2] = {{sx, 0}, {0, sy}};
    if (abs(dy) > abs(dx)) { tries[0][0] = 0; tries[0][1] = sy; tries[1][0] = sx; tries[1][1] = 0; }
    for (auto& t : tries) {
      int nx = m.x + t[0], ny = m.y + t[1];
      if ((t[0] || t[1]) && walkable(nx, ny) && mobAt(nx, ny) < 0 && !(nx == px && ny == py)) {
        m.x = nx;
        m.y = ny;
        break;
      }
    }
  }
}

void drawTile(int sx, int sy, int x, int y) {
  uint8_t t = map_[y][x];
  switch (t) {
    case WALL:
      // only draw walls that touch a floor (keeps the screen readable)
      for (int k = 0; k < 4; k++) {
        int nx = x + DX[k], ny = y + DY[k];
        if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && map_[ny][nx] != WALL) { fillRect(sx, sy, 3, 3); break; }
      }
      break;
    case STAIRS: pixel(sx + 3, sy); hline(sx + 2, sy + 1, 2); hline(sx + 1, sy + 2, 3); hline(sx, sy + 3, 4); break;
    case POTION: pixel(sx + 1, sy); hline(sx, sy + 1, 3); pixel(sx + 1, sy + 2); break;
    case GOLD: pixel(sx + 1, sy); pixel(sx, sy + 1); pixel(sx + 2, sy + 1); pixel(sx + 1, sy + 2); break;
    default: break;
  }
}

}  // namespace

void runDungeon() {
  if (!titleCard("DUNGEON", "L/R TURN  S STEP", "FIND THE STAIRS")) return;
  for (;;) {
    hp = maxHp = 12; atk = 3; lvl = 1; xp = 0; gold = 0; floorNo = 1; kills = 0;
    msg[0] = 0;
    genFloor();
    reveal();
    say("FLOOR 1");
    for (;;) {
      in::update();
      if (quitHeld()) return;
      if (in::pressed(BL)) pdir = (pdir + 3) % 4;
      if (in::pressed(BR)) pdir = (pdir + 1) % 4;
      if (in::tapped(BS)) {
        int nx = px + DX[pdir], ny = py + DY[pdir];
        int mi = mobAt(nx, ny);
        bool acted = false;
        if (mi >= 0) {
          Mob& m = mobs[mi];
          int d = rndRange(1, atk);
          m.hp -= d;
          char b[24];
          if (m.hp <= 0) {
            m.alive = false;
            kills++;
            xp += TYPES[m.type].xp;
            snprintf(b, sizeof(b), "KILLED %s", TYPES[m.type].name);
            if (xp >= lvl * 10) {
              xp -= lvl * 10;
              lvl++;
              maxHp += 3;
              hp = maxHp;
              atk++;
              snprintf(b, sizeof(b), "LEVEL UP! LV%d", lvl);
            }
          } else snprintf(b, sizeof(b), "HIT %s %d", TYPES[m.type].name, d);
          say(b);
          acted = true;
        } else if (walkable(nx, ny)) {
          px = nx;
          py = ny;
          acted = true;
          uint8_t& t = map_[py][px];
          if (t == POTION) { hp = min(maxHp, hp + 6); t = FLOOR; say("POTION +6 HP"); }
          else if (t == GOLD) { int g = rndRange(3, 8 + floorNo * 2); gold += g; t = FLOOR; char b[16]; snprintf(b, sizeof(b), "+%d GOLD", g); say(b); }
          else if (t == STAIRS) {
            floorNo++;
            genFloor();
            char b[16];
            snprintf(b, sizeof(b), "FLOOR %d", floorNo);
            say(b);
            acted = false;  // monsters on the new floor don't get a free hit
          }
          reveal();
        }
        if (acted) mobsTurn();
      }

      // ---- draw
      clear();
      int camX = constrain(px - VW / 2, 0, MW - VW), camY = constrain(py - VH / 2, 0, MH - VH);
      for (int y = 0; y < VH; y++)
        for (int x = 0; x < VW; x++) {
          int mx = camX + x, my = camY + y;
          if (seen[my][mx]) drawTile(x * 4, 8 + y * 4, mx, my);
        }
      for (int i = 0; i < nMobs; i++) {
        Mob& m = mobs[i];
        if (!m.alive || abs(m.x - px) > 5 || abs(m.y - py) > 4) continue;
        int sx = (m.x - camX) * 4, sy = 8 + (m.y - camY) * 4;
        if (sx < 0 || sx > 60 || sy < 8) continue;
        pixel(sx, sy); pixel(sx + 3, sy); pixel(sx + 1, sy + 1); pixel(sx + 2, sy + 1);
        pixel(sx + 1, sy + 2); pixel(sx + 2, sy + 2); pixel(sx, sy + 3); pixel(sx + 3, sy + 3);
      }
      {
        int sx = (px - camX) * 4, sy = 8 + (py - camY) * 4;
        fillRect(sx + 1, sy + 1, 2, 2);  // body + a "nose" on the facing side
        if (pdir == 0) vline(sx + 3, sy + 1, 2);
        else if (pdir == 2) vline(sx, sy + 1, 2);
        else if (pdir == 1) hline(sx + 1, sy + 3, 2);
        else hline(sx + 1, sy, 2);
      }
      hline(0, 7, 64);
      char b[24];
      if (millis() < msgUntil) marqueeCentered(1, msg);
      else {
        // HP on the left, floor + gold on the right; the HP slot shrinks so they never touch
        char r[16];
        snprintf(r, sizeof(r), "F%d $%d", floorNo, gold);
        int rw = textWidth(r);
        snprintf(b, sizeof(b), "HP%d/%d", max(0, hp), maxHp);
        marquee(0, 1, 63 - rw - 4, b);
        textRight(63, 1, r);
      }
      show();

      if (hp <= 0) {
        delay(800);
        break;
      }
      delay(15);
    }
    int score = gold + floorNo * 50 + kills * 5;
    if (!gameOver("dungeon", score, false, "SCORE", "YOU DIED")) return;
  }
}
