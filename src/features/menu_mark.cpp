// "COMPLETE" over the game's title in the main menu, and the mod's version
// beside it, so that everybody sees which game this is.
//
// The word is set out of the title's own letters: its picture is shown again
// in pieces, at run time, from the texture the game has loaded. So it has the
// title's red, its weight and its scratches, and nothing of the game is in
// this file but the places of a few letters. C is an O without its right side,
// P an R without its leg, L an E without two arms, M an N and its mirror image.
//
// It is a child of the title, so it moves and grows with it on every screen.
// If a new version of the game has another title, the word is written in the
// menu's font instead.
#include <array>
#include <cmath>
#include <vector>

#include "feature.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("menu_mark");
SC_CLASS(TitleMenu, "Sons.Gui", "MenuTooltipActivator");  // sits on the title menu and nowhere else
SC_CLASS(VersionReadout, "Sons.Gui", "VersionGui");
SC_FIELD(VersionText, VersionReadout, "TMPro.TMP_Text _versionText", Obj*);

// The title's picture, in its own pixels from the top left.
constexpr float kPictureWidth = 925, kPictureHeight = 720;
struct Piece {
    float x0, y0, x1, y1;  // where it is in the title
    float x, y, w, h;      // where it goes in the word
    bool mirrored;
    float shade;
};
constexpr float kTop = 362, kBottom = 718;  // the row of letters most are taken from
constexpr float kWordWidth = 1250, kWordHeight = kBottom - kTop;

constexpr Piece FromRow(float x0, float y0, float x1, float y1, float at) {
    return {x0, y0, x1, y1, at, y0 - kTop, x1 - x0, y1 - y0, false, 1};
}
// The upper row of the title is a brighter red.
constexpr float kUpperShade = 0.84f;
constexpr std::array kWord = {
    // C
    FromRow(146, kTop, 228, kBottom, 0),
    FromRow(228, kTop, 297, 460, 82),
    FromRow(228, 620, 297, kBottom, 82),
    // O
    FromRow(146, kTop, 297, kBottom, 168),
    // M
    Piece{307, 7, 388, 340, 336, 0, 81, kWordHeight, false, kUpperShade},
    Piece{307, 7, 388, 340, 417, 0, 81, kWordHeight, true, kUpperShade},
    // P
    FromRow(317, kTop, 463, 553, 515),
    FromRow(317, 553, 440, 575, 515),
    FromRow(317, 575, 374, kBottom, 515),
    // L
    FromRow(481, kTop, 542, 665, 675),
    FromRow(481, 665, 609, kBottom, 675),
    // E
    FromRow(481, kTop, 610, kBottom, 819),
    // T
    FromRow(784, kTop, 923, kBottom, 965),
    // E
    FromRow(481, kTop, 610, kBottom, 1121),
};

// Of the title's width.
constexpr float kHeight = 0.198f;  // flatter than the letters are: a line above the title, not a third row
constexpr float kGap = 0.025f;
// The free place beside "SONS", above "OF THE".
constexpr float kVersionX = 0.675f, kVersionTop = 0.035f, kVersionSize = 0.052f;

class MenuMark final : public Feature {
public:
    MenuMark()
        : Feature({.id = "menu_mark",
                   .section = "interface",
                   .mode = Mode::kOn,
                   .title = {"COMPLETE in the main menu", "COMPLETE в главном меню"},
                   .help = {"The game's title says that the mod is there", "Название игры показывает, что мод есть"},
                   .inMenu = true,
                   .always = true,
                   .fixed = true,
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready}}) {}

    void Tick(const Frame& frame) override {
        if (frame.place != Place::kMenu) {
            if (mark_) Reset();
            return;
        }
        if (unity::Alive(mark_.Get())) return;
        const int32_t scene = ui::ActiveScene();
        if (scene != scene_) {
            scene_ = scene;
            looks_ = 0;
            next_ = frame.now;
        }
        if (frame.now < next_) return;
        next_ = frame.now + (++looks_ < 20 ? 0.1 : 2.0);
        const std::vector<Obj*> found = ui::OnCanvases(TitleMenu);
        if (found.empty()) return;  // another menu
        Obj* menu = found.front();
        const char* how = Draw(menu);
        if (how) {
            LOGI("menu_mark: %s", how);
        } else if (looks_ == 20) {
            LOGW("menu_mark: the title of the main menu was not found; it stays as it is");
        }
    }

    void Reset() override {
        for (ManagedRef* part : {&version_, &mark_}) {
            if (unity::Alive(part->Get())) unity::Destroy(part->Get());
            part->Reset();
        }
        nursery_.Destroy();
        scene_ = -1;
        next_ = 0;
        looks_ = 0;
    }

