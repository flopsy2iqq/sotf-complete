// Length decoder and x64 inline detour (src/inline_hook.*).
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "inline_hook.h"
#include "test_framework.h"

using namespace sc;

namespace {

// Real prologues of optimised C++ code, captured from release DLLs: each must decode to whole instructions and be safe to copy.
struct Prologue {
    const char* name;
    std::vector<uint8_t> bytes;
    bool hasRip;  // contains a RIP-relative mov we must relocate
};

std::vector<Prologue> RealPrologues() {
    return {
        // a stack frame, then a load
        {"frame_push", {0x48, 0x89, 0x6c, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xec, 0x40, 0x48, 0x8b, 0x01}, false},
        // a stack frame, then a load
        {"home_push", {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57}, false},
        // two register homes, then a push run
        {"home_push_sub", {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xec, 0x50}, false},
        // push run then sub rsp,imm32 then mov rax,[rip+disp32]
        {"push_sub32_rip", {0x40, 0x53, 0x55, 0x56, 0x48, 0x81, 0xec, 0x80, 0x02, 0x00, 0x00, 0x48, 0x8b, 0x05, 0x7e, 0xcc, 0x12, 0x01}, true},
        // push run, sub rsp,imm32, mov rax,[rip+disp32]
        {"push3_sub32_rip", {0x40, 0x53, 0x56, 0x57, 0x48, 0x81, 0xec, 0x60, 0x02, 0x00, 0x00, 0x48, 0x8b, 0x05, 0x1e, 0xcb, 0x6f, 0x00}, true},
        // sub rsp,imm8; mov [rsp+0x20],rcx; call rel32
        {"sub_home_call", {0x48, 0x83, 0xec, 0x38, 0x48, 0x89, 0x4c, 0x24, 0x20, 0xe8, 0x42, 0x07, 0x00, 0x00, 0x48, 0x83, 0xc4, 0x38}, false},
        // lea rbp,[rsp-x]
        {"lea_rbp", {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8d, 0xac, 0x24, 0x48, 0xfe, 0xff, 0xff}, false},
    };
}

}  // namespace

TEST(Decoder_SizesSingleInstructions) {
    struct C {
        std::vector<uint8_t> b;
        size_t len;
        bool rip;
    };
    const C cases[] = {
        {{0x56}, 1, false},                                            // push rsi
        {{0x41, 0x56}, 2, false},                                      // push r14
        {{0x40, 0x53}, 2, false},                                      // push rbx (REX)
        {{0x48, 0x89, 0x6c, 0x24, 0x18}, 5, false},                    // mov [rsp+0x18], rbp
        {{0x48, 0x83, 0xec, 0x40}, 4, false},                          // sub rsp, 0x40
        {{0x48, 0x81, 0xec, 0x80, 0x02, 0x00, 0x00}, 7, false},        // sub rsp, 0x280
        {{0x48, 0x8b, 0x01}, 3, false},                                // mov rax, [rcx]
        {{0x48, 0x8b, 0x05, 0x7e, 0xcc, 0x12, 0x01}, 7, true},         // mov rax, [rip+disp32]
        {{0x48, 0x8d, 0xac, 0x24, 0x48, 0xfe, 0xff, 0xff}, 8, false},  // lea rbp, [rsp-0x1b8]
        {{0xe8, 0x42, 0x07, 0x00, 0x00}, 5, false},                    // call rel32
        {{0xe9, 0x00, 0x10, 0x00, 0x00}, 5, false},                    // jmp rel32
        {{0xc3}, 1, false},                                            // ret
        {{0x90}, 1, false},                                            // nop
        {{0x48, 0xb8, 1, 2, 3, 4, 5, 6, 7, 8}, 10, false},            // mov rax, imm64
    };
    for (const auto& c : cases) {
        DecodedInsn d = DecodeInsn(c.b.data(), c.b.size());
        CHECK(d.understood);
        CHECK_EQ(d.length, c.len);
        CHECK_EQ(d.ripRelative, c.rip);
    }
}

TEST(Decoder_FlagsRelBranches) {
    const uint8_t call[] = {0xe8, 0x11, 0x22, 0x33, 0x44};
    DecodedInsn d = DecodeInsn(call, sizeof(call));
    CHECK(d.understood && d.relBranch);
    CHECK_EQ(d.relSize, 4);
    CHECK_EQ(d.relOffset, 1);
}

