#pragma once
// x64 inline detour with a trampoline. A 5-byte jump is written over the start
// of the target; it leads to a relay beside the trampoline, within reach of a
// rel32, and from there to the detour. The first instructions are copied into
// the trampoline, which ends with a jump back, so Original() reaches the
// function as it was.
//
// Stacking with other mods:
//  - A target that already starts with somebody's jump (E9 rel32, FF 25
//    [rip+disp32], mov reg,imm64 + jmp reg) is chained: our detour runs first
//    and Original() goes on to theirs. Only those five bytes change, because
//    their own trampoline returns right behind the bytes they replaced.
//  - Somebody who hooks after us finds whole instructions and copies our jump.
//    The trampoline returns behind the 14 bytes the longest of these jumps
//    takes, not right behind our own five.
//    Remove then leaves their jump alone and keeps relay and trampoline, so
//    that their chain, which still ends in our detour, keeps working.
//
// The length decoder understands the instructions compilers put at the start
// of functions; anything else makes Install fail and change nothing.
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace sc {

// One decoded x64 instruction. length == 0 (or understood == false) means the
// decoder could not size it and the prologue must not be copied.
struct DecodedInsn {
    size_t length = 0;
    bool understood = false;
    bool ripRelative = false;  // has a RIP-relative memory operand (needs disp fix-up)
    int dispOffset = 0;        // byte offset of that disp32 inside the instruction
    bool relBranch = false;    // E8/E9/EB/7x/0F8x relative branch
    int relSize = 0;           // 1 or 4
    int relOffset = 0;         // byte offset of the rel operand inside the instruction
};

// Decodes the single instruction at p, reading at most `avail` bytes.
DecodedInsn DecodeInsn(const uint8_t* p, size_t avail);

// Total length of whole instructions covering at least `need` bytes, or 0 if the
// decoder meets something it does not understand before reaching `need`. A rel8
// branch is allowed here; Install widens it to rel32 when it copies the prologue.
size_t PrologueLength(const uint8_t* code, size_t need, std::string* why);

// Where a jump at the very start of code leads: E9 rel32, FF 25 [rip+disp32],
// or mov reg,imm64 followed by jmp of the same register. nullptr when code
// starts with anything else or cannot be read.
const void* LeadingJumpDestination(const void* code);

// Follows leading jumps, relays included, to the code they end in; code itself
// when it starts with none. For naming the mod that owns a hook.
const void* FinalJumpDestination(const void* code);

// True when code starts with such a jump and it leads outside
// [moduleBase, moduleBase + moduleSize). *destination gets where the jump
// leads (nullptr when there is none).
bool IsForeignHook(const void* code, const void* moduleBase, size_t moduleSize, const void** destination);

class InlineHook {
public:
    InlineHook() = default;
    ~InlineHook();
    InlineHook(const InlineHook&) = delete;
    InlineHook& operator=(const InlineHook&) = delete;

    // Patches `target` to jump to `detour` and builds the way to the original.
    // On failure returns false, sets *error and changes nothing. Call it where
    // the target cannot be running: on its own thread.
    bool Install(void* target, void* detour, std::string* error);
    // Puts the replaced bytes back, but only over our own patch. When somebody
    // hooked the target after us, nothing is written and Original() stays
    // valid for good; when other code occupies the address, like Detach.
    void Remove();
    // Frees the trampoline and forgets the hook without touching the target's
    // memory: for a module that has been unloaded.
    void Detach();

    bool Active() const { return active_; }
    // The target started with another mod's jump, and Original() leads there.
    bool Chained() const { return chained_; }
    // True while the target is readable and still starts with the jump Install
    // wrote. Fresh code mapped at the same address never contains that jump.
    bool PatchIntact() const;
    // Call through this to reach the original function.
    void* Original() const { return trampoline_; }
    void* Target() const { return target_; }

private:
    void Forget();

    void* target_ = nullptr;
    uint8_t* block_ = nullptr;      // relay, then trampoline
    void* trampoline_ = nullptr;
    uint8_t patch_[32] = {};        // what Install wrote over the target
    uint8_t saved_[32] = {};        // what was there
    size_t savedLen_ = 0;
    bool active_ = false;
    bool chained_ = false;
};

}  // namespace sc
