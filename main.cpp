// =============================================================================
//  PIXEL ROGUE — 2D Pixel-Art Roguelike (offline), C++17 + SFML 2.6
//  Все спрайты генерируются в коде (внешние ассеты не нужны, кроме шрифта).
//  Управление: WASD — движение, мышь — прицел, ЛКМ — атака,
//              ПРОБЕЛ / ПКМ — навык, E — взаимодействие, Esc — пауза.
// =============================================================================
#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <SFML/System.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "security.hpp"

using Vec = sf::Vector2f;
using Col = sf::Color;

// ------------------------------- константы ---------------------------------
constexpr int TS = 16;                  // размер тайла (px)
constexpr int RW = 24, RH = 14;         // размер комнаты (тайлы)
constexpr float VW = 320.f, VH = 180.f; // виртуальное разрешение (масштаб x4 -> 1280x720)
constexpr int SCALE = 4;
constexpr float PI = 3.14159265f;
constexpr int STAGES = 5;

// ------------------------------- утилиты -----------------------------------
static std::mt19937 g_rng{std::random_device{}()};
static float rf(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }
static int ri(int a, int b) { return std::uniform_int_distribution<int>(a, b)(g_rng); }
static float len(Vec v) { return std::sqrt(v.x * v.x + v.y * v.y); }
static Vec norm(Vec v) { float l = len(v); return l > 1e-4f ? Vec(v.x / l, v.y / l) : Vec(0, 0); }
static Vec dirA(float a) { return Vec(std::cos(a), std::sin(a)); }
static float angOf(Vec v) { return std::atan2(v.y, v.x); }
static float deg(float r) { return r * 180.f / PI; }
static float angDiff(float a, float b) {
    float d = std::fmod(a - b + PI, 2 * PI);
    if (d < 0) d += 2 * PI;
    return d - PI;
}
static Vec rnd(Vec v) { return Vec(std::round(v.x), std::round(v.y)); }  // pixel snap
static Col alpha(Col c, int a) { c.a = static_cast<sf::Uint8>(std::max(0, std::min(255, a))); return c; }

// ------------------------------- перечисления ------------------------------
enum class Cls { Knight = 0, Mage = 1, Rogue = 2 };
enum class WKind { Melee, Proj };
enum class Fx { None, Burn, Slow };
enum class EType { Melee, Ranged, Shield, Boss };
enum class BossId { Brute = 0, Ghost, Necro, Abyss, Core };
enum class Scene { Menu, Game, Paused, Victory, Defeat };

// ------------------------------- классы ------------------------------------
struct ClassDef {
    const char *name, *skill, *skillDesc, *speedTxt, *skinName;
    float hp, armor, speed, cd;
};
static const ClassDef CLASSES[3] = {
    {"Рыцарь", "Щит и Сокрушение", "5 с неуязвимости, x1.5 скорость атаки", "Средняя", "Золотой Паладин", 120, 5, 75, 12},
    {"Маг", "Огненный всплеск", "8 огненных шаров по кругу, AoE + поджог", "Высокая", "Багровый Чародей", 70, 0, 92, 8},
    {"Разбойник", "Рывок сквозь Бездну", "Дэш к прицелу, неуязвимость, урон", "Очень высокая", "Тень Бездны", 85, 2, 108, 4}};

// ------------------------------- оружие ------------------------------------
struct Weapon {
    std::string name;
    WKind kind = WKind::Melee;
    float dmg = 10, interval = 0.5f, reach = 0, arc = 0, knock = 0;
    float speed = 0, life = 0, spread = 0, mana = 0, aoe = 0, crit = 0;
    int count = 1, icon = 0;
    bool pierce = false, wave = false;
    Fx fx = Fx::None;
    Col col = Col(200, 200, 210);
};
static Weapon mel(const char* n, float dmg, float iv, float reach, float arc, float kn, int icon, Col c) {
    Weapon w; w.name = n; w.kind = WKind::Melee; w.dmg = dmg; w.interval = iv;
    w.reach = reach; w.arc = arc; w.knock = kn; w.icon = icon; w.col = c; return w;
}
static Weapon prj(const char* n, float dmg, float iv, float spd, float life, int icon, Col c) {
    Weapon w; w.name = n; w.kind = WKind::Proj; w.dmg = dmg; w.interval = iv;
    w.speed = spd; w.life = life; w.icon = icon; w.col = c; return w;
}
// icon: 0 клинок, 1 топор, 2 булава, 3 сюрикен, 4 арбалет, 5 пистолет, 6 посох, 7 фолиант, 8 жезл
static Weapon startWeapon(Cls c) {
    if (c == Cls::Knight) return mel("Ржавый меч", 22, 0.45f, 28, 110, 60, 0, Col(170, 150, 130));
    if (c == Cls::Mage) { Weapon w = prj("Деревянный посох", 14, 0.4f, 140, 1.2f, 6, Col(120, 200, 255)); w.mana = 6; return w; }
    Weapon w = mel("Кинжалы новичка", 12, 0.22f, 20, 80, 20, 0, Col(200, 205, 215)); return w;
}
static std::vector<Weapon> weaponPool(Cls c) {
    std::vector<Weapon> v;
    if (c == Cls::Knight) {
        v.push_back(mel("Двуручный меч", 45, 0.85f, 36, 150, 90, 0, Col(210, 215, 230)));
        v.push_back(mel("Боевой топор", 38, 0.7f, 30, 130, 70, 1, Col(190, 190, 205)));
        v.push_back(mel("Булава", 32, 0.6f, 26, 100, 170, 2, Col(150, 150, 165)));
        Weapon w = mel("Энергетический клинок", 26, 0.35f, 32, 110, 50, 0, Col(90, 230, 255)); w.wave = true; v.push_back(w);
    } else if (c == Cls::Mage) {
        Weapon w;
        w = prj("Посох огня", 18, 0.5f, 150, 1.2f, 6, Col(255, 140, 40)); w.mana = 10; w.fx = Fx::Burn; w.aoe = 20; v.push_back(w);
        w = prj("Посох льда", 16, 0.45f, 150, 1.2f, 6, Col(120, 220, 255)); w.mana = 9; w.fx = Fx::Slow; v.push_back(w);
        w = prj("Посох молнии", 14, 0.25f, 300, 0.5f, 6, Col(255, 240, 90)); w.mana = 6; w.pierce = true; v.push_back(w);
        w = prj("Магический фолиант", 12, 0.6f, 160, 1.1f, 7, Col(190, 110, 255)); w.mana = 14; w.count = 3; w.spread = 26; v.push_back(w);
        w = prj("Дальнобойный жезл", 20, 0.55f, 320, 1.6f, 8, Col(235, 235, 255)); w.mana = 7; v.push_back(w);
    } else {
        Weapon w;
        w = prj("Метательные ножи", 16, 0.3f, 230, 0.6f, 0, Col(210, 215, 225)); v.push_back(w);
        w = prj("Сюрикены", 11, 0.35f, 200, 0.7f, 3, Col(190, 195, 210)); w.count = 3; w.spread = 20; v.push_back(w);
        w = prj("Лёгкий арбалет", 34, 0.7f, 300, 1.0f, 4, Col(200, 170, 120)); w.pierce = true; v.push_back(w);
        w = mel("Скрытые клинки", 18, 0.25f, 18, 70, 15, 0, Col(110, 110, 130)); w.crit = 0.35f; v.push_back(w);
        w = prj("Парные пистолеты", 9, 0.15f, 260, 0.7f, 5, Col(255, 220, 120)); w.spread = 5; v.push_back(w);
    }
    return v;
}

// ------------------------------- сущности ----------------------------------
struct Player {
    Vec pos{192, 112};
    Cls cls = Cls::Knight;
    float hp = 100, maxHp = 100, armor = 0, speed = 80, mana = 100, maxMana = 100;
    Weapon w;
    float atkCd = 0, skillCd = 0, skillT = 0, hitInv = 0, hitFlash = 0, aimAng = 0;
    float swingT = 0, swingDur = 0.15f, swingDir = 1;
    bool dashing = false, skinned = false, alt = false;
    Vec dashDir{1, 0};
    float dashLeft = 0;
    std::vector<int> dashHit;
};

struct Enemy {
    int id = 0;
    EType type = EType::Melee;
    BossId boss = BossId::Brute;
    Vec pos, kb, target, dirv;
    float hp = 1, maxHp = 1, r = 6, speed = 50, dmg = 5;
    float cd = 0, flash = 0, burnT = 0, burnTick = 0, slowT = 0, knockT = 0, facing = 0;
    float spawnT = 0.6f, t = 0, t2 = 0, t3 = 0, invT = 0, alphaV = 1;
    int state = 0, cnt = 0, phase = 1;
    bool alive = true, hitDone = false;
    float strafe = 1;
    std::string name;
};

struct Proj {
    Vec pos, vel;
    float dmg = 5, life = 1, r = 3, aoe = 0;
    bool friendly = false, pierce = false, dead = false;
    Fx fx = Fx::None;
    Col col = Col::White;
    std::vector<int> hit;
};
struct Slash { Vec pos; float ang, arc, reach, t, maxT; Col col; };
struct Boom { Vec pos; float r, t, maxT; Col col; };
struct Tele { Vec pos; float r, ang, length, t, maxT; bool line; };
struct FText { Vec pos; std::string s; float t; Col c; unsigned size; };
struct Chest { Vec pos; bool open = false; };
struct Pickup { Vec pos; float heal = 20; bool taken = false; };

struct Room {
    int gx = 0, gy = 0, type = 0;  // type: 0 обычная, 1 старт, 2 выход/босс
    bool door[4] = {false, false, false, false};  // 0 вверх,1 вправо,2 вниз,3 влево
    bool visited = false, cleared = false, closed = false, portal = false;
    int wave2 = 0;
    int tiles[RH][RW] = {};  // 0 пол, 1 стена, 2 препятствие, 3 дверь
    std::vector<Chest> chests;
    std::vector<Pickup> pickups;
};
static const int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};

// ------------------------------- сохранения --------------------------------
struct Save {
    bool skin[3] = {false, false, false};
    static std::string payload(const bool* s) {
        return std::string("k=") + (s[0] ? "1" : "0") + ";m=" + (s[1] ? "1" : "0") + ";r=" + (s[2] ? "1" : "0");
    }
    void load() {
        std::ifstream f("save.json");
        if (!f) return;
        std::stringstream ss; ss << f.rdbuf();
        std::string j = ss.str();
        auto flag = [&](const char* k) {
            auto p = j.find(std::string("\"") + k + "\":");
            if (p == std::string::npos) return false;
            p += std::strlen(k) + 3;
            return j.compare(p, 4, "true") == 0;
        };
        bool tmp[3] = {flag("knight"), flag("mage"), flag("rogue")};
        auto p = j.find("\"sig\":\"");
        if (p == std::string::npos || j.size() < p + 7 + 64) return;
        std::string sig = j.substr(p + 7, 64);
        // Файл подписан HMAC-SHA256: ручная правка save.json = подпись не совпадёт = игнор.
        if (sec::constTimeEq(sec::hmacHex(sec::embeddedKey(), payload(tmp)), sig))
            for (int i = 0; i < 3; ++i) skin[i] = tmp[i];
    }
    void store() const {
        std::ofstream f("save.json", std::ios::trunc);
        auto b = [](bool v) { return v ? "true" : "false"; };
        f << "{\"skin_unlocked\":" << b(skin[0] || skin[1] || skin[2])
          << ",\"skins\":{\"knight\":" << b(skin[0]) << ",\"mage\":" << b(skin[1]) << ",\"rogue\":" << b(skin[2])
          << "},\"sig\":\"" << sec::hmacHex(sec::embeddedKey(), payload(skin)) << "\"}\n";
    }
};

// Дописываем генерацию пиксельных спрайтов (halfTex, tileTex, Assets) и отрисовку иконок оружия (drawIcon)

// ------------------------------- процедурные спрайты -----------------------
using Pal = std::map<char, Col>;
// Спрайт задаётся ЛЕВОЙ половиной (8 колонок) и зеркалится до 16x16.
static const std::vector<std::string> P_KNIGHT = {
    "........", "...ooooo", "..ogggww", "..oggggg", "..oooeee", "..osssss", "...ossss", ".oooaaaa",
    "ooaoaaaa", "ogoabbbb", "osoabbbb", ".ooaaaaa", "...aaaaa", "...aaa..", "..oooo..", "........"};
static const std::vector<std::string> P_MAGE = {
    ".......o", "......ob", ".....obb", "....obbb", "..ooobbb", "..oooooo", "....osss", "....oses",
    "...oaaaa", "..oaaaaa", ".osaaaay", ".osaaaaa", "..oaaaaa", "..oaaaaa", "...ooooo", "........"};
static const std::vector<std::string> P_ROGUE = {
    "........", "....oooo", "...oaaaa", "..oaaaaa", "..oaasss", "..oaaess", "..oabbbb", "...oaaaa",
    "..oaaaaa", ".ogoaaaa", ".osoabbb", "..ooaaaa", "...aaaaa", "...aaa..", "..oooo..", "........"};
static const std::vector<std::string> P_ORC = {
    "........", "..o.....", "..oo....", "..ooaaaa", "..oaaaaa", "..oaeaaa", "..oaaaww", "..oaaaaa",
    ".ooobbbb", "oabbbbbb", "oabbbbbb", ".oobbbbb", "..obbbbb", "..obb...", "..ooo...", "........"};
static const std::vector<std::string> P_CASTER = {
    "........", "....oooo", "...obbbb", "..obbbbb", "..obbbee", "..obbbbb", "..oobbbb", "...oaaaa",
    "..oaaaaa", ".ooaaaaa", ".oaaaaay", ".ooaaaaa", "..oaaaaa", "..oaaaaa", "...ooooo", "........"};
static const std::vector<std::string> P_HEART = {
    "........", "........", "..oooo..", ".orrwro.", ".orrrrro", ".orrrrrr", "..orrrrr", "...orrrr",
    "....orrr", ".....orr", "......or", ".......o", "........", "........", "........", "........"};
static const std::vector<std::string> P_CHEST = {
    "........", "........", "........", "........", ".ooooooo", ".obbbbbb", ".obbbbbb", ".ooooooy",
    ".obbbbby", ".obbbbbb", ".obbbbbb", ".ooooooo", "........", "........", "........", "........"};
static const std::vector<std::string> P_CHEST_OPEN = {
    "........", "........", "........", ".ooooooo", ".obbbbbb", ".ooooooo", ".odddddd", ".odddyyy",
    ".obbbbbb", ".obbbbbb", ".ooooooo", "........", "........", "........", "........", "........"};