private:
    // How it was drawn, or nullptr when there is no title yet.
    const char* Draw(Obj* menu) {
        Obj* title = unity::FindChild(unity::TransformOf(menu), "MenuBottomStripWithLogo/GameLogo");
        Obj* image = unity::Alive(title) ? unity::GetComponent(title, ui::ImageClass()) : nullptr;
        if (!image) return nullptr;
        Obj* sprite = ui::ImageSprite(image);
        const Rect picture = ui::SpriteRect(sprite);
        const Rect box = ui::RectOf(title);
        if (box.width < 1 || box.height < 1) return nullptr;  // no layout yet
        // The picture keeps its shape inside of the box, in the middle.
        const bool known = std::fabs(picture.width - kPictureWidth) < 1 && std::fabs(picture.height - kPictureHeight) < 1;
        const float scale = known ? std::min(box.width / kPictureWidth, box.height / kPictureHeight) : box.width / kPictureWidth;
        const float width = kPictureWidth * scale;
        const float top = known ? kPictureHeight * scale / 2 : box.height / 2;

        const std::vector<Obj*> versions = ui::OnCanvases(VersionReadout);
        Obj* readout = versions.empty() ? nullptr : VersionText.Get(versions.front());
        Obj* letters = known ? ui::SpriteTexture(sprite) : nullptr;
        if (!letters && !unity::Alive(readout)) return nullptr;
        Obj* mark = ui::AddGroup(title, "SotfCompleteMark");
        mark_.Set(mark);
        ui::SetPlace(unity::TransformOf(mark), {{0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0}, {0, top + kGap * width},
                                                {width, kHeight * width}});
        const Color red = ui::GraphicColor(image);
        if (letters) {
            SetLetters(unity::TransformOf(mark), letters, red, width);
        } else {
            Obj* word = Write(readout, unity::TransformOf(mark), "COMPLETE", kHeight * width * 1.15f, ui::Align::kCenter);
            ui::SetTextColor(unity::GetComponent(word, ui::TextClass()), {0.78f, 0.03f, 0.05f, red.a});
            ui::SetPlace(unity::TransformOf(word), {{0, 0}, {1, 1}, {0.5f, 0.5f}, {0, 0}, {0, 0}});
        }
        if (unity::Alive(readout)) {
            Obj* version = Write(readout, title, SC_VERSION, kVersionSize * width, ui::Align::kLeft);
            version_.Set(version);
            ui::SetTextColor(unity::GetComponent(version, ui::TextClass()), {0.6f, 0.6f, 0.6f, red.a});
            ui::SetPlace(unity::TransformOf(version), {{0.5f, 0.5f}, {0.5f, 0.5f}, {0, 1},
                                                       {(kVersionX - 0.5f) * width, top - kVersionTop * width},
                                                       {0.3f * width, 1.4f * kVersionSize * width}});
        }
        nursery_.Destroy();
        return letters ? "the title is complete" : "another title than expected; the word is written in the menu's font";
    }

    static void SetLetters(Obj* mark, Obj* texture, Color red, float width) {
        const float x = width / kWordWidth, y = kHeight * width / kWordHeight;
        for (const Piece& p : kWord) {
            Rect uv{p.x0 / kPictureWidth, 1 - p.y1 / kPictureHeight, (p.x1 - p.x0) / kPictureWidth,
                    (p.y1 - p.y0) / kPictureHeight};
            if (p.mirrored) {
                uv.x += uv.width;
                uv.width = -uv.width;
            }
            Obj* piece = ui::AddCutout(mark, "letter", texture, uv,
                                       {red.r * p.shade, red.g * p.shade, red.b * p.shade, red.a});
            ui::SetPlace(unity::TransformOf(piece),
                         {{0, 1}, {0, 1}, {0, 1}, {p.x * x, -p.y * y}, {p.w * x, p.h * y}});
        }
    }

    // A copy of the game's version number with another text.
    Obj* Write(Obj* readout, Obj* parent, const char* text, float size, ui::Align align) {
        Obj* made = nursery_.Clone(unity::GameObjectOf(readout), parent);
        Obj* words = made ? unity::GetComponent(made, ui::TextClass()) : nullptr;
        if (!words) return made;
        unity::SetName(made, "SotfCompleteText");
        unity::SetText(words, text);
        ui::SetFontSize(words, size);
        ui::SetAlignment(words, align);
        ui::SetWrapping(words, false);
        ui::SetRaycastTarget(words, false);
        unity::SetActive(made, true);
        return made;
    }

    ui::Nursery nursery_;
    ManagedRef mark_, version_;
    int32_t scene_ = -1;
    int looks_ = 0;
    double next_ = 0;
};

SC_FEATURE(MenuMark);

}  // namespace
}  // namespace sc
