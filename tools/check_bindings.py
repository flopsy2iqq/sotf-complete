"""Compares every binding in src/ with the game's dump. It stands in for running the game.

    python tools/check_bindings.py [--dump dump.cs] [--game "...\\Sons Of The Forest"] [files...]

Reads the SC_* macros of src/core/bind.h as text and checks, for each one: that the class exists; that the method or
field exists in it or in a base class with exactly these types, static or not as written; that a method has code; that
the C++ type fits the real kind of the type (an enum's size, a struct's size, a class); that internal calls are
declared in the dump and named in UnityPlayer.dll. A list of all mismatches and exit code 1 when anything differs.

A short name that several namespaces share cannot be told apart in the dump; those are printed as notes.
"""
import argparse
import glob
import os
import re
import sys
from dataclasses import dataclass, field

import il2cpp_dump as d

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_GAME = r"H:\SteamLibrary\steamapps\common\Sons Of The Forest"
NO_DUMP = 77

SIZES = {"System.Boolean": 1, "System.SByte": 1, "System.Byte": 1, "System.Char": 2, "System.Int16": 2,
         "System.UInt16": 2, "System.Int32": 4, "System.UInt32": 4, "System.Single": 4, "System.Int64": 8,
         "System.UInt64": 8, "System.Double": 8, "System.IntPtr": 8, "System.UIntPtr": 8, "System.Decimal": 16}
CPP = {"System.Void": "void", "System.Boolean": "bool", "System.SByte": "int8_t", "System.Byte": "uint8_t",
       "System.Char": "wchar_t", "System.Int16": "int16_t", "System.UInt16": "uint16_t", "System.Int32": "int32_t",
       "System.UInt32": "uint32_t", "System.Single": "float", "System.Int64": "int64_t", "System.UInt64": "uint64_t",
       "System.Double": "double"}
INTEGERS = {"int8_t": 1, "uint8_t": 1, "int16_t": 2, "uint16_t": 2, "int32_t": 4, "uint32_t": 4, "int": 4,
            "int64_t": 8, "uint64_t": 8, "bool": 0, "float": 0, "double": 0}
OBJECT = "Obj*"

MACRO = re.compile(r"\bSC_(OPTIONAL_)?(CLASS_OF_FIELD|CLASS|METHOD|VIRTUAL|FIELD|ICALL|ENGINE_ICALL|ENUM|VALUE_TYPE)\s*\(")


@dataclass
class Result:
    errors: list = field(default_factory=list)
    notes: list = field(default_factory=list)
    count: int = 0


@dataclass
class Signature:
    static: bool
    type: str
    name: str
    params: list      # None for a field


class Mismatch(Exception):
    pass


# ---- Reading the sources

