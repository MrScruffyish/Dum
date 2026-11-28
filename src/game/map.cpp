// Dum - map utilities and dungeon generator (rooms + corridors + caves, Angband style).
#include "game/map.h"

#include <queue>

namespace {
// Wall and floor textures for each level theme: a primary and a secondary (variation).
struct ThemeDef { uint8_t wall, wall2, floor, floor2; };
const ThemeDef kThemes[THEME_COUNT] = {
    {WT_BRICK, WT_BRICK, FT_STONE, FT_TILES},   // STONE
    {WT_CAVE,  WT_CAVE,  FT_DIRT,  FT_STONE},   // CAVERN
    {WT_MOSS,  WT_BRICK, FT_STONE, FT_DIRT},    // RUINS
    {WT_WOOD,  WT_WOOD,  FT_WOOD,  FT_TILES},   // HALLS
    {WT_DARK,  WT_DARK,  FT_STONE, FT_STONE},   // DARK
    {WT_BLOOD, WT_DARK,  FT_TILES, FT_STONE},   // TEMPLE
    {WT_DARK,  WT_BRICK, FT_TILES, FT_STONE},   // CRYPT
};

// Stable per-tile choice for quiet scenery variants. This is not part of the RNG stream, so
// adding accents never changes level layout, monsters or loot for an existing seed.
uint32_t tileHash(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ seed * 83492791u;
    h ^= h >> 16; h *= 0x7feb352du;
    h ^= h >> 15; h *= 0x846ca68bu;
    return h ^ (h >> 16);
}
}  // namespace

const char* levelThemeName(int theme) {
    static const char* n[THEME_COUNT] = {"built of stone", "a natural cavern", "mossy ruins",
                                         "a wooden hall", "bare, dark stone", "a blood-stained temple", "a catacomb"};
    return theme >= 0 && theme < THEME_COUNT ? n[theme] : "built of stone";
}

void Map::resize(int w_, int h_) {
    w = w_;
    h = h_;
    tiles.assign(w * h, T_ROCK);
    flags.assign(w * h, 0);
    wallTex.assign(w * h, WT_BRICK);
    floorTex.assign(w * h, FT_STONE);
    rooms.clear();
}

bool Map::los(Vec2 a, Vec2 b) const {
    Vec2 d = b - a;
    float L = d.len();
    if (L < 1e-4f) return true;
    int steps = (int)(L / 0.15f) + 1;
    int ax = (int)std::floor(a.x), ay = (int)std::floor(a.y);
    int bx = (int)std::floor(b.x), by = (int)std::floor(b.y);
    for (int i = 1; i < steps; i++) {
        Vec2 p = a + d * ((float)i / steps);
        int x = (int)std::floor(p.x), y = (int)std::floor(p.y);
        if ((x == ax && y == ay) || (x == bx && y == by)) continue;
        if (opaque(x, y)) return false;
    }
    return true;
}

bool Map::circleFree(Vec2 p, float r) const {
    int x0 = (int)std::floor(p.x - r), x1 = (int)std::floor(p.x + r);
    int y0 = (int)std::floor(p.y - r), y1 = (int)std::floor(p.y + r);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (solid(x, y)) return false;
    return true;
}

bool Map::moveCircle(Vec2& pos, Vec2 delta, float r) const {
    bool free = true;
    // Sub-step so fast movement can't tunnel through walls.
    int steps = (int)(delta.len() / 0.25f) + 1;
    Vec2 step = delta * (1.0f / steps);
    for (int i = 0; i < steps; i++) {
        Vec2 nx{pos.x + step.x, pos.y};
        if (circleFree(nx, r)) pos.x = nx.x; else free = false;
        Vec2 ny{pos.x, pos.y + step.y};
        if (circleFree(ny, r)) pos.y = ny.y; else free = false;
    }
    return free;
}

void Map::serialize(Writer& wr, bool hideSecrets) const {
    wr.u16((uint16_t)w);
    wr.u16((uint16_t)h);
    wr.u8((uint8_t)depth);
    wr.u32(seed);
    wr.u16((uint16_t)startX); wr.u16((uint16_t)startY);
    for (int i = 0; i < w * h; i++) {
        uint8_t t = tiles[i];
        if (hideSecrets && (t == T_DOOR_SECRET || t == T_DOOR_TIMED)) t = T_WALL;
        wr.u8(t);
    }
    for (int i = 0; i < w * h; i++) wr.u8(flags[i] & (F_LIT | F_ROOM | F_CORRIDOR | F_OUTDOOR));
    for (int i = 0; i < w * h; i++) wr.u8((uint8_t)(wallTex[i] | (floorTex[i] << 4)));
}

bool Map::deserialize(Reader& r) {
    int nw = r.u16(), nh = r.u16();
    if (!r.ok || nw <= 0 || nh <= 0 || nw > 512 || nh > 512) return false;
    resize(nw, nh);
    depth = r.u8();
    seed = r.u32();
    startX = r.u16(); startY = r.u16();
    for (int i = 0; i < w * h; i++) tiles[i] = r.u8();
    for (int i = 0; i < w * h; i++) flags[i] = r.u8();
    for (int i = 0; i < w * h; i++) { uint8_t t = r.u8(); wallTex[i] = t & 15; floorTex[i] = t >> 4; }
    return r.ok;
}

