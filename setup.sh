#!/bin/sh
# Linux and macOS: not yet. The host (src/runtime/main.c) is a Win32 window on
# pcrecomp's dos32 and its presenter, and nobody has built them with mingw or
# run them under Wine. Setup.cmd on Windows is the only tested route (ROADMAP.md).
echo "The Need for Speed recomp: there is no Linux or macOS build yet." >&2
echo "Use Setup.cmd on Windows; ROADMAP.md tracks the port." >&2
exit 1
