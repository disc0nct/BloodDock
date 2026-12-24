# Local, non-system native build dependencies for the Linux UI host.
# Usage: source dev-env.sh && blood build blooddock.main -o BloodDock --dev
DEPS=/home/silini/.local/blood-dock-deps
export BLOOD_CC="$DEPS/bin/clang"
export LD_LIBRARY_PATH="$DEPS/usr/lib/x86_64-linux-gnu:$DEPS/usr/lib/llvm-20/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
