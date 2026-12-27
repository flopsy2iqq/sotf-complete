// The photo and flight camera. A key takes the game's camera out of the
// player's head: it flies freely with the mouse and the keyboard, or along
// points that were set before, on one smooth curve at a constant speed. Another
// key switches the whole mod off and on meanwhile, so that one can look at, or
// film, the same place with and without it.
//
// It is the game's own main camera (cinema_camera.h says why), so trees,
// creatures, weather and sound are there wherever it flies.
//
// While it is out, the game gets no key: the feature switches the game's input
// to the map it uses in cutscenes, which has nothing but "skip". The player
// stays where they are, and in a game with others the camera stays near them,
// because the host's creatures live around the host's camera.
#include "cinema.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "cinema_camera.h"
#include "cinema_path.h"
#include "diag_util.h"
#include "feature.h"
#include "guard.h"
#include "host.h"
#include "runner.h"

namespace sc::cinema {
namespace {

SC_BINDINGS("cinema");
SC_CLASS(Input, "UnityEngine", "Input");
SC_METHOD(KeyHeld, Input, "static System.Boolean GetKey(UnityEngine.KeyCode)", bool(int32_t));
SC_METHOD(KeyDown, Input, "static System.Boolean GetKeyDown(UnityEngine.KeyCode)", bool(int32_t));
SC_METHOD(KeyUp, Input, "static System.Boolean GetKeyUp(UnityEngine.KeyCode)", bool(int32_t));
SC_METHOD(AxisRaw, Input, "static System.Single GetAxisRaw(System.String)", float(Obj*));
SC_METHOD(Wheel, Input, "static UnityEngine.Vector2 get_mouseScrollDelta()", Vec2());
SC_ENUM(kEnter, "UnityEngine.KeyCode.Return", 13);
SC_ENUM(kEscape, "UnityEngine.KeyCode.Escape", 27);
SC_ENUM(kBackspace, "UnityEngine.KeyCode.Backspace", 8);
SC_ENUM(kDelete, "UnityEngine.KeyCode.Delete", 127);
SC_ENUM(kInsert, "UnityEngine.KeyCode.Insert", 277);
SC_ENUM(kF1, "UnityEngine.KeyCode.F1", 282);
SC_ENUM(kPad0, "UnityEngine.KeyCode.Keypad0", 256);
SC_ENUM(kLeftShift, "UnityEngine.KeyCode.LeftShift", 304);
SC_ENUM(kLeftControl, "UnityEngine.KeyCode.LeftControl", 306);
SC_ENUM(kLeftAlt, "UnityEngine.KeyCode.LeftAlt", 308);
SC_ENUM(kRightMouse, "UnityEngine.KeyCode.Mouse1", 324);

SC_CLASS(InputSystem, "Sons.Input", "InputSystem");
SC_METHOD(SetInputState, InputSystem,
          "static System.Void SetState(TheForest.Utils.InputState, System.Boolean)", void(int32_t, bool));
SC_ENUM(kCutsceneInput, "TheForest.Utils.InputState.Cutscene", 18);
SC_CLASS(UnityTime, "UnityEngine", "Time");
SC_METHOD(SetTimeScale, UnityTime, "static System.Void set_timeScale(System.Single)", void(float));

constexpr float kDegreesPerUnit = 0.12f;  // of the mouse axis
constexpr float kReachWithOthers = 60;    // metres from the player
constexpr float kFast = 5, kSlow = 0.2f;

std::wstring& TestFolder() {
    static auto* folder = new std::wstring();
    return *folder;
}

struct Modifiers {
    bool ctrl, shift, alt;
};
Modifiers Held() {
    const auto either = [](int32_t left) { return KeyHeld(left) || KeyHeld(left - 1); };  // the right one is before it
    return {either(kLeftControl), either(kLeftShift), either(kLeftAlt)};
}
bool Pressed(const Key& key) {
    if (!key.code || !KeyDown(key.code)) return false;
    const Modifiers m = Held();
    return m.ctrl == key.ctrl && m.shift == key.shift && m.alt == key.alt;
}
float Direction(char plus, char minus) {
    return (KeyHeld(plus) ? 1.0f : 0.0f) - (KeyHeld(minus) ? 1.0f : 0.0f);
}

class Cinema final : public Feature {
public:
    Cinema()
        : Feature({.id = "cinema",
                   .section = "cinema",
                   .title = {"Photo and flight camera", "Камера для фото и пролётов"},
                   .help = {"A key (F9) takes the camera out of your head; your character stays where it is. "
                            "W A S D fly, E and Q up and down, Shift fast, Ctrl slow, the wheel sets the speed, with the "
                            "right mouse button it zooms; Z and C tilt, X levels. K sets a point, Backspace removes the "
                            "last one, Enter flies along them, T stops time (alone only), Esc goes back.",
                            "Клавиша (F9) отпускает камеру, персонаж остаётся на месте. W A S D полёт, E и Q вверх и "
                            "вниз, Shift быстро, Ctrl медленно, колесо меняет скорость, с правой кнопкой мыши зум; "
                            "Z и C наклон, X выровнять. K ставит точку, Backspace убирает последнюю, Enter летит по "
                            "точкам, T останавливает время (только в одиночной игре), Esc возвращает назад."},
                   .always = true,
                   .bindings = &sc_bindings,
                   .needs = {CameraReady}}) {}

