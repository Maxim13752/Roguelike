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
