#!/bin/sh
set -eu
bin_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
prefix="$bin_dir/.."
if [ -d "$prefix/lib/blooddock" ]; then
  lib_dir="$prefix/lib/blooddock"
elif [ -d "$prefix/lib64/blooddock" ]; then
  lib_dir="$prefix/lib64/blooddock"
else
  lib_dir="$prefix/lib/blooddock"
fi
LD_LIBRARY_PATH="$lib_dir${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LD_LIBRARY_PATH
exec "$lib_dir/BloodDock" "$@"
