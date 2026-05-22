#include "game.h"
#include "audio.h"
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/color.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/component/loop.hpp>
#include <thread>
#include <chrono>
#include <cstdio>

using namespace ftxui;

// ============================================================
// Color palette
// ============================================================
namespace Palette {
    const Color BG        = Color::RGB(22, 22, 34);
    const Color PANEL_BG  = Color::RGB(28, 28, 42);
    const Color WALL      = Color::RGB(90, 90, 110);
    const Color WALL_BG   = Color::RGB(55, 55, 70);
    const Color SOFT      = Color::RGB(185, 145, 85);
    const Color SOFT_BG   = Color::RGB(110, 80, 40);
    const Color PLAYER    = Color::RGB(60, 210, 255);
    const Color PLAYER_BG = Color::RGB(15, 50, 90);
    const Color ENEMY     = Color::RGB(255, 60, 60);
    const Color ENEMY_BG  = Color::RGB(90, 15, 15);
    const Color BOMB      = Color::RGB(30, 30, 30);
    const Color BOMB_BG   = Color::RGB(255, 195, 40);
    const Color EXPLOSION = Color::RGB(255, 140, 20);
    const Color EXPL_BG   = Color::RGB(200, 55, 5);
    const Color POWERUP   = Color::RGB(50, 255, 110);
    const Color GOLD      = Color::RGB(255, 210, 0);
    const Color GOLD2     = Color::RGB(255, 175, 0);
    const Color WHITE     = Color::RGB(225, 225, 230);
    const Color GRAY      = Color::RGB(130, 130, 140);
    const Color DIM       = Color::RGB(85, 85, 95);
    const Color TITLE     = Color::RGB(255, 175, 50);
    const Color TITLE2    = Color::RGB(255, 140, 30);
    const Color TITLE3    = Color::RGB(255, 110, 20);
    const Color RED       = Color::RGB(255, 45, 45);
    const Color GREEN     = Color::RGB(60, 255, 100);
    const Color CYAN      = Color::RGB(50, 200, 255);
    const Color OVERLAY   = Color::RGB(18, 18, 28);
    const Color BOSS      = Color::RGB(220, 50, 220);
    const Color BOSS_BG   = Color::RGB(80, 10, 80);
    const Color BOSS_BOMB = Color::RGB(200, 140, 255);
    const Color BOSS_BMBG = Color::RGB(100, 30, 130);
    const Color BLAST_PU  = Color::RGB(255, 140, 40);
    const Color HEAL_PU   = Color::RGB(255, 90, 130);
    const Color KEY_BG    = Color::RGB(40, 40, 55);
    const Color KEY_W     = Color::RGB(255, 215, 100);
    const Color KEY_A     = Color::RGB(100, 215, 255);
    const Color KEY_S     = Color::RGB(255, 100, 100);
    const Color KEY_D     = Color::RGB(100, 255, 130);
    const Color KEY_SPACE = Color::RGB(220, 180, 255);
    const Color KEY_ESC   = Color::RGB(255, 150, 100);
}

// ============================================================
// Decorators
// ============================================================
Decorator col(Color c)   { return color(c); }
Decorator bgcol(Color c) { return bgcolor(c); }

// ============================================================
// Helper: single colored character cell
// ============================================================
Element Cell(const std::string& s, Color fg, Color bg) {
    return text(s) | col(fg) | bgcol(bg) | bold;
}
Element Cell(char ch, Color fg, Color bg) {
    return Cell(std::string(1, ch), fg, bg);
}
Element EmptyCell() {
    return text(" ") | bgcol(Palette::BG);
}

// ============================================================
// Helper: styled key cap
// ============================================================
Element KeyCap(const std::string& label, Color key_color) {
    return text("[" + label + "]") | col(Palette::BG) | bgcol(key_color) | bold;
}
Element KeyCapWide(const std::string& label, Color key_color, int w) {
    std::string pad(w - (int)label.size(), ' ');
    return text("[" + label + pad + "]") | col(Palette::BG) | bgcol(key_color) | bold;
}

