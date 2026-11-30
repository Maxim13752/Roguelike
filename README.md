# Pixel Rogue — 2D Pixel-Art Roguelike (C++17 / SFML 2.6, offline)

Одиночный рогалик: 3 класса, 5 этапов процедурных комнат, 3 типа мобов, 5 случайных боссов,
пермасмерть, эксклюзивный скин за победу (хранится в `save.json`).
Все спрайты рисуются кодом — внешних картинок не нужно.

## Сборка

Нужны: компилятор C++17, CMake ≥ 3.16, SFML 2.6.x.

```bash
# Linux (Debian/Ubuntu)
sudo apt install build-essential cmake libsfml-dev   # убедитесь, что версия SFML ≥ 2.6
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/pixel_rogue

# Windows (vcpkg + Visual Studio)
vcpkg install sfml:x64-windows
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

Или напрямую:
`g++ -std=c++17 -O3 -s main.cpp -o pixel_rogue -lsfml-graphics -lsfml-window -lsfml-system`

**Шрифт.** Нужен TTF с кириллицей. Игра ищет `assets/font.ttf`, затем системные
(Arial / Segoe UI / DejaVu / Liberation). Любой пиксельный шрифт положите в `assets/font.ttf`.

## Управление
| Действие | Клавиши |
|---|---|
| Движение | WASD / стрелки |
| Атака | ЛКМ (можно удерживать) / J / F |
| Навык | Пробел / ПКМ / K |
| Сундук / портал | E |
| Пауза | Esc |
| Полный экран | F11 или Alt+Enter |
| Меню | ← → выбор, S — скин, Enter — старт |

**Тачпад ноутбука** часто блокируется, пока нажаты клавиши. Если мышь молчит больше 2,5 с, включается автоприцел
на ближайшего врага, а атаковать можно клавишами J / F. Полный экран — F11 или Alt+Enter.

## Что реализовано:
* **Классы**: Рыцарь (HP 120/Броня 5, «Щит и Сокрушение» 5 с неуязвимости + x1.5 скорость атаки, КД 12),
  Маг (HP 70, мана 0–100, +10/с, «Огненный всплеск» 8 шаров + AoE + поджог, КД 8),
  Разбойник (HP 85/Броня 2, дэш с неуязвимостью и уроном, КД 4).
* **Оружие**: стартовое + классовый пул из сундуков (4/5/5 видов) — арки меча, снаряды, огонь/лёд/молния,
  фолиант-веер, арбалет с пробиванием, парные пистолеты, крит скрытых клинков и т.д.
* **Этапы**: 4 / 6 / 8 / 9 / 11 комнат; двери запираются до зачистки; 2 волны на этапах 3–5;
  количество мобов растёт с этапом (характеристики мобов фиксированы).
* **Мобы**: Melee (HP 50, урон 10), Ranged (HP 30, урон 8, выстрел раз в 1.5 с), Щитоносец (HP 80, урон 5,
  100 % блок спереди, медленный поворот — бейте в спину).
* **Боссы (случайный из 5)**: Громила (AoE-удары), Призрак-Стрелок (телепорты, веера), Некромант (призыв),
  Рыцарь Бездны (рывки-тараны с телеграфом), Хранитель Ядра (3 фазы: ближний бой → магия → всё вместе).
* **Победа**: экран с текстом из ТЗ, открывается эксклюзивный скин (для класса, которым выиграли), запись в `save.json`.
* **Поражение**: пермасмерть, возврат в меню, ничего не переносится (скин остаётся).
* **Графика**: `setSmooth(false)` для всех текстур, целочисленный масштаб ×4 (320×180 → 1280×720),
  pixel-snap камеры и спрайтов (`std::round`).
* **HUD**: HP, броня, мана (маг), кулдаун навыка, «Этап N/5», иконка и название оружия, миникарта, полоска босса.

## Экономика, магазин и оружие
* **Монеты.** С каждого врага падает 0–1 монета (50 %). Монеты сами притягиваются к игроку; при зачистке комнаты
  или выходе из неё подбираются все. Призванные Некромантом миньоны монет не дают.
* **Броня** теперь тратится: удары сначала снимают броню, затем HP. Через 3 с без урона броня
  восстанавливается (2 ед./с). Запас брони: Рыцарь 10, Маг 15, Разбойник 8 (массив `ARMOR_POOL` в `main.cpp`).
* **Сундуки.** Первое нажатие E открывает сундук и показывает, что внутри (название, ранг, урон, скорость, ДПС,
  эффекты и сравнение с текущим оружием). Второе нажатие обменивает оружие: **ваше прежнее остаётся в сундуке**,
  и его можно в любой момент забрать обратно (обмен сколько угодно раз).
* **Магазин** — раз в 5 этапов (`SHOP_EVERY` в `main.cpp`; сейчас это 5-й этап, перед боссом), в одной из комнат.
  Торговец продаёт 2 зелья лечения (+30 HP за 10, +75 HP за 22) и 3 оружия вашего класса.
  Цены по рангу: обычное 20, редкое 40, эпическое 70 монет. Купленное оружие меняется местами с товаром,
  прежнее лежит на постаменте и забирается обратно бесплатно. Чтобы магазин был раньше, поставьте `SHOP_EVERY = 3`.

## Раздел: сетевая безопасность
Игра полностью офлайн и сетевых вызовов не делает. Модуль `security.hpp` (только STL) —
готовые блоки на случай подключения статистики/обновлений:

| Требование | Где |
|---|---|
| HMAC-SHA256 подпись пакетов + timestamp + nonce (anti-replay) | `sec::signRequest`, `sec::RequestVerifier` |
| Token Bucket, 5–10 запросов/мин на клиенте | `sec::TokenBucket` (по умолчанию 10/мин) |
| Скользящее окно по IP, ответ `429 Too Many Requests` | `sec::SlidingWindowLimiter::allow()` |
| Challenge-Response (PoW) для тяжёлых эндпоинтов | `sec::powSolve / powValid` |
| Защита `save.json` от ручной правки | HMAC подписи в `Save::load/store` |
| Strip символов, -O3 | `CMakeLists.txt` (Release: `-O3 -s -fvisibility=hidden`) |

Проверка: `cmake --build build --target security_test && ./build/security_test`
(тестовые векторы SHA-256/HMAC, replay, подмена тела, устаревший timestamp, лимитеры).

> Честно: секрет, зашитый в клиент, всегда извлекаем — обфускация лишь поднимает цену атаки.
> Реальная защита — проверки на сервере (подпись, лимиты, валидация).

### Серверная часть (развёртывание)

**L3/L4 — nftables (лимит соединений с одного IP, анти-SYN-flood):**
```nft
table inet filter {
  set flood { type ipv4_addr; flags dynamic,timeout; timeout 10m; }
  chain input {
    type filter hook input priority 0; policy drop;
    ct state established,related accept
    iif lo accept
    tcp dport 443 ct state new add @flood { ip saddr limit rate over 20/second burst 40 packets } drop
    tcp dport 443 meter perip { ip saddr ct count over 30 } drop
    tcp flags syn tcp dport 443 limit rate 200/second burst 400 packets accept
    udp dport != 443 drop   # режем UDP-амплификацию
  }
}
```
Эквивалент iptables: `-m connlimit --connlimit-above 30 -j DROP`, `-m hashlimit --hashlimit-above 20/sec --hashlimit-mode srcip -j DROP`, включить `net.ipv4.tcp_syncookies=1`.

**Прокси/WAF:** домен API за Cloudflare (Proxy ON, «Under Attack»/Managed Challenge для `/api/*`),
origin принимает трафик только с диапазонов Cloudflare.

**L7 — nginx (429 вместо долгой обработки):**
```nginx
limit_req_zone  $binary_remote_addr zone=api:10m rate=10r/m;
limit_conn_zone $binary_remote_addr zone=conn:10m;
server {
  location /api/ {
    limit_req  zone=api burst=5 nodelay;
    limit_conn conn 10;
    limit_req_status 429;
    proxy_pass http://127.0.0.1:8080;
  }
}
```
Бэкенд дополнительно проверяет заголовки `X-Timestamp`, `X-Nonce`, `X-Signature`
через `sec::RequestVerifier`, а на «тяжёлых» ручках требует решение PoW-challenge.