TEST(Decoder_RejectsUnknown) {
    const uint8_t junk[] = {0x0f, 0x0b};  // ud2: not a prologue instruction
    DecodedInsn d = DecodeInsn(junk, sizeof(junk));
    CHECK(!d.understood);
}

TEST(Prologue_CoversRealEntryPoints) {
    for (const auto& p : RealPrologues()) {
        std::string why;
        const size_t n = PrologueLength(p.bytes.data(), 14, &why);
        if (n == 0) std::printf("  %s not covered: %s\n", p.name, why.c_str());
        CHECK(n >= 14);
        CHECK(n <= p.bytes.size());
    }
}

// An ordinary function, detoured through the trampoline, keeps working: the
// detour runs, Original() reaches the untouched body, Remove() restores it.
namespace {
using AddFn = int (*)(int, int);
InlineHook* g_addHook = nullptr;
volatile int g_detourCalls = 0;

__declspec(noinline) int Add(int a, int b) {
    // A body long enough that a 14-byte patch stays inside it.
    volatile int x = a;
    x += b;
    x ^= 0x55;
    x += a * 3;
    x -= b;
    return x - (a * 3) - 0x55 + (a + b) - (a + b) + (a + b) - a - b + a + b;
}

int DetourAdd(int a, int b) {
    ++g_detourCalls;
    AddFn orig = reinterpret_cast<AddFn>(g_addHook->Original());
    return orig(a, b) + 1000;
}
}  // namespace

TEST(InlineHook_DetoursAndRestores) {
    const int base = Add(2, 3);
    InlineHook hook;
    g_addHook = &hook;
    g_detourCalls = 0;
    std::string err;
    REQUIRE(hook.Install(reinterpret_cast<void*>(&Add), reinterpret_cast<void*>(&DetourAdd), &err));
    CHECK(hook.Active());

    const int hooked = Add(2, 3);
    CHECK_EQ(g_detourCalls, 1);
    CHECK_EQ(hooked, base + 1000);
    // Original() bypasses the detour.
    CHECK_EQ(reinterpret_cast<AddFn>(hook.Original())(2, 3), base);
    CHECK_EQ(g_detourCalls, 1);

    hook.Remove();
    CHECK(!hook.Active());
    CHECK_EQ(Add(2, 3), base);
    CHECK_EQ(g_detourCalls, 1);
    g_addHook = nullptr;
}

// A prologue with an early short conditional branch is relocated by widening the
// rel8 to rel32 in the trampoline (optimised prologues have it).
namespace {
using IntFn = int (*)(int);
InlineHook* g_branchHook = nullptr;

// A hand-assembled function whose first bytes contain a `je rel8` whose target
// lies past the copied region:
//   cmp ecx,0 ; je L ; mov eax,1 ; ret ; nops... ; L: mov eax,2 ; ret
// Returns 2 when the argument is 0, else 1.
uint8_t* MakeBranchingFn() {
    static const uint8_t code[] = {
        0x83, 0xF9, 0x00,              // cmp ecx, 0
        0x74, 0x0F,                    // je +0x0F -> offset 0x14
        0xB8, 0x01, 0x00, 0x00, 0x00,  // mov eax, 1
        0xC3,                          // ret
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,  // padding to offset 0x14
        0xB8, 0x02, 0x00, 0x00, 0x00,  // (0x14) mov eax, 2
        0xC3,                          // ret
    };
    auto* mem = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (mem) {
        memcpy(mem, code, sizeof(code));
        FlushInstructionCache(GetCurrentProcess(), mem, sizeof(code));
    }
    return mem;
}

int DetourBranch(int x) {
    IntFn orig = reinterpret_cast<IntFn>(g_branchHook->Original());
    return orig(x) + 100;
}
}  // namespace

TEST(InlineHook_WidensShortBranch) {
    uint8_t* fn = MakeBranchingFn();
    REQUIRE(fn != nullptr);
    IntFn f = reinterpret_cast<IntFn>(fn);
    CHECK_EQ(f(0), 2);
    CHECK_EQ(f(1), 1);

    InlineHook hook;
    g_branchHook = &hook;
    std::string err;
    REQUIRE(hook.Install(fn, reinterpret_cast<void*>(&DetourBranch), &err));
    // Both branches survive relocation into the trampoline.
    CHECK_EQ(f(0), 102);
    CHECK_EQ(f(1), 101);
    CHECK_EQ(reinterpret_cast<IntFn>(hook.Original())(0), 2);
    CHECK_EQ(reinterpret_cast<IntFn>(hook.Original())(1), 1);
    hook.Remove();
    CHECK_EQ(f(0), 2);
    g_branchHook = nullptr;
    VirtualFree(fn, 0, MEM_RELEASE);
}

