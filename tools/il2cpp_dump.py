"""Reads an Il2CppDumper dump.cs into classes with their methods and fields.

Used by check_bindings.py (the strict comparison) and dump_query.py (looking things up while writing a
feature). The dump itself is made from the game and is never committed.

dump.cs prints type names without their namespace, so every type here keeps the short spelling, and
Dump.full_names maps a short name back to the full ones.
"""
import os
import pickle
import re
from dataclasses import dataclass, field

DEFAULT_DUMP = r"H:\code projects\sotf-dlssg\.work\dump\dump.cs"
CACHE_VERSION = 7

# C# keywords as dump.cs prints them, and the full names the il2cpp runtime gives.
KEYWORDS = {
    "void": "System.Void", "bool": "System.Boolean", "byte": "System.Byte", "sbyte": "System.SByte",
    "short": "System.Int16", "ushort": "System.UInt16", "int": "System.Int32", "uint": "System.UInt32",
    "long": "System.Int64", "ulong": "System.UInt64", "float": "System.Single", "double": "System.Double",
    "char": "System.Char", "string": "System.String", "object": "System.Object", "decimal": "System.Decimal",
    "IntPtr": "System.IntPtr", "UIntPtr": "System.UIntPtr",
}

MODIFIERS = {"public", "private", "protected", "internal", "static", "readonly", "const", "virtual", "override",
             "sealed", "abstract", "extern", "new", "unsafe", "volatile"}


@dataclass
class Method:
    name: str
    returns: str
    params: list           # short type names, "X&" for ref/in/out
    static: bool
    rva: int
    line: int
    text: str
    attributes: list = field(default_factory=list)


@dataclass
class Field:
    name: str
    type: str
    static: bool
    const: bool
    offset: int            # -1 for a constant
    line: int
    text: str
    value: str = ""


@dataclass
class Class:
    ns: str
    name: str              # "Outer.Inner" for a nested class
    kind: str              # class, struct, enum, interface
    bases: list
    line: int
    image: str = ""
    methods: list = field(default_factory=list)
    fields: list = field(default_factory=list)
    generics: list = field(default_factory=list)   # ["T"] for List<T>

    @property
    def full(self):
        return (self.ns + "." if self.ns else "") + self.name


@dataclass
class Dump:
    classes: list = field(default_factory=list)
    by_full: dict = field(default_factory=dict)    # "Ns.Outer.Inner" -> [Class]; nested classes have no namespace
    by_short: dict = field(default_factory=dict)   # "Outer.Inner" -> [Class]

    def find(self, ns, name):
        """The class ns.name. A nested one is found through its outermost class, whose namespace it shares."""
        outer = name.split(".")[0]
        if outer != name:
            tops = self.find(ns, outer)
            return [c for c in self.by_short.get(name, []) if any(t.image == c.image for t in tops)]
        return [c for c in self.by_short.get(name, []) if c.ns == ns]

    def namespace_of(self, cls):
        if cls.ns or "." not in cls.name:
            return cls.ns
        for top in self.by_short.get(cls.name.split(".")[0], []):
            if top.image == cls.image:
                return top.ns
        return ""

    def find_full(self, full):
        """The classes a full name stands for, wherever its namespace ends."""
        parts = full.split(".")
        out = []
        for i in range(len(parts)):
            out += self.find(".".join(parts[:i]), ".".join(parts[i:]))
        return out

    def full_names(self, short):
        """Every full name a short type name of dump.cs can stand for."""
        if short in KEYWORDS:
            return [KEYWORDS[short]]
        out = []
        for c in self.by_short.get(short, []):
            ns = self.namespace_of(c)
            out.append((ns + "." if ns else "") + c.name)
        # System.Object and its like are printed as keywords, so the plain name means the other class.
        return sorted(set(out) - set(KEYWORDS.values()))

    def base_of(self, cls):
        """The base class, or None. The base's short name is looked up in the same way as a type."""
        for b in cls.bases[:1]:
            found = [c for c in self.by_short.get(strip_generic(b), []) if c.kind == "class"]
            same = [c for c in found if c.image == cls.image]
            if same or found:
                return (same or found)[0]
        return None


def strip_generic(name):
    """'List<int>' and 'List<T>' -> 'List`1', the name the runtime gives the class. Compiler-made names such as
    'Outer.<Run>d__5' keep their brackets."""
    if not name.endswith(">") or name.startswith("<") or ".<" in name:
        return name
    head, _, args = name[:-1].partition("<")
    return f"{head}`{len(split_top(args))}"


def split_top(text, sep=","):
    """Splits at sep outside of <>, () and []."""
    out, depth, cur = [], 0, ""
    for ch in text:
        if ch in "<([":
            depth += 1
        elif ch in ">)]":
            depth -= 1
        if ch == sep and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur)
    return [s.strip() for s in out]


def _type_and_name(text):
    """'Dictionary<int, X> name' -> ('Dictionary<int, X>', 'name'). Compiler-made names may hold <> themselves."""
    depth = 0
    for i, ch in enumerate(text):
        if ch in "<([":
            depth += 1
        elif ch in ">)]":
            depth -= 1
        elif ch == " " and depth == 0:
            return text[:i], text[i + 1:].strip()
    return text, ""