static sf::Texture halfTex(const std::vector<std::string>& half, const Pal& pal) {
    sf::Image img; img.create(16, 16, Col::Transparent);
    for (int y = 0; y < 16 && y < (int)half.size(); ++y)
        for (int x = 0; x < 8; ++x) {
            char c = x < (int)half[y].size() ? half[y][x] : '.';
            auto it = pal.find(c);
            if (it == pal.end()) continue;
            img.setPixel(x, y, it->second);
            img.setPixel(15 - x, y, it->second);
        }
    sf::Texture t; t.loadFromImage(img); t.setSmooth(false); return t;
}
static sf::Texture tileTex(int kind, int variant) {
    sf::Image im; im.create(16, 16, Col::Black);
    std::mt19937 r(variant * 977 + kind * 131 + 7);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            int n = r() % 100;
            Col c;
            if (kind == 0) {  // пол
                c = variant ? Col(50, 44, 62) : Col(46, 40, 58);
                if (n < 7) c = Col(38, 33, 49); else if (n > 95) c = Col(66, 60, 80);
                if (x == 15 || y == 15) c = Col(36, 31, 46);
            } else if (kind == 1) {  // стена (кирпич)
                int row = y / 4, off = (row % 2) * 4;
                if (y % 4 == 0 || (x + off) % 8 == 0) c = Col(58, 52, 74);
                else c = Col(92 + n % 12, 84 + n % 10, 112 + n % 14);
                if (y < 2) c = Col(120, 112, 142);
            } else if (kind == 2) {  // препятствие-колонна
[29.11.2026 13:31] Maxim: c = Col(116 + n % 10, 108 + n % 10, 136 + n % 10);
                if (x < 2 || y < 2) c = Col(150, 142, 170);
                if (x > 13 || y > 13) c = Col(66, 60, 84);
            } else if (kind == 3) {  // открытая дверь
                c = Col(24, 20, 32);
                if (x < 2  x > 13  y < 2) c = Col(90, 80, 60);
            } else {  // закрытая дверь (решётка)
                c = Col(60, 60, 72);
                if (x % 4 == 1 || x % 4 == 2) c = Col(150, 150, 165);
                if (y % 8 == 3) c = Col(110, 100, 90);
                if (x < 1 || x > 14) c = Col(120, 60, 60);
            }
            im.setPixel(x, y, c);
        }
    sf::Texture t; t.loadFromImage(im); t.setSmooth(false); return t;
}

struct Assets {
    sf::Texture cls[3][2], melee, ranged, shield, boss[5], floor[2], wall, obst, doorO, doorC, chestC, chestO, heart;
    Assets() {
        auto C = [](int r, int g, int b) { return Col(r, g, b); };
        const Col O = C(20, 16, 28), W = C(235, 238, 248), E = C(25, 25, 35), SK = C(240, 192, 152);
        auto H = [&](const std::vector<std::string>& p, const Pal& pal) { return halfTex(p, pal); };
        // Рыцарь / Маг / Разбойник: [0] обычный, [1] эксклюзивный скин
        cls[0][0] = H(P_KNIGHT, {{'o', O}, {'g', C(170, 175, 190)}, {'w', W}, {'e', E}, {'s', SK}, {'a', C(70, 110, 205)}, {'b', C(240, 210, 90)}});
        cls[0][1] = H(P_KNIGHT, {{'o', O}, {'g', C(245, 245, 255)}, {'w', W}, {'e', E}, {'s', SK}, {'a', C(225, 185, 55)}, {'b', C(190, 45, 45)}});
        cls[1][0] = H(P_MAGE, {{'o', O}, {'b', C(120, 60, 200)}, {'s', SK}, {'e', E}, {'a', C(60, 80, 190)}, {'y', C(240, 200, 70)}});
        cls[1][1] = H(P_MAGE, {{'o', O}, {'b', C(30, 25, 50)}, {'s', SK}, {'e', E}, {'a', C(205, 45, 90)}, {'y', C(90, 240, 255)}});
        cls[2][0] = H(P_ROGUE, {{'o', O}, {'a', C(50, 120, 70)}, {'b', C(30, 30, 38)}, {'s', SK}, {'e', E}, {'g', C(170, 175, 190)}});
        cls[2][1] = H(P_ROGUE, {{'o', O}, {'a', C(60, 55, 85)}, {'b', C(210, 40, 50)}, {'s', SK}, {'e', E}, {'g', C(170, 175, 190)}});
        // Враги
        melee = H(P_ORC, {{'o', O}, {'a', C(190, 70, 60)}, {'b', C(120, 40, 45)}, {'e', C(255, 230, 60)}, {'w', W}});
        ranged = H(P_CASTER, {{'o', O}, {'b', C(110, 70, 160)}, {'a', C(70, 50, 110)}, {'e', C(120, 255, 160)}, {'y', C(255, 200, 60)}});
        shield = H(P_KNIGHT, {{'o', O}, {'g', C(150, 160, 175)}, {'w', W}, {'e', C(255, 80, 80)}, {'s', C(120, 120, 130)}, {'a', C(110, 115, 130)}, {'b', C(180, 60, 60)}});
        // Боссы
        boss[0] = H(P_ORC, {{'o', O}, {'a', C(210, 130, 60)}, {'b', C(110, 70, 40)}, {'e', C(255, 60, 40)}, {'w', W}});
        boss[1] = H(P_MAGE, {{'o', C(40, 60, 90)}, {'b', C(170, 210, 255)}, {'s', C(220, 240, 255)}, {'e', C(30, 60, 160)}, {'a', C(120, 170, 230)}, {'y', W}});
        boss[2] = H(P_CASTER, {{'o', O}, {'b', C(40, 90, 60)}, {'a', C(30, 50, 40)}, {'e', C(150, 255, 90)}, {'y', C(210, 255, 200)}});
        boss[3] = H(P_KNIGHT, {{'o', C(10, 5, 20)}, {'g', C(70, 40, 110)}, {'w', C(160, 100, 220)}, {'e', C(255, 40, 80)}, {'s', C(40, 30, 60)}, {'a', C(45, 25, 80)}, {'b', C(200, 40, 120)}});
        boss[4] = H(P_KNIGHT, {{'o', O}, {'g', C(220, 235, 245)}, {'w', W}, {'e', C(80, 240, 255)}, {'s', C(60, 90, 120)}, {'a', C(40, 150, 200)}, {'b', C(255, 215, 80)}});
        floor[0] = tileTex(0, 0); floor[1] = tileTex(0, 1);
        wall = tileTex(1, 0); obst = tileTex(2, 0); doorO = tileTex(3, 0); doorC = tileTex(4, 0);
        Pal chestP = {{'o', O}, {'b', C(150, 95, 45)}, {'y', C(240, 200, 70)}, {'d', C(40, 25, 20)}};
        chestC = H(P_CHEST, chestP); chestO = H(P_CHEST_OPEN, chestP);
        heart = H(P_HEART, {{'o', O}, {'r', C(225, 50, 70)}, {'w', C(255, 190, 200)}});
    }
};

// ------------------------------- иконки оружия -----------------------------
[29.11.2026 13:31] Maxim: // Иконка рисуется в локальных координатах: ось +X — «вперёд» оружия.
static void drawIcon(sf::RenderTarget& t, const sf::Transform& tr, const Weapon& w) {
    sf::RenderStates rs(tr);
    auto R = [&](float x, float y, float ww, float hh, Col c) {
        sf::RectangleShape r(Vec(ww, hh)); r.setPosition(x, y); r.setFillColor(c); t.draw(r, rs);
    };
    const Col metal(205, 210, 222), wood(130, 90, 50), gold(235, 195, 75), c = w.col;
    switch (w.icon) {
        case 0: { float L = std::max(8.f, w.reach * 0.45f);
            R(-3, -1, 5, 2, wood); R(2, -3, 1.5f, 6, gold); R(3.5f, -1.5f, L, 3, c); R(3.5f + L, -0.5f, 2, 1, c); break; }
        case 1: R(-3, -1, 14, 2, wood); R(8, -6, 4, 12, c); R(12, -4, 1.5f, 8, metal); break;
        case 2: R(-3, -1, 12, 2, wood); R(8, -4, 6, 8, c); R(9, -5, 4, 1, metal); break;
        case 3: R(-1, -6, 2, 12, c); R(-6, -1, 12, 2, c); R(-2, -2, 4, 4, metal); break;
        case 4: R(-3, -1, 14, 2, wood); R(7, -6, 2, 12, metal); R(-2, -0.5f, 12, 1, c); break;
        case 5: R(-2, -2, 9, 3, metal); R(-2, 1, 3, 4, wood); R(7, -1.5f, 3, 2, c); break;
        case 6: { R(-4, -1, 16, 2, wood);
            sf::CircleShape o(3.f, 8); o.setPosition(10, -3); o.setFillColor(c); t.draw(o, rs); break; }
        case 7: R(-2, -4, 8, 8, c); R(-2, -4, 1.5f, 8, gold); R(1, -2, 3, 1, Col::White); break;
        default: R(-3, -0.5f, 12, 1.5f, wood); R(9, -1.5f, 3, 3, c); break;
    }
}
// =============================================================================
//                                   ИГРА
// =============================================================================
class Game {
public:
    Game();
    void run();

private:
    // --- окно/ресурсы
    sf::RenderWindow win;
    sf::Font font;
    sf::Text txt;
    sf::Sprite sp;
    Assets* A = nullptr;
    Save save;
    sf::View worldView;

    // --- меню/состояние
    Scene scene = Scene::Menu;
    int selCls = 0;
    bool useSkin = false;

    // --- забег
    Player pl;
    std::vector<Room> rooms;
    int cur = 0, stage = 1, nextId = 1;
    std::vector<Enemy> en, spawnQ;
    std::vector<Proj> pr;
    std::vector<Slash> sl;
    std::vector<Boom> bo;
    std::vector<Tele> te;
    std::vector<FText> ft;
    BossId bossId = BossId::Brute;
    float victoryT = -1, shake = 0, bannerT = 0, timeAcc = 0;
    Vec camC{192, 112}, camSnap{192, 112}, lastKill{192, 112};
    std::string banner;

    // --- структура
    struct Btn { float x, y, w, h; std::string label; };

    // --- главные методы
    void events();
    void update(float dt);
    void render();

    // --- генерация
    void startRun();
    void genStage();
    void buildRoom(Room& r);
    void enterRoom(int idx, int fromDir);
    Enemy makeEnemy(EType t, Vec p);
    void spawnWave(int n);
    void spawnBoss();
    Vec randFloorPos(float minDist);

    // --- коллизии
    bool solidAt(float x, float y) const;
    bool boxBlocked(float x, float y, float hr) const;
    void moveCol(Vec& p, Vec d, float hr);

    // --- логика
    void updatePlayer(float dt);
    void playerAttack();
    void useSkill();
    void hurtPlayer(float dmg);
    bool hitEnemy(Enemy& e, float dmg, Vec src, Fx fx, float knock, bool crit = false);
    void dot(Enemy& e, float dmg);
    void killEnemy(Enemy& e);
    void updateEnemy(Enemy& e, float dt);
    void updateBoss(Enemy& e, float dt);
    void updateProjs(float dt);
    void explode(const Proj& p);
    void shoot(Vec pos, float ang, float spd, float dmg, Col c, float r = 3, float life = 3);
    void checkRoom();
    void interact();
    void updateCamera(float dt);
    int minions() const;
    void addText(Vec p, const std::string& s, Col c, unsigned size = 18) { ft.push_back({p, s, 0.9f, c, size}); }
    void addBoom(Vec p, float r, float t, Col c) { bo.push_back({p, r, t, t, c}); }
    void addTele(Vec p, float r, float t) { te.push_back({p, r, 0, 0, t, t, false}); }
    void addLine(Vec p, float ang, float l, float t) { te.push_back({p, 0, ang, l, t, t, true}); }
    void setBanner(const std::string& s) { banner = s; bannerT = 2.2f; }

    // --- отрисовка
    void renderWorld();
    void renderHUD();
    void renderMenu();
    void renderOverlay();
    void drawEnemy(const Enemy& e);
    void drawPlayer();
    void spr(const sf::Texture& t, Vec p, float scale = 1, bool flip = false, Col c = Col::White);
    void tileSpr(const sf::Texture& t, int x, int y);
    void text(const std::string& s, float x, float y, unsigned size, Col c, int align = 0);
    void rect(float x, float y, float w, float h, Col fill, Col outline = Col::Transparent, float th = 0);
    void bar(float x, float y, float w, float h, float frac, Col fill);
    void button(const Btn& b);
    bool hit(const Btn& b, sf::Vector2i m) const { return sf::FloatRect(b.x, b.y, b.w, b.h).contains(Vec((float)m.x, (float)m.y)); }
    Vec toScreen(Vec w) const { return (w - (camSnap - Vec(VW / 2, VH / 2))) * (float)SCALE; }
    bool skinFor(int i) const { return i == selCls && useSkin && save.skin[i]; }

    Btn btnStart{660, 590, 300, 56, "Начать забег"}, btnSkin{320, 590, 300, 56, ""};
    Btn btnMenu{540, 520, 200, 56, "В главное меню"}, btnResume{540, 330, 200, 56, "Продолжить"}, btnQuit{540, 400, 200, 56, "В меню"};
};

// ----------------------------------------------------------------------------
Game::Game() {
    win.create(sf::VideoMode(1280, 720), "Pixel Rogue", sf::Style::Titlebar | sf::Style::Close);
    win.setFramerateLimit(60);
    const char* fonts[] = {"assets/font.ttf", "font.ttf", "C:/Windows/Fonts/arial.ttf", "C:/Windows/Fonts/segoeui.ttf",
                           "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                           "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
                           "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
                           "/System/Library/Fonts/Supplemental/Arial.ttf"};
    bool ok = false;
    for (auto f : fonts) if (font.loadFromFile(f)) { ok = true; break; }
    if (!ok) { std::fprintf(stderr, "Не найден шрифт с кириллицей. Положите TTF в assets/font.ttf\n"); std::exit(1); }
    font.setSmooth(false);
    txt.setFont(font);
    A = new Assets();
    worldView = sf::View(Vec(VW / 2, VH / 2), Vec(VW, VH));
    save.load();
}

void Game::run() {
    sf::Clock clk;
    while (win.isOpen()) {
        float dt = std::min(clk.restart().asSeconds(), 1.f / 30.f);
        events();
        if (scene == Scene::Game) update(dt);
        timeAcc += dt;
        render();
    }
    delete A;
}