def strip_comments(text):
    """Blanks comments and preprocessor definitions, keeping line numbers and string literals."""
    out = re.sub(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/',
                 lambda m: m.group(0) if m.group(0)[0] == '"' else re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    return re.sub(r"^[ \t]*#[ \t]*define(?:[^\n]*\\\r?\n)*[^\n]*",
                  lambda m: re.sub(r"[^\n]", " ", m.group(0)), out, flags=re.M)


def arguments(text, start):
    """The comma-separated arguments of the call whose '(' is just before start."""
    args, depth, cur, i = [], 0, "", start
    while i < len(text):
        ch = text[i]
        if ch == '"':
            end = i + 1
            while end < len(text) and text[end] != '"':
                end += 2 if text[end] == "\\" else 1
            cur += text[i:end + 1]
            i = end + 1
            continue
        if ch == ")" and depth == 0:
            args.append(cur.strip())
            return args
        depth += (ch == "(") - (ch == ")")
        if ch == "," and depth == 0:
            args.append(cur.strip())
            cur = ""
        else:
            cur += ch
        i += 1
    raise Mismatch("the macro call does not end")


def literal(arg):
    parts = re.findall(r'"((?:\\.|[^"\\])*)"', arg)
    if not parts or re.sub(r'"(?:\\.|[^"\\])*"', "", arg).strip():
        raise Mismatch(f"not a plain string literal: {arg}")
    return "".join(parts)


def parse_signature(text):
    static = text.startswith("static ")
    if static:
        text = text[7:]
    kind, rest = d._type_and_name(text)
    # The name of a compiler-made method holds <> and may hold no "(" of its own.
    if "(" not in rest:
        return Signature(static, kind, rest, None)
    name, _, args = rest.partition("(")
    if not args.endswith(")"):
        raise Mismatch(f"the parameter list does not end: {text}")
    return Signature(static, kind, name, d.split_top(args[:-1]))


def cpp_signature(text):
    """'Vec3(Obj*, float)' -> ('Vec3', ['Obj*', 'float'])"""
    text = re.sub(r"\s+", " ", text)
    head, _, args = text.partition("(")
    if not args.endswith(")"):
        raise Mismatch(f"not a C++ function type: {text}")
    return cpp_type(head), [cpp_type(a) for a in d.split_top(args[:-1])]


def cpp_type(text):
    return re.sub(r"\s*([*&])", r"\1", text.replace("const ", "").strip()).replace("sc::", "")


# ---- Types

class Types:
    def __init__(self, dump, notes):
        self.dump = dump
        self.notes = notes
        self.sizes = {}
        self.structs = {}  # C++ name -> il2cpp name, from SC_VALUE_TYPE

    def same(self, full, short, arguments_of=None):
        """Does the full name in a binding stand for this short type of the dump?"""
        full, short = full.strip(), short.strip()
        if arguments_of and short in arguments_of:
            short = arguments_of[short]
        if full.endswith("&") or short.endswith("&"):
            return full[-1:] == short[-1:] and self.same(full[:-1], short[:-1], arguments_of)
        mf, ms = (re.match(r"^(.*?)(\[,*\])$", t) for t in (full, short))
        if mf or ms:
            return bool(mf and ms and mf.group(2) == ms.group(2) and self.same(mf.group(1), ms.group(1), arguments_of))
        if full.endswith("*") or short.endswith("*"):
            return full[-1:] == short[-1:] and self.same(full[:-1], short[:-1], arguments_of)
        if short.endswith(">") and not short.startswith("<") and ".<" not in short:
            if not full.endswith(">"):
                return False
            fh, _, fa = full[:-1].partition("<")
            sa = short[:-1].partition("<")[2]
            fa, sa = d.split_top(fa), d.split_top(sa)
            names = self.dump.full_names(d.strip_generic(short))
            return (len(fa) == len(sa) and f"{fh}`{len(fa)}" in names and
                    all(self.same(f, s, arguments_of) for f, s in zip(fa, sa)))
        names = self.dump.full_names(short)
        if full not in names:
            return False
        if len(names) > 1:
            self.notes.add(f"{short} may be {' or '.join(names)}; the binding says {full}")
        return True

    def text(self, short, arguments_of=None):
        """The dump's type in full, for messages."""
        if arguments_of and short in arguments_of:
            short = arguments_of[short]
        for end in ("&", "[]", "*"):
            if short.endswith(end):
                return self.text(short[:-len(end)], arguments_of) + end
        if short.endswith(">") and not short.startswith("<") and ".<" not in short:
            names = self.dump.full_names(d.strip_generic(short)) or [short]
            inner = ", ".join(self.text(a, arguments_of) for a in d.split_top(short[:-1].partition("<")[2]))
            return re.sub(r"`\d+$", "", names[0]) + f"<{inner}>"
        return " or ".join(self.dump.full_names(short)) or short

    def cls(self, full):
        if full.endswith(">"):
            head, _, args = full[:-1].partition("<")
            full = f"{head}`{len(d.split_top(args))}"
        found = self.dump.find_full(full)
        return found[0] if found else None

    def size(self, full):
        """Bytes and alignment of a value type; None when it cannot be told."""
        if full in SIZES:
            return SIZES[full], min(SIZES[full], 8)
        if full in self.sizes:
            return self.sizes[full]
        self.sizes[full] = None
        cls = self.cls(full)
        result = None
        if cls is None or cls.kind in ("class", "interface"):
            result = (8, 8)
        elif not cls.generics:
            end, align = 0, 1
            for f in cls.fields:
                if f.static:
                    continue
                kinds = self.dump.full_names(f.type)
                inner = (8, 8) if f.type.endswith(("[]", "*", ">")) else self.size(kinds[0]) if kinds else None
                if f.type.startswith("Nullable<") or inner is None:
                    return None
                end, align = max(end, f.offset + inner[0]), max(align, inner[1])
            result = (max(1, (end + align - 1) // align * align), align)
        self.sizes[full] = result
        return result

    def fits(self, cpp, full):
        """Raises when a C++ type is not what a value of this type looks like in memory."""
        if full.endswith("&"):
            if not cpp.endswith("*"):
                raise Mismatch(f"{full} needs a pointer, not {cpp}")
            if cpp != "void*":
                self.fits(cpp[:-1], full[:-1])
            return
        if full in CPP:
            if cpp != CPP[full] and not (cpp == "int" and full == "System.Int32"):
                raise Mismatch(f"{full} is {CPP[full]} in C++, not {cpp}")
            return
        if full in ("System.IntPtr", "System.UIntPtr") or full.endswith("*"):
            if not cpp.endswith("*") and cpp not in ("intptr_t", "uintptr_t"):
                raise Mismatch(f"{full} is a pointer, not {cpp}")
            return
        if cpp in self.structs:
            if self.structs[cpp] != full:
                raise Mismatch(f"{cpp} stands for {self.structs[cpp]}, not for {full}")
            return
        cls = None if full.endswith("]") else self.cls(full)
        kind = "class" if full.endswith("]") or full in ("System.String", "System.Object") else cls.kind if cls else None
        if kind is None:
            raise Mismatch(f"type {full} is not in the dump")
        if kind in ("class", "interface"):
            if cpp != OBJECT:
                raise Mismatch(f"{full} is a {kind}, so {OBJECT}, not {cpp}")
        elif kind == "enum":
            base = next((f.type for f in cls.fields if f.name == "value__"), "int")
            size = SIZES[d.KEYWORDS[base]]
            if INTEGERS.get(cpp, 0) != size:
                raise Mismatch(f"{full} is an enum of {size} bytes, not {cpp}")
        else:
            raise Mismatch(f"{full} is a struct; declare its C++ type with SC_VALUE_TYPE, not {cpp}")


# ---- Checking

class Checker:
    def __init__(self, dump, icalls=None):
        self.dump = dump
        self.result = Result()
        self.notes = set()
        self.types = Types(dump, self.notes)
        self.icalls = icalls

    def chain(self, cls):
        """cls and its base classes, each with what its generic parameters stand for."""
        given = {}
        seen = 0
        while cls and seen < 32:
            yield cls, given
            seen += 1
            base = self.dump.base_of(cls)
            if base is None and cls.kind == "class" and cls.full != "System.Object":
                base = next(iter(self.dump.find("System", "Object")), None)
            args = []
            if base is not None and base.generics and cls.bases:
                args = [given.get(a, a) for a in d.split_top(cls.bases[0][:-1].partition("<")[2])]
            given = dict(zip(base.generics, args)) if base is not None else {}
            cls = base

    def describe(self, m, given, name=None):
        return ("static " if m.static else "") + self.types.text(m.returns, given) + f" {name or m.name}(" + ", ".join(
            self.types.text(p, given) for p in m.params) + ")"

    def find_method(self, cls, sig):
        named, generic = [], False
        prefix = sig.name.endswith("*")
        for c, given in self.chain(cls):
            for m in c.methods:
                if m.name.partition("<")[0] == sig.name and m.name != sig.name and not m.name.startswith("<"):
                    generic = True
                if not (m.name.startswith(sig.name[:-1]) if prefix else m.name == sig.name):
                    continue
                named.append((m, given))
                if (m.static == sig.static and len(m.params) == len(sig.params) and
                        self.types.same(sig.type, m.returns, given) and
                        all(self.types.same(a, b, given) for a, b in zip(sig.params, m.params))):
                    return m, c
        if not named:
            raise Mismatch(f"no method {sig.name}(" + (") that is not generic" if generic else ")") + f" in {cls.name}")
        raise Mismatch("the game has: " + "; ".join(self.describe(m, g) for m, g in named))

    def find_field(self, cls, sig):
        for c, given in self.chain(cls):
            for f in c.fields:
                if f.name != sig.name:
                    continue
                if f.const:
                    raise Mismatch(f"{sig.name} is a constant, use its value: {f.value}")
                if f.static != sig.static:
                    raise Mismatch(f"{sig.name} is {'' if f.static else 'not '}static")
                if not self.types.same(sig.type, f.type, given):
                    raise Mismatch(f"{sig.name} is a {self.types.text(f.type, given)}, not a {sig.type}")
                return f
        raise Mismatch(f"no field {sig.name} in {cls.name}")

    def find_class(self, ns, name):
        found = self.dump.find(ns, name)
        if found:
            return found[0]
        others = self.dump.full_names(name)
        raise Mismatch(f"no class {ns + '.' if ns else ''}{name}" + (f"; the game has {', '.join(others)}" if others else ""))

    def check_call(self, sig, cpp):
        returns, params = cpp_signature(cpp)
        self.types.fits(returns, sig.type)
        if not sig.static:
            if not params or not params[0].endswith("*"):
                raise Mismatch("an instance method takes the object first")
            params = params[1:]
        if len(params) != len(sig.params):
            raise Mismatch(f"{len(sig.params)} parameters in the literal, {len(params)} in C++")
        for full, c in zip(sig.params, params):
            self.types.fits(c, full)

    def value_type(self, args):
        cpp, name, size = args[0], literal(args[1]), int(args[2], 0)
        if cpp in self.types.structs and self.types.structs[cpp] != name:
            raise Mismatch(f"{cpp} already stands for {self.types.structs[cpp]}")
        self.types.structs[cpp] = name
        cls = self.types.cls(name)
        if cls is None or cls.kind != "struct":
            raise Mismatch(f"no struct {name}")
        real = self.types.size(name)
        if real is None:
            self.notes.add(f"the size of {name} cannot be computed from the dump; the game checks it when it starts")
        elif real[0] != size:
            raise Mismatch(f"{name} has {real[0]} bytes, not {size}")

    def binding(self, kind, args, classes):
        if kind == "CLASS":
            var, ns, name = args[0], literal(args[1]), literal(args[2])
            classes[var] = None
            classes[var] = self.find_class(ns, name)
            return
        if kind == "ENUM":
            name, _, member = literal(args[1]).rpartition(".")
            cls = self.types.cls(name)
            if cls is None or cls.kind != "enum":
                raise Mismatch(f"no enum {name}")
            value = next((f.value for f in cls.fields if f.name == member), None)
            if value is None:
                raise Mismatch(f"no {member} in {name}: " + ", ".join(f"{f.name} {f.value}" for f in cls.fields if f.const))
            if int(value) != int(args[2], 0):
                raise Mismatch(f"{name}.{member} is {value}, not {args[2]}")
            return
        if kind in ("ICALL", "ENGINE_ICALL"):
            sig = parse_signature(literal(args[1]))
            cls_name, _, name = sig.name.partition("::")
            cls = self.types.cls(cls_name.replace("/", "."))
            declared = cls is not None and any(m.name == name for m in cls.methods)
            if kind == "ICALL" and cls is None:
                raise Mismatch(f"no class {cls_name}")
            if kind == "ICALL" or declared:
                self.find_method(cls, Signature(sig.static, sig.type, name, sig.params))
            self.check_call(sig, args[2])
            if self.icalls is not None and sig.name not in self.icalls:
                raise Mismatch(f"UnityPlayer.dll does not name {sig.name}")
            return
        if args[1] not in classes:
            raise Mismatch(f"{args[1]} is not declared with SC_CLASS in this file")
        cls = classes[args[1]]
        if cls is None:
            return  # reported at the class
        sig = parse_signature(literal(args[2]))
        if kind == "CLASS_OF_FIELD":
            classes[args[0]] = None
            self.find_field(cls, sig)
            classes[args[0]] = self.types.cls(sig.type)
            if classes[args[0]] is None:
                raise Mismatch(f"no class {sig.type}")
        elif kind == "FIELD":
            if sig.params is not None:
                raise Mismatch("a field has no parameter list")
            self.find_field(cls, sig)
            self.types.fits(cpp_type(args[3]), sig.type)
        else:
            if sig.params is None:
                raise Mismatch("a method needs a parameter list")
            method, _ = self.find_method(cls, sig)
            text = method.text
            if kind == "VIRTUAL" and not re.search(r"\b(virtual|abstract|override)\b", text) and cls.kind != "interface":
                raise Mismatch(f"{sig.name} is not virtual, use SC_METHOD")
            if kind == "METHOD" and method.rva < 0:
                raise Mismatch(f"{sig.name} is abstract, use SC_VIRTUAL")
            self.check_call(sig, ",".join(args[3:]))

    def file(self, path, text, kinds):
        text = strip_comments(text)
        classes = {}
        for m in MACRO.finditer(text):
            kind = m.group(2)
            if (kind == "VALUE_TYPE") != (kinds == "structs"):
                continue
            line = text.count("\n", 0, m.start()) + 1
            args = []
            try:
                args = arguments(text, m.end())
                need = {"CLASS": 3, "CLASS_OF_FIELD": 3, "ICALL": 3, "ENGINE_ICALL": 3, "ENUM": 3, "VALUE_TYPE": 3}.get(kind, 4)
                if len(args) < need:
                    raise Mismatch(f"{need} arguments expected")
                self.result.count += 1
                if kind in ("ICALL", "ENGINE_ICALL"):
                    args = args[:2] + [", ".join(args[2:])]
                if kind == "VALUE_TYPE":
                    self.value_type(args)
                else:
                    self.binding(kind, args, classes)
            except Mismatch as e:
                self.result.errors.append(f"{path}:{line}: {args[0] if args else kind}: {e}")


def check_sources(sources, dump, icalls=None):
    checker = Checker(dump, icalls)
    for kinds in ("structs", "bindings"):
        for path, text in sources:
            checker.file(path, text, kinds)
    checker.result.notes = sorted(checker.notes)
    return checker.result


def engine_strings(game):
    """The names of internal calls in UnityPlayer.dll; None when the game is not there."""
    path = os.path.join(game, "UnityPlayer.dll")
    if not os.path.isfile(path):
        return None
    with open(path, "rb") as f:
        data = f.read()
    return {m.group(1).decode() for m in re.finditer(rb"([A-Za-z_][\w./]*::[\w.]+)\0", data)}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("files", nargs="*")
    p.add_argument("--dump", default=os.environ.get("SC_DUMP", d.DEFAULT_DUMP))
    p.add_argument("--game", default=os.environ.get("SC_GAME", DEFAULT_GAME))
    p.add_argument("--skip-without-dump", action="store_true", help=f"exit code {NO_DUMP} instead of 1")
    p.add_argument("--quiet", action="store_true", help="no notes")
    a = p.parse_args()
    if not os.path.isfile(a.dump):
        print(f"check_bindings: no dump at {a.dump}")
        return NO_DUMP if a.skip_without_dump else 1
    files = a.files or sorted(f for ext in ("h", "cpp") for f in
                              glob.glob(os.path.join(ROOT, "src", "**", "*." + ext), recursive=True))
    if not a.files:
        files.append(os.path.join(ROOT, "tests", "example_feature.cpp"))
    # The struct declarations of types.h are needed for any single file too.
    types = os.path.join(ROOT, "src", "core", "types.h")
    if a.files and os.path.isfile(types):
        files = [types] + files
    sources = []
    for path in files:
        with open(path, encoding="utf-8") as f:
            sources.append((os.path.relpath(path, ROOT) if os.path.abspath(path).startswith(ROOT) else path, f.read()))
    result = check_sources(sources, d.load(a.dump, d.default_cache_dir()), engine_strings(a.game))
    if not a.quiet:
        for n in result.notes:
            print("note:", n)
    for e in result.errors:
        print(e)
    print(f"check_bindings: {result.count} bindings in {len(sources)} files, {len(result.errors)} wrong")
    return 1 if result.errors else 0


if __name__ == "__main__":
    sys.exit(main())