def _strip_modifiers(text):
    mods = set()
    while True:
        word, _, rest = text.partition(" ")
        if word not in MODIFIERS:
            return mods, text
        mods.add(word)
        text = rest


CLASS_RE = re.compile(r"^(?:(?:public|private|protected|internal|static|sealed|abstract|readonly|ref) )*"
                      r"(class|struct|enum|interface) (.+?)(?: : (.+?))? // TypeDefIndex: (\d+)$")
OFFSET_RE = re.compile(r"; // (0x[0-9A-F]+)$")
RVA_RE = re.compile(r"// RVA: (0x[0-9A-F]+|-1) ")


def _param_type(text):
    text = re.sub(r"^\[[^\]]*\] ?", "", text.strip())
    text = text.split(" = ")[0].strip()
    ref = False
    while True:
        word, _, rest = text.partition(" ")
        if word in ("ref", "out", "in"):
            ref = True
        elif word not in ("params", "this"):
            break
        text = rest
    kind, _ = _type_and_name(text)
    return kind + ("&" if ref else "")


def parse(lines):
    dump = Dump()
    images = []
    ns, cls, section, rva, attributes = "", None, "", -1, []
    for number, raw in enumerate(lines, 1):
        line = raw.rstrip("\r\n")
        if cls is None:
            if line.startswith("// Image "):
                m = re.match(r"// Image \d+: (.+) - (\d+)$", line)
                if m:
                    images.append((int(m.group(2)), m.group(1)))
            elif line.startswith("// Namespace: "):
                ns = line[14:].strip()
            elif line.endswith(tuple("0123456789")) and "// TypeDefIndex: " in line:
                m = CLASS_RE.match(line)
                if not m:
                    continue
                kind, name, bases, index = m.groups()
                cls = Class(ns, strip_generic(name), kind, split_top(bases) if bases else [], number)
                if cls.name != name:
                    cls.generics = split_top(name[name.index("<") + 1:-1])
                for first, image in images:
                    if int(index) >= first:
                        cls.image = image
                section, rva, attributes = "", -1, []
            continue
        if line in ("}", "{}"):
            dump.classes.append(cls)
            cls = None
            continue
        text = line.strip()
        if not text or text == "{":
            continue
        if text.startswith("// "):
            if text.startswith("// RVA: "):
                m = RVA_RE.match(text)
                rva = int(m.group(1), 16) if m and m.group(1) != "-1" else -1
            elif text in ("// Fields", "// Properties", "// Methods"):
                section = text[3:]
            continue
        if text.startswith("["):
            attributes.append(text)
            continue
        if text.startswith(("/*", "|", "*/")):
            continue
        if section == "Fields":
            mods, rest = _strip_modifiers(text)
            m = OFFSET_RE.search(rest)
            offset = int(m.group(1), 16) if m else -1
            body = rest[:m.start()] if m else rest.rstrip(";")
            body, _, value = body.partition(" = ")
            kind, name = _type_and_name(body)
            const = "const" in mods
            cls.fields.append(Field(name, kind, "static" in mods or const, const, offset, number, text, value))
            attributes = []
        elif section == "Methods" and "(" in text:
            mods, rest = _strip_modifiers(text)
            kind, tail = _type_and_name(rest)
            if kind in ("ref",):
                kind, tail = _type_and_name(tail)
                kind += "&"
            # The parameter list opens at the "(" that the last ")" closes.
            end = tail.rfind(")")
            depth, start = 0, -1
            for i in range(end, -1, -1):
                depth += (tail[i] == ")") - (tail[i] == "(")
                if depth == 0:
                    start = i
                    break
            name = tail[:start]
            # Decimal commas in default values ("= 0,5") come from the dumper's locale.
            args = re.sub(r"(= -?\d+),(\d+)", r"\1.\2", tail[start + 1:end])
            cls.methods.append(Method(name, kind, [_param_type(p) for p in split_top(args)], "static" in mods, rva,
                                      number, text, attributes))
            rva, attributes = -1, []
        else:
            attributes = []
    for c in dump.classes:
        dump.by_short.setdefault(c.name, []).append(c)
        dump.by_full.setdefault(c.full, []).append(c)
    return dump


def load(path=DEFAULT_DUMP, cache_dir=None):
    """Parses path, or takes the parsed form from cache_dir when the dump has not changed."""
    stat = os.stat(path)
    key = (CACHE_VERSION, stat.st_size, stat.st_mtime_ns)
    cache = os.path.join(cache_dir, "il2cpp-dump.pickle") if cache_dir else None
    if cache and os.path.exists(cache):
        try:
            with open(cache, "rb") as f:
                if pickle.load(f) == key:
                    return pickle.load(f)
        except Exception:  # an old or broken cache is only slower, never wrong
            pass
    with open(path, encoding="utf-8", errors="replace") as f:
        dump = parse(f)
    if cache:
        os.makedirs(cache_dir, exist_ok=True)
        with open(cache, "wb") as f:
            pickle.dump(key, f)
            pickle.dump(dump, f, protocol=pickle.HIGHEST_PROTOCOL)
    return dump


def default_cache_dir():
    return os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), ".work", "cache")