// ------------------------------- события -----------------------------------
void Game::events() {
    sf::Event ev;
    while (win.pollEvent(ev)) {
        if (ev.type == sf::Event::Closed) win.close();
        if (ev.type == sf::Event::KeyPressed) {
            auto k = ev.key.code;
            if (scene == Scene::Menu) {
                if (k == sf::Keyboard::Left || k == sf::Keyboard::A) selCls = (selCls + 2) % 3;
                if (k == sf::Keyboard::Right || k == sf::Keyboard::D) selCls = (selCls + 1) % 3;
                if (k == sf::Keyboard::S && save.skin[selCls]) useSkin = !useSkin;
                if (k == sf::Keyboard::Return || k == sf::Keyboard::Space) startRun();
                if (k == sf::Keyboard::Escape) win.close();
            } else if (scene == Scene::Game) {
                if (k == sf::Keyboard::Escape) scene = Scene::Paused;
                if (k == sf::Keyboard::E) interact();
                if (k == sf::Keyboard::Space) useSkill();
            } else if (scene == Scene::Paused) {
                if (k == sf::Keyboard::Escape) scene = Scene::Game;
            } else if (k == sf::Keyboard::Return || k == sf::Keyboard::Escape) {
                scene = Scene::Menu;  // Victory / Defeat
            }
        }
        if (ev.type == sf::Event::MouseButtonPressed) {
            sf::Vector2i m(ev.mouseButton.x, ev.mouseButton.y);
            if (ev.mouseButton.button == sf::Mouse::Left) {
                if (scene == Scene::Menu) {
                    for (int i = 0; i < 3; ++i)
                        if (sf::FloatRect(70.f + i * 390, 140, 360, 420).contains(Vec((float)m.x, (float)m.y))) {
                            if (selCls != i) useSkin = false;
                            selCls = i;
                        }
                    if (hit(btnSkin, m) && save.skin[selCls]) useSkin = !useSkin;
                    if (hit(btnStart, m)) startRun();
                } else if (scene == Scene::Paused) {
                    if (hit(btnResume, m)) scene = Scene::Game;
                    if (hit(btnQuit, m)) scene = Scene::Menu;
                } else if (scene == Scene::Victory || scene == Scene::Defeat) {
                    if (hit(btnMenu, m)) scene = Scene::Menu;
                }
            }
            if (ev.mouseButton.button == sf::Mouse::Right && scene == Scene::Game) useSkill();
        }
    }
}
// ------------------------------- генерация ---------------------------------
void Game::startRun() {
    const ClassDef& cd = CLASSES[selCls];
    pl = Player();
    pl.cls = static_cast<Cls>(selCls);
    pl.maxHp = pl.hp = cd.hp;
    pl.armor = cd.armor;
    pl.speed = cd.speed;
    pl.w = startWeapon(pl.cls);
    pl.skinned = useSkin && save.skin[selCls];
    stage = 1;
    victoryT = -1;
    genStage();
    enterRoom(0, -1);
    setBanner("Этап 1/5");
    scene = Scene::Game;
}

void Game::genStage() {
    static const int counts[STAGES] = {4, 6, 8, 9, 11};
    int n = counts[stage - 1];
    rooms.clear();
    std::map<std::pair<int, int>, int> at;
    Room first; first.type = 1;
    rooms.push_back(first);
    at[{0, 0}] = 0;
    while ((int)rooms.size() < n) {
        int pi = ri(0, (int)rooms.size() - 1), d = ri(0, 3);
        int nx = rooms[pi].gx + DX[d], ny = rooms[pi].gy + DY[d];
        if (at.count({nx, ny})) continue;
        rooms[pi].door[d] = true;
        Room r; r.gx = nx; r.gy = ny; r.door[(d + 2) % 4] = true;
        at[{nx, ny}] = (int)rooms.size();
        rooms.push_back(r);
    }
    // выход/босс-арена = самая далёкая комната (BFS по дверям)
    std::vector<int> dist(rooms.size(), -1);
    std::vector<int> q{0}; dist[0] = 0;
    for (size_t h = 0; h < q.size(); ++h) {
        const Room& r = rooms[q[h]];
        for (int d = 0; d < 4; ++d)
            if (r.door[d]) {
                int j = at[{r.gx + DX[d], r.gy + DY[d]}];
                if (dist[j] < 0) { dist[j] = dist[q[h]] + 1; q.push_back(j); }
            }
    }
    int best = 1;
    for (size_t i = 1; i < rooms.size(); ++i) if (dist[i] > dist[best]) best = (int)i;
    rooms[best].type = 2;
    for (auto& r : rooms) buildRoom(r);
    // хотя бы один сундук на этапе
    bool anyChest = false;
    std::vector<int> normal;
    for (size_t i = 0; i < rooms.size(); ++i) {
        if (!rooms[i].chests.empty()) anyChest = true;
        if (rooms[i].type == 0) normal.push_back((int)i);
    }
    if (!anyChest && !normal.empty()) {
        Room& r = rooms[normal[ri(0, (int)normal.size() - 1)]];
        for (int tries = 0; tries < 50; ++tries) {
            int x = ri(3, RW - 4), y = ri(3, RH - 4);
            if (r.tiles[y][x] == 0) { Chest c; c.pos = Vec(x * TS + 8.f, y * TS + 8.f); r.chests.push_back(c); break; }
        }
    }
}

void Game::buildRoom(Room& r) {
    for (int y = 0; y < RH; ++y)
        for (int x = 0; x < RW; ++x) r.tiles[y][x] = (x == 0  y == 0  x == RW - 1 || y == RH - 1) ? 1 : 0;
    if (r.door[0]) r.tiles[0][RW / 2 - 1] = r.tiles[0][RW / 2] = 3;
    if (r.door[2]) r.tiles[RH - 1][RW / 2 - 1] = r.tiles[RH - 1][RW / 2] = 3;
    if (r.door[3]) r.tiles[RH / 2 - 1][0] = r.tiles[RH / 2][0] = 3;
    if (r.door[1]) r.tiles[RH / 2 - 1][RW - 1] = r.tiles[RH / 2][RW - 1] = 3;
    bool bossRoom = (r.type == 2 && stage == STAGES);
    if (bossRoom) {
        int px[4] = {6, 17, 6, 17}, py[4] = {4, 4, 9, 9};
        for (int i = 0; i < 4; ++i) r.tiles[py[i]][px[i]] = 2;
        return;
    }
    if (r.type == 1) return;
    int n = ri(2, 5);
    for (int i = 0; i < n; ++i) {
        int x = ri(4, RW - 5), y = ri(3, RH - 4);
        if (std::abs(x - RW / 2) <= 1 && std::abs(y - RH / 2) <= 1) continue;  // центр свободен
        r.tiles[y][x] = 2;
        if (ri(0, 1) && x + 1 < RW - 4) r.tiles[y][x + 1] = 2;
    }
    if (r.type == 0) {
        if (ri(0, 99) < 30) {
            for (int tries = 0; tries < 30; ++tries) {
                int x = ri(3, RW - 4), y = ri(3, RH - 4);
                if (r.tiles[y][x] == 0) { Chest c; c.pos = Vec(x * TS + 8.f, y * TS + 8.f); r.chests.push_back(c); break; }
}
        }
        if (ri(0, 99) < 22) {
            for (int tries = 0; tries < 30; ++tries) {
                int x = ri(3, RW - 4), y = ri(3, RH - 4);
                if (r.tiles[y][x] == 0) { Pickup p; p.pos = Vec(x * TS + 8.f, y * TS + 8.f); r.pickups.push_back(p); break; }
            }
        }
    }
}

void Game::enterRoom(int idx, int fromDir) {
    cur = idx;
    Room& r = rooms[cur];
    en.clear(); spawnQ.clear(); pr.clear(); sl.clear(); bo.clear(); te.clear();
    const float cx = RW * TS / 2.f, cy = RH * TS / 2.f;
    switch (fromDir) {
        case 0: pl.pos = Vec(cx, (RH - 2) * TS + 4.f); break;
        case 1: pl.pos = Vec(TS + 10.f, cy); break;
        case 2: pl.pos = Vec(cx, TS + 10.f); break;
        case 3: pl.pos = Vec((RW - 2) * TS + 6.f, cy); break;
        default: pl.pos = Vec(cx, cy); break;
    }
    camC = pl.pos;
    if (!r.visited) {
        r.visited = true;
        if (r.type == 0 || r.type == 2) {
            if (r.type == 2 && stage == STAGES) {
                spawnBoss();
            } else {
                int n = std::min(12, 2 + stage + ri(0, 2) + (r.type == 2 ? 2 : 0));
                int c1 = n;
                if (stage >= 3) { c1 = (n + 1) / 2; r.wave2 = n - c1; }
                spawnWave(c1);
            }
            r.closed = true;
        } else {
            r.cleared = true;
        }
    }
}

Vec Game::randFloorPos(float minDist) {
    for (int i = 0; i < 80; ++i) {
        Vec p(rf(2 * TS + 4, (RW - 2) * TS - 4), rf(2 * TS + 4, (RH - 2) * TS - 4));
        if (boxBlocked(p.x, p.y, 9) || len(p - pl.pos) < minDist) continue;
        return p;
    }
    return Vec(RW * TS / 2.f, RH * TS / 2.f - 30);
}

Enemy Game::makeEnemy(EType t, Vec p) {
    Enemy e; e.id = nextId++; e.type = t; e.pos = p; e.spawnT = 0.6f; e.cd = rf(0.4f, 1.1f);
    switch (t) {
        case EType::Melee: e.hp = 50; e.dmg = 10; e.speed = 55; e.r = 6; break;
        case EType::Ranged: e.hp = 30; e.dmg = 8; e.speed = 45; e.r = 6; break;
        default: e.hp = 80; e.dmg = 5; e.speed = 38; e.r = 7; break;
    }
    e.maxHp = e.hp;
    e.strafe = ri(0, 1) ? 1.f : -1.f;
    return e;
}

void Game::spawnWave(int n) {
    for (int i = 0; i < n; ++i) {
        int roll = ri(0, 99);
        EType t;
        if (stage == 1) t = roll < 70 ? EType::Melee : EType::Ranged;
        else if (stage == 2) t = roll < 45 ? EType::Melee : (roll < 75 ? EType::Ranged : EType::Shield);
        else t = roll < 35 ? EType::Melee : (roll < 65 ? EType::Ranged : EType::Shield);
        en.push_back(makeEnemy(t, randFloorPos(90)));
    }
}

void Game::spawnBoss() {
    bossId = static_cast<BossId>(ri(0, 4));
    Enemy e; e.id = nextId++; e.type = EType::Boss; e.boss = bossId;
    e.pos = Vec(RW * TS / 2.f, 4.5f * TS); e.spawnT = 1.5f; e.t = 2.f; e.t2 = 2.5f;
    switch (bossId) {
        case BossId::Brute: e.name = "Гигантский Громила"; e.hp = 650; e.r = 14; e.speed = 38; break;
        case BossId::Ghost: e.name = "Призрак-Стрелок"; e.hp = 450; e.r = 10; e.speed = 0; e.t = 0.8f; break;
        case BossId::Necro: e.name = "Некромант"; e.hp = 520; e.r = 10; e.speed = 40; break;
        case BossId::Abyss: e.name = "Рыцарь Бездны"; e.hp = 650; e.r = 12; e.speed = 45; break;
        default: e.name = "Хранитель Ядра"; e.hp = 900; e.r = 14; e.speed = 50; break;
    }
    e.maxHp = e.hp;
    setBanner("БОСС: " + e.name);
    en.push_back(e);
}

// ------------------------------- коллизии ----------------------------------
bool Game::solidAt(float x, float y) const {
    int tx = (int)std::floor(x / TS), ty = (int)std::floor(y / TS);
    if (tx < 0  ty < 0  tx >= RW || ty >= RH) return true;
    int t = rooms[cur].tiles[ty][tx];
    return t == 1  t == 2  (t == 3 && rooms[cur].closed);
}
bool Game::boxBlocked(float x, float y, float hr) const {
    return solidAt(x - hr, y - hr)  solidAt(x + hr, y - hr)  solidAt(x - hr, y + hr) || solidAt(x + hr, y + hr);
}
void Game::moveCol(Vec& p, Vec d, float hr) {
    if (!boxBlocked(p.x + d.x, p.y, hr)) p.x += d.x;
    if (!boxBlocked(p.x, p.y + d.y, hr)) p.y += d.y;
}

// ------------------------------- игрок -------------------------------------
void Game::updatePlayer(float dt) {
    pl.atkCd -= dt; pl.skillCd = std::max(0.f, pl.skillCd - dt);
    pl.hitInv -= dt; pl.hitFlash -= dt; pl.swingT -= dt;
    if (pl.skillT > 0) pl.skillT -= dt;
    if (pl.cls == Cls::Mage) pl.mana = std::min(pl.maxMana, pl.mana + 10.f * dt);

    Vec mw = win.mapPixelToCoords(sf::Mouse::getPosition(win), worldView);
    pl.aimAng = angOf(mw - pl.pos);

    if (pl.dashing) {
        Vec before = pl.pos;
        moveCol(pl.pos, pl.dashDir * 720.f * dt, 5);
        pl.dashLeft -= dt;
        addBoom(pl.pos, 7, 0.2f, Col(160, 120, 255));
        for (auto& e : en)
            if (e.alive && e.spawnT <= 0 && len(e.pos - pl.pos) < e.r + 9 &&
                std::find(pl.dashHit.begin(), pl.dashHit.end(), e.id) == pl.dashHit.end()) {
                pl.dashHit.push_back(e.id);
                hitEnemy(e, 30, pl.pos - pl.dashDir * 4.f, Fx::None, 80);
            }
        if (pl.dashLeft <= 0 || len(pl.pos - before) < 0.1f) { pl.dashing = false; pl.hitInv = std::max(pl.hitInv, 0.15f); }
        return;
    }
    Vec in(0, 0);
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::W) || sf::Keyboard::isKeyPressed(sf::Keyboard::Up)) in.y -= 1;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::S) || sf::Keyboard::isKeyPressed(sf::Keyboard::Down)) in.y += 1;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::A) || sf::Keyboard::isKeyPressed(sf::Keyboard::Left)) in.x -= 1;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::D) || sf::Keyboard::isKeyPressed(sf::Keyboard::Right)) in.x += 1;
    moveCol(pl.pos, norm(in) * pl.speed * dt, 5);
    if (sf::Mouse::isButtonPressed(sf::Mouse::Left)) playerAttack();
}

