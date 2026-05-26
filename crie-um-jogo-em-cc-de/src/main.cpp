#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace {

constexpr int kScreenWidth = 960;
constexpr int kScreenHeight = 540;
constexpr int kRenderWidth = 320;
constexpr int kRenderHeight = 180;
constexpr double kPi = std::numbers::pi_v<double>;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kFov = kPi / 3.0;
constexpr double kGameSeconds = 7.0 * 60.0;
constexpr int kZombieGoal = 10;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    [[nodiscard]] Vec2 operator+(Vec2 rhs) const { return {x + rhs.x, y + rhs.y}; }
    [[nodiscard]] Vec2 operator-(Vec2 rhs) const { return {x - rhs.x, y - rhs.y}; }
    [[nodiscard]] Vec2 operator*(double scalar) const { return {x * scalar, y * scalar}; }
};

[[nodiscard]] double Length(Vec2 value) {
    return std::sqrt(value.x * value.x + value.y * value.y);
}

[[nodiscard]] Vec2 Normalize(Vec2 value) {
    const double length = Length(value);
    if (length <= 0.0001) {
        return {};
    }
    return {value.x / length, value.y / length};
}

[[nodiscard]] double WrapAngle(double angle) {
    while (angle < -kPi) {
        angle += kTwoPi;
    }
    while (angle > kPi) {
        angle -= kTwoPi;
    }
    return angle;
}

[[nodiscard]] COLORREF Rgb(int r, int g, int b) {
    return RGB(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
}

[[nodiscard]] COLORREF ScaleColor(COLORREF color, double factor) {
    return Rgb(
        static_cast<int>(GetRValue(color) * factor),
        static_cast<int>(GetGValue(color) * factor),
        static_cast<int>(GetBValue(color) * factor));
}

[[nodiscard]] COLORREF BlendColor(COLORREF a, COLORREF b, double t) {
    return Rgb(
        static_cast<int>(GetRValue(a) * (1.0 - t) + GetRValue(b) * t),
        static_cast<int>(GetGValue(a) * (1.0 - t) + GetGValue(b) * t),
        static_cast<int>(GetBValue(a) * (1.0 - t) + GetBValue(b) * t));
}

[[nodiscard]] int HashNoise(int x, int y, int seed = 0) {
    int value = x * 374761393 + y * 668265263 + seed * 982451653;
    value = (value ^ (value >> 13)) * 1274126177;
    return (value ^ (value >> 16)) & 255;
}

struct RayHit {
    double distance = 1000.0;
    bool vertical = false;
    int mapX = 0;
    int mapY = 0;
    double textureX = 0.0;
};

class World {
public:
    static constexpr int kWidth = 16;
    static constexpr int kHeight = 16;

    [[nodiscard]] bool IsWall(int x, int y) const {
        if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) {
            return true;
        }
        return map_[y][x] == '#';
    }

    [[nodiscard]] bool IsWall(Vec2 position) const {
        return IsWall(static_cast<int>(std::floor(position.x)), static_cast<int>(std::floor(position.y)));
    }

    [[nodiscard]] RayHit CastRay(Vec2 origin, double angle) const {
        const Vec2 direction{std::cos(angle), std::sin(angle)};
        int mapX = static_cast<int>(std::floor(origin.x));
        int mapY = static_cast<int>(std::floor(origin.y));

        const double deltaX = std::abs(1.0 / (std::abs(direction.x) < 0.0001 ? 0.0001 : direction.x));
        const double deltaY = std::abs(1.0 / (std::abs(direction.y) < 0.0001 ? 0.0001 : direction.y));

        int stepX = 0;
        int stepY = 0;
        double sideX = 0.0;
        double sideY = 0.0;

        if (direction.x < 0.0) {
            stepX = -1;
            sideX = (origin.x - mapX) * deltaX;
        } else {
            stepX = 1;
            sideX = (mapX + 1.0 - origin.x) * deltaX;
        }

        if (direction.y < 0.0) {
            stepY = -1;
            sideY = (origin.y - mapY) * deltaY;
        } else {
            stepY = 1;
            sideY = (mapY + 1.0 - origin.y) * deltaY;
        }

        bool vertical = false;
        for (int i = 0; i < 64; ++i) {
            if (sideX < sideY) {
                sideX += deltaX;
                mapX += stepX;
                vertical = true;
            } else {
                sideY += deltaY;
                mapY += stepY;
                vertical = false;
            }

            if (IsWall(mapX, mapY)) {
                const double distance = vertical
                    ? (mapX - origin.x + (1 - stepX) / 2.0) / direction.x
                    : (mapY - origin.y + (1 - stepY) / 2.0) / direction.y;
                double textureX = vertical
                    ? origin.y + distance * direction.y
                    : origin.x + distance * direction.x;
                textureX -= std::floor(textureX);
                if ((vertical && direction.x > 0.0) || (!vertical && direction.y < 0.0)) {
                    textureX = 1.0 - textureX;
                }
                return {std::max(0.01, distance), vertical, mapX, mapY, textureX};
            }
        }

        return {};
    }

    [[nodiscard]] bool HasLineOfSight(Vec2 from, Vec2 to) const {
        const Vec2 delta = to - from;
        const double distance = Length(delta);
        const Vec2 direction = Normalize(delta);
        const int steps = static_cast<int>(distance / 0.05);

        for (int i = 1; i < steps; ++i) {
            if (IsWall(from + direction * (i * 0.05))) {
                return false;
            }
        }
        return true;
    }

private:
    const std::array<std::string, kHeight> map_ = {
        "################",
        "#......#.......#",
        "#..##..#..##...#",
        "#..............#",
        "#.####....###..#",
        "#....#.........#",
        "#....#..##.....#",
        "#..........#...#",
        "###..####..#...#",
        "#............#.#",
        "#..##..###....##",
        "#......#.......#",
        "#..#.......##..#",
        "#..#...........#",
        "#..............#",
        "################",
    };
};

