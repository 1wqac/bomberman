#pragma once
#include <vector>
#include <random>
#include <algorithm>
#include <string>
#include <chrono>

// ============================================================
// Constants
// ============================================================
constexpr int MAP_WIDTH = 25;
constexpr int MAP_HEIGHT = 17;
constexpr int BOMB_FUSE_FRAMES = 150;       // 2.5s at 60fps
constexpr int EXPLOSION_FRAMES = 30;        // 0.5s at 60fps
constexpr int BASE_ENEMY_MOVE_INTERVAL = 35;
constexpr int INVINCIBLE_FRAMES = 120;      // 2s
constexpr int SCORE_RANGE_INTERVAL = 500;   // +1 range per 500 score
constexpr int MAX_BOMB_RANGE = 10;          // absolute max range cap
constexpr int MAX_BLAST_POWER = 4;          // max soft-wall penetration
constexpr int BOSS_BOMB_COOLDOWN = 150;     // frames between boss bomb placements
constexpr int BOSS_MOVE_INTERVAL_BASE = 45; // boss moves slower than regular enemies

// ============================================================
// Enums
// ============================================================
enum class Tile : int { EMPTY = 0, WALL = 1, SOFT = 2 };

enum class PowerUpType : int { BOMB_UP = 0, FIRE_UP = 1, SPEED_UP = 2, BLAST_UP = 3, HEAL_UP = 4, FREEZE = 5 };

enum class Dir : int { NONE = -1, UP = 0, DOWN = 1, LEFT = 2, RIGHT = 3 };

enum class GameScreen : int { MENU = 0, PLAYING = 1, GAME_OVER = 2, VICTORY = 3, HOWTO = 4 };

// ============================================================
// Structures
// ============================================================
struct Position {
    int x, y;
    bool operator==(const Position& o) const { return x == o.x && y == o.y; }
    bool operator!=(const Position& o) const { return !(*this == o); }
};

struct Bomb {
    Position pos;
    int timer;
    int range;
    bool boss_bomb = false;   // boss bombs don't kill any enemies
    int blast = 1;            // soft-wall penetration power
};

struct ExplosionCell {
    Position pos;
    int timer;
};

struct Enemy {
    Position pos;
    Dir dir;
    float move_cooldown;
    float base_move_interval = (float)BASE_ENEMY_MOVE_INTERVAL;
    bool alive = true;
    // Boss fields
    bool is_boss = false;
    int lives = 1;
    int bomb_range = 2;
    int bomb_cooldown = 0;
    bool can_move = true;
};

struct PowerUp {
    Position pos;
    PowerUpType type;
};

struct Player {
    Position pos;
    int max_bombs = 1;
    int bomb_range = 2;
    int blast_power = 1;    // soft-wall penetration (1 = normal, up to MAX_BLAST_POWER)
    float speed = 1.0f;
    int lives = 3;
    int score = 0;
    int invincible = 0;
    int active_bombs = 0;
    Dir facing = Dir::DOWN;
};

// ============================================================
// Game class
// ============================================================
class Game {
public:
    Game() : rng_(std::random_device{}()) {
        map_.resize(MAP_HEIGHT, std::vector<Tile>(MAP_WIDTH, Tile::EMPTY));
    }

    // --- State access ---
    GameScreen screen = GameScreen::MENU;
    int level = 1;
    int menu_sel = 0;
    bool paused = false;
    int shake_frames = 0;
    int frame_count = 0;
    int boss_appearance_count = 0;
    int map_template = 0;
    int freeze_timer = 0;  // frames remaining, 0 = inactive
    int pending_sfx = -1;  // -1 = none, audio trigger for main loop

    auto& map()       { return map_; }
    auto& player()    { return player_; }
    auto& bombs()     { return bombs_; }
    auto& expls()     { return expls_; }
    auto& enemies()   { return enemies_; }
    auto& powerups()  { return powerups_; }
    auto& map() const { return map_; }

    // --- Core ---
    void ResetLevel(int lvl) {
        level = lvl;
        paused = false;
        shake_frames = 0;
        freeze_timer = 0;
        frame_count = 0;
        bombs_.clear();
        expls_.clear();
        enemies_.clear();
        powerups_.clear();

        // Keep player stats but reset position and bombs
        player_.pos = {1, 1};
        player_.active_bombs = 0;
        player_.invincible = 120;
        player_.facing = Dir::DOWN;

        GenerateMap();
        SpawnEnemies();
    }