void Game::playerAttack() {
    if (pl.atkCd > 0) return;
    Weapon& w = pl.w;
    if (w.mana > 0) {
        if (pl.mana < w.mana) return;
        pl.mana -= w.mana;
    }
    bool rage = pl.cls == Cls::Knight && pl.skillT > 0;
    pl.atkCd = w.interval / (rage ? 1.5f : 1.f);
    float aim = pl.aimAng;
    if (w.kind == WKind::Melee) {
        float arcR = w.arc * PI / 180.f;
        pl.swingT = pl.swingDur = 0.15f; pl.swingDir = -pl.swingDir;
        Slash s{pl.pos, aim, arcR, w.reach, 0.16f, 0.16f, alpha(w.col, 190)};
        sl.push_back(s);
        for (auto& e : en) {
            if (!e.alive || e.spawnT > 0) continue;
            Vec d = e.pos - pl.pos;
            float dist = len(d);
            if (dist <= w.reach + e.r && std::fabs(angDiff(angOf(d), aim)) <= arcR / 2 + e.r / std::max(dist, 1.f)) {
                bool crit = w.crit > 0 && rf(0, 1) < w.crit;
                hitEnemy(e, w.dmg * (crit ? 2.5f : 1.f), pl.pos, w.fx, w.knock, crit);
            }
        }
        if (w.wave) {
            Proj p; p.pos = pl.pos + dirA(aim) * 10.f; p.vel = dirA(aim) * 210.f; p.dmg = 12; p.life = 0.45f;
            p.r = 5; p.friendly = true; p.pierce = true; p.col = w.col; pr.push_back(p);
        }
    } else {
        for (int i = 0; i < w.count; ++i) {
            float a = aim;
            if (w.count > 1) a += (-w.spread / 2 + i * w.spread / (w.count - 1)) * PI / 180.f;
            else a += rf(-w.spread / 2, w.spread / 2) * PI / 180.f;
            Vec off(0, 0);
            if (w.icon == 5) { pl.alt = !pl.alt; off = dirA(aim + PI / 2) * (pl.alt ? 4.f : -4.f); }  // парные пистолеты
            Proj p; p.pos = pl.pos + dirA(aim) * 8.f + off; p.vel = dirA(a) * w.speed; p.dmg = w.dmg;
            p.life = w.life; p.r = w.icon == 3 ? 3.f : 3.f; p.friendly = true; p.pierce = w.pierce;
            p.fx = w.fx; p.aoe = w.aoe; p.col = w.col; pr.push_back(p);
        }
    }
}
void Game::useSkill() {
    if (scene != Scene::Game  pl.skillCd > 0  pl.dashing) return;
    pl.skillCd = CLASSES[(int)pl.cls].cd;
    switch (pl.cls) {
        case Cls::Knight:
            pl.skillT = 5.f;
            addText(pl.pos + Vec(0, -14), "Щит и Сокрушение!", Col(140, 210, 255), 20);
            break;
        case Cls::Mage:
            for (int i = 0; i < 8; ++i) {
                float a = pl.aimAng + i * PI / 4;
                Proj p; p.pos = pl.pos + dirA(a) * 8.f; p.vel = dirA(a) * 130.f; p.dmg = 20; p.life = 0.9f; p.r = 4;
                p.friendly = true; p.aoe = 26; p.fx = Fx::Burn; p.col = Col(255, 120, 30); pr.push_back(p);
            }
            addBoom(pl.pos, 20, 0.3f, Col(255, 150, 40));
            break;
        case Cls::Rogue:
            pl.dashing = true; pl.dashLeft = 0.15f; pl.dashDir = dirA(pl.aimAng); pl.dashHit.clear();
            break;
    }
}

void Game::hurtPlayer(float dmg) {
    if (victoryT >= 0  pl.dashing  pl.hitInv > 0 || (pl.cls == Cls::Knight && pl.skillT > 0)) return;
    float taken = std::max(1.f, dmg - pl.armor * 0.5f);
    pl.hp -= taken; pl.hitInv = 0.45f; pl.hitFlash = 0.2f; shake = 0.2f;
    addText(pl.pos + Vec(0, -12), "-" + std::to_string((int)std::round(taken)), Col(255, 80, 80));
    if (pl.hp <= 0) { pl.hp = 0; scene = Scene::Defeat; }  // пермасмерть: забег сбрасывается при новом старте
}

// ------------------------------- враги -------------------------------------
int Game::minions() const {
    int n = 0;
    for (auto& e : en) if (e.alive && e.type != EType::Boss) ++n;
    return n;
}

bool Game::hitEnemy(Enemy& e, float dmg, Vec src, Fx fx, float knock, bool crit) {
    if (!e.alive  e.spawnT > 0  e.invT > 0) return false;
    if (e.type == EType::Boss && e.boss == BossId::Ghost && e.alphaV < 0.6f) return false;
    if (e.type == EType::Shield && std::fabs(angDiff(angOf(src - e.pos), e.facing)) < 75.f * PI / 180.f) {
        addText(e.pos + Vec(0, -12), "Блок", Col(190, 200, 220), 16);  // щит блокирует 100% урона спереди
        addBoom(e.pos + dirA(e.facing) * 10.f, 6, 0.15f, Col(255, 255, 255));
        return false;
    }
    e.hp -= dmg; e.flash = 0.12f;
    addText(e.pos + Vec(rf(-4, 4), -12), std::to_string((int)std::round(dmg)) + (crit ? "!" : ""), crit ? Col(255, 220, 60) : Col::White, crit ? 22 : 18);
    if (fx == Fx::Burn) e.burnT = 3.f;
    if (fx == Fx::Slow) e.slowT = 2.5f;
    if (e.type != EType::Boss && knock > 0) { e.kb = norm(e.pos - src) * knock; e.knockT = 0.15f; }
    if (e.hp <= 0) killEnemy(e);
    return true;
}

void Game::dot(Enemy& e, float dmg) {
    e.hp -= dmg; e.flash = 0.08f;
    addText(e.pos + Vec(rf(-4, 4), -10), std::to_string((int)dmg), Col(255, 150, 50), 14);
    if (e.hp <= 0) killEnemy(e);
}

void Game::killEnemy(Enemy& e) {
    if (!e.alive) return;
    e.alive = false; lastKill = e.pos;
    addBoom(e.pos, e.type == EType::Boss ? 40.f : 12.f, 0.4f, Col(255, 200, 120));
    if (e.type == EType::Boss) {
        victoryT = 2.2f; shake = 0.6f;
        for (auto& o : en) if (o.id != e.id) o.alive = false;
        for (auto& q : pr) q.dead = true;  // нельзя clear() — вызывается из цикла по снарядам
        te.clear(); spawnQ.clear();
        setBanner("Босс повержен!");
    }
}

void Game::shoot(Vec pos, float ang, float spd, float dmg, Col c, float r, float life) {
    Proj p; p.pos = pos; p.vel = dirA(ang) * spd; p.dmg = dmg; p.r = r; p.life = life; p.friendly = false; p.col = c;
    pr.push_back(p);
}

void Game::updateEnemy(Enemy& e, float dt) {
    if (!e.alive) return;
    if (e.spawnT > 0) { e.spawnT -= dt; return; }
    e.flash -= dt; e.cd -= dt; e.invT -= dt;
    if (e.burnT > 0) { e.burnT -= dt; e.burnTick -= dt; if (e.burnTick <= 0) { e.burnTick = 0.5f; dot(e, 3); if (!e.alive) return; } }
    if (e.slowT > 0) e.slowT -= dt;
if (e.knockT > 0) {
        e.knockT -= dt; moveCol(e.pos, e.kb * dt, e.r * 0.8f); e.kb = e.kb * (1.f - std::min(1.f, dt * 6.f));
        return;
    }
    if (e.type == EType::Boss) { updateBoss(e, dt); return; }
    float sp = e.speed * (e.slowT > 0 ? 0.5f : 1.f);
    Vec toP = pl.pos - e.pos; float d = len(toP); Vec dir = norm(toP);
    switch (e.type) {
        case EType::Melee:  // идёт напрямую и бьёт вплотную
            if (d > 12) moveCol(e.pos, dir * sp * dt, e.r * 0.8f);
            if (d < 17 && e.cd <= 0) { hurtPlayer(e.dmg); e.cd = 1.0f; addBoom(pl.pos, 8, 0.15f, Col(255, 90, 90)); }
            break;
        case EType::Ranged:  // держит дистанцию, стреляет каждые 1.5 с
            if (d < 75) moveCol(e.pos, dir * -sp * dt, e.r * 0.8f);
            else if (d > 115) moveCol(e.pos, dir * sp * dt, e.r * 0.8f);
            else moveCol(e.pos, Vec(-dir.y, dir.x) * e.strafe * sp * 0.6f * dt, e.r * 0.8f);
            if (e.cd <= 0) { shoot(e.pos, angOf(toP), 95, e.dmg, Col(190, 110, 255)); e.cd = 1.5f; }
            break;
        default: {  // щитоносец: поворачивается с задержкой
            float diff = angDiff(angOf(toP), e.facing), mx = 1.5f * dt;
            e.facing += std::max(-mx, std::min(mx, diff));
            moveCol(e.pos, dirA(e.facing) * sp * dt, e.r * 0.8f);
            if (d < 20 && e.cd <= 0) { hurtPlayer(e.dmg); e.cd = 1.2f; }
        } break;
    }
}

void Game::updateBoss(Enemy& e, float dt) {
    Vec toP = pl.pos - e.pos; float d = len(toP); Vec dir = norm(toP); float ang = angOf(toP);
    float sp = e.speed * (e.slowT > 0 ? 0.6f : 1.f);
    bool enr = e.hp < e.maxHp * 0.5f;
    auto chase = [&](float s) { if (d > e.r + 6) moveCol(e.pos, dir * s * dt, e.r * 0.8f); };
    auto contact = [&](float dmg) { if (d < e.r + 7 && e.cd <= 0) { hurtPlayer(dmg); e.cd = 1.f; } };
    switch (e.boss) {
        case BossId::Brute: {  // медленные мощные AoE-удары
            sp *= enr ? 1.5f : 1.f;
            if (e.state == 0) {
                chase(sp); contact(12); e.t -= dt;
                if (e.t <= 0 && d < 140) { e.state = 1; e.t = 0.9f; e.target = e.pos; addTele(e.pos, enr ? 64.f : 52.f, 0.9f); }
            } else if (e.state == 1) {
                e.t -= dt;
                if (e.t <= 0) {
                    float R = enr ? 64.f : 52.f;
                    addBoom(e.target, R, 0.35f, Col(255, 140, 50)); shake = 0.4f;
                    if (len(pl.pos - e.target) < R) hurtPlayer(25);
                    if (enr) for (int i = 0; i < 10; ++i) shoot(e.pos, i * 2 * PI / 10, 90, 10, Col(255, 150, 60));
                    e.state = 2; e.t = 0.8f;
                }
            } else { e.t -= dt; if (e.t <= 0) { e.state = 0; e.t = enr ? 1.4f : 2.6f; } }
        } break;
        case BossId::Ghost: {  // телепорты + веерные залпы
            if (e.state == 0) {
                e.alphaV = std::max(0.f, e.alphaV - dt * 4); e.t -= dt;
                if (e.t <= 0) { e.pos = randFloorPos(70); e.state = 1; e.t = 0.45f; }
            } else if (e.state == 1) {
                e.alphaV = std::min(1.f, e.alphaV + dt * 3); e.t -= dt;
                if (e.t <= 0) { e.state = 2; e.t = 0.35f; e.cnt = enr ? 3 : 2; }
            } else {
                e.t -= dt;
                if (e.t <= 0) {
                    int n = enr ? 9 : 7; float spread = PI * 0.45f;
                    for (int i = 0; i < n; ++i) shoot(e.pos, ang + (i - (n - 1) / 2.f) * (spread / (n - 1)), 115, 10, Col(170, 220, 255));
                    if (--e.cnt > 0) e.t = 0.55f; else { e.state = 0; e.t = 0.5f; }
                }
            }
        } break;
        case BossId::Necro: {  // призыв волн мелких мобов
            if (e.state == 0) {
                if (d < 90) moveCol(e.pos, dir * -sp * dt, e.r * 0.8f); else if (d > 150) chase(sp);
e.t -= dt; e.t2 -= dt;
                if (e.t <= 0) { shoot(e.pos, ang, 85, 12, Col(160, 60, 210), 4); e.t = enr ? 1.4f : 2.2f; }
                if (e.t2 <= 0 && minions() < 8) { e.state = 1; e.t3 = 0.9f; addTele(e.pos, 36, 0.9f); }
            } else {
                e.t3 -= dt;
                if (e.t3 <= 0) {
                    for (int i = 0; i < 3; ++i) {
                        Vec p = e.pos + dirA(rf(0, 2 * PI)) * 28.f;
                        if (boxBlocked(p.x, p.y, 8)) p = randFloorPos(40);
                        spawnQ.push_back(makeEnemy(ri(0, 1) ? EType::Melee : EType::Ranged, p));
                    }
                    addBoom(e.pos, 36, 0.4f, Col(120, 255, 120));
                    e.state = 0; e.t2 = enr ? 4.f : 6.f;
                }
            }
        } break;
        case BossId::Abyss: {  // таранящие рывки через арену
            auto aim = [&](float t) { e.state = 1; e.t = t; e.dirv = dir; addLine(e.pos, ang, 420, t); };
            if (e.state == 0) {
                chase(sp * 0.8f); contact(12); e.t -= dt;
                if (e.t <= 0) { e.cnt = enr ? 2 : 1; aim(0.8f); }
            } else if (e.state == 1) {
                e.t -= dt;
                if (e.t <= 0) { e.state = 2; e.t = 0.9f; e.hitDone = false; }
            } else if (e.state == 2) {
                e.t -= dt; Vec before = e.pos;
                moveCol(e.pos, e.dirv * 290.f * dt, e.r * 0.8f);
                bool stuck = len(e.pos - before) < 290.f * dt * 0.5f;
                if (!e.hitDone && d < e.r + 7) { hurtPlayer(22); e.hitDone = true; }
                if (stuck || e.t <= 0) {
                    shake = 0.3f;
                    if (e.cnt > 1) { --e.cnt; aim(0.5f); } else { e.state = 3; e.t = 1.3f; }
                }
            } else { e.t -= dt; if (e.t <= 0) { e.state = 0; e.t = 1.0f; } }  // оглушён — уязвим
        } break;
        default: {  // Хранитель Ядра: 3 фазы (ближний бой + магия)
            int ph = e.hp > e.maxHp * 0.66f ? 1 : (e.hp > e.maxHp * 0.33f ? 2 : 3);
            if (ph != e.phase) {
                e.phase = ph; e.invT = 1.2f; e.state = 0; e.t = 1.5f; e.t2 = 1.5f;
                addBoom(e.pos, 50, 0.6f, Col(80, 240, 255)); shake = 0.4f;
                addText(e.pos + Vec(0, -24), "ФАЗА " + std::to_string(ph), Col(255, 215, 80), 26);
                return;
            }
            bool melee = ph != 2, magic = ph != 1;
            float s2 = sp * (ph == 3 ? 1.3f : 1.f);
            if (e.state == 0) {
                if (melee) chase(s2);
                else { if (d < 85) moveCol(e.pos, dir * -s2 * dt, e.r * 0.8f); else if (d > 130) chase(s2); }
            }
            if (melee) {
                contact(12);
                if (e.state == 0) {
                    e.t -= dt;
                    if (e.t <= 0 && d < 90) { e.state = 1; e.t = 0.6f; addTele(e.pos, 42, 0.6f); e.target = e.pos; }
                } else {
                    e.t -= dt;
                    if (e.t <= 0) {
                        addBoom(e.target, 42, 0.3f, Col(80, 240, 255)); shake = 0.3f;
                        if (len(pl.pos - e.target) < 42) hurtPlayer(16);
                        e.state = 0; e.t = ph == 3 ? 2.2f : 3.f;
                    }
                }
            }
            if (magic) {
                e.t2 -= dt;
                if (e.t2 <= 0) {
                    e.t2 = ph == 3 ? 1.8f : 2.2f; ++e.cnt;
                    if (e.cnt % 2 == 0) for (int i = 0; i < 12; ++i) shoot(e.pos, i * 2 * PI / 12 + e.cnt, 85, 10, Col(120, 230, 255));
                    else for (int i = -1; i <= 1; ++i) shoot(e.pos, ang + i * 0.22f, 120, 12, Col(255, 220, 90));
                }
            }
        } break;
    }
}