// ============================================================
// Render: Game map (25x17 grid)
// ============================================================
Element RenderMap(Game& game) {
    Elements rows;
    const auto& map      = game.map();
    const auto& bombs    = game.bombs();
    const auto& expls    = game.expls();
    const auto& enemies  = game.enemies();
    const auto& powerups = game.powerups();
    const auto& player   = game.player();

    for (int y = 0; y < MAP_HEIGHT; y++) {
        Elements cols;
        for (int x = 0; x < MAP_WIDTH; x++) {
            // --- Explosions (top) ---
            int remain = 0;
            bool isExpl = false;
            for (auto& e : expls) {
                if (e.pos.x == x && e.pos.y == y) { isExpl = true; remain = e.timer; break; }
            }
            if (isExpl) {
                Color c = (remain / 3) % 2 == 0 ? Palette::EXPL_BG : Palette::EXPLOSION;
                cols.push_back(Cell('*', Palette::WHITE, c));
                continue;
            }

            // --- Player ---
            if (player.pos.x == x && player.pos.y == y) {
                bool blink = player.invincible > 0 && (player.invincible / 4) % 2 == 0;
                Color bg = blink ? Palette::BG : Palette::PLAYER_BG;
                cols.push_back(Cell('P', Palette::PLAYER, bg));
                continue;
            }

            // --- Enemies (including boss) ---
            bool found = false;
            for (auto& e : enemies) {
                if (e.alive && e.pos.x == x && e.pos.y == y) {
                    if (e.is_boss)
                        cols.push_back(Cell('X', Palette::BOSS, Palette::BOSS_BG));
                    else
                        cols.push_back(Cell('E', Palette::ENEMY, Palette::ENEMY_BG));
                    found = true; break;
                }
            }
            if (found) continue;

            // --- Bombs ---
            for (auto& b : bombs) {
                if (b.pos.x == x && b.pos.y == y) {
                    bool urgent = b.timer < 30 && (b.timer / 5) % 2 == 0;
                    if (b.boss_bomb) {
                        Color bg = urgent ? Palette::RED : Palette::BOSS_BMBG;
                        cols.push_back(Cell('O', Palette::BOSS_BOMB, bg));
                    } else {
                        Color bg = urgent ? Palette::RED : Palette::BOMB_BG;
                        cols.push_back(Cell('B', Palette::BOMB, bg));
                    }
                    found = true; break;
                }
            }
            if (found) continue;

            // --- Power-ups ---
            for (auto& pu : powerups) {
                if (pu.pos.x == x && pu.pos.y == y) {
                    char ch = '?';
                    Color fg = Palette::BG;
                    Color bg = Palette::POWERUP;
                    switch (pu.type) {
                        case PowerUpType::BOMB_UP:  ch = 'M'; break;
                        case PowerUpType::FIRE_UP:  ch = 'R'; break;
                        case PowerUpType::SPEED_UP: ch = 'S'; break;
                        case PowerUpType::BLAST_UP: ch = 'K'; bg = Palette::BLAST_PU; break;
                        case PowerUpType::HEAL_UP:  ch = '+'; bg = Palette::HEAL_PU;  break;
                        case PowerUpType::FREEZE:   ch = 'F'; bg = Palette::CYAN;   break;
                    }
                    cols.push_back(Cell(ch, fg, bg));
                    found = true; break;
                }
            }
            if (found) continue;

            // --- Tiles ---
            switch (map[y][x]) {
                case Tile::WALL:
                    cols.push_back(Cell('#', Palette::WALL_BG, Palette::WALL));
                    break;
                case Tile::SOFT:
                    cols.push_back(Cell('%', Palette::SOFT, Palette::SOFT_BG));
                    break;
                default:
                    cols.push_back(EmptyCell());
                    break;
            }
        }
        rows.push_back(hbox(std::move(cols)));
    }
    return vbox(std::move(rows));
}

