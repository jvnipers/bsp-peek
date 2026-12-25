# vim: set sts=4 ts=8 sw=4 tw=99 et:
import sys

try:
    from ambuild2 import run, util
except:
    try:
        import ambuild

        sys.stderr.write(
            "It looks like you have AMBuild 1 installed, but this project uses AMBuild 2.\n"
        )
        sys.stderr.write("Upgrade to the latest version of AMBuild to continue.\n")
    except:
        sys.stderr.write("AMBuild must be installed to build this project.\n")
        sys.stderr.write("http://www.alliedmods.net/ambuild\n")
    sys.exit(1)

# Hack to show a decent upgrade message, which wasn't done until 2.2.
ambuild_version = getattr(run, "CURRENT_API", "2.1")
if ambuild_version.startswith("2.1"):
    sys.stderr.write("AMBuild 2.2 or higher is required; please update\n")
    sys.exit(1)

parser = run.BuildParser(sourcePath=sys.path[0], api="2.2")
parser.options.add_argument(
    "--sm-path",
    type=str,
    dest="sm_path",
    default="../sourcemod",
    help="Path to SourceMod",
)
parser.options.add_argument(
    "--mms-path",
    type=str,
    dest="mms_path",
    default="../metamod-source",
    help="Path to Metamod:Source 1.12",
)
parser.options.add_argument(
    "--hl2sdk-path",
    type=str,
    dest="hl2sdk_path",
    default="../hl2sdk-csgo",
    help="Path to HL2SDK (CSGO). Defaults to the vendored hl2sdk-csgo submodule",
)
parser.options.add_argument(
    "--enable-debug",
    action="store_const",
    const="1",
    dest="debug",
    help="Enable debugging symbols",
)
parser.options.add_argument(
    "--enable-optimize",
    action="store_const",
    const="1",
    dest="opt",
    help="Enable optimization",
)
parser.options.add_argument(
    "--enable-tests",
    action="store_const",
    const="1",
    dest="tests",
    help="Build the tests instead of the extension",
)
parser.options.add_argument(
    "--targets",
    type=str,
    dest="targets",
    default="x86",
    help="Override the target architecture (use commas to separate multiple targets).",
)
parser.Configure()