// ------------------------------- снаряды -----------------------------------
void Game::explode(const Proj& p) {
    addBoom(p.pos, p.aoe, 0.3f, p.col);
    for (auto& e : en)
        if (e.alive && len(e.pos - p.pos) < p.aoe + e.r) hitEnemy(e, p.dmg, p.pos, p.fx, 40);
}
void Game::updateProjs(float dt) {
    for (auto& p : pr) {
        if (p.dead) continue;
        p.life -= dt; p.pos += p.vel * dt;
        if (p.life <= 0 || solidAt(p.pos.x, p.pos.y)) {
            p.dead = true;
            if (p.friendly && p.aoe > 0) explode(p);
            continue;
        }
        if (p.friendly) {
            for (auto& e : en) {
                if (!e.alive || e.spawnT > 0 || len(e.pos - p.pos) >= e.r + p.r) continue;
                if (std::find(p.hit.begin(), p.hit.end(), e.id) != p.hit.end()) continue;
                p.hit.push_back(e.id);
                if (p.aoe > 0) { explode(p); p.dead = true; break; }
                hitEnemy(e, p.dmg, p.pos, p.fx, 40);
                if (!p.pierce) { p.dead = true; break; }
            }
        } else if (len(pl.pos - p.pos) < 5 + p.r) {
            hurtPlayer(p.dmg); p.dead = true;
        }
    }
    pr.erase(std::remove_if(pr.begin(), pr.end(), [](const Proj& p) { return p.dead; }), pr.end());
}



Commit: Дописываем генерацию этажей/комнат, спавн волн и боссов, коллизии, логику игрока, врагов, боссов и снарядов. 


// ------------------------------- генерация ---------------------------------
void Game::startRun() {
    const ClassDef& cd = CLASSES[selCls];
    pl = Player();
    pl.cls = static_cast<Cls>(selCls);
    pl.maxHp = pl.hp = cd.hp;
    pl.armor = cd.armor;
    pl.speed = cd.speed;
    pl.w = startWeapon(pl.cls);
    pl.skinned = useSkin && save.skin[selCls];
    stage = 1;
    victoryT = -1;
    genStage();
    enterRoom(0, -1);
    setBanner("Этап 1/5");
    scene = Scene::Game;
}

void Game::genStage() {
    static const int counts[STAGES] = {4, 6, 8, 9, 11};
    int n = counts[stage - 1];
    rooms.clear();
    std::map<std::pair<int, int>, int> at;
    Room first; first.type = 1;
    rooms.push_back(first);
    at[{0, 0}] = 0;
    while ((int)rooms.size() < n) {
        int pi = ri(0, (int)rooms.size() - 1), d = ri(0, 3);
        int nx = rooms[pi].gx + DX[d], ny = rooms[pi].gy + DY[d];
        if (at.count({nx, ny})) continue;
        rooms[pi].door[d] = true;
        Room r; r.gx = nx; r.gy = ny; r.door[(d + 2) % 4] = true;
        at[{nx, ny}] = (int)rooms.size();
        rooms.push_back(r);
    }
    // выход/босс-арена = самая далёкая комната (BFS по дверям)
    std::vector<int> dist(rooms.size(), -1);
    std::vector<int> q{0}; dist[0] = 0;
    for (size_t h = 0; h < q.size(); ++h) {
        const Room& r = rooms[q[h]];
        for (int d = 0; d < 4; ++d)
            if (r.door[d]) {
                int j = at[{r.gx + DX[d], r.gy + DY[d]}];
                if (dist[j] < 0) { dist[j] = dist[q[h]] + 1; q.push_back(j); }
            }
    }
    int best = 1;
    for (size_t i = 1; i < rooms.size(); ++i) if (dist[i] > dist[best]) best = (int)i;
    rooms[best].type = 2;
    for (auto& r : rooms) buildRoom(r);
    // хотя бы один сундук на этапе
    bool anyChest = false;
    std::vector<int> normal;
    for (size_t i = 0; i < rooms.size(); ++i) {
        if (!rooms[i].chests.empty()) anyChest = true;
        if (rooms[i].type == 0) normal.push_back((int)i);
    }
    if (!anyChest && !normal.empty()) {
        Room& r = rooms[normal[ri(0, (int)normal.size() - 1)]];
        for (int tries = 0; tries < 50; ++tries) {
            int x = ri(3, RW - 4), y = ri(3, RH - 4);
            if (r.tiles[y][x] == 0) { Chest c; c.pos = Vec(x * TS + 8.f, y * TS + 8.f); r.chests.push_back(c); break; }
        }
    }
}

void Game::buildRoom(Room& r) {
    for (int y = 0; y < RH; ++y)
        for (int x = 0; x < RW; ++x) r.tiles[y][x] = (x == 0  y == 0  x == RW - 1 || y == RH - 1) ? 1 : 0;
    if (r.door[0]) r.tiles[0][RW / 2 - 1] = r.tiles[0][RW / 2] = 3;
    if (r.door[2]) r.tiles[RH - 1][RW / 2 - 1] = r.tiles[RH - 1][RW / 2] = 3;
    if (r.door[3]) r.tiles[RH / 2 - 1][0] = r.tiles[RH / 2][0] = 3;
    if (r.door[1]) r.tiles[RH / 2 - 1][RW - 1] = r.tiles[RH / 2][RW - 1] = 3;
    bool bossRoom = (r.type == 2 && stage == STAGES);
    if (bossRoom) {
        int px[4] = {6, 17, 6, 17}, py[4] = {4, 4, 9, 9};
        for (int i = 0; i < 4; ++i) r.tiles[py[i]][px[i]] = 2;
        return;
    }
    if (r.type == 1) return;
    int n = ri(2, 5);
    for (int i = 0; i < n; ++i) {
        int x = ri(4, RW - 5), y = ri(3, RH - 4);
        if (std::abs(x - RW / 2) <= 1 && std::abs(y - RH / 2) <= 1) continue;  // центр свободен
        r.tiles[y][x] = 2;
        if (ri(0, 1) && x + 1 < RW - 4) r.tiles[y][x + 1] = 2;
    }
    if (r.type == 0) {
        if (ri(0, 99) < 30) {
            for (int tries = 0; tries < 30; ++tries) {
                int x = ri(3, RW - 4), y = ri(3, RH - 4);
                if (r.tiles[y][x] == 0) { Chest c; c.pos = Vec(x * TS + 8.f, y * TS + 8.f); r.chests.push_back(c); break; }
[30.11.2026 1:02] Maxim: }
        }
        if (ri(0, 99) < 22) {
            for (int tries = 0; tries < 30; ++tries) {
                int x = ri(3, RW - 4), y = ri(3, RH - 4);
                if (r.tiles[y][x] == 0) { Pickup p; p.pos = Vec(x * TS + 8.f, y * TS + 8.f); r.pickups.push_back(p); break; }
            }
        }
    }
}

void Game::enterRoom(int idx, int fromDir) {
    cur = idx;
    Room& r = rooms[cur];
    en.clear(); spawnQ.clear(); pr.clear(); sl.clear(); bo.clear(); te.clear();
    const float cx = RW * TS / 2.f, cy = RH * TS / 2.f;
    switch (fromDir) {
        case 0: pl.pos = Vec(cx, (RH - 2) * TS + 4.f); break;
        case 1: pl.pos = Vec(TS + 10.f, cy); break;
        case 2: pl.pos = Vec(cx, TS + 10.f); break;
        case 3: pl.pos = Vec((RW - 2) * TS + 6.f, cy); break;
        default: pl.pos = Vec(cx, cy); break;
    }
    camC = pl.pos;
    if (!r.visited) {
        r.visited = true;
        if (r.type == 0 || r.type == 2) {
            if (r.type == 2 && stage == STAGES) {
                spawnBoss();
            } else {
                int n = std::min(12, 2 + stage + ri(0, 2) + (r.type == 2 ? 2 : 0));
                int c1 = n;
                if (stage >= 3) { c1 = (n + 1) / 2; r.wave2 = n - c1; }
                spawnWave(c1);
            }
            r.closed = true;
        } else {
            r.cleared = true;
        }
    }
}

Vec Game::randFloorPos(float minDist) {
    for (int i = 0; i < 80; ++i) {
        Vec p(rf(2 * TS + 4, (RW - 2) * TS - 4), rf(2 * TS + 4, (RH - 2) * TS - 4));
        if (boxBlocked(p.x, p.y, 9) || len(p - pl.pos) < minDist) continue;
        return p;
    }
    return Vec(RW * TS / 2.f, RH * TS / 2.f - 30);
}

Enemy Game::makeEnemy(EType t, Vec p) {
    Enemy e; e.id = nextId++; e.type = t; e.pos = p; e.spawnT = 0.6f; e.cd = rf(0.4f, 1.1f);
    switch (t) {
        case EType::Melee: e.hp = 50; e.dmg = 10; e.speed = 55; e.r = 6; break;
        case EType::Ranged: e.hp = 30; e.dmg = 8; e.speed = 45; e.r = 6; break;
        default: e.hp = 80; e.dmg = 5; e.speed = 38; e.r = 7; break;
    }
    e.maxHp = e.hp;
    e.strafe = ri(0, 1) ? 1.f : -1.f;
    return e;
}

void Game::spawnWave(int n) {
    for (int i = 0; i < n; ++i) {
        int roll = ri(0, 99);
        EType t;
        if (stage == 1) t = roll < 70 ? EType::Melee : EType::Ranged;
        else if (stage == 2) t = roll < 45 ? EType::Melee : (roll < 75 ? EType::Ranged : EType::Shield);
        else t = roll < 35 ? EType::Melee : (roll < 65 ? EType::Ranged : EType::Shield);
        en.push_back(makeEnemy(t, randFloorPos(90)));
    }
}

void Game::spawnBoss() {
    bossId = static_cast<BossId>(ri(0, 4));
    Enemy e; e.id = nextId++; e.type = EType::Boss; e.boss = bossId;
    e.pos = Vec(RW * TS / 2.f, 4.5f * TS); e.spawnT = 1.5f; e.t = 2.f; e.t2 = 2.5f;
    switch (bossId) {
        case BossId::Brute: e.name = "Гигантский Громила"; e.hp = 650; e.r = 14; e.speed = 38; break;
        case BossId::Ghost: e.name = "Призрак-Стрелок"; e.hp = 450; e.r = 10; e.speed = 0; e.t = 0.8f; break;
        case BossId::Necro: e.name = "Некромант"; e.hp = 520; e.r = 10; e.speed = 40; break;
        case BossId::Abyss: e.name = "Рыцарь Бездны"; e.hp = 650; e.r = 12; e.speed = 45; break;
        default: e.name = "Хранитель Ядра"; e.hp = 900; e.r = 14; e.speed = 50; break;
    }
    e.maxHp = e.hp;
    setBanner("БОСС: " + e.name);
    en.push_back(e);
}

// ------------------------------- коллизии ----------------------------------
bool Game::solidAt(float x, float y) const {
    int tx = (int)std::floor(x / TS), ty = (int)std::floor(y / TS);
    if (tx < 0  ty < 0  tx >= RW || ty >= RH) return true;
    int t = rooms[cur].tiles[ty][tx];
    return t == 1  t == 2  (t == 3 && rooms[cur].closed);
}
bool Game::boxBlocked(float x, float y, float hr) const {
[30.11.2026 1:02] Maxim: return solidAt(x - hr, y - hr)  solidAt(x + hr, y - hr)  solidAt(x - hr, y + hr) || solidAt(x + hr, y + hr);
}
void Game::moveCol(Vec& p, Vec d, float hr) {
    if (!boxBlocked(p.x + d.x, p.y, hr)) p.x += d.x;
    if (!boxBlocked(p.x, p.y + d.y, hr)) p.y += d.y;
}

// ------------------------------- игрок -------------------------------------
void Game::updatePlayer(float dt) {
    pl.atkCd -= dt; pl.skillCd = std::max(0.f, pl.skillCd - dt);
    pl.hitInv -= dt; pl.hitFlash -= dt; pl.swingT -= dt;
    if (pl.skillT > 0) pl.skillT -= dt;
    if (pl.cls == Cls::Mage) pl.mana = std::min(pl.maxMana, pl.mana + 10.f * dt);

    Vec mw = win.mapPixelToCoords(sf::Mouse::getPosition(win), worldView);
    pl.aimAng = angOf(mw - pl.pos);

    if (pl.dashing) {
        Vec before = pl.pos;
        moveCol(pl.pos, pl.dashDir * 720.f * dt, 5);
        pl.dashLeft -= dt;
        addBoom(pl.pos, 7, 0.2f, Col(160, 120, 255));
        for (auto& e : en)
            if (e.alive && e.spawnT <= 0 && len(e.pos - pl.pos) < e.r + 9 &&
                std::find(pl.dashHit.begin(), pl.dashHit.end(), e.id) == pl.dashHit.end()) {
                pl.dashHit.push_back(e.id);
                hitEnemy(e, 30, pl.pos - pl.dashDir * 4.f, Fx::None, 80);
            }
        if (pl.dashLeft <= 0 || len(pl.pos - before) < 0.1f) { pl.dashing = false; pl.hitInv = std::max(pl.hitInv, 0.15f); }
        return;
    }
    Vec in(0, 0);
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::W) || sf::Keyboard::isKeyPressed(sf::Keyboard::Up)) in.y -= 1;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::S) || sf::Keyboard::isKeyPressed(sf::Keyboard::Down)) in.y += 1;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::A) || sf::Keyboard::isKeyPressed(sf::Keyboard::Left)) in.x -= 1;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::D) || sf::Keyboard::isKeyPressed(sf::Keyboard::Right)) in.x += 1;
    moveCol(pl.pos, norm(in) * pl.speed * dt, 5);
    if (sf::Mouse::isButtonPressed(sf::Mouse::Left)) playerAttack();
}

