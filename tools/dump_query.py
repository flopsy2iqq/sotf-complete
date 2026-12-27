"""Looks a class up in the game's dump and prints it as binding lines, ready to paste into a feature.

    python tools/dump_query.py LocalPlayer                 the whole class
    python tools/dump_query.py LocalPlayer Water           only members whose text matches a regular expression
    python tools/dump_query.py --search "Shutter"          class names that match
    python tools/dump_query.py --uses ShutterControl       members of any class whose type is this class

Every member is printed with the full type names the runtime uses. "?" marks a short name that several
namespaces share: choose the right one, check_bindings.py then accepts any of them that exists.
"""
import argparse
import re
import sys

import il2cpp_dump as d


def full(dump, short):
    """The runtime's spelling of a dump type."""
    if short.endswith("&"):
        return full(dump, short[:-1]) + "&"
    m = re.match(r"^(.*?)((?:\[,*\])+)$", short)
    if m:
        return full(dump, m.group(1)) + m.group(2)
    m = re.match(r"^([^<]+)<(.*)>$", short)
    if m:
        args = ", ".join(full(dump, a) for a in d.split_top(m.group(2)))
        generic = full(dump, d.strip_generic(short))
        return re.sub(r"`\d+", "", generic) + "<" + args + ">"
    names = dump.full_names(short)
    if not names:
        return short
    unity = [n for n in names if n.startswith("UnityEngine.") and n.count(".") == 1]
    return names[0] if len(names) == 1 else unity[0] if len(unity) == 1 else "?".join(names)


def show(dump, cls, pattern):
    ns = dump.namespace_of(cls)
    bases = " : " + ", ".join(cls.bases) if cls.bases else ""
    print(f"// {cls.kind} {ns + '.' if ns else ''}{cls.name}{bases}   [{cls.image}, line {cls.line}]")
    print(f'SC_CLASS({cls.name.replace(".", "_")}, "{ns}", "{cls.name}");')
    for f in cls.fields:
        text = f"{'static ' if f.static and not f.const else ''}{full(dump, f.type)} {f.name}"
        if f.const:
            text = f"const {text} = {f.value}"
        if not pattern or re.search(pattern, text):
            print(f"  F  {text}" + ("" if f.const else f"   // 0x{f.offset:X}"))
    for m in cls.methods:
        text = f"{'static ' if m.static else ''}{full(dump, m.returns)} {m.name}(" + ", ".join(
            full(dump, p) for p in m.params) + ")"
        if not pattern or re.search(pattern, text):
            print(f"  M  {text}   // RVA 0x{m.rva:X}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("name")
    p.add_argument("pattern", nargs="?")
    p.add_argument("--search", action="store_true")
    p.add_argument("--uses", action="store_true")
    p.add_argument("--dump", default=d.DEFAULT_DUMP)
    a = p.parse_args()
    dump = d.load(a.dump, d.default_cache_dir())
    if a.search:
        for c in dump.classes:
            if re.search(a.name, c.name):
                print(f"{c.kind} {dump.namespace_of(c)}.{c.name} : {', '.join(c.bases)}   [{c.image}, line {c.line}]")
        return 0
    if a.uses:
        want = re.compile(r"(?<![\w.])" + re.escape(a.name) + r"(?![\w.])")
        for c in dump.classes:
            for f in c.fields:
                if want.search(f.type):
                    print(f"{c.full}: F {'static ' if f.static else ''}{f.type} {f.name}")
            for m in c.methods:
                if want.search(m.returns + " " + " ".join(m.params)):
                    print(f"{c.full}: M {'static ' if m.static else ''}{m.returns} {m.name}({', '.join(m.params)})")
        return 0
    found = dump.by_short.get(a.name, []) or dump.find_full(a.name) or \
        [c for c in dump.classes if re.sub(r"`\d+", "", c.name) == a.name]
    if not found:
        print(f"no class {a.name}; try --search", file=sys.stderr)
        return 1
    for c in found:
        show(dump, c, a.pattern)
    return 0


if __name__ == "__main__":
    sys.exit(main())