    TextOption cameraKey{this, "camera_key", "F9", {"The key that frees the camera", "Клавиша свободной камеры"}};
    TextOption compareKey{this, "compare_key", "F8",
                          {"With the camera out: the key that switches the whole mod off and on, for before and after",
                           "При свободной камере: клавиша, которая выключает и включает весь мод, до и после"}};
    Option<float> speed{this, "speed", 6, 0.5f, 60, {"Speed, metres per second", "Скорость, метров в секунду"}};
    Option<float> mouse{this, "mouse", 1, 0.1f, 5, {"How fast it turns with the mouse", "Насколько быстро поворачивает мышь"}};
    Option<float> smoothness{this, "smoothness", 0.5f, 0, 1,
                             {"How softly it starts, stops and turns", "Насколько плавно разгоняется, тормозит и поворачивает"}};
    Option<bool> hidePlayer{this, "hide_player", true, {"Hide the character", "Скрыть персонажа"}};
    Option<bool> hideHud{this, "hide_hud", true, {"Hide the interface", "Скрыть интерфейс"}};
    TextOption pointsFile{this, "points", "camera.txt",
                          {"The file in the mod's folder with the points of a flight",
                           "Файл с точками пролёта в папке мода"}};

    void Tick(const Frame& frame) override {
        if (hold_.Held()) {
            Fly(frame);
        } else {
            if (out_) Leave("the world changed");
            if (!frame.paused && Pressed(KeyOf(cameraKey, &cameraKeyNow_, &cameraKeyText_))) Enter(frame);
        }
    }

    void Reset() override {
        if (out_) Leave("switched off");
        axisX_.Reset();
        axisY_.Reset();
    }

private:
    // The key an option names; read again when the text changes.
    const Key& KeyOf(const TextOption& option, Key* key, std::string* text) {
        if (*text != option.Value()) {
            *text = option.Value();
            const auto parsed = ParseKey(*text);
            if (!parsed) LOGW("cinema: %s=%s is not a key", option.Key(), text->c_str());
            *key = parsed.value_or(Key{});
        }
        return *key;
    }

