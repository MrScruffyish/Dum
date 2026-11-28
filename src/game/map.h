// Dum - tile map and procedural dungeon generator.
#pragma once

#include <cstdint>
#include <vector>

#include "common/common.h"
#include "common/serialize.h"

enum Tile : uint8_t {
    T_ROCK = 0,
    T_WALL,
    T_FLOOR,
    T_DOOR,          // closed door
    T_DOOR_OPEN,
    T_DOOR_LOCKED,
    T_DOOR_SECRET,   // looks like a wall until found
    T_STAIRS_DOWN,
    T_STAIRS_UP,
    T_RUBBLE,        // blocks movement and sight until cleared
    T_SHOP,          // town shop entrance (store index in floorTex)
    T_DOOR_KEY,      // door with a coloured lock: only the key of that colour opens it (colour: keyDoorColor)
    // Static floor hazards: walkable, but they hurt whoever stands on them. Keep these together
    // (tileHazard() and hazardIndex() rely on the order).
    T_POISON,
    T_SHARDS,
    T_GAS,
    T_LAVA,
    T_FIRE,
    T_ICE,
    // Mechanisms. A lever is a wall tile with a clear brass handle; the timed door is a
    // wall until its lever opens it, and closes again by itself.
    T_LEVER,
    T_DOOR_TIMED,       // closed: looks and behaves like a wall
    T_DOOR_TIMED_OPEN,  // open: walkable until the timer runs out
    // A one-way drop to the next level. Walkable, like a floor tile, but stepping on it
    // takes the whole party down. There is no matching way back up through it.
    T_TRAPDOOR,
};

// Colours of key doors and keys.
enum KeyColor : uint8_t { KEY_RED = 0, KEY_BLUE, KEY_GREEN, KEY_YELLOW, KEY_COUNT };
inline const char* keyColorName(int c) {
    static const char* n[KEY_COUNT] = {"red", "blue", "green", "yellow"};
    return c >= 0 && c < KEY_COUNT ? n[c] : "strange";
}

inline const char* hazardName(uint8_t t) {
    switch (t) {
        case T_POISON: return "poison";
        case T_SHARDS: return "sharp shards";
        case T_GAS: return "poison gas";
        case T_LAVA: return "lava";
        case T_FIRE: return "fire";
        case T_ICE: return "ice";
        default: return "hazard";
    }
}

enum TileFlag : uint8_t {
    F_LIT = 1,       // room is lit by itself
    F_ROOM = 2,
    F_CORRIDOR = 4,
    F_SEEN = 8,      // client side: player has seen this tile (automap)
    F_OUTDOOR = 16,  // open sky above (town)
};

// A room can be "special": a themed set of contents the server fills in when it populates the
// level. ROOM_NONE is an ordinary room.
enum RoomSpecial : uint8_t {
    ROOM_NONE = 0,
    ROOM_DEN,       // a nest of one monster kind
    ROOM_ARMORY,    // weapons, armour and helms
    ROOM_LIBRARY,   // scrolls, potions and wands
    ROOM_GARDEN,    // food and herbs
    ROOM_TREASURY,  // a pile of gold and a chest
    ROOM_CRYPT,     // the undead and their grave goods
    ROOM_SPECIAL_COUNT
};

struct Room {
    int x, y, w, h;
    bool lit;
    RoomSpecial special = ROOM_NONE;
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
};

// A level-wide theme: a cohesive look (walls and floors) chosen per level so levels feel
// distinct. The client renders the wallTex/floorTex tiles; the theme only picks the palette
// and names it for the arrival message. Not serialized (only needed when generating).
enum LevelTheme : uint8_t {
    THEME_STONE = 0,  // brick walls, stone and tiled floors
    THEME_CAVERN,     // natural cave walls, dirt floors
    THEME_RUINS,      // mossy stone, dirt and grass
    THEME_HALLS,      // wooden halls
    THEME_DARK,       // bare dark stone
    THEME_TEMPLE,     // blood-stained walls, tiled floors
    THEME_CRYPT,      // catacombs of dark walls and tiles
    THEME_COUNT
};
const char* levelThemeName(int theme);

struct Map {
    int w = 0, h = 0;
    int depth = 1;
    uint8_t theme = THEME_STONE;   // LevelTheme used when this level was generated
    uint32_t seed = 0;
    std::vector<uint8_t> tiles, flags, wallTex, floorTex;
    std::vector<Room> rooms;
    int startX = 1, startY = 1;   // up staircase
    int downX = 1, downY = 1;     // down staircase

    void resize(int w_, int h_);
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    uint8_t at(int x, int y) const { return inside(x, y) ? tiles[y * w + x] : (uint8_t)T_ROCK; }
    void set(int x, int y, uint8_t t) { if (inside(x, y)) tiles[y * w + x] = t; }
    uint8_t flag(int x, int y) const { return inside(x, y) ? flags[y * w + x] : 0; }

    static bool tileSolid(uint8_t t) {
        return t == T_ROCK || t == T_WALL || t == T_DOOR || t == T_DOOR_LOCKED || t == T_DOOR_SECRET || t == T_RUBBLE || t == T_SHOP ||
               t == T_DOOR_KEY || t == T_DOOR_TIMED || t == T_LEVER;
    }
    static bool tileIsDoor(uint8_t t) { return t == T_DOOR || t == T_DOOR_OPEN || t == T_DOOR_LOCKED; }
    static bool tileHazard(uint8_t t) { return t >= T_POISON && t <= T_ICE; }
    static int hazardIndex(uint8_t t) { return t - T_POISON; }   // 0..5, index into the hazard art
    bool solid(int x, int y) const { return tileSolid(at(x, y)); }
    // Colour of a T_DOOR_KEY tile's lock (kept in wallTex as 8 + colour).
    int keyDoorColor(int x, int y) const { return inside(x, y) ? (wallTex[y * w + x] - 8) & 3 : 0; }
    bool opaque(int x, int y) const { return tileSolid(at(x, y)); }
    bool solidAt(Vec2 p) const { return solid((int)std::floor(p.x), (int)std::floor(p.y)); }

    // Line of sight between two points (sampled; endpoints' own tiles are ignored).
    bool los(Vec2 a, Vec2 b) const;
    // Move a circle with wall sliding. Returns true if not blocked at all.
    bool moveCircle(Vec2& pos, Vec2 delta, float radius) const;
    bool circleFree(Vec2 p, float radius) const;

    void serialize(Writer& w, bool hideSecrets) const;
    bool deserialize(Reader& r);
};

// Build a level. Deterministic for a given seed and depth. Depth 0 is the town.
// 'danger' scales traps, floor hazards, trapdoors and vaults (1 = the normal amount).
void generateLevel(Map& m, uint32_t seed, int depth, float danger = 1.0f);
void generateTown(Map& m, uint32_t seed);
extern int gTownStores;   // number of shops in town (set from the data files)

// Theme texture ids (kept in sync with the client's texture set).
// Texture ids 0..9 (four bits each in saves). The extras are quiet scenery: worn/damp walls,
// dusty/cracked floors, and faint ash/stain patches. None changes a tile's meaning.
enum WallTexId : uint8_t { WT_BRICK = 0, WT_CAVE, WT_MOSS, WT_DARK, WT_WOOD, WT_BLOOD, WT_WORN, WT_SEEP, WT_COUNT };
enum FloorTexId : uint8_t {
    FT_STONE = 0, FT_DIRT, FT_TILES, FT_WOOD, FT_GRASS, FT_COBBLE, FT_DUST, FT_CRACKED,
    FT_ASH, FT_STAIN, FT_COUNT
};