// ============================================================
// Render: Keyboard legend panel (right side of game)
// ============================================================
Element RenderKeyboardPanel(Game& game) {
    auto header = text(" CONTROLS ") | col(Palette::GOLD) | bold | center;

    auto sep = separator() | col(Palette::DIM);

    auto row_wasd = hbox({
        KeyCap("W", Palette::KEY_W),
        text(" "),
        KeyCap("A", Palette::KEY_A),
        KeyCap("S", Palette::KEY_S),
        KeyCap("D", Palette::KEY_D),
    }) | center;

    auto row_arrows = hbox({
        text("  ") | dim,
        KeyCap("▲", Palette::KEY_W),
        text("  "),
    }) | center;

    auto row_arrows2 = hbox({
        KeyCap("◄", Palette::KEY_A),
        KeyCap("▼", Palette::KEY_S),
        KeyCap("►", Palette::KEY_D),
    }) | center;

    auto move_label = text("Move") | col(Palette::GRAY) | center;

    auto bomb_key = hbox({
        KeyCapWide("SPACE", Palette::KEY_SPACE, 7),
    }) | center;
    auto bomb_label = text("Place Bomb") | col(Palette::GRAY) | center;

    auto esc_key = hbox({
        KeyCapWide("ESC", Palette::KEY_ESC, 7),
    }) | center;
    auto esc_label = text("Pause") | col(Palette::GRAY) | center;

    // Score-range info
    int effective = game.GetEffectiveRange();
    int base_range = game.player().bomb_range;
    int score_bonus = game.player().score / SCORE_RANGE_INTERVAL;

    auto range_header = text(" BOMB RANGE ") | col(Palette::GOLD) | bold | center;
    auto range_base  = text("Base: " + std::to_string(base_range)) | col(Palette::CYAN);
    auto range_score = text("Score: +" + std::to_string(score_bonus)) | col(Palette::GREEN);
    auto range_total = text("Total: " + std::to_string(effective)) | col(Palette::WHITE) | bold;
    auto range_info  = vbox({range_base, range_score, range_total}) | center;

    // Legend
    auto legend_header = text(" LEGEND ") | col(Palette::GOLD) | bold | center;
    auto legend = vbox({
        hbox({Cell('#', Palette::WALL_BG, Palette::WALL), text(" Wall") | col(Palette::GRAY)}),
        hbox({Cell('%', Palette::SOFT, Palette::SOFT_BG), text(" Soft") | col(Palette::GRAY)}),
        hbox({Cell('E', Palette::ENEMY, Palette::ENEMY_BG), text(" Enemy") | col(Palette::GRAY)}),
        hbox({Cell('X', Palette::BOSS, Palette::BOSS_BG), text(" Boss") | col(Palette::GRAY)}),
        hbox({Cell('M', Palette::BG, Palette::POWERUP), text(" +Bomb") | col(Palette::GRAY)}),
        hbox({Cell('R', Palette::BG, Palette::POWERUP), text(" +Range") | col(Palette::GRAY)}),
        hbox({Cell('S', Palette::BG, Palette::POWERUP), text(" +Speed") | col(Palette::GRAY)}),
        hbox({Cell('K', Palette::BG, Palette::BLAST_PU), text(" +Blast") | col(Palette::GRAY)}),
        hbox({Cell('+', Palette::BG, Palette::HEAL_PU), text(" +Heal") | col(Palette::GRAY)}),
        hbox({Cell('F', Palette::BG, Palette::CYAN), text(" Freeze") | col(Palette::GRAY)}),
    });

    return vbox({
        header,
        sep,
        row_wasd,
        row_arrows,
        row_arrows2,
        move_label,
        emptyElement() | size(HEIGHT, EQUAL, 1),
        sep,
        bomb_key,
        bomb_label,
        emptyElement() | size(HEIGHT, EQUAL, 1),
        sep,
        esc_key,
        esc_label,
        emptyElement() | size(HEIGHT, EQUAL, 1),
        sep,
        range_header,
        range_info,
        emptyElement() | size(HEIGHT, EQUAL, 1),
        sep,
        legend_header,
        legend,
    }) | borderRounded | bgcol(Palette::PANEL_BG);
}