struct Zombie {
    Vec2 position;
    double hitRadius = 0.34;
    bool alive = true;
    double attackCooldown = 0.0;
};

struct Player {
    Vec2 position{2.5, 2.5};
    double angle = 0.0;
    int health = 100;
};

class Game {
public:
    Game() {
        Reset();
    }

    void Reset() {
        player_ = {};
        killed_ = 0;
        elapsed_ = 0.0;
        shotCooldown_ = 0.0;
        weaponKick_ = 0.0;
        mouseLookInitialized_ = false;
        state_ = State::Playing;
        zombies_.clear();

        constexpr std::array<Vec2, kZombieGoal> spawns = {
            Vec2{6.5, 1.5}, Vec2{11.5, 2.5}, Vec2{13.5, 5.5}, Vec2{8.5, 7.5}, Vec2{2.5, 8.5},
            Vec2{5.5, 10.5}, Vec2{10.5, 11.5}, Vec2{13.5, 13.5}, Vec2{3.5, 14.5}, Vec2{7.5, 14.5},
        };

        for (Vec2 spawn : spawns) {
            zombies_.push_back(Zombie{spawn});
        }
    }

    void Update(double dt, HWND window) {
        if (GetAsyncKeyState('R') & 0x8000) {
            Reset();
        }

        if (state_ != State::Playing) {
            return;
        }

        elapsed_ += dt;
        shotCooldown_ = std::max(0.0, shotCooldown_ - dt);
        weaponKick_ = std::max(0.0, weaponKick_ - dt * 7.0);

        UpdatePlayer(dt, window);
        UpdateZombies(dt);

        if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) || (GetAsyncKeyState(VK_SPACE) & 0x8000)) {
            TryShoot(window);
        }

        if (killed_ >= kZombieGoal) {
            state_ = State::Won;
        } else if (elapsed_ >= kGameSeconds || player_.health <= 0) {
            state_ = State::Lost;
        }
    }

    void RenderScene(std::vector<COLORREF>& pixels) {
        std::fill(pixels.begin(), pixels.end(), Rgb(18, 22, 31));
        RenderCeilingAndFloor(pixels);
        RenderWalls(pixels);
        RenderZombies(pixels);
        RenderWeapon(pixels);
        RenderCrosshair(pixels);
        RenderMiniMap(pixels);
    }

    void DrawHud(HDC hdc) const {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(245, 245, 235));

        HFONT font = CreateFontW(22, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        const HGDIOBJ previousFont = SelectObject(hdc, font);

        const int remaining = std::max(0, static_cast<int>(std::ceil(kGameSeconds - elapsed_)));
        const int minutes = remaining / 60;
        const int seconds = remaining % 60;

        wchar_t hud[128]{};
        std::swprintf(hud, sizeof(hud) / sizeof(hud[0]), L"Zumbis: %d/%d   Tempo: %d:%02d   Vida: %d",
            killed_, kZombieGoal, minutes, seconds, std::max(0, player_.health));
        TextOutW(hdc, 18, 16, hud, static_cast<int>(std::wcslen(hud)));

        SetTextColor(hdc, RGB(230, 230, 205));
        const std::wstring help = L"WASD mover | mouse virar camera | Mouse esquerdo/Espaco atirar | R reiniciar";
        TextOutW(hdc, 18, kScreenHeight - 34, help.c_str(), static_cast<int>(help.size()));

        if (state_ != State::Playing) {
            HFONT bigFont = CreateFontW(44, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            SelectObject(hdc, bigFont);
            SetTextColor(hdc, state_ == State::Won ? RGB(126, 245, 156) : RGB(245, 118, 118));

            const std::wstring message = state_ == State::Won
                ? L"MISSAO CUMPRIDA"
                : L"VOCE PERDEU";
            SIZE size{};
            GetTextExtentPoint32W(hdc, message.c_str(), static_cast<int>(message.size()), &size);
            TextOutW(hdc, (kScreenWidth - size.cx) / 2, kScreenHeight / 2 - 35, message.c_str(), static_cast<int>(message.size()));

            SelectObject(hdc, previousFont);
            DeleteObject(bigFont);
        } else {
            SelectObject(hdc, previousFont);
        }

        DeleteObject(font);
    }

private:
    enum class State {
        Playing,
        Won,
        Lost,
    };

    void UpdatePlayer(double dt, HWND window) {
        const double turnSpeed = 2.35;
        const double moveSpeed = 2.65;

        UpdateMouseLook(window);

        if (GetAsyncKeyState(VK_LEFT) & 0x8000) {
            player_.angle -= turnSpeed * dt;
        }
        if (GetAsyncKeyState(VK_RIGHT) & 0x8000) {
            player_.angle += turnSpeed * dt;
        }
        if (GetAsyncKeyState('Q') & 0x8000) {
            player_.angle -= turnSpeed * dt;
        }
        if (GetAsyncKeyState('E') & 0x8000) {
            player_.angle += turnSpeed * dt;
        }

        Vec2 movement{};
        const Vec2 forward{std::cos(player_.angle), std::sin(player_.angle)};
        const Vec2 right{-forward.y, forward.x};

        if (GetAsyncKeyState('W') & 0x8000) {
            movement = movement + forward;
        }
        if (GetAsyncKeyState('S') & 0x8000) {
            movement = movement - forward;
        }
        if (GetAsyncKeyState('D') & 0x8000) {
            movement = movement + right;
        }
        if (GetAsyncKeyState('A') & 0x8000) {
            movement = movement - right;
        }

        movement = Normalize(movement) * (moveSpeed * dt);
        TryMove(player_.position + Vec2{movement.x, 0.0});
        TryMove(player_.position + Vec2{0.0, movement.y});
    }

    void UpdateMouseLook(HWND window) {
        if (GetForegroundWindow() != window) {
            mouseLookInitialized_ = false;
            return;
        }

        RECT client{};
        if (!GetClientRect(window, &client)) {
            return;
        }

        POINT center{
            (client.right - client.left) / 2,
            (client.bottom - client.top) / 2,
        };
        ClientToScreen(window, &center);

        if (!mouseLookInitialized_) {
            SetCursorPos(center.x, center.y);
            mouseLookInitialized_ = true;
            return;
        }

        POINT cursor{};
        if (!GetCursorPos(&cursor)) {
            return;
        }

        const int deltaX = cursor.x - center.x;
        if (std::abs(deltaX) > 0) {
            player_.angle += deltaX * 0.0032;
        }

        if (std::abs(deltaX) > 1 || std::abs(cursor.y - center.y) > 1) {
            SetCursorPos(center.x, center.y);
        }
    }

    void TryMove(Vec2 target) {
        constexpr double radius = 0.18;
        if (!world_.IsWall({target.x - radius, target.y}) &&
            !world_.IsWall({target.x + radius, target.y}) &&
            !world_.IsWall({target.x, target.y - radius}) &&
            !world_.IsWall({target.x, target.y + radius})) {
            player_.position = target;
        }
    }

    void UpdateZombies(double dt) {
        for (Zombie& zombie : zombies_) {
            if (!zombie.alive) {
                continue;
            }

            zombie.attackCooldown = std::max(0.0, zombie.attackCooldown - dt);
            const Vec2 toPlayer = player_.position - zombie.position;
            const double distance = Length(toPlayer);

            if (distance < 0.55) {
                if (zombie.attackCooldown <= 0.0) {
                    player_.health -= 10;
                    zombie.attackCooldown = 0.8;
                }
                continue;
            }

            const double speed = distance < 7.5 ? 1.05 : 0.55;
            const Vec2 direction = Normalize(toPlayer);
            const Vec2 target = zombie.position + direction * (speed * dt);

            if (!world_.IsWall(target) && !CollidesWithOtherZombie(zombie, target)) {
                zombie.position = target;
            }
        }
    }

    [[nodiscard]] bool CollidesWithOtherZombie(const Zombie& current, Vec2 target) const {
        return std::any_of(zombies_.begin(), zombies_.end(), [&](const Zombie& other) {
            return &other != &current && other.alive && Length(other.position - target) < 0.55;
        });
    }

    void TryShoot(HWND window) {
        if (shotCooldown_ > 0.0) {
            return;
        }

        shotCooldown_ = 0.25;
        weaponKick_ = 1.0;
        PlaySound(TEXT("SystemExclamation"), nullptr, SND_ALIAS | SND_ASYNC);

        std::optional<size_t> bestIndex;
        double bestDistance = 1000.0;
        const RayHit wall = world_.CastRay(player_.position, player_.angle);

        for (size_t i = 0; i < zombies_.size(); ++i) {
            Zombie& zombie = zombies_[i];
            if (!zombie.alive) {
                continue;
            }

            const Vec2 delta = zombie.position - player_.position;
            const double distance = Length(delta);
            const double angleToZombie = std::atan2(delta.y, delta.x);
            const double angleDiff = std::abs(WrapAngle(angleToZombie - player_.angle));
            const double allowedAngle = std::atan2(zombie.hitRadius, distance);

            if (angleDiff <= allowedAngle && distance < wall.distance && world_.HasLineOfSight(player_.position, zombie.position)) {
                if (distance < bestDistance) {
                    bestDistance = distance;
                    bestIndex = i;
                }
            }
        }

        if (bestIndex.has_value()) {
            zombies_[*bestIndex].alive = false;
            ++killed_;
            InvalidateRect(window, nullptr, FALSE);
        }
    }

    void RenderCeilingAndFloor(std::vector<COLORREF>& pixels) const {
        for (int y = 0; y < kRenderHeight; ++y) {
            const double t = static_cast<double>(y) / kRenderHeight;
            for (int x = 0; x < kRenderWidth; ++x) {
                if (y < kRenderHeight / 2) {
                    const int glow = HashNoise(x / 8, y / 5, 11) / 28;
                    const double horizon = static_cast<double>(y) / (kRenderHeight / 2);
                    pixels[y * kRenderWidth + x] = Rgb(
                        16 + static_cast<int>(24 * horizon) + glow,
                        22 + static_cast<int>(26 * horizon) + glow,
                        35 + static_cast<int>(30 * horizon) + glow);
                } else {
                    const int grid = ((x / 12) ^ (y / 8)) & 1;
                    const int grit = HashNoise(x / 5, y / 5, 21) / 18;
                    const double depth = (t - 0.5) * 2.0;
                    COLORREF concrete = grid == 0 ? Rgb(45, 45, 39) : Rgb(35, 39, 36);
                    concrete = BlendColor(concrete, Rgb(73, 70, 58), depth * 0.25);
                    pixels[y * kRenderWidth + x] = Rgb(
                        GetRValue(concrete) + grit,
                        GetGValue(concrete) + grit,
                        GetBValue(concrete) + grit / 2);
                }
            }
        }
    }

    void RenderWalls(std::vector<COLORREF>& pixels) {
        zBuffer_.fill(1000.0);

        for (int x = 0; x < kRenderWidth; ++x) {
            const double camera = (2.0 * x / static_cast<double>(kRenderWidth)) - 1.0;
            const double rayAngle = player_.angle + camera * (kFov / 2.0);
            const RayHit hit = world_.CastRay(player_.position, rayAngle);
            const double correctedDistance = hit.distance * std::cos(rayAngle - player_.angle);
            zBuffer_[x] = correctedDistance;

            const int wallHeight = static_cast<int>(kRenderHeight / correctedDistance);
            const int start = std::max(0, (kRenderHeight - wallHeight) / 2);
            const int end = std::min(kRenderHeight - 1, (kRenderHeight + wallHeight) / 2);
            const int texX = static_cast<int>(hit.textureX * 63.0);

            for (int y = start; y <= end; ++y) {
                const int texY = static_cast<int>(((y - (kRenderHeight - wallHeight) / 2.0) / wallHeight) * 64.0) & 63;
                const bool mortar = texY % 16 <= 1 || ((texX + ((texY / 16) % 2) * 32) % 64) <= 2;
                const bool stain = HashNoise(hit.mapX * 11 + texX / 4, hit.mapY * 17 + texY / 4, 7) > 214;
                const bool crack = ((texX * 5 + texY * 11 + hit.mapX * 19 + hit.mapY * 23) % 97) < 3;

                COLORREF color = Rgb(106 + HashNoise(texX, texY, 3) / 18, 91, 70);
                if (mortar) {
                    color = Rgb(54, 56, 52);
                } else if (stain) {
                    color = BlendColor(color, Rgb(47, 72, 45), 0.55);
                } else if (crack) {
                    color = Rgb(29, 28, 25);
                }

                const double sideShade = hit.vertical ? 0.92 : 0.74;
                const double distanceShade = 1.0 / (1.0 + correctedDistance * 0.13);
                color = ScaleColor(color, sideShade * (0.45 + distanceShade * 0.85));
                pixels[y * kRenderWidth + x] = color;
            }
        }
    }

    void RenderZombies(std::vector<COLORREF>& pixels) {
        std::vector<size_t> order(zombies_.size());
        for (size_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }

        std::sort(order.begin(), order.end(), [&](size_t lhs, size_t rhs) {
            return Length(zombies_[lhs].position - player_.position) > Length(zombies_[rhs].position - player_.position);
        });

        for (size_t index : order) {
            const Zombie& zombie = zombies_[index];
            if (!zombie.alive) {
                continue;
            }

            const Vec2 delta = zombie.position - player_.position;
            const double distance = Length(delta);
            const double angleToZombie = std::atan2(delta.y, delta.x);
            const double relativeAngle = WrapAngle(angleToZombie - player_.angle);

            if (std::abs(relativeAngle) > kFov * 0.75 || distance < 0.1) {
                continue;
            }

            const int screenX = static_cast<int>((0.5 + relativeAngle / kFov) * kRenderWidth);
            const int spriteHeight = static_cast<int>(kRenderHeight / distance * 0.95);
            const int spriteWidth = std::max(5, spriteHeight / 2);
            const int startX = std::max(0, screenX - spriteWidth / 2);
            const int endX = std::min(kRenderWidth - 1, screenX + spriteWidth / 2);
            const int startY = std::max(0, kRenderHeight / 2 - spriteHeight / 2);
            const int endY = std::min(kRenderHeight - 1, kRenderHeight / 2 + spriteHeight / 2);

            for (int x = startX; x <= endX; ++x) {
                if (distance >= zBuffer_[x]) {
                    continue;
                }

                const double u = (x - screenX) / (spriteWidth / 2.0);
                for (int y = startY; y <= endY; ++y) {
                    const double v = (y - startY) / static_cast<double>(std::max(1, spriteHeight));
                    const bool head = u * u / 0.22 + (v - 0.18) * (v - 0.18) / 0.018 < 1.0;
                    const bool neck = std::abs(u) < 0.12 && v >= 0.28 && v < 0.35;
                    const bool torso = std::abs(u) < (0.42 - std::abs(v - 0.48) * 0.28) && v >= 0.34 && v < 0.68;
                    const bool leftArm = v >= 0.36 && v < 0.70 && u < -0.34 && u > -0.70 + (v - 0.36) * 0.55;
                    const bool rightArm = v >= 0.36 && v < 0.70 && u > 0.34 && u < 0.70 - (v - 0.36) * 0.55;
                    const bool leftLeg = v >= 0.66 && v < 0.98 && u > -0.34 && u < -0.07;
                    const bool rightLeg = v >= 0.66 && v < 0.98 && u > 0.07 && u < 0.34;

                    if (!head && !neck && !torso && !leftArm && !rightArm && !leftLeg && !rightLeg) {
                        continue;
                    }

                    const bool eyes = head && std::abs(u) > 0.16 && std::abs(u) < 0.31 && v > 0.15 && v < 0.20;
                    const bool mouth = head && std::abs(u) < 0.20 && v > 0.23 && v < 0.25;
                    const bool rippedShirt = torso && HashNoise(x / 2, y / 2, static_cast<int>(index)) > 218;
                    const double shade = 0.55 + 0.75 / (1.0 + distance * 0.16);

                    COLORREF color = Rgb(69, 92, 65);
                    if (head || neck) {
                        color = Rgb(86, 137, 83);
                    } else if (torso) {
                        color = rippedShirt ? Rgb(96, 54, 54) : Rgb(58, 69, 78);
                    } else if (leftLeg || rightLeg) {
                        color = Rgb(38, 43, 50);
                    }
                    if (eyes) {
                        color = Rgb(242, 38, 38);
                    } else if (mouth) {
                        color = Rgb(34, 20, 20);
                    }

                    pixels[y * kRenderWidth + x] = ScaleColor(color, shade);
                }
            }
        }
    }

    void RenderWeapon(std::vector<COLORREF>& pixels) const {
        const int kick = static_cast<int>(weaponKick_ * 8.0);
        const int bob = state_ == State::Playing ? static_cast<int>(std::sin(elapsed_ * 8.0) * 2.0) : 0;
        const int baseY = 126 + kick + bob;

        FillRectPixels(pixels, 172, baseY + 29, 33, 24, Rgb(72, 58, 48));
        FillRectPixels(pixels, 181, baseY + 25, 26, 14, Rgb(168, 119, 86));
        FillRectPixels(pixels, 202, baseY + 17, 64, 14, Rgb(38, 43, 49));
        FillRectPixels(pixels, 216, baseY + 10, 78, 10, Rgb(63, 68, 73));
        FillRectPixels(pixels, 286, baseY + 12, 14, 6, Rgb(23, 26, 30));
        FillRectPixels(pixels, 224, baseY + 28, 18, 18, Rgb(28, 31, 35));
        FillRectPixels(pixels, 230, baseY + 44, 12, 30, Rgb(29, 31, 34));
        FillRectPixels(pixels, 247, baseY + 27, 16, 5, Rgb(18, 20, 23));
        FillRectPixels(pixels, 217, baseY + 12, 68, 2, Rgb(120, 126, 129));
        FillRectPixels(pixels, 179, baseY + 32, 24, 5, Rgb(202, 151, 107));

        if (weaponKick_ > 0.65) {
            FillRectPixels(pixels, 301, baseY + 10, 9, 5, Rgb(245, 206, 94));
            FillRectPixels(pixels, 309, baseY + 8, 7, 8, Rgb(235, 80, 35));
        }
    }

    void RenderCrosshair(std::vector<COLORREF>& pixels) const {
        const int cx = kRenderWidth / 2;
        const int cy = kRenderHeight / 2;
        const COLORREF color = RGB(235, 235, 220);

        for (int i = -6; i <= 6; ++i) {
            if (std::abs(i) > 2) {
                pixels[cy * kRenderWidth + (cx + i)] = color;
                pixels[(cy + i) * kRenderWidth + cx] = color;
            }
        }
    }

    void RenderMiniMap(std::vector<COLORREF>& pixels) const {
        constexpr int cell = 4;
        constexpr int offsetX = 4;
        constexpr int offsetY = 4;

        for (int y = 0; y < World::kHeight; ++y) {
            for (int x = 0; x < World::kWidth; ++x) {
                const COLORREF color = world_.IsWall(x, y) ? Rgb(92, 88, 80) : Rgb(31, 37, 43);
                FillRectPixels(pixels, offsetX + x * cell, offsetY + y * cell, cell - 1, cell - 1, color);
            }
        }

        for (const Zombie& zombie : zombies_) {
            if (zombie.alive) {
                FillRectPixels(pixels, offsetX + static_cast<int>(zombie.position.x * cell) - 1,
                    offsetY + static_cast<int>(zombie.position.y * cell) - 1, 3, 3, Rgb(190, 49, 49));
            }
        }

        FillRectPixels(pixels, offsetX + static_cast<int>(player_.position.x * cell) - 1,
            offsetY + static_cast<int>(player_.position.y * cell) - 1, 3, 3, Rgb(245, 230, 120));
    }

    static void FillRectPixels(std::vector<COLORREF>& pixels, int x, int y, int w, int h, COLORREF color) {
        for (int py = std::max(0, y); py < std::min(kRenderHeight, y + h); ++py) {
            for (int px = std::max(0, x); px < std::min(kRenderWidth, x + w); ++px) {
                pixels[py * kRenderWidth + px] = color;
            }
        }
    }

    World world_;
    Player player_;
    std::vector<Zombie> zombies_;
    std::array<double, kRenderWidth> zBuffer_{};
    int killed_ = 0;
    double elapsed_ = 0.0;
    double shotCooldown_ = 0.0;
    double weaponKick_ = 0.0;
    bool mouseLookInitialized_ = false;
    State state_ = State::Playing;
};

