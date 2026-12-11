#!/usr/bin/env python3
"""felucca-3ds-kit: turn a Felucca-based fork's firmware/src into a 3DS unity file.

    gen_unity.py <fork>/firmware/src <build-dir> [--glue FILE] [--boot FILE] [--usb FILE] [--patches FILE]
                 [--unity NAME] [--keep-main]

  --unity NAME   the fork's one-unit file (default felucca.c; Tonitor: tonitor.c)
  --keep-main    keep the fork's main.c in the build (it holds code the rest needs,
                 e.g. Tonitor's flash/session glue) and append the kit core, boot
                 file and glue after it instead of replacing it. No felucca_init()
                 is extracted; the port's boot file calls the fork's own init
                 steps, and fm1_cstart/fm1_main simply never run.

What it does (the fork's tree is never modified):

1. Mirrors firmware/src into <build>/fw/, rewriting relative HAL includes
   (#include "../hal/fm1_x.h" -> #include "fm1_x.h") so the kit's 3DS HAL
   (kit/hal3ds) shadows the FM-1 one. This is SLOOP 3DS port patch P1,
   applied automatically to every fork: a relative include that reaches the
   FM-1 header pulls in FM-1 addresses (e.g. the 0x0200xxxx XIP window) that
   are unmapped on the 3DS and crash on real hardware.
2. Reads the fork's own felucca.c (its include list, order and flag defaults)
   and writes <build>/fel_unity.c with exactly three substitutions:
       #include "lcd.c"  -> #include "fel_lcd.inc"   (RAM framebuffer)
       #include "usb*.c" -> #include "fel_usb.inc"   (usb.c, usb_app.c, usb_app8.c:
                                                     no USB device on 3DS)
       #include "main.c" -> the fork's felucca_init() (cut out of its main.c)
                            + fel_core.inc + the boot file + the glue
3. Finds the fork's boot-logo call (the call right after lcd_init() in
   fm1_main: SLOOP sloop_splash, Hortator draw_boot_title) -> FEL_SPLASH().
4. Applies the port's patch file (--patches) to the MIRROR in build/fw:
   exact-text replacements, each of which must match exactly once, so an
   upstream change that invalidates a patch fails the build instead of
   silently compiling something else. Format:
       @@ enc.c
       <<<<
       old text (one or more lines)
       ====
       new text
       >>>>

It fails loudly if the fork's felucca.c no longer has those three includes or
its main.c has no felucca_init(): those are the points where a fork has
diverged enough to need a hand-written port file.
"""
import os
import re
import sys

HAL_REL = re.compile(r'(#\s*include\s*")(?:\.\./)+hal/([^"]+")')


def die(msg):
    sys.stderr.write("gen_unity: " + msg + "\n")
    sys.exit(1)


def read(path):
    with open(path, "r", encoding="utf-8", errors="surrogateescape") as f:
        return f.read()


def write_if_changed(path, text):
    """Keep timestamps stable so make only rebuilds what changed."""
    if os.path.exists(path) and read(path) == text:
        return False
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="\n") as f:
        f.write(text)
    return True


def mirror(src, dst, rel=""):
    """firmware/src -> build/fw, subfolders too (CoralFlower's flora/: the unity file includes "flora/flora.c")."""
    os.makedirs(dst, exist_ok=True)
    patched = []
    for name in sorted(os.listdir(src)):
        p = os.path.join(src, name)
        if os.path.isdir(p):
            patched += mirror(p, os.path.join(dst, name), rel + name + "/")
            continue
        if not name.endswith((".c", ".h", ".inc")):
            continue
        text = read(p)
        new = HAL_REL.sub(r"\1\2", text)
        if new != text:
            patched.append(rel + name)
        write_if_changed(os.path.join(dst, name), new)
    return patched


def apply_patches(fw, path):
    """Apply a port's exact-text patches to the mirrored sources in fw/."""
    text = read(path)
    blocks = re.findall(r"^@@ (\S+)\n<<<<\n(.*?)\n====\n(.*?)\n?>>>>$", text, re.S | re.M)
    if not blocks and text.strip():
        die("%s: no patches parsed (format: @@ file / <<<< / ==== / >>>>)" % path)
    done = []
    for name, old, new in blocks:
        target = os.path.join(fw, name)
        if not os.path.isfile(target):
            die("patch: %s not in firmware/src" % name)
        src = read(target)
        n = src.count(old)
        if n != 1:
            die("patch for %s matched %d times (needs exactly 1): upstream changed, update %s"
                % (name, n, os.path.basename(path)))
        write_if_changed(target, src.replace(old, new))
        done.append(name)
    return done