// ============================================================
// Render: HUD
// ============================================================
Element RenderHUD(Game& game) {
    auto& p = game.player();
    int eff_range = game.GetEffectiveRange();

    auto mk = [](const std::string& label, const std::string& val, Color c) {
        return hbox({text(" " + label + " ") | col(Palette::GRAY), text(val) | col(c) | bold});
    };

    // Lives
    std::string lives_str;
    for (int i = 0; i < p.lives; i++) lives_str += "♥ ";
    auto lives_seg = mk("LIVES", lives_str, Palette::RED);

    // Bombs
    std::string bomb_str;
    for (int i = 0; i < p.max_bombs; i++)
        bomb_str += (i < p.max_bombs - p.active_bombs) ? "● " : "○ ";
    auto bombs_seg = mk("BOMBS", bomb_str, Palette::GOLD);

    // Range (show effective range with score bonus indicator)
    std::string range_str = std::to_string(eff_range);
    if (eff_range > p.bomb_range)
        range_str += " (+" + std::to_string(eff_range - p.bomb_range) + ")";
    auto range_seg = mk("RANGE", range_str, Palette::CYAN);

    // Blast (penetration power)
    auto blast_seg = mk("BLAST", std::to_string(p.blast_power), Palette::BLAST_PU);

    // Speed
    char spd[8];
    std::snprintf(spd, sizeof(spd), "%.1f", p.speed);
    auto speed_seg = mk("SPD", std::string(spd), Palette::GREEN);

    // Score
    auto score_seg = mk("SCORE", std::to_string(p.score), Palette::GOLD2);

    // Level
    auto level_seg = text(" LV." + std::to_string(game.level) + " ") | col(Palette::BG) | bgcol(Palette::GOLD) | bold;

    return hbox({
        level_seg,
        separator() | col(Palette::DIM),
        lives_seg,
        separator() | col(Palette::DIM),
        bombs_seg,
        separator() | col(Palette::DIM),
        range_seg,
        separator() | col(Palette::DIM),
        blast_seg,
        separator() | col(Palette::DIM),
        speed_seg,
        separator() | col(Palette::DIM),
        score_seg,
        game.freeze_timer > 0 ? hbox({
            separator() | col(Palette::DIM),
            mk("FREEZE", std::to_string((game.freeze_timer + 59) / 60) + "s", Palette::CYAN),
        }) : text(""),
        text(" ") | bgcol(Palette::BG),
    }) | borderRounded | bgcol(Palette::PANEL_BG);
}

// ============================================================
// Render: Instructions bar
// ============================================================
Element RenderInstructions() {
    auto mk = [](const std::string& key, const std::string& action, Color c) {
        return hbox({KeyCap(key, c), text(" " + action + " ") | col(Palette::DIM)});
    };
    return hbox({
        mk("W", "Up", Palette::KEY_W),
        mk("A", "Left", Palette::KEY_A),
        mk("S", "Down", Palette::KEY_S),
        mk("D", "Right", Palette::KEY_D),
        separator() | col(Palette::DIM),
        mk("SPACE", "Bomb", Palette::KEY_SPACE),
        separator() | col(Palette::DIM),
        mk("ESC", "Pause", Palette::KEY_ESC),
    }) | center | bgcol(Palette::BG);
}

// ============================================================
// Render: Game over screen
// ============================================================
Element RenderGameOver(Game& game) {
    auto skull = vbox({
        text("     .-^^^-.     ") | col(Palette::RED),
        text("   .'       `.   ") | col(Palette::RED),
        text("  /   O   O   \\  ") | col(Palette::RED),
        text(" :           :   ") | col(Palette::RED),
        text(" |   .-----.  |  ") | col(Palette::RED),
        text(" :   \\_____/  :  ") | col(Palette::RED),
        text("  \\           /  ") | col(Palette::RED),
        text("   `.       .'   ") | col(Palette::RED),
        text("     `-...-'     ") | col(Palette::RED),
    }) | center;

    auto title  = text("GAME OVER") | col(Palette::RED) | bold | center;
    auto score  = text("Final Score: " + std::to_string(game.player().score))
                  | col(Palette::GOLD) | bold | center;
    auto lev    = text("Reached Level: " + std::to_string(game.level))
                  | col(Palette::WHITE) | center;
    auto prompt = text("Press ENTER to return to menu") | col(Palette::DIM) | center;

    return hbox({
        emptyElement() | flex_grow,
        vbox({
            emptyElement() | flex_grow,
            skull,
            emptyElement() | size(HEIGHT, EQUAL, 1),
            title,
            emptyElement() | size(HEIGHT, EQUAL, 2),
            score,
            lev,
            emptyElement() | size(HEIGHT, EQUAL, 3),
            prompt,
            emptyElement() | flex_grow,
        }) | bgcol(Palette::BG) | borderRounded | size(WIDTH, EQUAL, 38),
        emptyElement() | flex_grow,
    });
}

