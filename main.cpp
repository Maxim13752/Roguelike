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
