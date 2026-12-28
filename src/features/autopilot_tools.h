#pragma once
// What autopilot.cpp shares with the files that hold more of its commands:
//   autopilot_input.cpp   look, key, menu
//   autopilot_build.cpp   build beam, build wall, build gate, plan
//   autopilot_lab.cpp     global, volume, stack, field
//   autopilot_life.cpp    animal
//   autopilot_friends.cpp friend
//   autopilot_film.cpp    canvas, and the pictures of "record" while there is one
#include <cstdint>
#include <string>
#include <vector>

#include "frame.h"
#include "unity.h"

namespace sc::autopilot {

using Args = std::vector<std::string>;

// One command while it runs. It is called on every frame until it says that it
// is done; between the calls it keeps here what it needs.
struct Step {
    bool first;         // the first call
    double elapsed;     // seconds since that
    int& step;          // 0 at first
    double& retryAt;    // 0 at first
    double& limit;      // seconds after which the command has failed
    std::string& note;  // what it is waiting for, for the log
};

struct MoreCommand {
    const char* name;
    size_t least, most;  // arguments
    double limit;        // seconds
    bool world;          // needs a world
    bool (*run)(const Args& args, const Frame& frame, const Step& step);  // true when it is done
    const char* usage;
};

// ---- autopilot_input.cpp
bool InputReady(std::string* error);  // for FeatureInfo::needs
std::vector<MoreCommand> InputCommands();
void KeepKeys();  // every tick
void LetGo();     // no key stays down; whenever a script ends

// ---- autopilot_build.cpp
bool BuildReady(std::string* error);
std::vector<MoreCommand> BuildCommands();
bool IsLogWork(const std::string& word);  // "build beam", "build wall", "build gate"
bool BuildLogs(const Args& args, const Frame& frame, const Step& step);
// The side towards the eyes, half way along, of a log these commands have put
// up; 1 is the last one that still stands.
bool BuiltPoint(size_t number, Vec3 eyes, Vec3* point);
// Puts the plan out of the hand and forgets the logs; what stands stays.
void ForgetBuilding();

// ---- autopilot_lab.cpp
bool LabReady(std::string* error);
std::vector<MoreCommand> LabCommands();
void KeepLab();    // every tick
void ForgetLab();  // what the game writes itself comes back with its next write

// ---- autopilot_life.cpp
std::vector<MoreCommand> LifeCommands();

// ---- autopilot_friends.cpp
bool FriendsReady(std::string* error);
std::vector<MoreCommand> FriendCommands();
void ForgetFriends();

// ---- autopilot_film.cpp
bool FilmReady(std::string* error);
std::vector<MoreCommand> FilmCommands();
bool HasCanvas();
void StartFilm(const std::string& name, float rate);
void FilmPicture();  // every tick between the two
void EndFilm();
void ForgetFilm();  // the camera draws on the screen again

// ---- autopilot.cpp

// Ends the command with this reason.
[[noreturn]] void Fail(const std::string& why);

Obj* Str(const std::string& text);
std::string TextOf(Obj* string);
std::string Lower(std::string s);
bool Same(const std::string& a, const std::string& b);  // whatever the case
float Number(const std::string& text);
std::string Fixed(double v, int digits);
std::string At(Vec3 p);

// A thing by its number or its name: the whole name, or a part only one has.
struct Named {
    int32_t id;
    std::string name;
};
const Named& Pick(const std::vector<Named>& list, const std::string& wanted, const char* what);

struct Found {
    float distance;
    Vec3 position;
    std::string name;
    Obj* object;  // alive during this tick
};
std::vector<Found> Nearest(const std::string& cls, Vec3 from, size_t most);

// The crafted buildings of this version, and the objects they belong to.
std::vector<Named> RecipeList(Obj* craftingSystem, std::vector<Obj*>* objects);

// The ground below or above a point; the given height when there is none.
Vec3 Ground(Vec3 p, bool anyHeight);

// Presses a button of the interface that can be seen and used now, by the name
// of its object or the end of its path. Goes through all objects.
bool PressButton(const char* name);

}  // namespace sc::autopilot