// ---------------------------------------------------------------------------
// Generator
// ---------------------------------------------------------------------------
namespace {

struct Gen {
    Map& m;
    Rng rng;
    int depth;
    float danger;              // difficulty multiplier for traps, hazards, trapdoors and vaults
    LevelTheme theme;          // the level-wide look
    std::vector<int> roomId;   // -1 = none

    Gen(Map& map, uint32_t seed, int d, float dg) : m(map), rng(seed), depth(d), danger(dg) {
        theme = pickTheme();
        m.theme = (uint8_t)theme;
    }

    // A look that fits the depth: shallower levels are more varied, deep ones dark and bloody.
    LevelTheme pickTheme() {
        static const LevelTheme shallow[] = {THEME_STONE, THEME_CAVERN, THEME_RUINS, THEME_HALLS};
        static const LevelTheme mid[] = {THEME_STONE, THEME_CAVERN, THEME_RUINS, THEME_DARK, THEME_CRYPT};
        static const LevelTheme deep[] = {THEME_DARK, THEME_TEMPLE, THEME_CRYPT, THEME_CAVERN, THEME_STONE};
        if (depth <= 2) return shallow[rng.range(0, 3)];
        if (depth <= 5) return mid[rng.range(0, 4)];
        return deep[rng.range(0, 4)];
    }

    // Scale a percentage chance by the danger multiplier, kept in 0..100.
    int dangerPct(int base) const { return std::max(0, std::min(100, (int)std::lround(base * danger))); }

    bool isFloorish(int x, int y) const {
        uint8_t t = m.at(x, y);
        return !Map::tileSolid(t) || Map::tileIsDoor(t) || t == T_DOOR_SECRET;
    }

    bool areaFree(int x, int y, int w, int h) const {
        for (int j = y - 2; j < y + h + 2; j++)
            for (int i = x - 2; i < x + w + 2; i++) {
                if (i < 1 || j < 1 || i >= m.w - 1 || j >= m.h - 1) return false;
                if (m.at(i, j) != T_ROCK) return false;
            }
        return true;
    }

    void carveFloor(int x, int y, int room, uint8_t extraFlags, uint8_t ftex) {
        if (x < 1 || y < 1 || x >= m.w - 1 || y >= m.h - 1) return;
        m.set(x, y, T_FLOOR);
        m.flags[y * m.w + x] |= extraFlags;
        m.floorTex[y * m.w + x] = accentFloor(ftex, x, y);
        if (room >= 0) roomId[y * m.w + x] = room;
    }

    uint8_t themeWall() {
        const ThemeDef& t = kThemes[theme];
        return rng.chance(75) ? t.wall : t.wall2;
    }

    uint8_t themeFloor() {
        const ThemeDef& t = kThemes[theme];
        return rng.chance(80) ? t.floor : t.floor2;
    }

    // Quiet, deterministic scenery variants. They are still ordinary wall/floor art: no tile
    // changes, no pickup silhouettes, and nothing that suggests a hidden door or an item.
    uint8_t accentWall(uint8_t base, int x, int y) const {
        if (base == WT_WOOD || base >= WT_COUNT) return base;
        uint32_t r = tileHash(x, y, m.seed ^ 0x51D0u) % 100;
        if (base == WT_CAVE) return r < 7 ? (uint8_t)WT_SEEP : base;
        return r < 6 ? (uint8_t)WT_WORN : (r < 10 ? (uint8_t)WT_SEEP : base);
    }

    uint8_t accentFloor(uint8_t base, int x, int y) const {
        if (base == FT_WOOD || base == FT_GRASS || base == FT_ASH || base == FT_STAIN || base >= FT_COUNT) return base;
        uint32_t r = tileHash(x, y, m.seed ^ 0xA17Cu) % 100;
        if (base == FT_DIRT) return r < 5 ? (uint8_t)FT_DUST : base;
        return r < 5 ? (uint8_t)FT_CRACKED : (r < 9 ? (uint8_t)FT_DUST : base);
    }