class Application {
public:
    int Run(HINSTANCE instance, int showCommand) {
        instance_ = instance;
        if (!CreateMainWindow(showCommand)) {
            return 1;
        }

        MSG message{};
        auto previous = Clock::now();

        while (message.message != WM_QUIT) {
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }

            const auto now = Clock::now();
            const double dt = std::chrono::duration<double>(now - previous).count();
            previous = now;

            game_.Update(std::min(dt, 0.05), window_);
            RenderFrame();
        }

        return static_cast<int>(message.wParam);
    }

private:
    using Clock = std::chrono::steady_clock;

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }

        auto* app = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (app != nullptr) {
            return app->HandleMessage(window, message, wParam, lParam);
        }

        return DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
        case WM_CLOSE:
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                PostQuitMessage(0);
                return 0;
            }
            break;
        case WM_ERASEBKGND:
            return 1;
        default:
            break;
        }

        return DefWindowProcW(window, message, wParam, lParam);
    }

    bool CreateMainWindow(int /*showCommand*/) {
        const wchar_t* className = L"ZombieDeadlineFPSWindow";

        WNDCLASSW windowClass{};
        windowClass.lpfnWndProc = &Application::WindowProc;
        windowClass.hInstance = instance_;
        windowClass.hCursor = nullptr;
        windowClass.lpszClassName = className;
        windowClass.style = CS_HREDRAW | CS_VREDRAW;

        if (!RegisterClassW(&windowClass)) {
            return false;
        }

        RECT rect{0, 0, kScreenWidth, kScreenHeight};
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

        window_ = CreateWindowExW(
            0,
            className,
            L"Zombie Deadline FPS",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            rect.right - rect.left,
            rect.bottom - rect.top,
            nullptr,
            nullptr,
            instance_,
            this);

        if (window_ == nullptr) {
            return false;
        }

        ShowWindow(window_, SW_SHOWNORMAL);
        UpdateWindow(window_);
        return true;
    }

    void RenderFrame() {
        HDC hdc = GetDC(window_);
        if (hdc == nullptr) {
            return;
        }

        BITMAPINFO bitmapInfo{};
        bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmapInfo.bmiHeader.biWidth = kRenderWidth;
        bitmapInfo.bmiHeader.biHeight = -kRenderHeight;
        bitmapInfo.bmiHeader.biPlanes = 1;
        bitmapInfo.bmiHeader.biBitCount = 32;
        bitmapInfo.bmiHeader.biCompression = BI_RGB;

        game_.RenderScene(pixels_);
        StretchDIBits(hdc, 0, 0, kScreenWidth, kScreenHeight, 0, 0, kRenderWidth, kRenderHeight,
            pixels_.data(), &bitmapInfo, DIB_RGB_COLORS, SRCCOPY);
        game_.DrawHud(hdc);

        ReleaseDC(window_, hdc);
        Sleep(1);
    }

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    Game game_;
    std::vector<COLORREF> pixels_ = std::vector<COLORREF>(kRenderWidth * kRenderHeight);
};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    timeBeginPeriod(1);
    const int result = Application{}.Run(instance, showCommand);
    timeEndPeriod(1);
    return result;
}