// Remove() writes the saved prologue back only over its own patch. When the
// target no longer holds our jump (another module now occupies that address),
// it only forgets the hook and leaves the foreign bytes alone (ngx review F6).
TEST(InlineHook_RemoveLeavesForeignBytesAlone) {
    uint8_t* fn = MakeBranchingFn();
    REQUIRE(fn != nullptr);
    InlineHook hook;
    g_branchHook = &hook;
    std::string err;
    REQUIRE(hook.Install(fn, reinterpret_cast<void*>(&DetourBranch), &err));
    CHECK(hook.PatchIntact());

    uint8_t foreign[20];
    for (size_t i = 0; i < sizeof(foreign); ++i) foreign[i] = static_cast<uint8_t>(0xA0 + i);
    memcpy(fn, foreign, sizeof(foreign));  // the buffer is RWX
    CHECK(!hook.PatchIntact());

    hook.Remove();
    CHECK(!hook.Active());
    CHECK(hook.Original() == nullptr);
    CHECK(memcmp(fn, foreign, sizeof(foreign)) == 0);
    g_branchHook = nullptr;
    VirtualFree(fn, 0, MEM_RELEASE);
}

// PatchIntact on memory that is gone reports false instead of faulting.
TEST(InlineHook_PatchIntactOnReleasedMemory) {
    uint8_t* fn = MakeBranchingFn();
    REQUIRE(fn != nullptr);
    InlineHook hook;
    g_branchHook = &hook;
    std::string err;
    REQUIRE(hook.Install(fn, reinterpret_cast<void*>(&DetourBranch), &err));
    VirtualFree(fn, 0, MEM_RELEASE);  // "the module unloaded"
    CHECK(!hook.PatchIntact());
    hook.Detach();
    g_branchHook = nullptr;
}

// A pointer taken BEFORE Install still reaches the detour: the patch is at the
// function body, not in an import or export table.
TEST(InlineHook_PreTakenPointerReachesDetour) {
    AddFn before = &Add;
    InlineHook hook;
    g_addHook = &hook;
    g_detourCalls = 0;
    std::string err;
    REQUIRE(hook.Install(reinterpret_cast<void*>(&Add), reinterpret_cast<void*>(&DetourAdd), &err));
    const int r = before(4, 5);
    CHECK_EQ(g_detourCalls, 1);
    CHECK_EQ(r, Add(4, 5));  // both go through the detour now
    hook.Remove();
    g_addHook = nullptr;
}

// ---------------------------------------------------------------------------
// Another mod's hook, recognised by its jump: MinHook writes a 5-byte E9
// jump, others a 14-byte FF 25 absolute jump. The fake prologues sit in one
// buffer that plays the module: its first half is the module's range, its
// second half lies outside it.

