#!/usr/bin/env python
# Build the baboo GDExtension.
#   Linux:   scons
#   Windows: scons platform=windows use_mingw=yes use_llvm=yes
#   Release: add target=template_release
import os

env = SConscript("extern/godot-cpp/SConstruct", {"api_version": "4.7"})
# Nix compiler wrappers take library search paths from the environment; SCons scrubs it by default.
env["ENV"] = dict(os.environ)

# The LLVM-MinGW toolchain from nixpkgs uses libc++; godot-cpp asks for libstdc++.
if env["platform"] == "windows" and env.get("use_llvm", False) and env.get("use_mingw", False):
    env["LINKFLAGS"] = [f for f in env["LINKFLAGS"] if f != "-lstdc++"]
    env["LINK"] = env["CXX"]  # clang++ links libc++ (statically, with -static)

env.Append(CPPPATH=["src/"])
sources = Glob("src/*.cpp")

library = env.SharedLibrary(
    "game/bin/libbaboo{}{}".format(env["suffix"], env["SHLIBSUFFIX"]),
    source=sources,
)
env.NoCache(library)
Default(library)
