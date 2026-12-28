// On a hard disk a world is read before the player asks for it.
//
// A world needs some 4 GB: scenes, models and the small versions of all
// textures, which lie scattered over files of 10 GB. The engine reads the
// objects on one thread and their pictures on another, so the disk jumps between
// the two all the time, and that is what most of the minutes are.
//
// While the first world loads, this feature notes which parts of which files
// the engine reads (speed_read_ahead.h). Every time after that it reads the same
// parts while the game starts and the player is in the main menu, forwards and
// in long pieces, and Windows keeps them in memory that nobody uses. The rest it
// reads while the world loads, ahead of the engine: there the disk has nothing to
// do as long as the engine finds everything in memory. Nothing of the game is
// changed; what is missing is read by the engine as ever.
//
// Measured with files that were in no memory: 129 s as the game does it, 74 s
// with fast_loading.cpp and two thirds of the plan read in the menu, nothing
// after that.
//
// On a disk without moving parts none of this is needed, and none is done.
#include "feature.h"

#include <thread>
#include <utility>

#include "guard.h"
#include "host.h"
#include "ini.h"
#include "loading.h"
#include "runner.h"
#include "settings.h"
#include "speed_read_ahead.h"

namespace sc {
namespace {

constexpr double kMenuRests = 1;  // seconds after the menu is there: it still reads things of its own

unsigned long long Mb(uint64_t bytes) { return bytes >> 20; }

// Sorting takes a moment and writing waits for the disk: on a thread of its own.
void Keep(std::vector<speed::FileRead> files, const std::wstring& path, uint64_t least) {
    std::thread([files = std::move(files), path, least]() mutable {
        const GuardResult r = Guarded([&] {
            const speed::ReadPlan plan = speed::MakePlan(std::move(files));
            std::string error;
            if (plan.Bytes() < least)
                LOGI("read_ahead: the world read only %llu MB, that is not worth keeping", Mb(plan.Bytes()));
            else if (WriteText(path, speed::PlanText(plan), &error))
                LOGI("read_ahead: the world read %llu MB in %zu parts of %zu files; from the next start on they are read "
                     "in the menu", Mb(plan.Bytes()), plan.parts.size(), plan.files.size());
            else LOGW("read_ahead: %s", error.c_str());
        });
        if (!r) LOGW("read_ahead: %s", r.what.c_str());
    }).detach();
}

// Half a minute passes from the start of the program to the menu, and the disk
// has little to do in it. Low as this reading ranks, it is no slower for it.
std::shared_ptr<speed::ReadJob> g_early;  // until the first tick, which comes much later

void ReadEarly() {
    const auto ini = IniFile::Load(host::ModDir() + L"\\sotf-complete.ini");
    const auto off = [&](const char* section, const char* key) {
        const auto value = ini ? ini->Get(section, key) : std::nullopt;
        Mode mode = Mode::kOn;
        return value && settings::ParseMode(*value, &mode) && mode == Mode::kOff;
    };
    if (off("general", "enabled") || off("speed", "read_ahead") || off("speed", "fast_loading")) return;
    const speed::Surroundings around = speed::LookAround();
    if (around.movingHead) g_early = speed::StartReading(around.plan, around.leave, false);
}
const host::Early g_readEarly{&ReadEarly};

class ReadAhead final : public Feature {
public:
    ReadAhead()
        : Feature({.id = "read_ahead",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Read the world in the menu", "Читать мир ещё в меню"},
                   .help = {"Only when the game is on a hard disk: what a world needs is read into free memory while "
                            "you are in the main menu, and loading takes less time. Works from the second world on",
                            "Только если игра на жёстком диске: нужное миру читается в свободную память, пока вы в "
                            "главном меню, и загрузка идёт быстрее. Действует со второй загрузки мира"},
                   .interval = 0.1f,
                   .inMenu = true}) {}

    void Tick(const Frame& frame) override {
        // Alone it does harm. Measured on a hard disk: 66 s for a world as the game
        // loads it, 44 s with both features, but 87 s with this one alone.
        const Feature* fast = Feature::Find("fast_loading");
        const auto state = fast ? runner::StatusOf(*fast).state : runner::State::kUnavailable;
        if (state == runner::State::kUnavailable || state == runner::State::kFailed ||
            settings::ModeOf(*fast) == Mode::kOff) {
            if (std::exchange(rests_, true)) return;
            if (const auto early = std::exchange(g_early, nullptr)) early->stop = true;
            Reset();
            LOGI("read_ahead: fast_loading does not run, and without it this would make loading slower: nothing is read");
            return;
        }
        rests_ = false;
        if (!looked_) {
            looked_ = true;
            around_ = speed::LookAround();
            job_ = std::exchange(g_early, nullptr);
            if (!around_.movingHead) LOGI("read_ahead: the game is not on a hard disk, there is nothing to gain");
        }
        if (!around_.movingHead) return;
        if (loading::Now() == loading::What::kWorld) return Loading();
        if (loading_) return Loaded(frame.InWorld());
        if (job_ && frame.InWorld()) {
            // Nobody has said that a world loads: the loader of this version is
            // another one. What was begun in the menu ends here all the same.
            job_->stop = true;
            job_.reset();
        }
        if (frame.place != Place::kMenu || loading::Now() != loading::What::kNothing) {
            menuSince_ = -1;
            return;
        }
        if (menuSince_ < 0) menuSince_ = frame.now;
        if (!job_ && frame.now - menuSince_ >= kMenuRests)
            job_ = speed::StartReading(around_.plan, around_.leave, false);
    }

    void Reset() override {
        if (job_) job_->stop = true;
        job_.reset();
        speed::StopListening();
        looked_ = loading_ = deaf_ = false;
        menuSince_ = -1;
    }

private:
    void Loading() {
        if (!loading_) {
            loading_ = true;
            deaf_ = false;
            if (!job_) job_ = speed::StartReading(around_.plan, around_.leave, true);
            job_->hurry = true;
            if (job_->all > 0)
                loading::Note("read_ahead with " + std::to_string(Mb(job_->read)) + " of " + std::to_string(Mb(job_->all)) +
                              " MB ready");
        }
        if (!job_->noPlan || deaf_ || speed::Listening()) return;
        std::string why;
        deaf_ = !speed::Listen(around_.engine, around_.game, &why);
        if (deaf_) LOGW("read_ahead: what the engine reads cannot be noted: %s", why.c_str());
    }

    void Loaded(bool inWorld) {
        loading_ = false;
        if (job_->all > 0)
            LOGI("read_ahead: %llu of %llu MB were read ahead of the engine; %llu MB with what was read again to keep it",
                 Mb(job_->read), Mb(job_->all), Mb(job_->moved));
        job_->stop = true;
        job_.reset();  // the next menu starts another one
        if (!speed::Listening()) return;
        std::string summary;
        auto files = speed::StopListening(&summary);
        if (!inWorld) return;
        LOGI("read_ahead: the engine did %s", summary.c_str());
        Keep(std::move(files), around_.plan, around_.least);
    }

    speed::Surroundings around_;
    std::shared_ptr<speed::ReadJob> job_;
    bool looked_ = false, loading_ = false;
    bool rests_ = false;  // while fast_loading is off
    bool deaf_ = false;  // listening is not possible
    double menuSince_ = -1;
};
SC_FEATURE(ReadAhead);

}  // namespace
}  // namespace sc
