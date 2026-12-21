"""Bundle the Mac Debug client's libraries with a single rewrite of its executable."""

from pathlib import Path
import subprocess
import sys


def dependencies(binary):
    rows = subprocess.check_output(["otool", "-L", binary], text=True)
    return [
        row.strip().split(" (compatibility")[0]
        for row in rows.splitlines()[1:]
        if not row.strip().startswith(("/System/", "/usr/lib/"))
    ]


def deploy(app):
    contents = app / "Contents"
    executable = contents / "MacOS" / "Fluida"
    client = app.parent / "Fluida"
    libraries = dependencies(executable)
    if not libraries or not all(Path(path).is_file() for path in libraries):
        raise SystemExit("Expected the local Qt and media libraries from the Debug build.")

    # macdeployqt otherwise rewrites the entire Debug executable for every library.
    executable.rename(client)
    subprocess.run([
        "xcrun", "clang", "-x", "c", "-", "-o", executable,
        "-Wl,-headerpad_max_install_names", "-Wl,-rpath,@executable_path/../Frameworks",
        *["-Wl,-needed_library," + path for path in libraries],
    ], input="int main(void) { return 0; }", text=True, check=True)
    original = dependencies(executable)
    if sorted(original) != sorted(libraries):
        raise SystemExit("Incomplete dependency list for macdeployqt.")
    subprocess.run(["macdeployqt", app, "-no-strip", "-no-codesign"], check=True)
    packed = dependencies(executable)
    if len(original) != len(packed):
        raise SystemExit("macdeployqt changed the dependency count.")
    changes = []
    for source, target in zip(original, packed):
        file = Path(target.replace("@executable_path", str(executable.parent))
                    .replace("@rpath", str(contents / "Frameworks"))).resolve()
        if (file.name != Path(source).name or not file.is_file()
                or not file.is_relative_to(contents)):
            raise SystemExit(f"Unresolved package dependency {target}")
        changes.extend(["-change", source, target])
    for folder in ("/opt/homebrew/opt/openal-soft/lib", "/opt/homebrew/lib"):
        if f"path {folder} (offset" in subprocess.check_output(["otool", "-l", client], text=True):
            changes.extend(["-delete_rpath", folder])
    subprocess.run(["install_name_tool", *changes, client], check=True)
    client.replace(executable)
    if sorted(dependencies(executable)) != sorted(packed):
        raise SystemExit("The client still references local libraries.")
    for plugin in ("platforms/libqcocoa", "imageformats/libqwebp", "imageformats/libqjpeg"):
        if not (contents / "PlugIns" / (plugin + ".dylib")).is_file():
            raise SystemExit(f"Missing Qt plugin {plugin}")
    (contents / "Resources" / "qt.conf").write_text("[Paths]\nPlugins = PlugIns\n")


if __name__ == "__main__":
    deploy(Path(sys.argv[1]).resolve())