void Game::playerAttack() {
    if (pl.atkCd > 0) return;
    Weapon& w = pl.w;
    if (w.mana > 0) {
        if (pl.mana < w.mana) return;
        pl.mana -= w.mana;
    }
    bool rage = pl.cls == Cls::Knight && pl.skillT > 0;
    pl.atkCd = w.interval / (rage ? 1.5f : 1.f);
    float aim = pl.aimAng;
    if (w.kind == WKind::Melee) {
        float arcR = w.arc * PI / 180.f;
        pl.swingT = pl.swingDur = 0.15f; pl.swingDir = -pl.swingDir;
        Slash s{pl.pos, aim, arcR, w.reach, 0.16f, 0.16f, alpha(w.col, 190)};
        sl.push_back(s);
        for (auto& e : en) {
            if (!e.alive || e.spawnT > 0) continue;
            Vec d = e.pos - pl.pos;
            float dist = len(d);
            if (dist <= w.reach + e.r && std::fabs(angDiff(angOf(d), aim)) <= arcR / 2 + e.r / std::max(dist, 1.f)) {
                bool crit = w.crit > 0 && rf(0, 1) < w.crit;
                hitEnemy(e, w.dmg * (crit ? 2.5f : 1.f), pl.pos, w.fx, w.knock, crit);
            }
        }
        if (w.wave) {
            Proj p; p.pos = pl.pos + dirA(aim) * 10.f; p.vel = dirA(aim) * 210.f; p.dmg = 12; p.life = 0.45f;
            p.r = 5; p.friendly = true; p.pierce = true; p.col = w.col; pr.push_back(p);
        }
    } else {
        for (int i = 0; i < w.count; ++i) {
            float a = aim;
            if (w.count > 1) a += (-w.spread / 2 + i * w.spread / (w.count - 1)) * PI / 180.f;
            else a += rf(-w.spread / 2, w.spread / 2) * PI / 180.f;
            Vec off(0, 0);
            if (w.icon == 5) { pl.alt = !pl.alt; off = dirA(aim + PI / 2) * (pl.alt ? 4.f : -4.f); }  // парные пистолеты
            Proj p; p.pos = pl.pos + dirA(aim) * 8.f + off; p.vel = dirA(a) * w.speed; p.dmg = w.dmg;
            p.life = w.life; p.r = w.icon == 3 ? 3.f : 3.f; p.friendly = true; p.pierce = w.pierce;
            p.fx = w.fx; p.aoe = w.aoe; p.col = w.col; pr.push_back(p);
        }
    }
}
[30.11.2026 1:02] Maxim: void Game::useSkill() {
    if (scene != Scene::Game  pl.skillCd > 0  pl.dashing) return;
    pl.skillCd = CLASSES[(int)pl.cls].cd;
    switch (pl.cls) {
        case Cls::Knight:
            pl.skillT = 5.f;
            addText(pl.pos + Vec(0, -14), "Щит и Сокрушение!", Col(140, 210, 255), 20);
            break;
        case Cls::Mage:
            for (int i = 0; i < 8; ++i) {
                float a = pl.aimAng + i * PI / 4;
                Proj p; p.pos = pl.pos + dirA(a) * 8.f; p.vel = dirA(a) * 130.f; p.dmg = 20; p.life = 0.9f; p.r = 4;
                p.friendly = true; p.aoe = 26; p.fx = Fx::Burn; p.col = Col(255, 120, 30); pr.push_back(p);
            }
            addBoom(pl.pos, 20, 0.3f, Col(255, 150, 40));
            break;
        case Cls::Rogue:
            pl.dashing = true; pl.dashLeft = 0.15f; pl.dashDir = dirA(pl.aimAng); pl.dashHit.clear();
            break;
    }
}

void Game::hurtPlayer(float dmg) {
    if (victoryT >= 0  pl.dashing  pl.hitInv > 0 || (pl.cls == Cls::Knight && pl.skillT > 0)) return;
    float taken = std::max(1.f, dmg - pl.armor * 0.5f);
    pl.hp -= taken; pl.hitInv = 0.45f; pl.hitFlash = 0.2f; shake = 0.2f;
    addText(pl.pos + Vec(0, -12), "-" + std::to_string((int)std::round(taken)), Col(255, 80, 80));
    if (pl.hp <= 0) { pl.hp = 0; scene = Scene::Defeat; }  // пермасмерть: забег сбрасывается при новом старте
}

// ------------------------------- враги -------------------------------------
int Game::minions() const {
    int n = 0;
    for (auto& e : en) if (e.alive && e.type != EType::Boss) ++n;
    return n;
}

bool Game::hitEnemy(Enemy& e, float dmg, Vec src, Fx fx, float knock, bool crit) {
    if (!e.alive  e.spawnT > 0  e.invT > 0) return false;
    if (e.type == EType::Boss && e.boss == BossId::Ghost && e.alphaV < 0.6f) return false;
    if (e.type == EType::Shield && std::fabs(angDiff(angOf(src - e.pos), e.facing)) < 75.f * PI / 180.f) {
        addText(e.pos + Vec(0, -12), "Блок", Col(190, 200, 220), 16);  // щит блокирует 100% урона спереди
        addBoom(e.pos + dirA(e.facing) * 10.f, 6, 0.15f, Col(255, 255, 255));
        return false;
    }
    e.hp -= dmg; e.flash = 0.12f;
    addText(e.pos + Vec(rf(-4, 4), -12), std::to_string((int)std::round(dmg)) + (crit ? "!" : ""), crit ? Col(255, 220, 60) : Col::White, crit ? 22 : 18);
    if (fx == Fx::Burn) e.burnT = 3.f;
    if (fx == Fx::Slow) e.slowT = 2.5f;
    if (e.type != EType::Boss && knock > 0) { e.kb = norm(e.pos - src) * knock; e.knockT = 0.15f; }
    if (e.hp <= 0) killEnemy(e);
    return true;
}

void Game::dot(Enemy& e, float dmg) {
    e.hp -= dmg; e.flash = 0.08f;
    addText(e.pos + Vec(rf(-4, 4), -10), std::to_string((int)dmg), Col(255, 150, 50), 14);
    if (e.hp <= 0) killEnemy(e);
}

void Game::killEnemy(Enemy& e) {
    if (!e.alive) return;
    e.alive = false; lastKill = e.pos;
    addBoom(e.pos, e.type == EType::Boss ? 40.f : 12.f, 0.4f, Col(255, 200, 120));
    if (e.type == EType::Boss) {
        victoryT = 2.2f; shake = 0.6f;
        for (auto& o : en) if (o.id != e.id) o.alive = false;
        for (auto& q : pr) q.dead = true;  // нельзя clear() — вызывается из цикла по снарядам
        te.clear(); spawnQ.clear();
        setBanner("Босс повержен!");
    }
}

void Game::shoot(Vec pos, float ang, float spd, float dmg, Col c, float r, float life) {
    Proj p; p.pos = pos; p.vel = dirA(ang) * spd; p.dmg = dmg; p.r = r; p.life = life; p.friendly = false; p.col = c;
    pr.push_back(p);
}

void Game::updateEnemy(Enemy& e, float dt) {
    if (!e.alive) return;
    if (e.spawnT > 0) { e.spawnT -= dt; return; }
    e.flash -= dt; e.cd -= dt; e.invT -= dt;
    if (e.burnT > 0) { e.burnT -= dt; e.burnTick -= dt; if (e.burnTick <= 0) { e.burnTick = 0.5f; dot(e, 3); if (!e.alive) return; } }
    if (e.slowT > 0) e.slowT -= dt;
[30.11.2026 1:02] Maxim: if (e.knockT > 0) {
        e.knockT -= dt; moveCol(e.pos, e.kb * dt, e.r * 0.8f); e.kb = e.kb * (1.f - std::min(1.f, dt * 6.f));
        return;
    }
    if (e.type == EType::Boss) { updateBoss(e, dt); return; }
    float sp = e.speed * (e.slowT > 0 ? 0.5f : 1.f);
    Vec toP = pl.pos - e.pos; float d = len(toP); Vec dir = norm(toP);
    switch (e.type) {
        case EType::Melee:  // идёт напрямую и бьёт вплотную
            if (d > 12) moveCol(e.pos, dir * sp * dt, e.r * 0.8f);
            if (d < 17 && e.cd <= 0) { hurtPlayer(e.dmg); e.cd = 1.0f; addBoom(pl.pos, 8, 0.15f, Col(255, 90, 90)); }
            break;
        case EType::Ranged:  // держит дистанцию, стреляет каждые 1.5 с
            if (d < 75) moveCol(e.pos, dir * -sp * dt, e.r * 0.8f);
            else if (d > 115) moveCol(e.pos, dir * sp * dt, e.r * 0.8f);
            else moveCol(e.pos, Vec(-dir.y, dir.x) * e.strafe * sp * 0.6f * dt, e.r * 0.8f);
            if (e.cd <= 0) { shoot(e.pos, angOf(toP), 95, e.dmg, Col(190, 110, 255)); e.cd = 1.5f; }
            break;
        default: {  // щитоносец: поворачивается с задержкой
            float diff = angDiff(angOf(toP), e.facing), mx = 1.5f * dt;
            e.facing += std::max(-mx, std::min(mx, diff));
            moveCol(e.pos, dirA(e.facing) * sp * dt, e.r * 0.8f);
            if (d < 20 && e.cd <= 0) { hurtPlayer(e.dmg); e.cd = 1.2f; }
        } break;
    }
}

void Game::updateBoss(Enemy& e, float dt) {
    Vec toP = pl.pos - e.pos; float d = len(toP); Vec dir = norm(toP); float ang = angOf(toP);
    float sp = e.speed * (e.slowT > 0 ? 0.6f : 1.f);
    bool enr = e.hp < e.maxHp * 0.5f;
    auto chase = [&](float s) { if (d > e.r + 6) moveCol(e.pos, dir * s * dt, e.r * 0.8f); };
    auto contact = [&](float dmg) { if (d < e.r + 7 && e.cd <= 0) { hurtPlayer(dmg); e.cd = 1.f; } };
    switch (e.boss) {
        case BossId::Brute: {  // медленные мощные AoE-удары
            sp *= enr ? 1.5f : 1.f;
            if (e.state == 0) {
                chase(sp); contact(12); e.t -= dt;
                if (e.t <= 0 && d < 140) { e.state = 1; e.t = 0.9f; e.target = e.pos; addTele(e.pos, enr ? 64.f : 52.f, 0.9f); }
            } else if (e.state == 1) {
                e.t -= dt;
                if (e.t <= 0) {
                    float R = enr ? 64.f : 52.f;
                    addBoom(e.target, R, 0.35f, Col(255, 140, 50)); shake = 0.4f;
                    if (len(pl.pos - e.target) < R) hurtPlayer(25);
                    if (enr) for (int i = 0; i < 10; ++i) shoot(e.pos, i * 2 * PI / 10, 90, 10, Col(255, 150, 60));
                    e.state = 2; e.t = 0.8f;
                }
            } else { e.t -= dt; if (e.t <= 0) { e.state = 0; e.t = enr ? 1.4f : 2.6f; } }
        } break;
        case BossId::Ghost: {  // телепорты + веерные залпы
            if (e.state == 0) {
                e.alphaV = std::max(0.f, e.alphaV - dt * 4); e.t -= dt;
                if (e.t <= 0) { e.pos = randFloorPos(70); e.state = 1; e.t = 0.45f; }
            } else if (e.state == 1) {
                e.alphaV = std::min(1.f, e.alphaV + dt * 3); e.t -= dt;
                if (e.t <= 0) { e.state = 2; e.t = 0.35f; e.cnt = enr ? 3 : 2; }
            } else {
                e.t -= dt;
                if (e.t <= 0) {
                    int n = enr ? 9 : 7; float spread = PI * 0.45f;
                    for (int i = 0; i < n; ++i) shoot(e.pos, ang + (i - (n - 1) / 2.f) * (spread / (n - 1)), 115, 10, Col(170, 220, 255));
                    if (--e.cnt > 0) e.t = 0.55f; else { e.state = 0; e.t = 0.5f; }
                }
            }
        } break;
        case BossId::Necro: {  // призыв волн мелких мобов
            if (e.state == 0) {
                if (d < 90) moveCol(e.pos, dir * -sp * dt, e.r * 0.8f); else if (d > 150) chase(sp);
[30.11.2026 1:02] Maxim: e.t -= dt; e.t2 -= dt;
                if (e.t <= 0) { shoot(e.pos, ang, 85, 12, Col(160, 60, 210), 4); e.t = enr ? 1.4f : 2.2f; }
                if (e.t2 <= 0 && minions() < 8) { e.state = 1; e.t3 = 0.9f; addTele(e.pos, 36, 0.9f); }
            } else {
                e.t3 -= dt;
                if (e.t3 <= 0) {
                    for (int i = 0; i < 3; ++i) {
                        Vec p = e.pos + dirA(rf(0, 2 * PI)) * 28.f;
                        if (boxBlocked(p.x, p.y, 8)) p = randFloorPos(40);
                        spawnQ.push_back(makeEnemy(ri(0, 1) ? EType::Melee : EType::Ranged, p));
                    }
                    addBoom(e.pos, 36, 0.4f, Col(120, 255, 120));
                    e.state = 0; e.t2 = enr ? 4.f : 6.f;
                }
            }
        } break;
        case BossId::Abyss: {  // таранящие рывки через арену
            auto aim = [&](float t) { e.state = 1; e.t = t; e.dirv = dir; addLine(e.pos, ang, 420, t); };
            if (e.state == 0) {
                chase(sp * 0.8f); contact(12); e.t -= dt;
                if (e.t <= 0) { e.cnt = enr ? 2 : 1; aim(0.8f); }
            } else if (e.state == 1) {
                e.t -= dt;
                if (e.t <= 0) { e.state = 2; e.t = 0.9f; e.hitDone = false; }
            } else if (e.state == 2) {
                e.t -= dt; Vec before = e.pos;
                moveCol(e.pos, e.dirv * 290.f * dt, e.r * 0.8f);
                bool stuck = len(e.pos - before) < 290.f * dt * 0.5f;
                if (!e.hitDone && d < e.r + 7) { hurtPlayer(22); e.hitDone = true; }
                if (stuck || e.t <= 0) {
                    shake = 0.3f;
                    if (e.cnt > 1) { --e.cnt; aim(0.5f); } else { e.state = 3; e.t = 1.3f; }
                }
            } else { e.t -= dt; if (e.t <= 0) { e.state = 0; e.t = 1.0f; } }  // оглушён — уязвим
        } break;
        default: {  // Хранитель Ядра: 3 фазы (ближний бой + магия)
            int ph = e.hp > e.maxHp * 0.66f ? 1 : (e.hp > e.maxHp * 0.33f ? 2 : 3);
            if (ph != e.phase) {
                e.phase = ph; e.invT = 1.2f; e.state = 0; e.t = 1.5f; e.t2 = 1.5f;
                addBoom(e.pos, 50, 0.6f, Col(80, 240, 255)); shake = 0.4f;
                addText(e.pos + Vec(0, -24), "ФАЗА " + std::to_string(ph), Col(255, 215, 80), 26);
                return;
            }
            bool melee = ph != 2, magic = ph != 1;
            float s2 = sp * (ph == 3 ? 1.3f : 1.f);
            if (e.state == 0) {
                if (melee) chase(s2);
                else { if (d < 85) moveCol(e.pos, dir * -s2 * dt, e.r * 0.8f); else if (d > 130) chase(s2); }
            }
            if (melee) {
                contact(12);
                if (e.state == 0) {
                    e.t -= dt;
                    if (e.t <= 0 && d < 90) { e.state = 1; e.t = 0.6f; addTele(e.pos, 42, 0.6f); e.target = e.pos; }
                } else {
                    e.t -= dt;
                    if (e.t <= 0) {
                        addBoom(e.target, 42, 0.3f, Col(80, 240, 255)); shake = 0.3f;
                        if (len(pl.pos - e.target) < 42) hurtPlayer(16);
                        e.state = 0; e.t = ph == 3 ? 2.2f : 3.f;
                    }
                }
            }
            if (magic) {
                e.t2 -= dt;
                if (e.t2 <= 0) {
                    e.t2 = ph == 3 ? 1.8f : 2.2f; ++e.cnt;
                    if (e.cnt % 2 == 0) for (int i = 0; i < 12; ++i) shoot(e.pos, i * 2 * PI / 12 + e.cnt, 85, 10, Col(120, 230, 255));
                    else for (int i = -1; i <= 1; ++i) shoot(e.pos, ang + i * 0.22f, 120, 12, Col(255, 220, 90));
                }
            }
        } break;
    }
}