    bool placeRoom() {
        // Room shapes: mostly round (ovals, rounded rectangles, octagons), some plain
        // rectangles and crosses, and caves.
        int kind = rng.range(0, 99);
        enum { OVAL, ROUNDED, OCTAGON, RECT, CROSS, CAVE } shape =
            kind < 28 ? OVAL : kind < 56 ? ROUNDED : kind < 70 ? OCTAGON : kind < 80 ? RECT : kind < 86 ? CROSS : CAVE;
        int w = rng.range(5, 11), h = rng.range(5, 9);
        if (shape == OVAL || shape == CAVE) { w = rng.range(7, 13); h = rng.range(6, 11); }
        int x = rng.range(2, m.w - w - 3), y = rng.range(2, m.h - h - 3);
        if (!areaFree(x, y, w, h)) return false;

        Room r{x, y, w, h, rng.chance(std::max(10, 85 - depth * 12))};
        int id = (int)m.rooms.size();
        uint8_t fl = F_ROOM | (r.lit ? F_LIT : 0);
        uint8_t wt = themeWall();
        uint8_t ft = themeFloor();

        auto mark = [&](int i, int j) { carveFloor(i, j, id, fl, ft); };
        if (shape == RECT) {  // rectangle, maybe with pillars
            for (int j = y; j < y + h; j++)
                for (int i = x; i < x + w; i++) mark(i, j);
            if (w >= 7 && h >= 7 && rng.chance(35)) {
                for (int j = y + 2; j < y + h - 2; j += 3)
                    for (int i = x + 2; i < x + w - 2; i += 3) m.set(i, j, T_WALL);
            }
        } else if (shape == ROUNDED) {  // rectangle with round corners
            float rad = std::max(1.5f, std::min(w, h) / 2.6f);
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++) {
                    float px = i + 0.5f, py = j + 0.5f;
                    float cx = clampf(px, rad, w - rad), cy = clampf(py, rad, h - rad);
                    if ((px - cx) * (px - cx) + (py - cy) * (py - cy) <= rad * rad + 0.1f) mark(x + i, y + j);
                }
            if (w >= 9 && h >= 7 && rng.chance(25)) m.set(x + w / 2, y + h / 2, T_WALL);  // central pillar
        } else if (shape == OCTAGON) {  // corners cut diagonally
            int cut = std::max(1, std::min(w, h) / 3);
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++)
                    if (std::min(i, w - 1 - i) + std::min(j, h - 1 - j) >= cut) mark(x + i, y + j);
        } else if (shape == CROSS) {
            int hw = std::max(1, w / 4), hh = std::max(1, h / 4);
            for (int j = y; j < y + h; j++)
                for (int i = x; i < x + w; i++)
                    if ((i >= x + hw && i < x + w - hw) || (j >= y + hh && j < y + h - hh)) mark(i, j);
        } else if (shape == OVAL) {
            float cx = x + w / 2.0f, cy = y + h / 2.0f, rx = w / 2.0f, ry = h / 2.0f;
            for (int j = y; j < y + h; j++)
                for (int i = x; i < x + w; i++) {
                    float dx = (i + 0.5f - cx) / rx, dy = (j + 0.5f - cy) / ry;
                    if (dx * dx + dy * dy <= 1.08f) mark(i, j);
                }
        } else {  // cave blob via cellular automaton
            std::vector<uint8_t> c(w * h);
            for (auto& v : c) v = rng.chance(58);
            for (int it = 0; it < 4; it++) {
                std::vector<uint8_t> n(w * h);
                for (int j = 0; j < h; j++)
                    for (int i = 0; i < w; i++) {
                        int cnt = 0;
                        for (int dj = -1; dj <= 1; dj++)
                            for (int di = -1; di <= 1; di++) {
                                int a = i + di, b = j + dj;
                                if (a < 0 || b < 0 || a >= w || b >= h) continue;
                                cnt += c[b * w + a];
                            }
                        n[j * w + i] = cnt >= 5;
                    }
                c.swap(n);
            }
            // Always keep the center open so corridors can connect.
            for (int j = h / 2 - 1; j <= h / 2 + 1; j++)
                for (int i = w / 2 - 1; i <= w / 2 + 1; i++) c[j * w + i] = 1;
            // Keep only the part connected to the center.
            std::vector<uint8_t> keep(w * h);
            std::queue<std::pair<int, int>> q;
            q.push({w / 2, h / 2});
            keep[(h / 2) * w + w / 2] = 1;
            while (!q.empty()) {
                auto [i, j] = q.front();
                q.pop();
                const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; k++) {
                    int a = i + dx[k], b = j + dy[k];
                    if (a < 0 || b < 0 || a >= w || b >= h || keep[b * w + a] || !c[b * w + a]) continue;
                    keep[b * w + a] = 1;
                    q.push({a, b});
                }
            }
            wt = WT_CAVE;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++)
                    if (keep[j * w + i]) carveFloor(x + i, y + j, id, fl, FT_DIRT);
            r.lit = false;
        }
        // Theme the walls around this room.
        for (int j = y - 1; j <= y + h; j++)
            for (int i = x - 1; i <= x + w; i++)
                if (m.inside(i, j)) m.wallTex[j * m.w + i] = accentWall(wt, i, j);
        m.rooms.push_back(r);
        return true;
    }

    // Find a floor tile of a room close to its center.
    void roomAnchor(const Room& r, int& ox, int& oy) {
        ox = r.cx(); oy = r.cy();
        for (int rad = 0; rad < 8; rad++)
            for (int j = r.cy() - rad; j <= r.cy() + rad; j++)
                for (int i = r.cx() - rad; i <= r.cx() + rad; i++)
                    if (m.at(i, j) == T_FLOOR && (m.flag(i, j) & F_ROOM)) { ox = i; oy = j; return; }
    }

    void tunnel(int x0, int y0, int x1, int y1) {
        int x = x0, y = y0;
        bool horizFirst = rng.chance(50);
        int guard = 0;
        auto step = [&](int nx, int ny) {
            x = nx; y = ny;
            if (m.at(x, y) == T_ROCK) carveFloor(x, y, -1, F_CORRIDOR, FT_STONE);
            else if (m.at(x, y) == T_WALL && !(m.flag(x, y) & F_ROOM)) carveFloor(x, y, -1, F_CORRIDOR, FT_STONE);
        };
        // Occasionally wiggle to make corridors less straight.
        while ((x != x1 || y != y1) && guard++ < 1000) {
            bool moveH = horizFirst ? (x != x1) : (y == y1);
            if (rng.chance(12)) moveH = !moveH;
            if (moveH && x != x1) step(x + (x1 > x ? 1 : -1), y);
            else if (y != y1) step(x, y + (y1 > y ? 1 : -1));
            else step(x + (x1 > x ? 1 : -1), y);
        }
    }

    void placeDoors() {
        std::vector<std::pair<int, int>> placed;
        for (int y = 1; y < m.h - 1; y++)
            for (int x = 1; x < m.w - 1; x++) {
                if (m.at(x, y) != T_FLOOR || !(m.flag(x, y) & F_CORRIDOR)) continue;
                bool horiz = Map::tileSolid(m.at(x, y - 1)) && Map::tileSolid(m.at(x, y + 1)) &&
                             !Map::tileSolid(m.at(x - 1, y)) && !Map::tileSolid(m.at(x + 1, y));
                bool vert = Map::tileSolid(m.at(x - 1, y)) && Map::tileSolid(m.at(x + 1, y)) &&
                            !Map::tileSolid(m.at(x, y - 1)) && !Map::tileSolid(m.at(x, y + 1));
                if (!horiz && !vert) continue;
                // One side must be a room.
                bool roomSide = horiz ? ((m.flag(x - 1, y) | m.flag(x + 1, y)) & F_ROOM)
                                      : ((m.flag(x, y - 1) | m.flag(x, y + 1)) & F_ROOM);
                if (!roomSide) continue;
                bool near = false;
                for (auto& p : placed)
                    if (std::abs(p.first - x) <= 1 && std::abs(p.second - y) <= 1) near = true;
                if (near || !rng.chance(70)) continue;
                int r = rng.range(0, 99);
                int lockedPct = dangerPct(std::min(25, 6 + depth * 2));
                uint8_t t = r < lockedPct ? T_DOOR_LOCKED : (r < lockedPct + 12 ? T_DOOR_SECRET : (r < 85 ? T_DOOR : T_DOOR_OPEN));
                m.set(x, y, t);
                m.wallTex[y * m.w + x] = m.wallTex[(y + (horiz ? 1 : 0)) * m.w + x + (horiz ? 0 : 1)];
                placed.push_back({x, y});
            }
    }

    // Vaults: a dead-end room (one way in) gets a door with a coloured lock. The server puts
    // the key somewhere reachable without it, and treasure chests inside.
    bool deadEndEntry(int r, int& ex, int& ey) const {
        std::vector<std::pair<int, int>> entries;
        for (int y = 1; y < m.h - 1; y++)
            for (int x = 1; x < m.w - 1; x++) {
                // (doors, secret doors and rubble are ways in too)
                if (roomId[y * m.w + x] == r || m.at(x, y) == T_ROCK || m.at(x, y) == T_WALL) continue;
                const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; k++)
                    if (roomId[(y + dy[k]) * m.w + x + dx[k]] == r) { entries.push_back({x, y}); break; }
            }
        if (entries.size() != 1) return false;
        int x = entries[0].first, y = entries[0].second;
        bool horiz = Map::tileSolid(m.at(x, y - 1)) && Map::tileSolid(m.at(x, y + 1));
        bool vert = Map::tileSolid(m.at(x - 1, y)) && Map::tileSolid(m.at(x + 1, y));
        if (!horiz && !vert) return false;   // must be a doorway
        // There must be a real way onward outside the room: open floor (or an open door), not
        // just another closed door, so a vault door is never stacked directly behind one.
        bool onward = false;
        const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            int nx = x + ox[k], ny = y + oy[k];
            if (!m.inside(nx, ny) || roomId[ny * m.w + nx] == r) continue;
            if (!Map::tileSolid(m.at(nx, ny))) { onward = true; break; }
        }
        if (!onward) return false;
        ex = x; ey = y;
        return true;
    }

    void placeVaults() {
        if (depth < 2 || !rng.chance(dangerPct(std::min(75, 35 + depth * 5)))) return;
        int want = 1;
        if (depth >= 6 && rng.chance(dangerPct(35))) want = 2;
        if (want == 2 && danger >= 1.8f && rng.chance(dangerPct(35))) want = 3;
        int made = 0;
        int color = rng.range(0, KEY_COUNT - 1);
        std::vector<int> order(m.rooms.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
        for (size_t i = order.size(); i > 1; i--) std::swap(order[i - 1], order[rng.range(0, (int)i - 1)]);
        for (int r : order) {
            if (made >= want) break;
            // Never the rooms with the stairs.
            int sr = roomId[m.startY * m.w + m.startX], dr = roomId[m.downY * m.w + m.downX];
            if (r == sr || r == dr || m.rooms[r].special != ROOM_NONE) continue;
            int x, y;
            if (!deadEndEntry(r, x, y)) continue;
            m.set(x, y, T_DOOR_KEY);
            m.wallTex[y * m.w + x] = (uint8_t)(8 + (color + made) % KEY_COUNT);   // see keyDoorColor()
            made++;
        }
    }

    // A lever on the wall just outside a dead-end room, linked to a door that blends into
    // the wall until pulled. The server places treasure behind it and runs the close timer.
    void placeLeverVault() {
        if (depth < 2 || !rng.chance(dangerPct(std::min(80, 30 + depth * 4)))) return;
        std::vector<int> order(m.rooms.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
        for (size_t i = order.size(); i > 1; i--) std::swap(order[i - 1], order[rng.range(0, (int)i - 1)]);
        for (int r : order) {
            int sr = roomId[m.startY * m.w + m.startX], dr = roomId[m.downY * m.w + m.downX];
            if (r == sr || r == dr || m.rooms[r].special != ROOM_NONE) continue;
            int ex, ey;
            if (!deadEndEntry(r, ex, ey)) continue;
            uint8_t entry = m.at(ex, ey);
            if (entry != T_FLOOR && entry != T_DOOR) continue;   // don't take over a key/secret door
            // The lever must be reachable from the stairs without going through the hidden
            // door, otherwise it could be sealed inside another dead end.
            std::vector<int> d = distances(m.startX, m.startY, ey * m.w + ex);
            // Find a wall lever on a walkable tile outside the vault, as close to the doorway
            // as possible. The lever must never end up locked behind its own door.
            int bx = -1, by = -1, best = 1 << 30;
            for (int y = ey - 8; y <= ey + 8; y++)
                for (int x = ex - 8; x <= ex + 8; x++) {
                    if (!m.inside(x, y) || m.at(x, y) != T_WALL) continue;
                    if (std::abs(x - ex) + std::abs(y - ey) > 8) continue;
                    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
                    for (int k = 0; k < 4; k++) {
                        int nx = x + dx[k], ny = y + dy[k];
                        if (!m.inside(nx, ny) || m.at(nx, ny) != T_FLOOR || roomId[ny * m.w + nx] == r) continue;
                        if (d[ny * m.w + nx] < 0) continue;   // reachable from the stairs, outside the door
                        int score = std::abs(x - ex) + std::abs(y - ey) + d[ny * m.w + nx] / 4;
                        if (score < best) { best = score; bx = x; by = y; }
                    }
                }
            if (bx < 0) continue;
            // Blend the closed door into the wall it replaces, whatever the room theme.
            const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                int nx = ex + ox[k], ny = ey + oy[k];
                if (m.inside(nx, ny) && (m.at(nx, ny) == T_WALL || m.at(nx, ny) == T_ROCK)) {
                    m.wallTex[ey * m.w + ex] = m.wallTex[ny * m.w + nx];
                    break;
                }
            }
            m.set(ex, ey, T_DOOR_TIMED);   // hidden: looks like the surrounding wall
            m.set(bx, by, T_LEVER);
            return;
        }
    }

    void placeTrapdoors() {
        if (depth < 2 || !rng.chance(dangerPct(std::min(60, 25 + depth * 3)))) return;
        int want = 1;
        if (depth >= 8 && rng.chance(dangerPct(25))) want = 2;
        if (want == 2 && danger >= 1.8f && rng.chance(dangerPct(25))) want = 3;
        // Reachable from the stairs without a coloured key or the hidden lever door, so a
        // trapdoor never sits inside a vault that the party has not opened yet.
        std::vector<int> d(m.w * m.h, -1);
        std::queue<int> q;
        d[m.startY * m.w + m.startX] = 0;
        q.push(m.startY * m.w + m.startX);
        while (!q.empty()) {
            int c = q.front();
            q.pop();
            int x = c % m.w, y = c / m.w;
            const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                int nx = x + ox[k], ny = y + oy[k];
                if (!m.inside(nx, ny)) continue;
                int idx = ny * m.w + nx;
                if (d[idx] >= 0) continue;
                uint8_t t = m.at(nx, ny);
                if (t == T_ROCK || t == T_WALL || t == T_LEVER || t == T_DOOR_KEY || t == T_DOOR_TIMED) continue;
                d[idx] = d[c] + 1;
                q.push(idx);
            }
        }
        auto near = [](int x, int y, int tx, int ty, int r) {
            return std::abs(x - tx) <= r && std::abs(y - ty) <= r;
        };
        int made = 0;
        for (int tries = 0; tries < 500 && made < want; tries++) {
            int x = rng.range(2, m.w - 3), y = rng.range(2, m.h - 3);
            if (m.at(x, y) != T_FLOOR || !(m.flag(x, y) & F_ROOM)) continue;
            if (d[y * m.w + x] < 6) continue;   // keep the arrival room clear
            if (near(x, y, m.startX, m.startY, 4) || near(x, y, m.downX, m.downY, 4)) continue;
            bool busy = false;
            for (int yy = y - 1; yy <= y + 1 && !busy; yy++)
                for (int xx = x - 1; xx <= x + 1; xx++) {
                    uint8_t t = m.at(xx, yy);
                    if (Map::tileIsDoor(t) || t == T_DOOR_KEY || t == T_DOOR_SECRET || t == T_DOOR_TIMED || t == T_LEVER ||
                        t == T_STAIRS_DOWN || t == T_STAIRS_UP || t == T_TRAPDOOR) {
                        busy = true;
                        break;
                    }
                }
            if (busy) continue;
            m.set(x, y, T_TRAPDOOR);
            made++;
        }
    }

    // Faint ground detail: ash and old stains. These only change the floor picture. The tile,
    // its collision, its hints and its save bytes are otherwise untouched, so nothing here can
    // be mistaken for an item or a door, or picked up.
    void placeScenery() {
        if (depth <= 0) return;
        for (int y = 1; y < m.h - 1; y++)
            for (int x = 1; x < m.w - 1; x++) {
                int idx = y * m.w + x;
                if (m.at(x, y) != T_FLOOR || Map::tileHazard(m.at(x, y)) || (m.flags[idx] & F_OUTDOOR)) continue;
                uint32_t r = tileHash(x, y, m.seed ^ 0x5C3Eu) % 1000;
                if (r < 7) m.floorTex[idx] = FT_ASH;         // a few cold ashes
                else if (r < 11) m.floorTex[idx] = FT_STAIN; // fewer old, diffuse stains
            }
    }

    void placeRubble() {
        for (int y = 1; y < m.h - 1; y++)
            for (int x = 1; x < m.w - 1; x++)
                if (m.at(x, y) == T_FLOOR && (m.flag(x, y) & F_CORRIDOR) && rng.chance(1))
                    m.set(x, y, T_RUBBLE);
    }

    // A few static patches of dangerous floor. They are rare: most levels have none, and no
    // level gets more than a couple (a little more on harder difficulties). Patches are small,
    // walkable blobs in rooms (now and then a corridor), never on or next to the stairs or a
    // doorway.
    void placeHazards() {
        if (depth < 2) return;
        static const uint8_t kinds[6] = {T_POISON, T_SHARDS, T_GAS, T_LAVA, T_FIRE, T_ICE};
        int count = rng.chance(dangerPct(std::min(55, 22 + depth * 3))) ? 1 : 0;
        if (count && depth >= 7 && rng.chance(dangerPct(25))) count = 2;
        if (count == 2 && danger >= 1.8f && rng.chance(dangerPct(25))) count = 3;
        for (int p = 0; p < count; p++) {
            uint8_t kind = kinds[rng.range(0, 5)];
            int rad = rng.chance(30) ? 2 : 1;
            for (int tries = 0; tries < 120; tries++) {
                int cx = rng.range(2, m.w - 3), cy = rng.range(2, m.h - 3);
                if (m.at(cx, cy) != T_FLOOR) continue;
                if (specialRoomAt(cx, cy)) continue;   // special rooms stay clean
                bool inRoom = (m.flag(cx, cy) & F_ROOM) != 0;
                if (!inRoom && !((m.flag(cx, cy) & F_CORRIDOR) && rng.chance(20))) continue;
                auto nearStairs = [&](int x, int y, int d) {
                    return (std::abs(x - m.startX) <= d && std::abs(y - m.startY) <= d) ||
                           (std::abs(x - m.downX) <= d && std::abs(y - m.downY) <= d);
                };
                if (nearStairs(cx, cy, 3)) continue;
                bool nearDoor = false;
                for (int dy = -1; dy <= 1 && !nearDoor; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        uint8_t t = m.at(cx + dx, cy + dy);
                        if (Map::tileIsDoor(t) || t == T_DOOR_KEY || t == T_DOOR_SECRET || t == T_SHOP) { nearDoor = true; break; }
                    }
                if (nearDoor) continue;
                bool made = false;
                for (int dy = -rad; dy <= rad; dy++)
                    for (int dx = -rad; dx <= rad; dx++) {
                        if (dx * dx + dy * dy > rad * rad) continue;   // a round blob
                        int x = cx + dx, y = cy + dy;
                        if (m.at(x, y) != T_FLOOR || nearStairs(x, y, 2)) continue;
                        if (!(m.flag(x, y) & (F_ROOM | F_CORRIDOR))) continue;
                        m.set(x, y, kind);
                        made = true;
                    }
                if (made) break;
            }
        }
    }

    // Mark a few rooms as "special": the server fills them with themed contents (a monster den,
    // an armoury, a library, a garden, a treasury or a crypt). The stairs rooms stay ordinary,
    // and vaults never take over a special room.
    void placeSpecialRooms() {
        if (depth < 1) return;
        int sr = roomId[m.startY * m.w + m.startX], dr = roomId[m.downY * m.w + m.downX];
        std::vector<int> cand;
        for (size_t i = 0; i < m.rooms.size(); i++) {
            if ((int)i == sr || (int)i == dr) continue;
            if (m.rooms[i].w * m.rooms[i].h < 18) continue;
            cand.push_back((int)i);
        }
        for (size_t i = cand.size(); i > 1; i--) std::swap(cand[i - 1], cand[rng.range(0, (int)i - 1)]);
        int want = 1 + (depth >= 4 ? 1 : 0) + (depth >= 9 ? 1 : 0);
        if (depth >= 2 && rng.chance(dangerPct(20))) want++;
        want = std::min(want, (int)cand.size());
        static const RoomSpecial kinds[] = {ROOM_DEN, ROOM_ARMORY, ROOM_LIBRARY, ROOM_GARDEN, ROOM_TREASURY, ROOM_CRYPT};
        bool used[ROOM_SPECIAL_COUNT] = {false};
        int made = 0;
        for (int r : cand) {
            if (made >= want) break;
            RoomSpecial pick = ROOM_NONE;
            for (int tries = 0; tries < 12 && pick == ROOM_NONE; tries++) {
                RoomSpecial k = kinds[rng.range(0, 5)];
                if (used[k]) continue;                        // one of each kind per level
                if (k == ROOM_CRYPT && depth < 3) continue;   // the undead wait a little
                if (k == ROOM_TREASURY && depth < 2) continue;
                pick = k;
            }
            if (pick == ROOM_NONE) continue;
            used[pick] = true;
            m.rooms[r].special = pick;
            made++;
            // A floor that reads at a glance: dirt den, grass garden, wooden library, tiled
            // armoury/treasury, dark crypt.
            uint8_t ft = FT_STONE;
            switch (pick) {
                case ROOM_DEN: ft = FT_DIRT; break;
                case ROOM_GARDEN: ft = FT_GRASS; break;
                case ROOM_LIBRARY: ft = FT_WOOD; break;
                case ROOM_ARMORY:
                case ROOM_TREASURY: ft = FT_TILES; break;
                case ROOM_CRYPT: ft = FT_DUST; break;   // dusty ground with faint, muted flecks
                default: break;
            }
            const Room& rr = m.rooms[r];
            for (int y = rr.y; y < rr.y + rr.h; y++)
                for (int x = rr.x; x < rr.x + rr.w; x++)
                    if (roomId[y * m.w + x] == r) m.floorTex[y * m.w + x] = accentFloor(ft, x, y);
        }
    }

    bool specialRoomAt(int x, int y) const {
        int r = roomId[y * m.w + x];
        return r >= 0 && m.rooms[r].special != ROOM_NONE;
    }

    void buildWalls() {
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++) {
                if (m.at(x, y) != T_ROCK) continue;
                bool adj = false;
                for (int dy = -1; dy <= 1 && !adj; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if (isFloorish(x + dx, y + dy) && m.at(x + dx, y + dy) != T_ROCK && m.at(x + dx, y + dy) != T_WALL) { adj = true; break; }
                if (adj) {
                    m.set(x, y, T_WALL);
                    // Corridors follow the level's theme.
                    if (!(m.flag(x, y) & F_ROOM) && rng.chance(60))
                        m.wallTex[y * m.w + x] = accentWall(themeWall(), x, y);
                }
            }
    }

    // BFS distance from (sx,sy); doors/rubble count as passable. avoid (if >= 0) is a
    // tile index that is treated as a wall (used for the hidden lever door).
    std::vector<int> distances(int sx, int sy, int avoid = -1) {
        std::vector<int> d(m.w * m.h, -1);
        std::queue<int> q;
        d[sy * m.w + sx] = 0;
        q.push(sy * m.w + sx);
        while (!q.empty()) {
            int c = q.front();
            q.pop();
            int x = c % m.w, y = c / m.w;
            const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                int nx = x + dx[k], ny = y + dy[k];
                if (!m.inside(nx, ny) || d[ny * m.w + nx] >= 0 || ny * m.w + nx == avoid) continue;
                uint8_t t = m.at(nx, ny);
                if (t == T_ROCK || t == T_WALL) continue;
                d[ny * m.w + nx] = d[c] + 1;
                q.push(ny * m.w + nx);
            }
        }
        return d;
    }

    bool run() {
        m.resize(72, 56);
        roomId.assign(m.w * m.h, -1);
        int target = rng.range(9, 14);
        for (int tries = 0; tries < 600 && (int)m.rooms.size() < target; tries++) placeRoom();
        if (m.rooms.size() < 4) return false;

        // Connect rooms: chain sorted by x, plus a few loops.
        std::vector<int> order(m.rooms.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return m.rooms[a].cx() < m.rooms[b].cx(); });
        for (size_t i = 0; i + 1 < order.size(); i++) {
            int ax, ay, bx, by;
            roomAnchor(m.rooms[order[i]], ax, ay);
            roomAnchor(m.rooms[order[i + 1]], bx, by);
            tunnel(ax, ay, bx, by);
        }
        int extra = rng.range(2, 4);
        for (int i = 0; i < extra; i++) {
            int a = rng.range(0, (int)m.rooms.size() - 1), b = rng.range(0, (int)m.rooms.size() - 1);
            if (a == b) continue;
            int ax, ay, bx, by;
            roomAnchor(m.rooms[a], ax, ay);
            roomAnchor(m.rooms[b], bx, by);
            tunnel(ax, ay, bx, by);
        }
        buildWalls();
        placeDoors();
        placeRubble();

        // Stairs: up in first room, down in the farthest reachable room.
        int sx, sy;
        roomAnchor(m.rooms[0], sx, sy);
        auto d = distances(sx, sy);
        int best = -1, bx = sx, by = sy;
        for (auto& r : m.rooms) {
            int x, y;
            roomAnchor(r, x, y);
            int dd = d[y * m.w + x];
            if (dd > best) { best = dd; bx = x; by = y; }
        }
        if (best < 10) return false;
        for (auto& r : m.rooms) {  // every room must be reachable
            int x, y;
            roomAnchor(r, x, y);
            if (d[y * m.w + x] < 0) return false;
        }
        m.set(sx, sy, T_STAIRS_UP);
        m.set(bx, by, T_STAIRS_DOWN);
        m.startX = sx; m.startY = sy;
        m.downX = bx; m.downY = by;
        placeSpecialRooms();
        placeHazards();
        placeVaults();
        placeLeverVault();
        placeTrapdoors();
        placeScenery();
        return true;
    }
};

}  // namespace

