#!/usr/bin/env python3
"""Build sekwenz: its tests on this computer, the pack for the unit, and the simulator for the browser.

  python3 build.py setup    fetch open-field, open-xy and the Blackfin tools into vendor/ (once)
  python3 build.py test     build the tests for this computer and run them
  python3 build.py pack     build out/sekwenz.pack, the file for the unit, and out/sekwenz-plain.pack (README.md)
  python3 build.py sim      build out/sim/, the simulator (then: python3 build.py serve)
  python3 build.py serve    serve out/sim/ on http://localhost:8377
  python3 build.py echo     build open-field's own example `echo`, to prove the tools
  python3 build.py all      test, pack and sim

Needs Python 3.11 or later. `test` needs clang++ and zlib; `sim` needs a clang that can make wasm32 and wasm-ld
(Homebrew: llvm and lld). Nothing here touches a unit: the pack goes onto it through open-field's install page.
A build on this computer says nothing of how the pack behaves on the unit.
"""
import glob
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
VENDOR = os.path.join(HERE, "vendor")
FIELD = os.path.join(VENDOR, "open-field")
XY = os.path.join(VENDOR, "open-xy")
BUILD = os.path.join(HERE, "build")
OUT = os.path.join(HERE, "out")

# What the pack is built against. A newer open-field may move the interface: change these on purpose, not by chance.
FIELD_URL, FIELD_COMMIT = "https://github.com/lap0573/open-field.git", "afed89716566089e00dffc61f24755373676d364"
XY_URL, XY_COMMIT = "https://github.com/etcetc000/open-xy", "9a6b1b8a7fb5d1b06f00ab2bf2955ffb48f3e765"
PROFILE = "profiles/op1f-1.7.3.json"
PACK_ROOM = 0x1f0000                    # what a pack's code, data and zeroed data may take, linker/op1f-1.7.3-pack.ld

CORE = sorted(glob.glob(os.path.join(HERE, "src", "core", "*.cpp")))
UI = sorted(glob.glob(os.path.join(HERE, "src", "ui", "*.cpp")))
SIM_PORT = 8377


def say(text):
    print(text, flush=True)


def run(command, cwd=HERE, quiet=False):
    if not quiet:
        say("  " + " ".join(os.path.relpath(c, cwd) if os.path.isabs(c) and c.startswith(HERE) else c for c in command))
    done = subprocess.run(command, cwd=cwd, capture_output=True, text=True)
    if done.returncode:
        sys.stdout.write(done.stdout)
        sys.stderr.write(done.stderr)
        raise SystemExit("failed: %s" % " ".join(command[:3]))
    return done.stdout + done.stderr


def python():
    return [sys.executable, "-I"]


def need_vendor():
    if not os.path.isfile(os.path.join(FIELD, "tools", "pack_build.py")):
        raise SystemExit("vendor/open-field is not there: run `python3 build.py setup` first")


def tool(name):
    path = os.path.join(XY, "local", "toolchain", "bin", name)
    if not os.path.isfile(path):
        raise SystemExit("the Blackfin tool %s is not there: run `python3 build.py setup` first" % name)
    return path


def first_of(names, what):
    for name in names:
        path = name if os.path.isabs(name) else shutil.which(name)
        if path and os.path.isfile(path):
            return path
    raise SystemExit("%s was not found (looked for: %s)" % (what, ", ".join(names)))


# ---------------------------------------------------------------- setup

def checkout(url, commit, where):
    if not os.path.isdir(os.path.join(where, ".git")):
        os.makedirs(VENDOR, exist_ok=True)
        run(["git", "clone", url, where])
    run(["git", "-C", where, "fetch", "--quiet", "origin"], quiet=True)
    run(["git", "-C", where, "checkout", "--quiet", commit])
    say("  %s at %s" % (os.path.relpath(where, HERE), commit[:12]))


def cmd_setup():
    say("setup: open-field and open-xy into vendor/ (kept out of this repository)")
    checkout(FIELD_URL, FIELD_COMMIT, FIELD)
    checkout(XY_URL, XY_COMMIT, XY)
    link = os.path.join(FIELD, "open-xy")       # open-field's tools look for the Blackfin tools in open-xy/ at its root
    if not os.path.exists(link):
        os.symlink(os.path.join("..", "open-xy"), link)
    if not os.path.isfile(os.path.join(XY, "local", "toolchain", "bin", "bfin-elf-g++")):
        say("setup: the Blackfin tools (open-xy's own fetch)")
        sys.stdout.write(run(python() + ["sdk.py", "toolchain", "fetch"], cwd=XY))
    say("setup: done")


# ---------------------------------------------------------------- the tests on this computer

def font(out_dir):
    """The base's own letters (open-field, MIT), taken from its source at build time and never kept here."""
    need_vendor()
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, "font.inc")
    run(python() + [os.path.join(HERE, "host", "font.py"), os.path.join(FIELD, "module", "build_r6b_paint.cpp"), out], quiet=True)
    return out