    void FullReset() {
        player_ = Player{};
        player_.pos = {1, 1};
        player_.invincible = 120;
        level = 1;
        boss_appearance_count = 0;
        ResetLevel(1);
    }

    void Update() {
        if (paused || screen != GameScreen::PLAYING) return;
        frame_count++;

        if (player_.invincible > 0) player_.invincible--;
        if (shake_frames > 0) shake_frames--;
        if (freeze_timer > 0) freeze_timer--;

        // Activate first boss when all regular enemies are dead
        if (boss_appearance_count == 1) {
            bool has_regular = false;
            for (auto& e : enemies_) {
                if (e.alive && !e.is_boss) { has_regular = true; break; }
            }
            if (!has_regular) {
                for (auto& e : enemies_) {
                    if (e.is_boss && !e.can_move) e.can_move = true;
                }
            }
        }

        UpdateBombs();
        UpdateExplosions();
        UpdateEnemies();
        CheckPlayerEnemyCollision();
        CheckPlayerExplosionCollision();
        CheckPowerUpCollection();

        // Clean up dead regular enemies (bosses handled in AddExplosionCell)
        bool all_dead = true;
        for (auto& e : enemies_) {
            if (e.alive) { all_dead = false; break; }
        }
        if (all_dead && expls_.empty()) {
            screen = GameScreen::VICTORY;
            pending_sfx = 6;  // level clear fanfare
        }
    }

    // --- Input actions ---
    bool MovePlayer(Dir dir) {
        if (screen != GameScreen::PLAYING || paused) return false;
        player_.facing = dir;
        Position next = player_.pos;
        switch (dir) {
            case Dir::UP:    next.y--; break;
            case Dir::DOWN:  next.y++; break;
            case Dir::LEFT:  next.x--; break;
            case Dir::RIGHT: next.x++; break;
            default: return false;
        }
        if (CanMoveTo(next.x, next.y)) {
            player_.pos = next;
            return true;
        }
        return false;
    }

    int GetEffectiveRange() const {
        int score_bonus = player_.score / SCORE_RANGE_INTERVAL;
        return std::min(player_.bomb_range + score_bonus, MAX_BOMB_RANGE);
    }

    bool PlaceBomb() {
        if (screen != GameScreen::PLAYING || paused) return false;
        if (player_.active_bombs >= player_.max_bombs) return false;
        for (auto& b : bombs_) {
            if (b.pos == player_.pos) return false;
        }
        Bomb b;
        b.pos = player_.pos;
        b.timer = BOMB_FUSE_FRAMES;
        b.range = GetEffectiveRange();
        b.blast = player_.blast_power;
        bombs_.push_back(b);
        player_.active_bombs++;
        pending_sfx = 0;  // bomb placed
        return true;
    }

