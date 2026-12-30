#!/bin/sh
# Portable git pre-commit hook, installed by scripts/init-and-chores.sh.
#
# git-hooks.nix installs a hook that hardcodes /nix/store paths. Those paths
# vanish after a flake.lock bump and a garbage collection, and every existing
# clone then fails to commit until nix develop is entered again. This stub
# bakes in no store path: it resolves pre-commit through the flake on each
# run, so it keeps working across lock bumps.
#
# A failing check rejects the commit, exactly like the git-hooks.nix hook.
# The flake is only evaluated when the locked derivation is not already in
# the store.

hook_dir=$(cd "$(dirname "$0")" && pwd)
repo_root=$(cd "$hook_dir/.." && pwd)

cd "$repo_root" || exit 1

exec nix develop --command pre-commit run --hook-type pre-commit "$@"
