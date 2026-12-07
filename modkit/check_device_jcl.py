#!/usr/bin/env python3
"""check_device_jcl.py - every java.* / javax.* class, method and field the compiled
classes refer to must exist in the head unit's own class library.

The HMI runs IBM J9 with -jcl:foun11 (Foundation 1.1, see lsd.jxe), not a full Java 1.4
library: String.split, for one, is missing there (NoSuchMethodError on the A6, tel13,
2026-12-02). ECJ compiles against whatever library it is given and does not notice.

The unit's library classes come with the stock classes extracted from its lsd.jar
(<stock>/java/..., dated 2007). They are only read with javap, by file path: javap
-cp would take java.* from the JDK running it.

Usage: check_device_jcl.py <stock-classes-dir> <compiled-classes-dir>
Exit 0 when everything is there, 1 with a list of what is missing.
"""
import os
import re
import subprocess
import sys

STOCK, OUT = sys.argv[1], sys.argv[2]
LIB_PREFIXES = ("java/", "javax/")

_members = {}


def javap(args):
    return subprocess.run(["javap"] + args, capture_output=True, text=True).stdout


def library_class(name):
    """Members of a library class: (super, interfaces, {name+descriptor}), None if absent."""
    if name in _members:
        return _members[name]
    path = os.path.join(STOCK, name + ".class")
    if not os.path.isfile(path):
        _members[name] = None
        return None
    out = javap(["-p", "-s", path])
    sup, ifaces, members = None, [], set()
    header = re.search(r"^(?:[\w ]*?)(?:class|interface) (\S+)(?: extends ([^{]+?))?(?: implements ([^{]+?))? \{", out, re.M)
    if header:
        is_interface = " interface " in " " + header.group(0)
        ext = [x.strip().replace(".", "/") for x in (header.group(2) or "").split(",") if x.strip()]
        imp = [x.strip().replace(".", "/") for x in (header.group(3) or "").split(",") if x.strip()]
        if is_interface:
            ifaces = ext
        else:
            sup = ext[0] if ext else ("java/lang/Object" if name != "java/lang/Object" else None)
            ifaces = imp
    simple = name.split("/")[-1]
    lines = out.splitlines()
    for i, line in enumerate(lines):
        m = re.match(r"\s+descriptor: (\S+)", line)
        if not m:
            continue
        decl = lines[i - 1].strip()
        if "(" in decl:
            n = decl[:decl.index("(")].split()[-1]
            n = "<init>" if n == name.replace("/", ".") or n == simple else n
        elif decl.startswith("static {}"):
            n = "<clinit>"
        else:
            n = decl.rstrip(";").split()[-1]
        members.add(n + ":" + m.group(1))
    _members[name] = (sup, ifaces, members)
    return _members[name]


def has_member(cls, key, seen=None):
    seen = seen or set()
    if cls in seen:
        return False
    seen.add(cls)
    info = library_class(cls)
    if info is None:
        return False
    sup, ifaces, members = info
    if key in members:
        return True
    for c in ([sup] if sup else []) + ifaces:
        if has_member(c, key, seen):
            return True
    return False


missing = {}
checked = 0
for root, _, files in os.walk(OUT):
    for f in files:
        if not f.endswith(".class"):
            continue
        cls = os.path.relpath(os.path.join(root, f), OUT)[:-6]
        for line in javap(["-v", os.path.join(root, f)]).splitlines():
            m = re.match(r"\s+#\d+ = (Methodref|InterfaceMethodref|Fieldref|Class)\s+\S+\s+// (.*)$", line)
            if not m:
                continue
            kind, ref = m.group(1), m.group(2).strip().strip('"')
            if kind == "Class":
                target = ref.lstrip("[")
                if target.startswith("L"):
                    target = target[1:].rstrip(";")
                if target.startswith(LIB_PREFIXES):
                    checked += 1
                    if library_class(target) is None:
                        missing.setdefault("class " + target, set()).add(cls)
                continue
            owner, rest = ref.split(".", 1)
            if not owner.startswith(LIB_PREFIXES):
                continue
            name, desc = rest.split(":", 1)
            name = name.strip('"')
            checked += 1
            if not has_member(owner, name + ":" + desc):
                missing.setdefault(owner.replace("/", ".") + "." + name + " " + desc, set()).add(cls)

if missing:
    print("error: not in the head unit's class library (J9 Foundation 1.1):", file=sys.stderr)
    for k in sorted(missing):
        print("  %s  <- %s" % (k, ", ".join(sorted(missing[k]))), file=sys.stderr)
    sys.exit(1)
print("  device class library: %d java.*/javax.* references, all present" % checked)