// The town: an open-air walled square with shops around a central staircase.
void generateTown(Map& m, uint32_t seed) {
    Rng rng(seed ^ 0x70E4u);
    m.resize(36, 28);
    m.depth = 0;
    m.theme = THEME_STONE;
    m.seed = seed;
    for (int y = 0; y < m.h; y++)
        for (int x = 0; x < m.w; x++) {
            int i = y * m.w + x;
            bool edge = x == 0 || y == 0 || x == m.w - 1 || y == m.h - 1;
            m.tiles[i] = edge ? T_WALL : T_FLOOR;
            m.flags[i] = F_LIT | F_OUTDOOR;
            m.wallTex[i] = WT_BRICK;
            m.floorTex[i] = FT_GRASS;
        }
    int cx = m.w / 2, cy = m.h / 2;
    // Cobbled square in the middle.
    for (int y = 1; y < m.h - 1; y++)
        for (int x = 1; x < m.w - 1; x++) {
            float dx = (x + 0.5f - cx) / 7.0f, dy = (y + 0.5f - cy) / 4.5f;
            if (dx * dx + dy * dy <= 1.0f) m.floorTex[y * m.w + x] = FT_COBBLE;
        }
    // Shops: three along the top, two along the bottom; the rest line the sides when used.
    struct Slot { int x, y; bool top; };
    const Slot slots[8] = {{3, 3, true}, {14, 3, true}, {25, 3, true}, {8, 20, false}, {21, 20, false},
                           {2, 11, true}, {27, 11, true}, {1, 19, true}};
    int stores = std::min(8, gTownStores);
    for (int k = 0; k < stores; k++) {
        const Slot& sl = slots[k];
        int hw = 7, hh = 5;
        for (int y = sl.y; y < sl.y + hh; y++)
            for (int x = sl.x; x < sl.x + hw; x++) {
                m.set(x, y, T_WALL);
                m.wallTex[y * m.w + x] = (k % 2) ? WT_WOOD : WT_BRICK;
            }
        int ex = sl.x + hw / 2, ey = sl.top ? sl.y + hh - 1 : sl.y;
        m.set(ex, ey, T_SHOP);
        m.floorTex[ey * m.w + ex] = (uint8_t)k;  // which store
        // Cobbled path from the door toward the square.
        int py = sl.top ? ey + 1 : ey - 1, step = sl.top ? 1 : -1;
        int px = ex;
        for (int g = 0; g < 40 && m.floorTex[py * m.w + px] != FT_COBBLE; g++) {
            m.floorTex[py * m.w + px] = FT_COBBLE;
            if (std::abs(px - cx) > std::abs(py - cy) * 2) px += px < cx ? 1 : -1;
            else py += step;
            if (!m.inside(px, py) || m.at(px, py) != T_FLOOR) break;
        }
    }
    // A few trees (pillars of moss-covered stone) on the grass.
    for (int t = 0; t < 6; t++) {
        int x = rng.range(2, m.w - 3), y = rng.range(2, m.h - 3);
        bool ok = m.at(x, y) == T_FLOOR && m.floorTex[y * m.w + x] == FT_GRASS;
        for (int dy = -1; dy <= 1 && ok; dy++)
            for (int dx = -1; dx <= 1; dx++)
                if (m.at(x + dx, y + dy) != T_FLOOR) ok = false;
        if (ok) { m.set(x, y, T_WALL); m.wallTex[y * m.w + x] = WT_MOSS; }
    }
    m.set(cx, cy, T_STAIRS_DOWN);
    m.downX = cx; m.downY = cy;
    m.startX = cx; m.startY = cy + 2;
    m.rooms.push_back(Room{cx - 6, cy - 4, 12, 8, true});
}

int gTownStores = 5;

void generateLevel(Map& m, uint32_t seed, int depth, float danger) {
    if (depth <= 0) { generateTown(m, seed); return; }
    for (uint32_t attempt = 0;; attempt++) {
        Gen g(m, seed * 7919u + attempt * 104729u + (uint32_t)depth, depth, danger);
        if (g.run()) break;
    }
    m.depth = depth;
    m.seed = seed;
}
