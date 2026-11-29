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