// ============================================================
// Render: Victory screen
// ============================================================
Element RenderVictory(Game& game) {
    auto trophy = vbox({
        text("      .-'''''-.       ") | col(Palette::GOLD),
        text("    .'         `.     ") | col(Palette::GOLD),
        text("   /    _   _    \\    ") | col(Palette::GOLD),
        text("  :    (.) (.)    :   ") | col(Palette::GOLD),
        text("  |               |   ") | col(Palette::GOLD),
        text("  :  \\   ___   /  :   ") | col(Palette::GOLD),
        text("   \\  `-.___.-'  /    ") | col(Palette::GOLD),
        text("    `.         .'     ") | col(Palette::GOLD),
        text("      `-.....-'       ") | col(Palette::GOLD),
    }) | center;

    auto title  = text("LEVEL " + std::to_string(game.level) + " CLEAR!")
                  | col(Palette::GREEN) | bold | center;
    auto score  = text("Score: " + std::to_string(game.player().score))
                  | col(Palette::GOLD) | center;
    auto rng    = text("Bomb Range: " + std::to_string(game.GetEffectiveRange()))
                  | col(Palette::CYAN) | center;
    auto prompt = text("Press ENTER for next level") | col(Palette::DIM) | center;

    return hbox({
        emptyElement() | flex_grow,
        vbox({
            emptyElement() | flex_grow,
            trophy,
            emptyElement() | size(HEIGHT, EQUAL, 1),
            title,
            emptyElement() | size(HEIGHT, EQUAL, 2),
            score,
            rng,
            emptyElement() | size(HEIGHT, EQUAL, 3),
            prompt,
            emptyElement() | flex_grow,
        }) | bgcol(Palette::BG) | borderRounded | size(WIDTH, EQUAL, 38),
        emptyElement() | flex_grow,
    });
}

// ============================================================
// Render: How to play screen
// ============================================================
Element RenderHowTo() {
    auto title = text("HOW TO PLAY") | col(Palette::TITLE) | bold | center;

    auto section = [](const std::string& hdr, const std::vector<std::string>& lines) {
        Elements els;
        els.push_back(text(" " + hdr + " ") | col(Palette::GOLD) | bold);
        for (auto& l : lines)
            els.push_back(text("  " + l) | col(Palette::WHITE));
        els.push_back(text("") | col(Palette::WHITE));
        return vbox(std::move(els));
    };

    auto info = vbox({
        section("GOAL", {
            "Destroy all enemies and the boss (if present) to advance!",
        }),
        section("CONTROLS", {
            "WASD / Arrow Keys  -  Move player",
            "Space               -  Place bomb",
            "ESC                 -  Pause game",
        }),
        section("BOSS (every 3 levels)", {
            "X  Boss - has multiple lives, places its own bombs (O)",
            "Boss bombs don't hurt any enemies, only the player.",
            "First boss waits until minions die, then attacks!",
        }),
        section("POWER-UPS (hidden in walls)", {
            "M +Bomb   R +Range   S +Speed   K +Blast   + +Heal (restore 1 HP)",
        }),
        section("SCORING", {
            "Kill enemy: +100xLV    Collect power-up: +50    Kill boss: +500xLV",
            "Every 500 points = +1 bomb range (max " + std::to_string(MAX_BOMB_RANGE) + ")",
        }),
        section("LEGEND", {
            "# Wall (solid)    % Wall (breakable)    P Player",
            "E Enemy           X Boss                * Explosion",
            "B Player bomb     O Boss bomb           K Blast    + Heal",
        }),
    }) | center;

    auto back = text("Press ESC to return") | col(Palette::DIM) | center;

    return vbox({
        emptyElement() | flex_grow,
        title,
        emptyElement() | size(HEIGHT, EQUAL, 1),
        info,
        emptyElement() | size(HEIGHT, EQUAL, 2),
        back,
        emptyElement() | flex_grow,
    }) | bgcol(Palette::BG) | borderRounded | hcenter;
}