    void TogglePause() {
        if (screen == GameScreen::PLAYING)
            paused = !paused;
    }

private:
    // --- Map generation ---
    void GenerateMap() {
        // Pick a random template each level
        std::uniform_int_distribution<int> tpick(0, 4);
        map_template = tpick(rng_);

        // Step 1: Border walls + fill interior EMPTY
        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                if (x == 0 || x == MAP_WIDTH - 1 || y == 0 || y == MAP_HEIGHT - 1)
                    map_[y][x] = Tile::WALL;
                else
                    map_[y][x] = Tile::EMPTY;
            }
        }

        // Step 2: Template-specific pillars
        if (map_template == 0 || map_template == 2 || map_template == 4) {
            // CLASSIC, CORRIDOR, MAZE: standard pillar grid, skip player 2x2 spawn
            for (int y = 1; y < MAP_HEIGHT - 1; y++)
                for (int x = 1; x < MAP_WIDTH - 1; x++)
                    if (x % 2 == 0 && y % 2 == 0 && !(x == 2 && y == 2))
                        map_[y][x] = Tile::WALL;
        }

        if (map_template == 2) {
            // CORRIDOR: extra wall rows with periodic gaps
            for (int row : {5, 9, 13})
                for (int x = 1; x < MAP_WIDTH - 1; x++)
                    if (x % 5 != 0)
                        map_[row][x] = Tile::WALL;
        }

        if (map_template == 3) {
            // ARENA: 5 random pillars, skip player 2x2 spawn area
            std::uniform_int_distribution<int> px(2, MAP_WIDTH - 3);
            std::uniform_int_distribution<int> py(2, MAP_HEIGHT - 3);
            for (int i = 0; i < 5; i++) {
                for (int a = 0; a < 50; a++) {
                    int x = px(rng_), y = py(rng_);
                    if (x <= 2 && x >= 1 && y <= 2 && y >= 1) continue;
                    if (map_[y][x] == Tile::EMPTY) {
                        map_[y][x] = Tile::WALL;
                        break;
                    }
                }
            }
        }

        if (map_template == 4) {
            // MAZE: extra irregular pillars (30% chance where (x+y)%3==0), skip spawn
            std::uniform_int_distribution<int> extra(0, 99);
            for (int y = 1; y < MAP_HEIGHT - 1; y++)
                for (int x = 1; x < MAP_WIDTH - 1; x++)
                    if (x >= 1 && x <= 2 && y >= 1 && y <= 2) continue;
                    else if ((x + y) % 3 == 0 && map_[y][x] == Tile::EMPTY)
                        if (extra(rng_) < 30)
                            map_[y][x] = Tile::WALL;
        }

        // Step 3: Clear spawn areas (all templates)
        auto clearArea = [&](int cx, int cy, int r) {
            for (int dy = -r; dy <= r; dy++)
                for (int dx = -r; dx <= r; dx++) {
                    int ny = cy + dy, nx = cx + dx;
                    if (!InBounds(nx, ny)) continue;
                    if (map_[ny][nx] != Tile::WALL)
                        map_[ny][nx] = Tile::EMPTY;
                }
        };
        clearArea(1, 1, 5);                  // player spawn
        clearArea(MAP_WIDTH-2, 1, 2);        // top-right
        clearArea(1, MAP_HEIGHT-2, 2);       // bottom-left
        clearArea(MAP_WIDTH-2, MAP_HEIGHT-2, 2); // bottom-right

        // Step 4: Template-specific guaranteed soft block patterns
        if (map_template == 1) {
            // DIAMOND: soft blocks in a diamond shape at map center
            int cx = MAP_WIDTH / 2, cy = MAP_HEIGHT / 2;
            for (int y = 1; y < MAP_HEIGHT - 1; y++)
                for (int x = 1; x < MAP_WIDTH - 1; x++)
                    if (map_[y][x] == Tile::EMPTY && std::abs(x - cx) + std::abs(y - cy) <= 7)
                        map_[y][x] = Tile::SOFT;
        }

        // Step 5: Random soft blocks with template-varying density
        std::uniform_int_distribution<int> place(0, 100);
        int density;
        switch (map_template) {
            case 0: density = 45 + level * 2; break;  // CLASSIC
            case 1: density = 15 + level;     break;  // DIAMOND
            case 2: density = 50 + level * 2; break;  // CORRIDOR
            case 3: density = 30 + level;     break;  // ARENA
            case 4: density = 55 + level * 2; break;  // MAZE
            default: density = 45 + level * 2; break;
        }
        if (density > 70) density = 70;

        for (int y = 1; y < MAP_HEIGHT - 1; y++) {
            for (int x = 1; x < MAP_WIDTH - 1; x++) {
                if (map_[y][x] != Tile::EMPTY) continue;
                if (place(rng_) < density) {
                    map_[y][x] = Tile::SOFT;
                }
            }
        }

        // Final safeguard: player 2x2 spawn area always empty
        for (int dy = 0; dy < 2; dy++)
            for (int dx = 0; dx < 2; dx++)
                map_[1 + dy][1 + dx] = Tile::EMPTY;
    }

    void SpawnEnemies() {
        int reg_count = 2 + level;
        if (reg_count > 8) reg_count = 8;
        enemies_.clear();

        auto trySpawn = [&](int x, int y) -> bool {
            if (map_[y][x] != Tile::EMPTY) return false;
            for (auto& e : enemies_)
                if (e.pos.x == x && e.pos.y == y) return false;
            return true;
        };

        std::uniform_int_distribution<int> sx(2, MAP_WIDTH - 3);
        std::uniform_int_distribution<int> sy(2, MAP_HEIGHT - 3);

        // Spawn regular enemies
        for (int i = 0; i < reg_count; i++) {
            for (int attempt = 0; attempt < 100; attempt++) {
                int x = sx(rng_), y = sy(rng_);
                if (std::abs(x - player_.pos.x) + std::abs(y - player_.pos.y) < 5) continue;
                if (!trySpawn(x, y)) continue;
                Enemy e;
                e.pos = {x, y};
                e.dir = Dir::NONE;
                e.move_cooldown = (float)BASE_ENEMY_MOVE_INTERVAL;
                e.base_move_interval = (float)BASE_ENEMY_MOVE_INTERVAL;
                enemies_.push_back(e);
                break;
            }
        }

        // Boss every 3 levels
        if (level % 3 == 0) {
            boss_appearance_count++;
            for (int attempt = 0; attempt < 100; attempt++) {
                int x = sx(rng_), y = sy(rng_);
                if (std::abs(x - player_.pos.x) + std::abs(y - player_.pos.y) < 6) continue;
                if (!trySpawn(x, y)) continue;

                Enemy boss;
                boss.pos = {x, y};
                boss.dir = Dir::NONE;
                boss.is_boss = true;
                boss.lives = 2 + level / 6;
                boss.bomb_range = 2 + level / 6;
                if (boss.bomb_range > 6) boss.bomb_range = 6;
                boss.bomb_cooldown = BOSS_BOMB_COOLDOWN;
                // Speed: each boss appearance gets faster
                int spd_interval = BOSS_MOVE_INTERVAL_BASE - boss_appearance_count * 5;
                if (spd_interval < 22) spd_interval = 22;
                boss.move_cooldown = (float)spd_interval;
                boss.base_move_interval = (float)spd_interval;
                // First boss: immobile until regular enemies die
                boss.can_move = (boss_appearance_count > 1);
                boss.alive = true;
                enemies_.push_back(boss);
                break;
            }
        }
    }

    // --- Bomb logic ---
    void UpdateBombs() {
        for (auto& b : bombs_) {
            b.timer--;
        }
        for (auto it = bombs_.begin(); it != bombs_.end(); ) {
            if (it->timer <= 0) {
                bool bb = it->boss_bomb;
                TriggerExplosion(*it);
                if (!bb)  // player bomb
                    player_.active_bombs--;
                it = bombs_.erase(it);
            } else {
                ++it;
            }
        }
    }

    void TriggerExplosion(const Bomb& bomb) {
        int bx = bomb.pos.x, by = bomb.pos.y;
        int range = bomb.range;
        int blast = bomb.blast;
        bool boss_bomb = bomb.boss_bomb;

        AddExplosionCell(bx, by, boss_bomb);
        if (!boss_bomb) pending_sfx = 1;  // explosion sound

        const int dx[] = {0, 0, -1, 1};
        const int dy[] = {-1, 1, 0, 0};

        for (int d = 0; d < 4; d++) {
            int walls_broken = 0;
            for (int r = 1; r <= range; r++) {
                int nx = bx + dx[d] * r;
                int ny = by + dy[d] * r;
                if (!InBounds(nx, ny)) break;
                if (map_[ny][nx] == Tile::WALL) {
                    if (blast >= 3) {
                        AddExplosionCell(nx, ny, boss_bomb);
                        continue;  // pass through wall, don't destroy it
                    }
                    break;
                }

                AddExplosionCell(nx, ny, boss_bomb);

                if (map_[ny][nx] == Tile::SOFT) {
                    map_[ny][nx] = Tile::EMPTY;
                    TrySpawnPowerUp(nx, ny);
                    walls_broken++;
                    if (walls_broken >= blast) break;
                }

                bool chained = false;
                for (auto& ob : bombs_) {
                    if (ob.pos.x == nx && ob.pos.y == ny) {
                        ob.timer = 0;
                        chained = true;
                        break;
                    }
                }
                if (chained) break;
            }
        }
    }

    void AddExplosionCell(int x, int y, bool boss_bomb) {
        if (!boss_bomb) {
            // Player bomb: kills all enemies (including boss)
            for (auto& e : enemies_) {
                if (!e.alive || e.pos.x != x || e.pos.y != y) continue;
                if (e.is_boss && !e.can_move) continue;
                if (e.is_boss) {
                    e.lives--;
                    pending_sfx = 3;  // boss hit
                    if (e.lives <= 0) {
                        e.alive = false;
                        player_.score += 500 * level;  // boss kill bonus
                    }
                } else {
                    e.alive = false;
                    player_.score += 100 * level;
                    pending_sfx = 2;  // enemy killed
                }
            }
        }
        // Boss bombs don't kill any enemies (neither regular nor boss)

        // Remove powerups (both player and boss bombs destroy powerups)
        powerups_.erase(
            std::remove_if(powerups_.begin(), powerups_.end(),
                [&](const PowerUp& p) { return p.pos.x == x && p.pos.y == y; }),
            powerups_.end());

        expls_.push_back({{x, y}, EXPLOSION_FRAMES});
    }

    void UpdateExplosions() {
        for (auto& e : expls_) e.timer--;
        expls_.erase(
            std::remove_if(expls_.begin(), expls_.end(),
                [](const ExplosionCell& e) { return e.timer <= 0; }),
            expls_.end());
    }

    // --- Power-up logic ---
    void TrySpawnPowerUp(int x, int y) {
        // Dynamic drop rate: 30% + level*5%, capped at 65%
        int drop_chance = 30 + level * 5;
        if (drop_chance > 65) drop_chance = 65;

        std::uniform_int_distribution<int> roll(0, 99);
        if (roll(rng_) >= drop_chance) return;

        // Pick random type (5 types), with FREEZE chance from level 7
        std::uniform_int_distribution<int> ptype(0, 4);
        PowerUpType t = static_cast<PowerUpType>(ptype(rng_));
        if (level >= 7) {
            std::uniform_int_distribution<int> freeze_roll(0, 99);
            if (freeze_roll(rng_) < 10)  // 10% chance to convert to FREEZE
                t = PowerUpType::FREEZE;
        }
        powerups_.push_back({{x, y}, t});
    }

    void CheckPowerUpCollection() {
        for (auto it = powerups_.begin(); it != powerups_.end(); ) {
            if (it->pos == player_.pos) {
                pending_sfx = (it->type == PowerUpType::FREEZE) ? 8 : 4;
                ApplyPowerUp(it->type);
                player_.score += 50;
                it = powerups_.erase(it);
            } else {
                ++it;
            }
        }
    }

    void ApplyPowerUp(PowerUpType type) {
        switch (type) {
            case PowerUpType::BOMB_UP:
                if (player_.max_bombs < 6) player_.max_bombs++;
                break;
            case PowerUpType::FIRE_UP:
                if (player_.bomb_range < MAX_BOMB_RANGE) player_.bomb_range++;
                break;
            case PowerUpType::SPEED_UP:
                if (player_.speed < 3.0f) player_.speed += 0.25f;
                break;
            case PowerUpType::BLAST_UP:
                if (player_.blast_power < MAX_BLAST_POWER) player_.blast_power++;
                break;
            case PowerUpType::HEAL_UP:
                if (player_.lives < 5) player_.lives++;
                break;
            case PowerUpType::FREEZE:
                freeze_timer = 360;  // 6 seconds at 60fps
                break;
        }
    }

    // --- Enemy AI ---
    void UpdateEnemies() {
        // Remove dead enemies
        enemies_.erase(
            std::remove_if(enemies_.begin(), enemies_.end(),
                [](const Enemy& e) { return !e.alive; }),
            enemies_.end());

        if (freeze_timer > 0) return;

        for (auto& e : enemies_) {

            // Boss bomb cooldown and placement
            if (e.is_boss && e.can_move) {
                e.bomb_cooldown--;
                if (e.bomb_cooldown <= 0) {
                    e.bomb_cooldown = BOSS_BOMB_COOLDOWN;
                    TryBossPlaceBomb(e);
                }
            }

            // Movement
            if (!e.can_move) continue;

            e.move_cooldown -= player_.speed;
            if (e.move_cooldown <= 0) {
                e.move_cooldown = e.base_move_interval;
                MoveEnemy(e);
            }
        }
    }

    void TryBossPlaceBomb(Enemy& boss) {
        // Don't stack bombs
        for (auto& b : bombs_) {
            if (b.pos == boss.pos) return;
        }
        Bomb b;
        b.pos = boss.pos;
        b.timer = BOMB_FUSE_FRAMES;
        b.range = boss.bomb_range;
        b.blast = 1;  // bosses always have blast 1
        b.boss_bomb = true;
        bombs_.push_back(b);
    }

    void MoveEnemy(Enemy& e) {
        // Try to move in current direction, else pick new
        std::vector<Dir> dirs = {
            Dir::UP, Dir::DOWN, Dir::LEFT, Dir::RIGHT
        };

        // Smart AI: sometimes move toward player
        std::uniform_int_distribution<int> smart(0, 100);
        bool chase = smart(rng_) < 40;

        if (chase) {
            // Sort directions by proximity to player
            std::sort(dirs.begin(), dirs.end(), [&](Dir a, Dir b) {
                Position pa = e.pos, pb = e.pos;
                MovePos(pa, a); MovePos(pb, b);
                return DistToPlayer(pa) < DistToPlayer(pb);
            });
        } else {
            std::shuffle(dirs.begin(), dirs.end(), rng_);
        }

        // Try current direction first with bias
        if (e.dir != Dir::NONE) {
            Position next = e.pos;
            MovePos(next, e.dir);
            if (CanMoveTo(next.x, next.y)) {
                // Check not moving into another enemy
                bool conflict = false;
                for (auto& oe : enemies_) {
                    if (oe.alive && oe.pos == next && oe.pos != e.pos)
                        { conflict = true; break; }
                }
                if (!conflict) {
                    e.pos = next;
                    return;
                }
            }
        }

        // Try other directions
        for (auto d : dirs) {
            Position next = e.pos;
            MovePos(next, d);
            if (CanMoveTo(next.x, next.y)) {
                bool conflict = false;
                for (auto& oe : enemies_) {
                    if (oe.alive && oe.pos == next && oe.pos != e.pos)
                        { conflict = true; break; }
                }
                if (!conflict) {
                    e.pos = next;
                    e.dir = d;
                    return;
                }
            }
        }
        // Can't move anywhere
    }

    float DistToPlayer(const Position& p) const {
        int dx = p.x - player_.pos.x;
        int dy = p.y - player_.pos.y;
        return std::sqrt((float)(dx*dx + dy*dy));
    }

    // --- Collision ---
    void CheckPlayerEnemyCollision() {
        if (player_.invincible > 0) return;
        for (const auto& e : enemies_) {
            if (e.alive && e.pos == player_.pos) {
                OnPlayerHit();
                return;
            }
        }
    }

    void CheckPlayerExplosionCollision() {
        if (player_.invincible > 0) return;
        for (const auto& e : expls_) {
            if (e.pos == player_.pos) {
                OnPlayerHit();
                return;
            }
        }
    }

    void OnPlayerHit() {
        player_.lives--;
        shake_frames = 15;
        pending_sfx = (player_.lives <= 0) ? 7 : 5;  // game over or player hit
        if (player_.lives <= 0) {
            screen = GameScreen::GAME_OVER;
        } else {
            player_.invincible = INVINCIBLE_FRAMES;
            // Reset position
            player_.pos = {1, 1};
            // Clear bombs
            bombs_.clear();
            player_.active_bombs = 0;
        }
    }

    // --- Helpers ---
    bool CanMoveTo(int x, int y) const {
        if (!InBounds(x, y)) return false;
        if (map_[y][x] != Tile::EMPTY) return false;
        // Check bombs (can walk off a bomb you just placed, not onto others)
        // Actually, in Bomberman you can't walk through bombs
        for (const auto& b : bombs_) {
            if (b.pos.x == x && b.pos.y == y) return false;
        }
        return true;
    }

    static bool InBounds(int x, int y) {
        return x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT;
    }

    static void MovePos(Position& p, Dir d) {
        switch (d) {
            case Dir::UP:    p.y--; break;
            case Dir::DOWN:  p.y++; break;
            case Dir::LEFT:  p.x--; break;
            case Dir::RIGHT: p.x++; break;
            default: break;
        }
    }

    // --- Data ---
    std::vector<std::vector<Tile>> map_;
    Player player_;
    std::vector<Bomb> bombs_;
    std::vector<ExplosionCell> expls_;
    std::vector<Enemy> enemies_;
    std::vector<PowerUp> powerups_;
    std::mt19937 rng_;
};
