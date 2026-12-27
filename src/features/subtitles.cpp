// Subtitles that can be read on snow and against the sun: larger, on a dark
// ground that is as wide as the words and gone when nobody speaks.
#include <algorithm>

#include "feature.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("subtitles");
SC_CLASS(SubtitlesGui, "", "SubtitlesPlayerGui");
SC_FIELD(TextOf, SubtitlesGui, "TMPro.TMP_Text _text", Obj*);
SC_CLASS(Tmp, "TMPro", "TMP_Text");
SC_FIELD(Words, Tmp, "System.String m_text", Obj*);
SC_METHOD(WidthOnOneLine, Tmp, "System.Single get_preferredWidth()", float(Obj*));
SC_METHOD(HeightWrapped, Tmp, "System.Single get_preferredHeight()", float(Obj*));
SC_CLASS(Texture2D, "UnityEngine", "Texture2D");
SC_METHOD(White, Texture2D, "static UnityEngine.Texture2D get_whiteTexture()", Obj*());

constexpr float kSide = 18, kAbove = 6;  // the ground reaches this far beyond the words
constexpr float kWidest = 1500;          // of the 1920 the screen has at 16:9

class ReadableSubtitles final : public Feature {
public:
    ReadableSubtitles()
        : Feature({.id = "subtitles",
                   .section = "interface",
                   .title = {"Readable subtitles", "Читаемые субтитры"},
                   .help = {"Larger subtitles on a dark ground, if subtitles are on in the game's options",
                            "Субтитры крупнее и на тёмной подложке, если они включены в настройках игры"},
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready}}) {}

    Option<int> size{this, "size_percent", 125, 100, 200, {"Size, %", "Размер, %"}, 5};
    Option<int> ground{this, "background_percent", 55, 0, 100, {"Dark ground, %", "Тёмная подложка, %"}, 5};

    void Tick(const Frame& frame) override {
        if (unity::Alive(text_.Get())) return Show(text_.Get());
        if (text_.Get()) Reset();  // another world: the old ones are gone
        if (frame.now < next_) return;
        next_ = frame.now + 2;
        Obj* top = ui::GameUi();
        Obj* player = top ? unity::FindChild(top, "ScreenSpaceCanvas/GlobalSubtitlesPlayer") : nullptr;
        Obj* gui = unity::Alive(player) ? unity::GetComponent(player, SubtitlesGui) : nullptr;
        Obj* text = gui ? unity::OrNull(TextOf.Get(gui)) : nullptr;
        if (!text) {
            if (++looks_ == 5) LOGW("subtitles: the game's subtitles were not found; they stay as they are");
            return;
        }
        text_.Set(text);
        LOGI("subtitles: %d%% of %.0f units, ground %d%%", static_cast<int>(size), ui::FontSize(text),
             static_cast<int>(ground));
    }

    void Reset() override {
        if (Obj* text = unity::OrNull(text_.Get())) {
            size_.Restore(ui::FontSize(text), [&](float v) { ui::SetFontSize(text, v); });
            Obj* rect = unity::TransformOf(text);
            ui::Place place = ui::PlaceOf(rect);
            width_.Restore(place.size.x, [&](float v) {
                place.size.x = v;
                ui::SetPlace(rect, place);
            });
        }
        size_.Forget();
        width_.Forget();
        if (Obj* back = unity::OrNull(back_.Get())) unity::Destroy(back);
        back_.Reset();
        text_.Reset();
        words_ = nullptr;
        drawnSize_ = looks_ = 0;
        drawnGround_ = -1;
        next_ = 0;
    }

private:
    void Show(Obj* text) {
        Obj* words = Words.Get(text);
        if (words == words_ && drawnSize_ == size && drawnGround_ == ground) return;
        words_ = words;
        drawnSize_ = size;
        drawnGround_ = ground;

        Obj* rect = unity::TransformOf(text);
        const float by = static_cast<float>(size) / 100;
        size_.Update(ui::FontSize(text), [&](float base) { return base * by; },
                     [&](float v) { ui::SetFontSize(text, v); });
        ui::Place place = ui::PlaceOf(rect);
        width_.Update(place.size.x, [&](float base) { return std::max(base, std::min(base * by, kWidest)); },
                      [&](float v) {
                          place.size.x = v;
                          ui::SetPlace(rect, place);
                      });

        const bool any = words && Il2CppApi::Get().StringText(words).find_first_not_of(" \t\r\n") != std::string::npos;
        Obj* back = unity::OrNull(back_.Get());
        if (!any || ground == 0) {
            if (back) unity::SetActive(back, false);
            return;
        }
        const Color dark{0, 0, 0, static_cast<float>(ground) / 100};
        if (!back) {
            back = ui::AddCutout(unity::Parent(rect), "SotfCompleteSubtitleGround", White(), {0, 0, 1, 1}, dark);
            if (!back) return;
            back_.Set(back);
            ui::SetSiblingIndex(unity::TransformOf(back), ui::SiblingIndex(rect));  // behind the words
        } else {
            ui::SetGraphicColor(unity::GetComponent(back, ui::RawImageClass()), dark);
        }
        // The words stand on the lower edge of their box, in its middle.
        ui::Place under = place;
        under.size = {std::min(WidthOnOneLine(text), place.size.x) + 2 * kSide, HeightWrapped(text) + 2 * kAbove};
        under.position.y -= kAbove;
        ui::SetPlace(unity::TransformOf(back), under);
        unity::SetActive(back, true);
    }

    ManagedRef text_, back_;
    Borrowed<float> size_, width_;
    Obj* words_ = nullptr;  // only compared
    int drawnSize_ = 0, drawnGround_ = -1, looks_ = 0;
    double next_ = 0;
};

SC_FEATURE(ReadableSubtitles);

}  // namespace
}  // namespace sc