    static double Milliseconds() {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    void Enter(const Frame& frame) {
        std::string why;
        const double start = Milliseconds();
        const Pose now = CurrentPose();
        if (!hold_.Take(frame.role == Role::kSingle, &why)) {
            LOGI("cinema: not now: %s", why.c_str());
            return;
        }
        out_ = true;
        SetInputState(kCutsceneInput, true);
        if (!axisX_) {
            axisX_.Set(Il2CppApi::Get().NewString("Mouse X"));
            axisY_.Set(Il2CppApi::Get().NewString("Mouse Y"));
        }
        position_ = now.position;
        wanted_ = shown_ = ToAngles(now.rotation);
        fov_ = wantedFov_ = now.fov;
        velocity_ = {};
        flying_ = false;
        LOGI("cinema: the camera is out, in %.1f ms", Milliseconds() - start);
    }

    void Leave(const char* why, bool forAScene = false) {
        out_ = flying_ = false;
        const auto part = [](auto&& fn) {  // each by itself: one that fails must not keep the others
            const GuardResult r = Guarded(fn);
            if (!r) LOGW("cinema: %s", r.what.c_str());
        };
        part([&] { hold_.Release(forAScene); });
        part([&] { player_.Restore(); });
        part([&] { hud_.Restore(); });
        part([&] {
            if (std::exchange(stopped_, false)) SetTimeScale(1);
        });
        part([&] { SetInputState(kCutsceneInput, false); });
        if (std::exchange(suspended_, false)) runner::Suspend(false);
        LOGI("cinema: the camera is back: %s", why);
    }

    void Fly(const Frame& frame) {
        if (CameraHold::NeededByTheGame()) return Leave("the game shows something of its own", true);
        // On the release of the key: pressed, it would open the pause menu.
        if (KeyUp(kEscape) || Pressed(KeyOf(cameraKey, &cameraKeyNow_, &cameraKeyText_))) return Leave("as asked");
        if (Pressed(KeyOf(compareKey, &compareKeyNow_, &compareKeyText_))) {
            suspended_ = !runner::Suspended();
            runner::Suspend(suspended_);
        }
        if (KeyDown('t') && frame.role == Role::kSingle) {
            stopped_ = !stopped_;
            SetTimeScale(stopped_ ? 0.0f : 1.0f);
        }
        if (hidePlayer && !player_.Active()) {
            const double start = Milliseconds();
            player_.Update(frame.now);
            LOGI("cinema: %zu parts of the player hidden, in %.1f ms", player_.Count(), Milliseconds() - start);
        } else if (hidePlayer) {
            player_.Update(frame.now);
        } else if (player_.Active()) {
            player_.Restore();
        }
        if (hideHud) {
            hud_.Hide();
        } else {
            hud_.Restore();
        }
        if (KeyDown('k')) AddPoint();
        if (KeyDown(kBackspace)) DropPoint();
        if (KeyDown(kEnter)) StartOrStop();

        const Vec3 keys{Direction('d', 'a'), Direction('e', 'q'), Direction('w', 's')};
        if (flying_ && Dot(keys, keys) > 0) flying_ = false;  // taken over by hand
        if (flying_) {
            flown_ += frame.dt;
            const Pose p = path_.At(flown_);
            flying_ = flown_ < path_.Seconds();
            position_ = p.position;
            wanted_ = shown_ = ToAngles(p.rotation);
            fov_ = wantedFov_ = p.fov;
            velocity_ = {};
        } else {
            Steer(keys, frame.dt);
        }
        if (frame.role != Role::kSingle) {
            const Vec3 away = position_ - frame.playerPos;
            if (Length(away) > kReachWithOthers) position_ = frame.playerPos + Normalized(away) * kReachWithOthers;
        }
        const bool cut = std::exchange(cut_, false);
        hold_.Place({position_, ToQuat(shown_), fov_}, cut);
    }

    void Steer(Vec3 keys, float dt) {
        const Modifiers held = Held();
        const float wheel = Wheel().y;
        const bool zoom = KeyHeld(kRightMouse);
        if (wheel != 0 && !zoom) speed.SetNumber(speed * std::pow(1.2f, std::clamp(wheel, -3.0f, 3.0f)));
        if (wheel != 0 && zoom) wantedFov_ = std::clamp(wantedFov_ * std::pow(0.92f, std::clamp(wheel, -3.0f, 3.0f)), 8.0f, 110.0f);
        // Zoomed in, the same hand movement must turn it less.
        const float turn = mouse * kDegreesPerUnit * std::min(fov_ / 60, 1.0f);
        wanted_.yaw += AxisRaw(axisX_.Get()) * turn;
        wanted_.pitch = std::clamp(wanted_.pitch + AxisRaw(axisY_.Get()) * turn, -89.0f, 89.0f);
        wanted_.roll = std::clamp(wanted_.roll + Direction('z', 'c') * 30 * dt, -180.0f, 180.0f);
        if (KeyDown('x')) wanted_.roll = 0;

        const float soft = smoothness;
        shown_.yaw = Glide(shown_.yaw, wanted_.yaw, soft * 0.6f, dt);
        shown_.pitch = Glide(shown_.pitch, wanted_.pitch, soft * 0.6f, dt);
        shown_.roll = Glide(shown_.roll, wanted_.roll, 0.3f + soft, dt);
        fov_ = Glide(fov_, wantedFov_, 0.2f + soft, dt);

        // Up and down along the world, the rest along the view.
        const Quat view = ToQuat({shown_.yaw, shown_.pitch, 0});
        const Vec3 way = Normalized(Right(view) * keys.x + Vec3{0, keys.y, 0} + Forward(view) * keys.z);
        const Vec3 target = way * (speed * (held.shift ? kFast : held.ctrl ? kSlow : 1.0f));
        velocity_ = {Glide(velocity_.x, target.x, soft * 1.6f, dt), Glide(velocity_.y, target.y, soft * 1.6f, dt),
                     Glide(velocity_.z, target.z, soft * 1.6f, dt)};
        position_ = position_ + velocity_ * dt;
    }

    // ---- The points. The file is a path file (cinema_path.h) and stays what
    // the player made of it: a point is a line at its end.
    std::filesystem::path File() const {
        const std::string& name = pointsFile.Value();
        const bool plain = !name.empty() && name.find("..") == name.npos && name.find(':') == name.npos &&
                           name[0] != '\\' && name[0] != '/';
        const std::filesystem::path folder = TestFolder().empty() ? host::ModDir() : TestFolder();
        return folder / ToWide(plain ? name : "camera.txt");
    }
    static std::string Read(const std::filesystem::path& path) {
        std::ifstream f(path, std::ios::binary);
        std::ostringstream all;
        all << f.rdbuf();
        return all.str();
    }
    void AddPoint() {
        std::string text = Read(File());
        if (text.empty()) text = "# Points of a flight: x y z yaw pitch [roll] [fov]. \"seconds 20\" or \"speed 6\" sets how fast.\r\n";
        if (text.back() != '\n') text += "\r\n";
        text += PoseText({position_, ToQuat(shown_), fov_}) + "\r\n";
        if (Write(text)) LOGI("cinema: a point at %.1f %.1f %.1f", position_.x, position_.y, position_.z);
    }
    void DropPoint() {
        std::string text = Read(File());
        size_t end = text.size();
        while (end > 0) {
            const size_t before = text.rfind('\n', end - 1 > 0 ? end - 2 : 0);
            const size_t start = before == text.npos || end < 2 ? 0 : before + 1;
            const size_t first = text.find_first_not_of(" \t", start);
            if (first < end && (std::isdigit(static_cast<unsigned char>(text[first])) || text[first] == '-')) {
                text.erase(start, end - start);
                if (Write(text)) LOGI("cinema: the last point is gone");
                return;
            }
            end = start;
        }
    }
    bool Write(const std::string& text) {
        std::error_code ec;
        std::filesystem::create_directories(File().parent_path(), ec);
        std::ofstream f(File(), std::ios::binary | std::ios::trunc);
        f << text;
        f.close();
        if (!f) LOGW("cinema: %s cannot be written", pointsFile.Value().c_str());
        return static_cast<bool>(f);
    }
    void StartOrStop() {
        if (flying_) {
            flying_ = false;
            return;
        }
        std::string why;
        FlightPath next;
        next.SetSpeed(speed);
        if (!next.Parse(Read(File()), &why)) {
            LOGI("cinema: no flight: %s", why.c_str());
            return;
        }
        path_ = std::move(next);
        flown_ = 0;
        flying_ = cut_ = true;
        LOGI("cinema: a flight of %.0f m in %.1f s", path_.Metres(), path_.Seconds());
    }

    CameraHold hold_;
    PlayerHide player_;
    HudHide hud_;
    bool out_ = false, suspended_ = false, stopped_ = false;
    ManagedRef axisX_, axisY_;
    Key cameraKeyNow_, compareKeyNow_;
    std::string cameraKeyText_ = "\n", compareKeyText_ = "\n";  // not yet read
    Vec3 position_{}, velocity_{};
    Angles wanted_, shown_;
    float fov_ = 60, wantedFov_ = 60;
    FlightPath path_;
    bool flying_ = false, cut_ = false;
    float flown_ = 0;
};

SC_FEATURE(Cinema);

}  // namespace

void SetFolderForTest(const std::wstring& folder) { TestFolder() = folder; }

std::optional<Key> ParseKey(const std::string& text) {
    std::string s;
    for (const char c : text)
        if (c != ' ') s += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    Key key;
    if (s.empty() || s == "none") return key;
    for (size_t plus; (plus = s.find('+')) != s.npos; s.erase(0, plus + 1)) {
        const std::string m = s.substr(0, plus);
        if (m == "ctrl") {
            key.ctrl = true;
        } else if (m == "shift") {
            key.shift = true;
        } else if (m == "alt") {
            key.alt = true;
        } else {
            return std::nullopt;
        }
    }
    const auto number = [](const std::string& digits, int most) {
        if (digits.empty() || digits.size() > 2) return -1;
        int n = 0;
        for (const char c : digits) {
            if (c < '0' || c > '9') return -1;
            n = n * 10 + (c - '0');
        }
        return n <= most ? n : -1;
    };
    static constexpr struct {
        const char* name;
        int32_t code;
    } kNames[] = {{"insert", kInsert}, {"home", kInsert + 1}, {"end", kInsert + 2}, {"pageup", kInsert + 3},
                  {"pagedown", kInsert + 4}, {"delete", kDelete}};
    if (s.size() == 1 && ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9'))) key.code = s[0];
    if (s.size() > 1 && s[0] == 'f' && number(s.substr(1), 15) >= 1) key.code = kF1 + number(s.substr(1), 15) - 1;
    if (s.starts_with("num") && number(s.substr(3), 9) >= 0) key.code = kPad0 + number(s.substr(3), 9);
    for (const auto& n : kNames)
        if (s == n.name) key.code = n.code;
    if (!key.code) return std::nullopt;
    return key;
}

}  // namespace sc::cinema
