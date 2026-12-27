#include "guard.h"

#include <windows.h>

#include <cstdio>
#include <exception>

#include "diag_util.h"
#include "il2cpp_api.h"

// What compiled C# throws. il2cpp declares it in the global namespace with
// one pointer to the exception object; the C++ runtime matches it by its name,
// so this declaration catches the game's.
struct Il2CppExceptionWrapper {
    void* ex;
};

namespace sc {
namespace {

struct Crash {
    DWORD code = 0;
    const void* address = nullptr;
    ULONG_PTR kind = 0, target = 0;
};

int Filter(const EXCEPTION_POINTERS* p, Crash* out) {
    const EXCEPTION_RECORD& r = *p->ExceptionRecord;
    switch (r.ExceptionCode) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_IN_PAGE_ERROR:
            if (r.NumberParameters >= 2) {
                out->kind = r.ExceptionInformation[0];
                out->target = r.ExceptionInformation[1];
            }
            break;
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_DATATYPE_MISALIGNMENT:
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
            break;
        default:
            return EXCEPTION_CONTINUE_SEARCH;  // debugger events, a stack overflow: not ours to hide
    }
    out->code = r.ExceptionCode;
    out->address = r.ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}

struct Job {
    void (*fn)(void*);
    void* context;
    GuardResult* result;
};

void RunCatching(Job* job) {
    try {
        job->fn(job->context);
    } catch (const Il2CppExceptionWrapper& e) {
        job->result->fault = Fault::kException;
        job->result->what = Il2CppApi::Get().ExceptionText(static_cast<Obj*>(e.ex));
    } catch (const std::exception& e) {
        job->result->fault = Fault::kException;
        job->result->what = e.what();
    } catch (...) {
        job->result->fault = Fault::kException;
        job->result->what = "an unknown exception";
    }
}

// No C++ objects here: __try and unwinding do not mix in one function.
bool RunSeh(Job* job, Crash* crash) {
    __try {
        RunCatching(job);
        return true;
    } __except (Filter(GetExceptionInformation(), crash)) {
        return false;
    }
}

}  // namespace

GuardResult RunGuarded(void (*fn)(void*), void* context) {
    GuardResult result;
    Job job{fn, context, &result};
    Crash crash;
    if (!RunSeh(&job, &crash)) {
        char text[96];
        result.fault = Fault::kCrash;
        if (crash.code == EXCEPTION_ACCESS_VIOLATION) {
            std::snprintf(text, sizeof(text), ", %s 0x%llX",
                          crash.kind == 0 ? "reading" : crash.kind == 1 ? "writing" : "executing",
                          static_cast<unsigned long long>(crash.target));
            result.what = "access violation at " + ShortAddressText(crash.address) + text;
        } else {
            std::snprintf(text, sizeof(text), "exception 0x%08lX at ", crash.code);
            result.what = text + ShortAddressText(crash.address);
        }
    }
    return result;
}

}  // namespace sc
