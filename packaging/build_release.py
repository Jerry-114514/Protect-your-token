"""Build Windows x64 and offline web release assets with 64-bit Windows Python (3.12 or earlier; msilib was removed in 3.13)."""
import argparse
import uuid
import zipfile
from pathlib import Path

import msilib as msi
from msilib import schema, sequence

ROOT = Path(__file__).resolve().parents[1]
VERSION = "1.2"
PORTRAITS = [Path("art/portraits", name + ".jpg")
             for name in ("Claude", "DeepSeek", "DouBao", "GPT", "QWen", "Gemini")]
BINARIES = ["RiceWatch.exe", "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"]


def guid(name):
    return "{" + str(uuid.uuid5(uuid.NAMESPACE_URL, "https://github.com/Jerry-114514/Protect-your-token/" + name)).upper() + "}"


def build_windows(output):
    if not msi.AMD64:
        raise RuntimeError("The installer requires x64 Python.")
    db = msi.init_database(str(output), schema, "Protect Your Token", guid(VERSION), "1.8.0", "Jerry-114514")
    # Compressed, long file names, per-user installation without elevation.
    summary = db.GetSummaryInformation(1)
    summary.SetProperty(msi.PID_WORDCOUNT, 10)
    summary.Persist()
    for table in ("InstallExecuteSequence", "AdminExecuteSequence", "InstallUISequence", "AdminUISequence"):
        rows = [row for row in getattr(sequence, table) if row[2] > 0]
        msi.add_data(db, table, rows)
    msi.add_data(db, "Property", [("UpgradeCode", guid("windows-x64")), ("ARPNOMODIFY", "1")])
    cab = msi.CAB("game")
    root = msi.Directory(db, cab, None, str(ROOT), "TARGETDIR", "SourceDir")
    def directory(parent, logical, name):
        return msi.Directory(db, cab, parent, ".", logical, name)
    local = directory(root, "LocalAppDataFolder", ".")
    programs = directory(local, "UserPrograms", "Programs")
    game = directory(programs, "INSTALLDIR", "PROTEC~1|Protect Your Token")
    portraits = directory(directory(game, "Art", "art"), "Portraits", "portraits")
    directory(root, "ProgramMenuFolder", ".")
    feature = msi.Feature(db, "Game", "Protect Your Token", None, 1)
    for path in [Path(name) for name in BINARIES] + PORTRAITS:
        dest = game if path.parent == Path(".") else portraits
        component = msi.make_id("File_" + path.name)
        dest.start_component(component, feature, flags=0, keyfile=path.name, uuid=guid(path.as_posix()))
        file_id = dest.add_file(path.name, src=str(ROOT / path))
        if path.name == "RiceWatch.exe":
            msi.add_data(db, "Shortcut", [("StartGame", "ProgramMenuFolder", "PROTEC~1|Protect Your Token",
                                          component, "[#" + file_id + "]", None, None, None, None, None, 1, "INSTALLDIR")])
    cab.commit(db)
    db.Commit()


def build_web(output):
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.write(ROOT / "保卫大白饭-UI.html", "index.html")
        for path in [Path("web/rice-backend.js"), *PORTRAITS]:
            archive.write(ROOT / path, path.as_posix())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    build_windows(args.output / f"Protect-Your-Token-{VERSION}-Windows-x64.msi")
    build_web(args.output / f"Protect-Your-Token-{VERSION}-Web.zip")