namespace {

struct FakeModule {
    std::vector<uint8_t> mem = std::vector<uint8_t>(0x200, 0xCC);
    uint8_t* base() { return mem.data(); }
    size_t size() const { return 0x100; }       // the "module": mem[0, 0x100)
    uint8_t* inside(size_t at) { return mem.data() + at; }
    uint8_t* outside() { return mem.data() + 0x180; }  // past the module's end
};

void PutE9(uint8_t* at, const void* dest) {
    at[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(static_cast<const uint8_t*>(dest) - (at + 5));
    std::memcpy(at + 1, &rel, sizeof(rel));
}

// FF 25 disp32: jmp qword ptr [rip + disp32], the pointer at at + 6 + disp32.
void PutFf25(uint8_t* at, int32_t disp, uint8_t* slot, const void* dest) {
    at[0] = 0xFF;
    at[1] = 0x25;
    std::memcpy(at + 2, &disp, sizeof(disp));
    const uint64_t d = reinterpret_cast<uint64_t>(dest);
    std::memcpy(slot, &d, sizeof(d));
}

}  // namespace

TEST(ForeignHook_AnE9JumpOutOfTheModuleIsAForeignHook) {
    FakeModule m;
    uint8_t* fn = m.inside(0x10);
    PutE9(fn, m.outside());
    const void* dest = nullptr;
    CHECK(IsForeignHook(fn, m.base(), m.size(), &dest));
    CHECK(dest == m.outside());
    CHECK(LeadingJumpDestination(fn) == m.outside());
}

TEST(ForeignHook_AnE9JumpInsideTheModuleIsAThunkNotAHook) {
    FakeModule m;
    uint8_t* fn = m.inside(0x10);
    PutE9(fn, m.inside(0x80));
    const void* dest = nullptr;
    CHECK(!IsForeignHook(fn, m.base(), m.size(), &dest));
    CHECK(LeadingJumpDestination(fn) == m.inside(0x80));
}

TEST(ForeignHook_AnAbsoluteFf25JumpOutOfTheModuleIsAForeignHook) {
    FakeModule m;
    // Another mod's form: FF 25 00000000 <absolute address>.
    uint8_t* fn = m.inside(0x10);
    PutFf25(fn, 0, fn + 6, m.outside());
    const void* dest = nullptr;
    CHECK(IsForeignHook(fn, m.base(), m.size(), &dest));
    CHECK(dest == m.outside());
    // The pointer elsewhere: FF 25 disp32 with the slot 0x40 bytes on.
    uint8_t* fn2 = m.inside(0x40);
    PutFf25(fn2, 0x40, fn2 + 6 + 0x40, m.outside() + 8);
    CHECK(IsForeignHook(fn2, m.base(), m.size(), &dest));
    CHECK(dest == m.outside() + 8);
    // Into the module itself: an import thunk, not a hook.
    PutFf25(fn, 0, fn + 6, m.inside(0xA0));
    CHECK(!IsForeignHook(fn, m.base(), m.size(), &dest));
}

TEST(ForeignHook_ARealPrologueOrAnotherInstructionIsNoHook) {
    for (const Prologue& p : RealPrologues()) {
        std::vector<uint8_t> code = p.bytes;
        code.resize(32, 0xCC);
        const void* dest = reinterpret_cast<const void*>(1);
        if (IsForeignHook(code.data(), code.data(), code.size(), &dest)) std::printf("  %s taken for a hook\n", p.name);
        CHECK(!IsForeignHook(code.data(), code.data(), code.size(), &dest));
        CHECK(LeadingJumpDestination(code.data()) == nullptr);
    }
    // FF 15 is an indirect call, FF 24 a jump through a SIB operand, EB a short jump.
    std::vector<uint8_t> call = {0xFF, 0x15, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(LeadingJumpDestination(call.data()) == nullptr);
    std::vector<uint8_t> sib = {0xFF, 0x24, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(LeadingJumpDestination(sib.data()) == nullptr);
    std::vector<uint8_t> shortJmp = {0xEB, 0x10, 0xCC, 0xCC, 0xCC, 0xCC};
    CHECK(LeadingJumpDestination(shortJmp.data()) == nullptr);
    // Unreadable memory is no jump.
    const void* dest = nullptr;
    CHECK(LeadingJumpDestination(nullptr) == nullptr);
    CHECK(!IsForeignHook(nullptr, nullptr, 0, &dest));
}

// Our own patch over a function of a module is a jump out of it too, and the
// owner of the code it ends in can be named.
TEST(ForeignHook_OurOwnPatchCountsAsAJumpOutOfTheModule) {
    void* exec = VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    REQUIRE(exec != nullptr);
    std::memset(exec, 0x90, 64);
    const uint8_t sub[] = {0x48, 0x83, 0xEC, 0x28};  // sub rsp, 0x28
    std::memcpy(exec, sub, sizeof(sub));
    {
        InlineHook hook;
        std::string err;
        static uint8_t detour[16] = {0xC3};
        REQUIRE(hook.Install(exec, detour, &err));
        const void* dest = nullptr;
        CHECK(IsForeignHook(exec, exec, 0x1000, &dest));
        CHECK(FinalJumpDestination(exec) == detour);
        hook.Remove();
        CHECK(!IsForeignHook(exec, exec, 0x1000, &dest));
    }
    VirtualFree(exec, 0, MEM_RELEASE);
}

// ---------------------------------------------------------------------------
// Stacking with other mods. A function whose first bytes are already somebody's
// jump is chained: our detour runs first, and Original() goes on to theirs.
// Only the first five bytes change, because their trampoline returns to the
// first instruction they did not copy, which can be right behind their jump.

namespace {

// f(x) = x + 1, long enough for a 14-byte patch:
//   mov eax, ecx ; nop x12 ; add eax, 1 ; ret
uint8_t* MakePlusOne() {
    static const uint8_t code[] = {0x89, 0xC8, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
                                   0x90, 0x90, 0x90, 0x90, 0x83, 0xC0, 0x01, 0xC3};
    auto* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (mem) {
        std::memset(mem, 0xCC, 64);
        std::memcpy(mem, code, sizeof(code));
    }
    return mem;
}

void PutAbs(uint8_t* at, const void* dest) { PutFf25(at, 0, at + 6, dest); }

IntFn g_theirOriginal = nullptr;
int TheirDetour(int x) { return g_theirOriginal(x) * 10; }

// The other mod, in the forms seen in the wild. Each copies the whole
// instructions it overwrites into page + 0x100 and returns behind them.
struct OtherMod {
    enum Form { kE9, kFf25, kMovRax };
    uint8_t* fn;
    uint8_t saved[16];
    explicit OtherMod(uint8_t* target, Form form) : fn(target) {
        std::memcpy(saved, fn, sizeof(saved));
        uint8_t* tramp = fn + 0x100;
        size_t copied = 0;
        const void* on = LeadingJumpDestination(fn);
        if (on) {
            PutAbs(tramp, on);  // our jump is the first instruction: carry it on
        } else {
            const size_t need = form == kE9 ? 5 : form == kFf25 ? 14 : 12;
            std::string why;
            copied = PrologueLength(fn, need, &why);
            std::memcpy(tramp, fn, copied);
            PutAbs(tramp + copied, fn + copied);
        }
        g_theirOriginal = reinterpret_cast<IntFn>(tramp);
        const void* detour = reinterpret_cast<const void*>(&TheirDetour);
        if (form == kE9) {
            uint8_t* relay = fn + 0x180;  // MinHook's relay, within reach of rel32
            PutAbs(relay, detour);
            PutE9(fn, relay);
        } else if (form == kFf25) {
            PutAbs(fn, detour);
        } else {
            fn[0] = 0x48;
            fn[1] = 0xB8;
            std::memcpy(fn + 2, &detour, 8);
            fn[10] = 0xFF;
            fn[11] = 0xE0;
        }
    }
    void Remove() { std::memcpy(fn, saved, sizeof(saved)); }
};

InlineHook* g_chainHook = nullptr;
int OurDetour(int x) { return reinterpret_cast<IntFn>(g_chainHook->Original())(x) + 1000; }

const OtherMod::Form kForms[] = {OtherMod::kE9, OtherMod::kFf25, OtherMod::kMovRax};

}  // namespace

TEST(Chain_AFunctionSomebodyElsePatchedIsChained) {
    for (const auto form : kForms) {
        uint8_t* fn = MakePlusOne();
        REQUIRE(fn != nullptr);
        const IntFn f = reinterpret_cast<IntFn>(fn);
        CHECK_EQ(f(4), 5);
        OtherMod other(fn, form);
        CHECK_EQ(f(4), 50);
        uint8_t theirs[64];
        std::memcpy(theirs, fn, sizeof(theirs));

        InlineHook hook;
        g_chainHook = &hook;
        std::string err;
        REQUIRE(hook.Install(fn, reinterpret_cast<void*>(&OurDetour), &err));
        CHECK(hook.Chained());
        CHECK_EQ(f(4), 1050);  // ours, then theirs, then the function
        CHECK(std::memcmp(fn + 5, theirs + 5, sizeof(theirs) - 5) == 0);

        hook.Remove();
        CHECK(std::memcmp(fn, theirs, sizeof(theirs)) == 0);
        CHECK_EQ(f(4), 50);
        VirtualFree(fn, 0, MEM_RELEASE);
    }
    g_chainHook = nullptr;
}

// How nearly every il2cpp function starts: a frame, then a test of a flag that
// is addressed relative to the instruction and has an immediate behind it.
TEST(InlineHook_RelocatesTheUsualIl2cppPrologue) {
    uint8_t code[] = {0x40, 0x53,                    // push rbx
                      0x48, 0x83, 0xEC, 0x20,        // sub rsp, 0x20
                      0x80, 0x3D, 0, 0, 0, 0, 0,     // cmp byte [rip + flag], 0
                      0x48, 0x8B, 0xD9,              // mov rbx, rcx
                      0x75, 0x04,                    // jne +4
                      0x8B, 0xC3, 0xEB, 0x03,        // mov eax, ebx; jmp +3
                      0x8D, 0x43, 0x07,              // lea eax, [rbx + 7]
                      0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};  // add rsp, 0x20; pop rbx; ret
    auto* fn = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    REQUIRE(fn != nullptr);
    const int32_t toFlag = 0x200 - 13;
    std::memcpy(code + 8, &toFlag, 4);
    std::memcpy(fn, code, sizeof(code));
    const IntFn f = reinterpret_cast<IntFn>(fn);
    CHECK_EQ(f(5), 5);
    InlineHook hook;
    g_chainHook = &hook;
    std::string err;
    REQUIRE(hook.Install(fn, reinterpret_cast<void*>(&OurDetour), &err));
    CHECK_EQ(f(5), 1005);
    fn[0x200] = 1;
    CHECK_EQ(f(5), 1012);
    hook.Remove();
    CHECK_EQ(f(5), 12);
    g_chainHook = nullptr;
    VirtualFree(fn, 0, MEM_RELEASE);
}

TEST(Chain_AFreshFunctionIsNotChained) {
    uint8_t* fn = MakePlusOne();
    REQUIRE(fn != nullptr);
    InlineHook hook;
    g_chainHook = &hook;
    std::string err;
    REQUIRE(hook.Install(fn, reinterpret_cast<void*>(&OurDetour), &err));
    CHECK(!hook.Chained());
    CHECK_EQ(reinterpret_cast<IntFn>(fn)(4), 1005);
    // What is left of a partly overwritten instruction is filled, so that a
    // decoder that comes after us reads whole instructions.
    CHECK(PrologueLength(fn, 14, &err) >= 14);
    hook.Remove();
    CHECK_EQ(reinterpret_cast<IntFn>(fn)(4), 5);
    VirtualFree(fn, 0, MEM_RELEASE);
    g_chainHook = nullptr;
}

// They hook after us. Our Remove may then neither write the old bytes over
// their jump nor free the trampoline: their chain still ends in our detour.
TEST(Chain_SomebodyWhoHooksAfterUsKeepsWorkingWhenWeLeave) {
    for (const auto form : kForms) {
        uint8_t* fn = MakePlusOne();
        REQUIRE(fn != nullptr);
        const IntFn f = reinterpret_cast<IntFn>(fn);
        auto* hook = new InlineHook();
        g_chainHook = hook;
        std::string err;
        REQUIRE(hook->Install(fn, reinterpret_cast<void*>(&OurDetour), &err));
        CHECK_EQ(f(4), 1005);
        OtherMod other(fn, form);
        CHECK_EQ(f(4), 10050);  // theirs, then ours, then the function
        CHECK(!hook->PatchIntact());
        uint8_t theirs[16];
        std::memcpy(theirs, fn, sizeof(theirs));

        hook->Remove();
        CHECK(std::memcmp(fn, theirs, sizeof(theirs)) == 0);
        CHECK(hook->Original() != nullptr);
        CHECK_EQ(f(4), 10050);  // the detour still finds its way on

        other.Remove();  // back to the bytes they found: our jump
        CHECK_EQ(f(4), 1005);
        delete hook;  // frees nothing that code can still reach
        VirtualFree(fn, 0, MEM_RELEASE);
    }
    g_chainHook = nullptr;
}

TEST(Chain_LeadingJumpReadsTheRegisterForms) {
    const uint8_t dest = 0;
    const void* p = &dest;
    uint8_t rax[16] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    std::memcpy(rax + 2, &p, 8);
    CHECK(LeadingJumpDestination(rax) == p);
    uint8_t r11[16] = {0x49, 0xBB, 0, 0, 0, 0, 0, 0, 0, 0, 0x41, 0xFF, 0xE3};
    std::memcpy(r11 + 2, &p, 8);
    CHECK(LeadingJumpDestination(r11) == p);
    rax[11] = 0xE1;  // jmp rcx: not the register that was loaded
    CHECK(LeadingJumpDestination(rax) == nullptr);
    rax[11] = 0xD0;  // call rax
    CHECK(LeadingJumpDestination(rax) == nullptr);
}