// ============================================================
// Render: Main menu (beautified)
// ============================================================
Element RenderMenu(Game& game) {
    // Gradient-colored title using individual letters
    auto bomb_icon = text("~  BOMBERMAN  ~") | col(Palette::GOLD) | bold | center;

    // Title with gradient colors
    auto title_line1 = hbox({
        text("B") | col(Palette::TITLE3) | bold,
        text("O") | col(Palette::TITLE2) | bold,
        text("M") | col(Palette::TITLE) | bold,
        text("B") | col(Palette::GOLD) | bold,
        text("E") | col(Palette::GOLD) | bold,
        text("R") | col(Palette::TITLE) | bold,
        text("M") | col(Palette::TITLE2) | bold,
        text("A") | col(Palette::TITLE3) | bold,
        text("N") | col(Palette::TITLE2) | bold,
    }) | center;

    auto subtitle = text("FTXUI Terminal Edition") | col(Palette::DIM) | center;

    auto makeItem = [&](int idx, const std::string& label) -> Element {
        if (game.menu_sel == idx) {
            return hbox({
                text("  > ") | col(Palette::GOLD) | bold,
                text(label) | col(Palette::BG) | bold,
                text(" <  ") | col(Palette::GOLD) | bold,
            }) | bgcol(Palette::GOLD) | center;
        }
        return text("    " + label + "    ") | col(Palette::WHITE) | center;
    };

    auto menu = vbox({
        makeItem(0, "START GAME"),
        emptyElement() | size(HEIGHT, EQUAL, 1),
        makeItem(1, "HOW TO PLAY"),
        emptyElement() | size(HEIGHT, EQUAL, 1),
        makeItem(2, "QUIT"),
    }) | center;

    auto footer = hbox({
        text("▲ ") | col(Palette::GOLD),
        text("▼") | col(Palette::GOLD),
        text(" Navigate  ") | col(Palette::DIM),
        text("ENTER") | col(Palette::GREEN) | bold,
        text(" Select") | col(Palette::DIM),
    }) | center;

    return hbox({
        emptyElement() | flex_grow,
        vbox({
            emptyElement() | flex_grow,
            bomb_icon,
            title_line1,
            subtitle,
            emptyElement() | size(HEIGHT, EQUAL, 2),
            menu,
            emptyElement() | size(HEIGHT, EQUAL, 4),
            footer,
            emptyElement() | flex_grow,
        }) | bgcol(Palette::BG) | borderRounded | size(WIDTH, EQUAL, 35),
        emptyElement() | flex_grow,
    });
}

// ============================================================
// Render: Pause overlay
// ============================================================
Element RenderPauseOverlay() {
    return vbox({
        text(" PAUSED ") | col(Palette::GOLD) | bold | center,
        emptyElement() | size(HEIGHT, EQUAL, 1),
        text("Press ESC to resume") | col(Palette::DIM) | center,
    }) | borderRounded | bgcol(Palette::OVERLAY) | center;
}

// ============================================================
// Main game scene
// ============================================================
Element RenderGameScene(Game& game) {
    auto map_elem = RenderMap(game) | border | bgcol(Palette::BG);
    auto kb_panel = RenderKeyboardPanel(game);

    auto main_area = hbox({
        map_elem,
        kb_panel | size(WIDTH, GREATER_THAN, 20),
    });

    Element scene = game.paused
        ? dbox({main_area, RenderPauseOverlay() | center})
        : main_area;

    return vbox({
        RenderHUD(game),
        emptyElement() | flex_grow,
        scene | center,
        emptyElement() | flex_grow,
        RenderInstructions(),
    }) | bgcol(Palette::BG);
}

// ============================================================
// Main renderer
// ============================================================
Element Render(Game& game) {
    switch (game.screen) {
        case GameScreen::MENU:     return RenderMenu(game);
        case GameScreen::GAME_OVER:return RenderGameOver(game);
        case GameScreen::VICTORY:  return RenderVictory(game);
        case GameScreen::HOWTO:    return RenderHowTo();
        case GameScreen::PLAYING:  return RenderGameScene(game);
    }
    return text("Unknown screen state");
}