def cmd_test():
    say("test: the core and the screens, on this computer")
    out = os.path.join(BUILD, "host")
    font(out)
    binary = os.path.join(out, "tests")
    sources = CORE + UI + [os.path.join(HERE, "host", name) for name in ("port_host.cpp", "test_main.cpp", "test_core.cpp", "test_ui.cpp")]
    run(["clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
         "-I" + os.path.join(HERE, "host"), "-I" + out, "-I" + HERE] + sources + ["-lz", "-o", binary], quiet=True)
    done = subprocess.run([binary], cwd=HERE, capture_output=True, text=True)
    sys.stdout.write(done.stdout)
    sys.stderr.write(done.stderr)
    if done.returncode:
        raise SystemExit("test: FAILED")
    say("test: passed (on this computer; the unit is another matter). Pictures of the screens: build/host/screens/")


# ---------------------------------------------------------------- the pack

def undefined_names(objects):
    """What the objects want and none of them has. The pack is linked with every unknown name let through, so a
    forgotten function would only show on the unit: it is refused here."""
    wanted, have = set(), set()
    for obj in objects:
        for line in run([tool("bfin-elf-objdump"), "-t", obj], quiet=True).splitlines():
            parts = line.split()
            if len(parts) < 4 or not parts[0].isalnum() or len(parts[0]) != 8:
                continue
            name = parts[-1]
            if "*UND*" in parts:
                wanted.add(name)
            elif parts[1] in ("g", "w") or (len(parts) > 2 and parts[2] in ("F", "O") and parts[1] == "g"):
                have.add(name)
    return sorted(wanted - have)


def sections(elf):
    sizes = {}
    for line in run([tool("bfin-elf-objdump"), "-h", elf], quiet=True).splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[0].isdigit() and parts[1] in (".text", ".rodata", ".data", ".bss"):
            sizes[parts[1]] = int(parts[2], 16)
    return sizes