def extract_function(text, name):
    """Return the full definition of function `name` (signature to closing brace)."""
    m = re.search(r"^[^\n;{}]*\b" + re.escape(name) + r"\s*\(\s*void\s*\)\s*\{", text, re.M)
    if not m:
        return None
    i = m.end() - 1  # at '{'
    depth = 0
    in_str = in_chr = in_line = in_block = False
    j = i
    while j < len(text):
        c = text[j]
        n2 = text[j:j + 2]
        if in_line:
            if c == "\n":
                in_line = False
        elif in_block:
            if n2 == "*/":
                in_block = False
                j += 1
        elif in_str:
            if c == "\\":
                j += 1
            elif c == '"':
                in_str = False
        elif in_chr:
            if c == "\\":
                j += 1
            elif c == "'":
                in_chr = False
        else:
            if n2 == "//":
                in_line = True
            elif n2 == "/*":
                in_block = True
                j += 1
            elif c == '"':
                in_str = True
            elif c == "'":
                in_chr = True
            elif c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    return text[m.start():j + 1]
        j += 1
    return None


def main(argv):
    if len(argv) < 3:
        die("usage: gen_unity.py <fork>/firmware/src <build-dir> [--glue FILE]")
    src, build = argv[1], argv[2]
    def opt(flag, default):
        return argv[argv.index(flag) + 1] if flag in argv else default
    glue = opt("--glue", "fel_glue.inc")
    boot = opt("--boot", "fel_boot.inc")
    usb = opt("--usb", "fel_usb.inc")
    unity = opt("--unity", "felucca.c")
    keep_main = "--keep-main" in argv
    patches = opt("--patches", "")
    if not os.path.isfile(os.path.join(src, unity)):
        die("%s has no %s: not a Felucca-based firmware tree (or pass --unity)" % (src, unity))

    fw = os.path.join(build, "fw")
    patched = mirror(src, fw)
    port_patched = apply_patches(fw, patches) if patches else []

    felucca = read(os.path.join(fw, unity))
    main_c = read(os.path.join(fw, "main.c"))

    init = "" if keep_main else extract_function(main_c, "felucca_init")
    if init is None:
        die("main.c has no felucca_init(void): use --keep-main and a port boot file (see README)")

    m = re.search(r"\blcd_init\s*\(\s*\)\s*;\s*(?:/\*.*?\*/\s*)?(\w+)\s*\(\s*\)\s*;", main_c, re.S)
    splash = m.group(1) if m and m.group(1) not in ("if", "while", "for", "return") else None

    tail = ("#include \"fel_core.inc\"\n" + "#include \"%s\"\n" % boot + "#include \"%s\"" % glue)
    subs = {
        "lcd.c": '#include "fel_lcd.inc"   /* kit: lcd.c -> RAM framebuffer */ ',
        "usb.c": '#include "' + usb + '"   /* kit: %s -> stub (no USB device on 3DS) */ ',
        "main.c": ("/* kit: the fork's main.c kept (--keep-main), then the 3DS boot */\n"
                   + "#include \"main.c\"\n"
                   + ("#define FEL_PORT_FAULT 1   /* main.c defines fm1_fault */\n"
                      if re.search(r"^\s*(static\s+)?void\s+fm1_fault\s*\(", main_c, re.M) else "")
                   + tail) if keep_main else
                  ("/* kit: main.c -> the fork's felucca_init + the 3DS boot */\n" + init + "\n" + tail),
    }
    seen = set()
    out = []
    for line in felucca.splitlines():
        mm = re.match(r'\s*#\s*include\s*"([^"]+)"', line)
        key = mm.group(1) if mm else None
        # Replace only the #include itself and keep the rest of the line: a
        # trailing comment may open a /* ... */ that continues on the next line.
        rest = line[mm.end():] if mm else ""
        if key and re.fullmatch(r"usb\w*\.c", key):     # usb.c / usb_app.c / usb_app8.c ...
            out.append(subs["usb.c"] % key + rest)
            seen.add("usb.c")
        elif key == "lcd.c":
            out.append(subs[key] + rest)
            seen.add(key)
        elif key == "main.c":
            out.append(subs[key] + "\n" + rest if rest.strip() else subs[key])
            seen.add(key)
        else:
            out.append(line)
    missing = [k for k in subs if k not in seen]
    if missing:
        die("felucca.c no longer includes %s: write a port file by hand (see README)"
            % ", ".join(missing))

    head = [
        "/* GENERATED by felucca-3ds-kit/kit/tools/gen_unity.py -- do not edit.",
        " * Source: %s" % os.path.abspath(src).replace("\\", "/"),
        " * HAL includes rewritten in: %s" % (", ".join(patched) or "(none)"),
        " * Port patches applied to: %s" % (", ".join(port_patched) or "(none)"),
        " */",
        '#include "fel_prelude.h"',
    ]
    if splash:
        head.append("#ifndef FEL_SPLASH\n#define FEL_SPLASH() %s()\n#endif" % splash)
    text = "\n".join(head + out) + "\n"
    write_if_changed(os.path.join(build, "fel_unity.c"), text)
    print("gen_unity: ok (splash: %s; HAL includes rewritten: %s; port patches: %s)"
          % (splash or "none", ", ".join(patched) or "none", ", ".join(port_patched) or "none"))


if __name__ == "__main__":
    main(sys.argv)
