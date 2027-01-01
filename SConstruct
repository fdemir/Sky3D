#!/usr/bin/env python
# Builds the Sky3D GDExtension into addons/sky_3d/bin.
#   scons platform=<linux|windows|macos|android|web> target=<template_debug|template_release>
import os

ARGUMENTS.setdefault("api_version", "4.3")
ARGUMENTS.setdefault("build_profile", os.path.abspath("build_profile.json"))

env = SConscript("godot-cpp/SConstruct")
env.Append(CPPPATH=["src/"])
env.VariantDir("build/{}".format(env["suffix"].strip(".")), "src", duplicate=0)
sources = Glob("build/{}/*.cpp".format(env["suffix"].strip(".")))

if env["target"] in ["editor", "template_debug"]:
    sources.append(env.GodotCPPDocData("src/gen/doc_data.gen.cpp", source=Glob("doc_classes/*.xml")))

if env["platform"] == "linux" and env["arch"] == "x86_64":
    # See src/glibc_compat.cpp
    env.Append(LINKFLAGS=["-Wl,--wrap=fmod,--wrap=fmodf,--wrap=__isoc23_strtoul"])

# Keep fast math off: results must match between platforms.
if env["platform"] == "macos":
    target = "addons/sky_3d/bin/libsky3d.{0}.{1}.framework/libsky3d.{0}.{1}".format(env["platform"], env["target"])
else:
    target = "addons/sky_3d/bin/libsky3d{}{}".format(env["suffix"], env["SHLIBSUFFIX"])

Default(env.SharedLibrary(target, source=sources))
