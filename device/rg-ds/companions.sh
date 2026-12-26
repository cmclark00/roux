#!/usr/bin/env bash
# Operate on dedicated checkouts only. Never reset, pull or change branches.
set -euo pipefail
[[ $# == 1 ]] || { echo "Usage: $0 REPO_ROOT" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
repos=$(realpath "$1")
for pair in frontend:c715c8e5c1578d1a8fae3c0ee443963f73301e05 internal:0b6c2ac0df632a9172beb849a88789b221e25868; do
    repo=$repos/${pair%:*}
    [[ $(git -C "$repo" rev-parse HEAD) == "${pair#*:}" ]] || {
        echo "Expected $pair in $repos" >&2
        exit 1
    }
done
apply_patch() {
    local name=$1
    shift
    local options=()
    if [[ $name == frontend-sysroot ]]; then options+=(--unidiff-zero); fi
    git -C "$repos/${name%-sysroot}" apply "${options[@]}" "$@" "$here/patches/$name.patch"
}

# The stock standalone players ship a competing Nintendo DS system
# definition. Keep this port's catalogue and launchers in the dedicated
# internal checkout. Do not overwrite another project's sparse selection.
internal=$repos/internal
if [[ -d $internal/share/emulator/drastic-trngaje || -d $internal/share/emulator/drastic-legacy ]]; then
    if [[ $(git -C "$internal" config --bool core.sparseCheckout || true) == true ]]; then
        echo "Use a dedicated internal checkout without a custom sparse selection." >&2
        exit 1
    fi
    git -C "$internal" sparse-checkout set --no-cone '/*' \
        '!/share/emulator/drastic-trngaje/' '!/share/emulator/drastic-legacy/' \
        '!/script/launch/ext-drastic.sh' '!/script/launch/ext-drastic-legacy.sh'
fi
for player in drastic-trngaje drastic-legacy; do
    if [[ -e $internal/share/emulator/$player/manifest.json ]]; then
        echo "Conflicting standalone player in internal: $player" >&2
        exit 1
    fi
done

pending=()
for name in frontend frontend-sysroot internal; do
    if apply_patch "$name" --reverse --check 2>/dev/null; then
        echo "$name already applied"
    else
        apply_patch "$name" --check
        pending+=("$name")
    fi
done
for name in "${pending[@]}"; do
    apply_patch "$name"
done

# The pinned frontend runs this before compiling. The Roux VM doesn't ship
# pip. Populate its local tool cache without installing anything system-wide.
formatter=$repos/frontend/.cache/clang-format-21.1.8/bin/clang-format
if [[ ! -x $formatter && $(uname -m) == x86_64 ]]; then
    work=$(mktemp -d)
    trap 'rm -rf -- "$work"' EXIT
    url=https://files.pythonhosted.org/packages/a8/c2/403e7371b1ab0f6175d708ecc93cf18085ea9f903e8fe7d17c43df698f06
    wheel=clang_format-21.1.8-py2.py3-none-manylinux_2_27_x86_64.manylinux_2_28_x86_64.whl
    curl -fsSL --retry 2 "$url/$wheel" -o "$work/formatter.whl"
    printf '%s  %s\n' d12b864b596b80810cdd7f97556c485dc09cfe2952503958535f01359e025fbb "$work/formatter.whl" | sha256sum -c -
    unzip -p "$work/formatter.whl" clang_format/data/bin/clang-format >"$work/clang-format"
    install -Dm755 "$work/clang-format" "$formatter"
fi