def build_pack(file_name, plain):
    """One pack file from recipe.json. `plain`: without the lock layer, for a base before 47 (see README.md)."""
    work = os.path.join(BUILD, "pack-plain" if plain else "pack")
    objects_dir = os.path.join(work, "obj")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(objects_dir)
    with open(os.path.join(HERE, "recipe.json"), encoding="utf-8") as f:
        recipe = json.load(f)
    card = os.path.join(work, "sekwenz_card.s")
    listed = recipe["sources"]
    if plain:
        if "src/pack/layer.cpp" not in listed:
            raise SystemExit("pack: the recipe does not name src/pack/layer.cpp, the file the plain pack swaps")
        listed = ["src/pack/plain.cpp" if s == "src/pack/layer.cpp" else s for s in listed]
    sources = [card if s.endswith("_card.s") else os.path.join(HERE, s) for s in listed]   # the pack tool reads paths from its own root
    names = [os.path.basename(s) for s in sources]
    if len(set(names)) != len(names):
        raise SystemExit("pack: two sources share a file name; the pack tool names its objects by it")
    recipe["sources"] = sources
    if plain:
        asks = recipe["card"]["asks"]
        if asks[-1]["kind"] != "lfo":
            raise SystemExit("pack: the lock layer is not the recipe's last ask; the other asks' numbers would move")
        recipe["card"]["asks"] = asks[:-1]
        recipe["card"]["level"] = 7
    built_recipe = os.path.join(work, "recipe.json")
    with open(built_recipe, "w", encoding="utf-8") as f:
        json.dump(recipe, f, indent=2)
    pack_build = python() + [os.path.join("tools", "pack_build.py")]
    for line in run(pack_build + ["card", "--recipe", built_recipe, "--out", card], cwd=FIELD, quiet=True).splitlines():
        if "asks:" in line:
            say("pack: " + line.strip())
    os.makedirs(OUT, exist_ok=True)
    pack = os.path.join(OUT, file_name)
    if os.path.exists(pack):
        os.remove(pack)
    run(pack_build + ["build3", "--recipe", built_recipe, "--profile", PROFILE, "--out", pack, "--build-dir", objects_dir], cwd=FIELD, quiet=True)
    objects = sorted(glob.glob(os.path.join(objects_dir, "*.o")))
    wanted = undefined_names(objects)
    missing = [name for name in wanted if not name.startswith("op1f_")]
    if missing:
        os.remove(pack)
        raise SystemExit("pack: REFUSED: the pack wants names nobody has: %s" % ", ".join(missing))
    sizes = sections(os.path.join(objects_dir, recipe["build"] + ".elf"))
    used = sum(sizes.values())
    say("pack: code %d, constants %d, data %d, zeroed %d bytes: %d of %d (%d%%)"
        % (sizes.get(".text", 0), sizes.get(".rodata", 0), sizes.get(".data", 0), sizes.get(".bss", 0), used, PACK_ROOM, used * 100 // PACK_ROOM))
    check = run(pack_build + ["check", "--pack", pack], cwd=FIELD, quiet=True)
    with open(os.path.join(work, "check.txt"), "w", encoding="utf-8") as f:
        f.write(check)
    needs = [line for line in check.splitlines() if line.startswith("wants:")]
    say("pack: %s" % (needs[0] if needs else "wants: nothing"))
    say("pack: wrote out/%s, %d bytes; the pack tool's check passed (%s)"
        % (file_name, os.path.getsize(pack), os.path.relpath(os.path.join(work, "check.txt"), HERE)))


def cmd_pack():
    need_vendor()
    say("pack: sekwenz.pack, for a base that knows the lock layer (47 or later)")
    build_pack("sekwenz.pack", plain=False)
    say("pack: sekwenz-plain.pack, the same without the lock layer, for an earlier base")
    build_pack("sekwenz-plain.pack", plain=True)
    say("pack: built, not tested: only the unit can say they work. Put one of the two on the unit, never both.")


def cmd_echo():
    need_vendor()
    say("echo: open-field's example, to prove the tools on this computer")
    work = os.path.join(BUILD, "echo")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    pack = os.path.join(work, "echo.pack")
    say(run(python() + [os.path.join("tools", "pack_build.py"), "build3", "--recipe", "examples/echo/recipe.json", "--profile", PROFILE,
                        "--out", pack, "--build-dir", os.path.join(work, "obj")], cwd=FIELD, quiet=True).rstrip())
    run(python() + [os.path.join("tools", "pack_build.py"), "check", "--pack", pack], cwd=FIELD, quiet=True)
    say("echo: built and checked: build/echo/echo.pack")


# ---------------------------------------------------------------- the simulator

def cmd_sim():
    need_vendor()
    say("sim: the same code for the browser")
    work = os.path.join(BUILD, "sim")
    os.makedirs(work, exist_ok=True)
    font(work)
    clang = first_of(["/opt/homebrew/opt/llvm/bin/clang++", "/usr/local/opt/llvm/bin/clang++", "clang++"], "a clang++ that makes wasm32")
    linker = first_of(["wasm-ld", "/opt/homebrew/bin/wasm-ld", "/opt/homebrew/opt/lld/bin/wasm-ld", "/usr/local/bin/wasm-ld"], "wasm-ld")
    flags = ["--target=wasm32", "-O2", "-std=gnu++11", "-ffreestanding", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
             "-fno-builtin", "-nostdlib", "-fvisibility=hidden", "-Wall", "-Werror", "-Wno-unused-variable", "-DOP1F_HOST",
             "-I" + os.path.join(FIELD, "module"), "-I" + work]
    sources = CORE + UI + [os.path.join(HERE, "src", "pack", name) for name in ("sekwenz.cpp", "rt.cpp", "layer.cpp")] + [
                           os.path.join(HERE, "sim", "base_emul.cpp")]
    objects = []
    for source in sources:
        obj = os.path.join(work, os.path.basename(source) + ".o")
        run([clang] + flags + ["-c", source, "-o", obj], quiet=True)
        objects.append(obj)
    site = os.path.join(OUT, "sim")
    os.makedirs(site, exist_ok=True)
    wasm = os.path.join(site, "sekwenz.wasm")
    run([linker, "--no-entry", "--export-dynamic", "--allow-undefined", "--stack-first", "-z", "stack-size=262144", "-o", wasm] + objects, quiet=True)
    for name in ("index.html", "sim.js", "sim.css"):
        shutil.copyfile(os.path.join(HERE, "sim", name), os.path.join(site, name))
    say("sim: wrote out/sim/ (%d bytes of wasm). Try it: python3 build.py serve, then http://localhost:%d" % (os.path.getsize(wasm), SIM_PORT))
    say("sim: it shows the screens and the flow with stand-in sounds; it proves nothing of timing or feel on the unit.")


def cmd_serve():
    site = os.path.join(OUT, "sim")
    if not os.path.isfile(os.path.join(site, "sekwenz.wasm")):
        cmd_sim()
    say("serve: http://localhost:%d (Ctrl+C ends it)" % SIM_PORT)
    subprocess.run([sys.executable, "-m", "http.server", str(SIM_PORT), "--bind", "127.0.0.1", "--directory", site])


def cmd_all():
    cmd_test()
    cmd_pack()
    cmd_sim()


COMMANDS = {"setup": cmd_setup, "test": cmd_test, "pack": cmd_pack, "sim": cmd_sim, "serve": cmd_serve, "echo": cmd_echo, "all": cmd_all}


def main(argv):
    if sys.version_info < (3, 11):
        raise SystemExit("build.py needs Python 3.11 or later (this is %d.%d): open-field's tools do" % sys.version_info[:2])
    if len(argv) != 2 or argv[1] not in COMMANDS:
        say(__doc__.strip())
        return 2
    COMMANDS[argv[1]]()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