// ------------------------------- снаряды -----------------------------------
void Game::explode(const Proj& p) {
    addBoom(p.pos, p.aoe, 0.3f, p.col);
    for (auto& e : en)
        if (e.alive && len(e.pos - p.pos) < p.aoe + e.r) hitEnemy(e, p.dmg, p.pos, p.fx, 40);
}
[30.11.2026 1:02] Maxim: void Game::updateProjs(float dt) {
    for (auto& p : pr) {
        if (p.dead) continue;
        p.life -= dt; p.pos += p.vel * dt;
        if (p.life <= 0 || solidAt(p.pos.x, p.pos.y)) {
            p.dead = true;
            if (p.friendly && p.aoe > 0) explode(p);
            continue;
        }
        if (p.friendly) {
            for (auto& e : en) {
                if (!e.alive || e.spawnT > 0 || len(e.pos - p.pos) >= e.r + p.r) continue;
                if (std::find(p.hit.begin(), p.hit.end(), e.id) != p.hit.end()) continue;
                p.hit.push_back(e.id);
                if (p.aoe > 0) { explode(p); p.dead = true; break; }
                hitEnemy(e, p.dmg, p.pos, p.fx, 40);
                if (!p.pierce) { p.dead = true; break; }
            }
        } else if (len(pl.pos - p.pos) < 5 + p.r) {
            hurtPlayer(p.dmg); p.dead = true;
        }
    }
    pr.erase(std::remove_if(pr.begin(), pr.end(), [](const Proj& p) { return p.dead; }), pr.end());
}





// ------------------------------- комнаты / мир -----------------------------
void Game::checkRoom() {
    Room& r = rooms[cur];
    if (!r.closed || victoryT >= 0 || !en.empty()) return;
    if (r.wave2 > 0) { spawnWave(r.wave2); r.wave2 = 0; setBanner("Вторая волна!"); return; }
    r.closed = false; r.cleared = true;
    setBanner("Комната зачищена!");
    if (ri(0, 99) < 45) { Pickup p; p.pos = lastKill; if (boxBlocked(p.pos.x, p.pos.y, 4)) p.pos = Vec(RW * TS / 2.f, RH * TS / 2.f + 20); r.pickups.push_back(p); }
    if (r.type == 2 && stage < STAGES) r.portal = true;
}

void Game::interact() {
    Room& r = rooms[cur];
    if (r.portal && len(pl.pos - Vec(RW * TS / 2.f, RH * TS / 2.f)) < 20) {
        ++stage;
        genStage(); enterRoom(0, -1);
        setBanner("Этап " + std::to_string(stage) + "/5");
        return;
    }
    for (auto& c : r.chests) {
        if (c.open || len(pl.pos - c.pos) > 20) continue;
        c.open = true;
        auto pool = weaponPool(pl.cls);
        Weapon w = pool[ri(0, (int)pool.size() - 1)];
        for (int i = 0; i < 6 && w.name == pl.w.name; ++i) w = pool[ri(0, (int)pool.size() - 1)];
        w.dmg = std::round(w.dmg * rf(0.95f, 1.2f));
        pl.w = w;
        addText(c.pos + Vec(0, -14), "Получено: " + w.name, Col(255, 230, 120), 20);
        addBoom(c.pos, 18, 0.4f, Col(255, 230, 120));
        return;
    }
}

void Game::updateCamera(float dt) {
    Vec t = pl.pos;
    t.x = std::max(VW / 2, std::min(RW * TS - VW / 2, t.x));
    t.y = std::max(VH / 2, std::min(RH * TS - VH / 2, t.y));
    camC += (t - camC) * std::min(1.f, dt * 10.f);
    Vec c = camC;
    if (shake > 0) { c.x += rf(-2, 2); c.y += rf(-2, 2); }
    camSnap = rnd(c);  // pixel snap камеры
    worldView.setCenter(camSnap);
    worldView.setSize(VW, VH);
}

void Game::update(float dt) {
    shake = std::max(0.f, shake - dt);
    bannerT -= dt;
    if (victoryT >= 0) {
        victoryT -= dt;
        if (victoryT < 0) {
            save.skin[selCls] = true; save.store();  // эксклюзивный скин -> save.json
            scene = Scene::Victory;
            return;
        }
    }
    updatePlayer(dt);
    for (size_t i = 0; i < en.size(); ++i) updateEnemy(en[i], dt);
    for (auto& e : spawnQ) en.push_back(e);
    spawnQ.clear();
    // мягкое расталкивание врагов
    for (size_t i = 0; i < en.size(); ++i)
        for (size_t j = i + 1; j < en.size(); ++j) {
            Vec d = en[j].pos - en[i].pos; float l = len(d), m = en[i].r + en[j].r;
            if (l < m && l > 0.01f && en[i].type != EType::Boss && en[j].type != EType::Boss) {
                Vec push = norm(d) * ((m - l) * 0.5f);
                moveCol(en[j].pos, push, en[j].r * 0.8f); moveCol(en[i].pos, push * -1.f, en[i].r * 0.8f);
            }
        }
    updateProjs(dt);
    en.erase(std::remove_if(en.begin(), en.end(), [](const Enemy& e) { return !e.alive; }), en.end());
    for (auto& s : sl) s.t -= dt;
    for (auto& b : bo) b.t -= dt;
    for (auto& t : te) t.t -= dt;
    for (auto& f : ft) { f.t -= dt; f.pos.y -= 14.f * dt; }
    sl.erase(std::remove_if(sl.begin(), sl.end(), [](const Slash& s) { return s.t <= 0; }), sl.end());
    bo.erase(std::remove_if(bo.begin(), bo.end(), [](const Boom& b) { return b.t <= 0; }), bo.end());
    te.erase(std::remove_if(te.begin(), te.end(), [](const Tele& t) { return t.t <= 0; }), te.end());
    ft.erase(std::remove_if(ft.begin(), ft.end(), [](const FText& f) { return f.t <= 0; }), ft.end());

    checkRoom();

    Room& r = rooms[cur];
    for (auto& p : r.pickups)
        if (!p.taken && len(pl.pos - p.pos) < 10 && pl.hp < pl.maxHp) {
            p.taken = true; pl.hp = std::min(pl.maxHp, pl.hp + p.heal);
[30.11.2026 13:05] Maxim: addText(pl.pos + Vec(0, -14), "+" + std::to_string((int)p.heal) + " HP", Col(110, 255, 140), 20);
        }
    // переход через открытые двери
    if (!r.closed && victoryT < 0) {
        int tx = (int)(pl.pos.x / TS), ty = (int)(pl.pos.y / TS);
        if (tx >= 0 && ty >= 0 && tx < RW && ty < RH && r.tiles[ty][tx] == 3) {
            int d = ty == 0 ? 0 : (ty == RH - 1 ? 2 : (tx == 0 ? 3 : 1));
            for (size_t i = 0; i < rooms.size(); ++i)
                if (rooms[i].gx == r.gx + DX[d] && rooms[i].gy == r.gy + DY[d]) { enterRoom((int)i, d); break; }
        }
    }
    updateCamera(dt);
}

// =============================================================================
//                                ОТРИСОВКА
// =============================================================================
void Game::spr(const sf::Texture& t, Vec p, float scale, bool flip, Col c) {
    Vec s((float)t.getSize().x, (float)t.getSize().y);
    sp.setTexture(t, true);
    sp.setOrigin(s.x / 2, s.y / 2);
    sp.setPosition(rnd(p));
    sp.setScale(flip ? -scale : scale, scale);
    sp.setColor(c);
    win.draw(sp);
}
void Game::tileSpr(const sf::Texture& t, int x, int y) {
    sp.setTexture(t, true); sp.setOrigin(0, 0); sp.setPosition((float)x * TS, (float)y * TS);
    sp.setScale(1, 1); sp.setColor(Col::White); win.draw(sp);
}
void Game::text(const std::string& s, float x, float y, unsigned size, Col c, int align) {
    txt.setString(sf::String::fromUtf8(s.begin(), s.end()));
    txt.setCharacterSize(size); txt.setFillColor(c);
    txt.setOutlineColor(Col(10, 8, 16)); txt.setOutlineThickness(2);
    sf::FloatRect b = txt.getLocalBounds();
    float ox = align == 1 ? b.left + b.width / 2 : (align == 2 ? b.left + b.width : 0);
    txt.setOrigin(ox, 0);
    txt.setPosition(std::round(x), std::round(y));
    win.draw(txt);
}
void Game::rect(float x, float y, float w, float h, Col fill, Col outline, float th) {
    sf::RectangleShape r(Vec(w, h)); r.setPosition(x, y); r.setFillColor(fill);
    if (th > 0) { r.setOutlineColor(outline); r.setOutlineThickness(th); }
    win.draw(r);
}
void Game::bar(float x, float y, float w, float h, float frac, Col fill) {
    rect(x, y, w, h, Col(25, 20, 35), Col(200, 195, 215), 2);
    rect(x, y, w * std::max(0.f, std::min(1.f, frac)), h, fill);
}
void Game::button(const Btn& b) {
    sf::Vector2i m = sf::Mouse::getPosition(win);
    bool h = hit(b, m);
    rect(b.x, b.y, b.w, b.h, h ? Col(90, 70, 140) : Col(55, 45, 90), Col(220, 200, 255), 3);
    text(b.label, b.x + b.w / 2, b.y + b.h / 2 - 13, 22, Col::White, 1);
}

void Game::drawPlayer() {
    bool flip = std::cos(pl.aimAng) < 0;
    Col c = Col::White;
    if (pl.hitFlash > 0) c = Col(255, 140, 140);
    if (pl.dashing) c.a = 120;
    sf::CircleShape sh(6, 12); sh.setScale(1, 0.4f); sh.setOrigin(6, 6); sh.setPosition(rnd(pl.pos + Vec(0, 8)));
    sh.setFillColor(Col(0, 0, 0, 90)); win.draw(sh);
    if (pl.cls == Cls::Knight && pl.skillT > 0) {  // аура щита
        sf::CircleShape a(15 + std::sin(timeAcc * 12) * 1.f, 16);
        a.setOrigin(a.getRadius(), a.getRadius()); a.setPosition(rnd(pl.pos));
        a.setFillColor(Col(120, 200, 255, 50)); a.setOutlineColor(Col(150, 220, 255, 200)); a.setOutlineThickness(1.5f);
        win.draw(a);
    }
    spr(A->cls[(int)pl.cls][pl.skinned ? 1 : 0], pl.pos, 1, flip, c);
    float off = 0;
    if (pl.swingT > 0 && pl.w.kind == WKind::Melee)
        off = ((1.f - pl.swingT / pl.swingDur) - 0.5f) * (pl.w.arc * PI / 180.f) * pl.swingDir;
    sf::Transform tr;
    tr.translate(rnd(pl.pos + Vec(0, 2))); tr.rotate(deg(pl.aimAng + off)); tr.translate(5, 0);
    drawIcon(win, tr, pl.w);
}

void Game::drawEnemy(const Enemy& e) {
    const sf::Texture* t = &A->melee; float sc = 1;
    if (e.type == EType::Ranged) t = &A->ranged;
[30.11.2026 13:05] Maxim: else if (e.type == EType::Shield) t = &A->shield;
    else if (e.type == EType::Boss) {
        t = &A->boss[(int)e.boss];
        sc = (e.boss == BossId::Brute || e.boss == BossId::Core) ? 3.f : 2.f;
    }
    Col c = Col::White;
    if (e.slowT > 0) c = Col(150, 200, 255);
    if (e.burnT > 0 && (int)(timeAcc * 10) % 2) c = Col(255, 190, 120);
    if (e.flash > 0) c = Col(255, 120, 120);
    if (e.spawnT > 0) c.a = static_cast<sf::Uint8>(90 + 60 * std::sin(timeAcc * 30));
    if (e.type == EType::Boss && e.boss == BossId::Ghost) c.a = static_cast<sf::Uint8>(std::min(255.f, e.alphaV * 255.f));
    if (e.type == EType::Boss && e.boss == BossId::Abyss && e.state == 3) c = Col(255, 255, 120);  // оглушён
    sf::CircleShape sh(e.r, 12); sh.setScale(1, 0.4f); sh.setOrigin(e.r, e.r);
    sh.setPosition(rnd(e.pos + Vec(0, e.r + 2))); sh.setFillColor(Col(0, 0, 0, 90)); win.draw(sh);
    if (e.type == EType::Boss && e.boss == BossId::Core) {
        sf::CircleShape a(26 + std::sin(timeAcc * 4) * 2, 20); a.setOrigin(a.getRadius(), a.getRadius());
        a.setPosition(rnd(e.pos)); a.setFillColor(Col(80, 240, 255, 35)); win.draw(a);
    }
    if (e.type == EType::Boss && e.invT > 0) c = Col(255, 255, 255, 140);
    spr(*t, e.pos + (e.type == EType::Boss ? Vec(0, -4) : Vec(0, 0)), sc, pl.pos.x < e.pos.x, c);
    if (e.type == EType::Shield) {  // щит
        Vec p = e.pos + dirA(e.facing) * 10.f;
        sf::RectangleShape s(Vec(3, 16)); s.setOrigin(1.5f, 8); s.setPosition(rnd(p)); s.setRotation(deg(e.facing));
        s.setFillColor(Col(170, 185, 205)); s.setOutlineColor(Col(230, 240, 255)); s.setOutlineThickness(1); win.draw(s);
    }
    if (e.type != EType::Boss && e.hp < e.maxHp && e.spawnT <= 0) {
        rect(std::round(e.pos.x - 7), std::round(e.pos.y - e.r - 7), 14, 2, Col(40, 20, 30));
        rect(std::round(e.pos.x - 7), std::round(e.pos.y - e.r - 7), 14 * e.hp / e.maxHp, 2, Col(230, 60, 70));
    }
}

