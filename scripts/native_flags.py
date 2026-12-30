# Compiler flags for the host tests. They are set here because build_flags would pass the
# C++ options to the C compiler as well.
Import("env")

env.Append(
    CCFLAGS=["-Wall", "-Wextra"],
    CXXFLAGS=["-std=c++17", "-fno-exceptions", "-fno-rtti"],
)

if env.GetProjectOption("custom_sanitize", "no") == "yes":
    flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-g"]
    env.Append(CCFLAGS=flags, LINKFLAGS=flags)