// ============================================================
// Keyboard legend content for menu screen
// ============================================================
Element RenderMenuControls() {
    return hbox({
        text("▲▼") | col(Palette::GOLD) | bold,
        text(" Navigate  ") | col(Palette::DIM),
        text("ENTER") | col(Palette::GREEN) | bold,
        text(" Select  ") | col(Palette::DIM),
        text("ESC") | col(Palette::RED) | bold,
        text(" Back") | col(Palette::DIM),
    }) | center | bgcol(Palette::BG);
}

// ============================================================
// Input handling
// ============================================================
bool HandleInput(Game& game, Event event, ScreenInteractive& screen) {
    // --- Menu ---
    if (game.screen == GameScreen::MENU) {
        if (event == Event::ArrowUp || event == Event::Character('w')) {
            game.menu_sel = (game.menu_sel - 1 + 3) % 3;
            return true;
        }
        if (event == Event::ArrowDown || event == Event::Character('s')) {
            game.menu_sel = (game.menu_sel + 1) % 3;
            return true;
        }
        if (event == Event::Return) {
            switch (game.menu_sel) {
                case 0: game.FullReset(); game.screen = GameScreen::PLAYING; break;
                case 1: game.screen = GameScreen::HOWTO; break;
                case 2: screen.Exit(); break;
            }
            return true;
        }
        if (event == Event::Escape) { screen.Exit(); return true; }
        return false;
    }

    // --- How to play ---
    if (game.screen == GameScreen::HOWTO) {
        if (event == Event::Escape) { game.screen = GameScreen::MENU; return true; }
        return false;
    }

    // --- Game over / Victory ---
    if (game.screen == GameScreen::GAME_OVER || game.screen == GameScreen::VICTORY) {
        if (event == Event::Return) {
            if (game.screen == GameScreen::VICTORY) {
                game.ResetLevel(game.level + 1);
                game.screen = GameScreen::PLAYING;
            } else {
                game.screen = GameScreen::MENU;
            }
            return true;
        }
        if (event == Event::Escape) { game.screen = GameScreen::MENU; return true; }
        return false;
    }

    // --- Playing ---
    if (game.screen == GameScreen::PLAYING) {
        if (event == Event::Escape) { game.TogglePause(); return true; }
        if (game.paused) return false;

        if (event == Event::ArrowUp    || event == Event::Character('w') || event == Event::Character('W'))
            { game.MovePlayer(Dir::UP);    return true; }
        if (event == Event::ArrowDown  || event == Event::Character('s') || event == Event::Character('S'))
            { game.MovePlayer(Dir::DOWN);  return true; }
        if (event == Event::ArrowLeft  || event == Event::Character('a') || event == Event::Character('A'))
            { game.MovePlayer(Dir::LEFT);  return true; }
        if (event == Event::ArrowRight || event == Event::Character('d') || event == Event::Character('D'))
            { game.MovePlayer(Dir::RIGHT); return true; }
        if (event == Event::Character(' '))
            { game.PlaceBomb(); return true; }

        return false;
    }

    return false;
}

// ============================================================
// Main
// ============================================================
int main() {
    auto screen = ScreenInteractive::Fullscreen();
    Game game;
    AudioManager audio;
    audio.Start();

    auto prev_screen = game.screen;

    auto component = Renderer([&] { return Render(game); });
    component |= CatchEvent([&](Event event) { return HandleInput(game, event, screen); });

    Loop loop(&screen, component);
    using clock = std::chrono::steady_clock;
    auto last_time = clock::now();

    while (!loop.HasQuitted()) {
        loop.RunOnce();

        // BGM transitions on screen change
        if (game.screen != prev_screen) {
            prev_screen = game.screen;
            if (game.screen == GameScreen::MENU || game.screen == GameScreen::HOWTO)
                audio.SetBGM(0);  // menu melody
            else if (game.screen == GameScreen::PLAYING)
                audio.SetBGM(1);  // playing melody
        }

        // Play pending sound effect
        if (game.pending_sfx >= 0) {
            audio.PlaySFX(game.pending_sfx);
            game.pending_sfx = -1;
        }

        auto now = clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - last_time).count();

        if (elapsed >= 16000) {
            int frames = std::min((int)(elapsed / 16000), 5);
            for (int i = 0; i < frames; i++) game.Update();
            last_time = now;
        }

        screen.RequestAnimationFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    audio.Stop();
    return 0;
}