void Game::renderWorld() {
    win.setView(worldView);
    const Room& r = rooms[cur];
    for (int y = 0; y < RH; ++y)
        for (int x = 0; x < RW; ++x) {
            int t = r.tiles[y][x];
            if (t == 1) tileSpr(A->wall, x, y);
            else if (t == 3) tileSpr(r.closed ? A->doorC : A->doorO, x, y);
            else { tileSpr(A->floor[(x + y) & 1], x, y); if (t == 2) tileSpr(A->obst, x, y); }
        }
    for (auto& c : r.chests) spr(c.open ? A->chestO : A->chestC, c.pos);
    for (auto& p : r.pickups) if (!p.taken) spr(A->heart, p.pos + Vec(0, std::sin(timeAcc * 4 + p.pos.x) * 1.5f));
    if (r.portal) {
        Vec c(RW * TS / 2.f, RH * TS / 2.f);
        for (int i = 0; i < 4; ++i) {
            sf::CircleShape o(16.f - i * 3.5f, 6 + i); o.setOrigin(o.getRadius(), o.getRadius()); o.setPosition(c);
            o.setRotation(timeAcc * (40 + i * 30) * (i % 2 ? -1 : 1));
            o.setFillColor(Col(110 + i * 25, 60, 230, 120)); win.draw(o);
        }
    }
    for (auto& t : te) {  // телеграфы атак боссов
        float k = 1.f - t.t / t.maxT;
        if (t.line) {
            sf::RectangleShape l(Vec(t.length, 16)); l.setOrigin(0, 8); l.setPosition(rnd(t.pos)); l.setRotation(deg(t.ang));
            l.setFillColor(Col(255, 60, 60, (sf::Uint8)(40 + 80 * k))); win.draw(l);
        } else {
            sf::CircleShape c(t.r, 24); c.setOrigin(t.r, t.r); c.setPosition(rnd(t.pos));
            c.setFillColor(Col(255, 60, 60, (sf::Uint8)(30 + 70 * k))); c.setOutlineColor(Col(255, 120, 120, 200)); c.setOutlineThickness(1);
            win.draw(c);
        }
    }
    // сортировка по Y: игрок + враги
    std::vector<std::pair<float, int>> order;
    order.push_back({pl.pos.y, -1});
    for (size_t i = 0; i < en.size(); ++i) order.push_back({en[i].pos.y, (int)i});
    std::sort(order.begin(), order.end());
    for (auto& o : order) { if (o.second < 0) drawPlayer(); else drawEnemy(en[o.second]); }
[30.11.2026 13:05] Maxim: for (auto& p : pr) {
        sf::CircleShape c(p.r, 8); c.setOrigin(p.r, p.r); c.setPosition(rnd(p.pos)); c.setFillColor(p.col);
        c.setOutlineColor(Col(255, 255, 255, 160)); c.setOutlineThickness(1); win.draw(c);
    }
    for (auto& s : sl) {  // дуги ударов
        float k = s.t / s.maxT;
        sf::VertexArray va(sf::TriangleStrip);
        Col c = alpha(s.col, (int)(200 * k));
        for (int i = 0; i <= 12; ++i) {
            float a = s.ang - s.arc / 2 + s.arc * i / 12.f;
            va.append(sf::Vertex(rnd(s.pos + dirA(a) * s.reach * 0.55f), alpha(c, 0)));
            va.append(sf::Vertex(rnd(s.pos + dirA(a) * s.reach), c));
        }
        win.draw(va);
    }
    for (auto& b : bo) {
        float k = 1.f - b.t / b.maxT;
        float rr = b.r * (0.3f + 0.7f * k);
        sf::CircleShape c(rr, 20); c.setOrigin(rr, rr); c.setPosition(rnd(b.pos));
        c.setFillColor(alpha(b.col, (int)(70 * (1 - k)))); c.setOutlineColor(alpha(b.col, (int)(230 * (1 - k)))); c.setOutlineThickness(1.5f);
        win.draw(c);
    }
}

void Game::renderHUD() {
    win.setView(win.getDefaultView());
    // всплывающие тексты
    for (auto& f : ft) { Vec s = toScreen(f.pos); text(f.s, s.x, s.y, f.size, alpha(f.c, (int)(255 * std::min(1.f, f.t * 2))), 1); }
    // HP / броня / мана
    bar(20, 20, 280, 24, pl.hp / pl.maxHp, Col(215, 50, 65));
    text("HP " + std::to_string((int)std::ceil(pl.hp)) + " / " + std::to_string((int)pl.maxHp), 160, 21, 18, Col::White, 1);
    bar(20, 52, 280, 14, pl.armor / 10.f, Col(110, 150, 220));
    text("Броня " + std::to_string((int)pl.armor), 160, 48, 14, Col::White, 1);
    if (pl.cls == Cls::Mage) {
        bar(20, 74, 280, 16, pl.mana / pl.maxMana, Col(60, 120, 255));
        text("Мана " + std::to_string((int)pl.mana), 160, 72, 14, Col::White, 1);
    }
    // этап / комнаты
    int cl = 0; for (auto& r : rooms) if (r.cleared) ++cl;
    text("Этап " + std::to_string(stage) + "/5", 640, 14, 28, Col(255, 225, 130), 1);
    text("Комнаты: " + std::to_string(cl) + "/" + std::to_string(rooms.size()), 640, 48, 16, Col(200, 200, 220), 1);
    // миникарта
    int minX = 99, minY = 99;
    for (auto& r : rooms) { minX = std::min(minX, r.gx); minY = std::min(minY, r.gy); }
    float mx = 1240, my = 20;
    int maxX = -99; for (auto& r : rooms) maxX = std::max(maxX, r.gx);
    float ox = mx - (maxX - minX + 1) * 26.f;
    for (size_t i = 0; i < rooms.size(); ++i) {
        const Room& r = rooms[i];
        bool shown = r.visited;
        for (int d = 0; d < 4 && !shown; ++d)
            if (r.door[d]) for (auto& o : rooms) if (o.visited && o.gx == r.gx + DX[d] && o.gy == r.gy + DY[d]) shown = true;
        if (!shown) continue;
        float x = ox + (r.gx - minX) * 26.f, y = my + (r.gy - minY) * 18.f;
        Col c = r.visited ? (r.cleared ? Col(120, 120, 150) : Col(180, 90, 90)) : Col(50, 45, 70);
        if ((int)i == cur) c = Col(255, 255, 255);
        else if (r.type == 2 && r.visited) c = Col(255, 190, 60);
        rect(x, y, 20, 12, c, Col(15, 12, 25), 1);
        if (r.type == 2 && !r.visited) rect(x + 7, y + 3, 6, 6, Col(255, 190, 60));
        if (r.door[1] && shown) rect(x + 20, y + 5, 6, 2, Col(150, 150, 170));
        if (r.door[2] && shown) rect(x + 9, y + 12, 2, 6, Col(150, 150, 170));
    }
    // навык
    float cdFrac = pl.skillCd / CLASSES[(int)pl.cls].cd;
    rect(20, 616, 76, 76, Col(30, 25, 45), Col(200, 195, 215), 3);
    Col sc = pl.cls == Cls::Knight ? Col(120, 190, 255) : (pl.cls == Cls::Mage ? Col(255, 140, 50) : Col(170, 120, 255));
    sf::CircleShape ic(22, 20); ic.setOrigin(22, 22); ic.setPosition(58, 654); ic.setFillColor(sc); win.draw(ic);
    if (cdFrac > 0) {
        rect(20, 616, 76, 76 * cdFrac, Col(0, 0, 0, 170));
        text(std::to_string((int)std::ceil(pl.skillCd)), 58, 636, 28, Col::White, 1);
[30.11.2026 13:05] Maxim: }
    if (pl.cls == Cls::Knight && pl.skillT > 0) text(std::to_string((int)std::ceil(pl.skillT)) + "с", 58, 622, 16, Col(150, 230, 255), 1);
    text(CLASSES[(int)pl.cls].skill, 106, 640, 18, Col::White);
    text("[ПРОБЕЛ / ПКМ]", 106, 664, 14, Col(180, 180, 200));
    // оружие
    rect(1184, 616, 76, 76, Col(30, 25, 45), Col(200, 195, 215), 3);
    sf::Transform tr; tr.translate(1222, 654); tr.rotate(-45); tr.scale(3.f, 3.f); tr.translate(-5, 0);
    drawIcon(win, tr, pl.w);
    text(pl.w.name, 1170, 636, 18, Col::White, 2);
    text("Урон " + std::to_string((int)pl.w.dmg), 1170, 662, 14, Col(180, 180, 200), 2);
    // босс
    for (auto& e : en)
        if (e.type == EType::Boss && e.alive) {
            text(e.name, 640, 76, 20, Col(255, 120, 120), 1);
            bar(340, 102, 600, 16, e.hp / e.maxHp, Col(200, 40, 60));
        }
    // подсказки
    const Room& r = rooms[cur];
    for (auto& c : r.chests)
        if (!c.open && len(pl.pos - c.pos) < 20) { Vec s = toScreen(c.pos); text("[E] Открыть сундук", s.x, s.y - 60, 18, Col(255, 230, 120), 1); }
    if (r.portal && len(pl.pos - Vec(RW * TS / 2.f, RH * TS / 2.f)) < 20) text("[E] Спуститься на следующий этап", 640, 560, 22, Col(200, 160, 255), 1);
    if (bannerT > 0) text(banner, 640, 150, 40, alpha(Col(255, 235, 160), (int)(255 * std::min(1.f, bannerT))), 1);
}

void Game::renderMenu() {
    win.setView(win.getDefaultView());
    win.clear(Col(18, 14, 28));
    text("ПОДЗЕМЕЛЬЕ ПИКСЕЛЕЙ", 640, 28, 46, Col(245, 215, 120), 1);
    text("Выберите персонажа  (← → / клик)", 640, 92, 20, Col(190, 190, 215), 1);
    for (int i = 0; i < 3; ++i) {
        float x = 70.f + i * 390;
        bool sel = i == selCls;
        rect(x, 140, 360, 420, sel ? Col(50, 40, 85) : Col(30, 25, 48), sel ? Col(255, 220, 120) : Col(90, 80, 120), sel ? 4 : 2);
        spr(A->cls[i][skinFor(i) ? 1 : 0], Vec(x + 180, 230), 8);
        const ClassDef& c = CLASSES[i];
        Weapon w = startWeapon(static_cast<Cls>(i));
        text(c.name, x + 180, 300, 30, Col::White, 1);
        text("HP: " + std::to_string((int)c.hp) + "   Броня: " + std::to_string((int)c.armor), x + 180, 344, 18, Col(230, 200, 200), 1);
        text(std::string("Скорость: ") + c.speedTxt, x + 180, 370, 18, Col(200, 230, 200), 1);
        if (i == 1) text("Мана: 100 (+10/с)", x + 180, 396, 18, Col(130, 170, 255), 1);
        text("Оружие: " + w.name, x + 180, 428, 18, Col(255, 230, 150), 1);
        text(std::string("Навык: ") + c.skill, x + 180, 462, 18, Col(180, 210, 255), 1);
        text(c.skillDesc, x + 180, 488, 14, Col(190, 190, 210), 1);
        text("Перезарядка: " + std::to_string((int)c.cd) + " с", x + 180, 512, 14, Col(190, 190, 210), 1);
    }
    btnSkin.label = save.skin[selCls]
        ? (useSkin ? std::string("Скин: ") + CLASSES[selCls].skinName : std::string("Скин: Стандартный"))
        : "Скин закрыт";
    button(btnSkin);
    button(btnStart);
    if (!save.skin[selCls]) text("Победите босса за этого героя, чтобы открыть скин", 640, 656, 16, Col(160, 160, 190), 1);
    else text("S — сменить скин      Enter — начать      Esc — выход", 640, 656, 16, Col(160, 160, 190), 1);
}

void Game::renderOverlay() {
    win.setView(win.getDefaultView());
    if (scene == Scene::Paused) {
        rect(0, 0, 1280, 720, Col(0, 0, 0, 150));
        text("ПАУЗА", 640, 240, 52, Col::White, 1);
        button(btnResume); button(btnQuit);
    } else if (scene == Scene::Victory) {
        rect(0, 0, 1280, 720, Col(0, 0, 0, 190));
        rect(240, 140, 800, 440, Col(32, 26, 52), Col(255, 220, 120), 4);
        text("ПОБЕДА!", 640, 170, 56, Col(255, 225, 120), 1);
        text("Вы успешно закончили первое подземелье.", 640, 262, 28, Col::White, 1);
        text("Игра находится в разработке...", 640, 304, 28, Col::White, 1);
        text(std::string("Открыт эксклюзивный скин: ") + CLASSES[selCls].skinName, 640, 380, 22, Col(150, 230, 255), 1);
[30.11.2026 13:05] Maxim: spr(A->cls[selCls][1], Vec(640, 450), 5);
        button(btnMenu);
    } else if (scene == Scene::Defeat) {
        rect(0, 0, 1280, 720, Col(40, 0, 0, 190));
        rect(340, 180, 600, 340, Col(32, 18, 24), Col(220, 70, 80), 4);
        text("ВЫ ПОГИБЛИ", 640, 210, 54, Col(235, 70, 80), 1);
        text("Пермасмерть: прогресс забега потерян.", 640, 300, 24, Col::White, 1);
        text("Достигнут этап " + std::to_string(stage) + " из 5", 640, 340, 22, Col(220, 200, 200), 1);
        button(btnMenu);
    }
}

void Game::render() {
    if (scene == Scene::Menu) { renderMenu(); win.display(); return; }
    win.clear(Col(10, 8, 16));
    renderWorld();
    renderHUD();
    renderOverlay();
    win.display();
}

int main() {
    Game g;
    g.run();
    return 0;
}
