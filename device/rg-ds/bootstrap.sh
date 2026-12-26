#!/usr/bin/env bash
# Host-only preparation. All downloaded and generated files stay in this checkout.
set -euo pipefail
edition=$1
wk=$2
inputs=$3
repos=$4
dev=$(cd "$(dirname "$0")" && pwd)
cd "$dev/../.."
temp=$(mktemp -d "$inputs/.preparing.XXXXXXXX")
trap 'rm -rf -- "$temp"' EXIT

download() {
    local file=$1 hash=$2 url=$3
    if [[ ! -f $file ]] || ! printf '%s  %s\n' "$hash" "$file" | sha256sum --status -c -; then
        echo "Fetching ${file##*/}"
        curl --proto '=https' --proto-redir '=https' -fLsS --connect-timeout 30 \
            --retry 4 --retry-all-errors "$url" -o "$temp/download"
        printf '%s  %s\n' "$hash" "$temp/download" | sha256sum -c -
        mv "$temp/download" "$file"
    fi
    echo "Verified ${file##*/} $hash"
}

checkout() {
    local repo=$1 commit=$2 path="$repos/${1##*/}" attempt
    if [[ ! -e $path ]]; then
        git init --quiet "$temp/repo"
        git -C "$temp/repo" remote add origin "https://github.com/$repo.git"
        for attempt in 1 2 3; do
            if git -C "$temp/repo" fetch --quiet --no-tags --depth=1 origin "$commit"; then break; fi
            sleep $((attempt * 3))
        done
        git -C "$temp/repo" checkout --quiet --detach "$commit"
        mv "$temp/repo" "$path"
    fi
    [[ -d $path/.git && $(git -C "$path" rev-parse HEAD) == "$commit" ]] ||
        { echo "Expected a dedicated $repo checkout at $commit" >&2; exit 1; }
    echo "$repo $commit"
}

checkout MustardOS/frontend c715c8e5c1578d1a8fae3c0ee443963f73301e05
checkout MustardOS/internal 0b6c2ac0df632a9172beb849a88789b221e25868
checkout MustardOS/language 21aa844c1b9372e6b478c2e951607807fac4f169
"$dev/companions.sh" "$repos"

# Early boot needs mount and umount, which are disabled in the target recipe.
download "$inputs/busybox-1.38.0.tar.bz2" 34f9ea6ff8636f2c9241153b9114eefa9e65674a45318ae1ef95bb5f31c53bb2 \
    https://www.busybox.net/downloads/busybox-1.38.0.tar.bz2
tar -xjf "$inputs/busybox-1.38.0.tar.bz2" -C "$temp"
bb=$temp/busybox-1.38.0
(
    cd "$bb"
    opts=(ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-)
    make "${opts[@]}" defconfig >/dev/null
    # tc needs legacy CBQ headers and has no role in the initramfs.
    sed -i -e 's/^# CONFIG_STATIC is not set$/CONFIG_STATIC=y/' \
        -e 's/^CONFIG_TC=y$/# CONFIG_TC is not set/' .config
    make "${opts[@]}" oldconfig </dev/null >/dev/null
    make "${opts[@]}" -j"$ROUX_JOBS" >"$wk/rgds-logs/busybox.log" 2>&1 ||
        { grep -m5 'error:' "$wk/rgds-logs/busybox.log" || tail -30 "$wk/rgds-logs/busybox.log"; exit 1; }
)
stock=ROCKNIX-RK3566.aarch64-20261101-Specific.img.gz
download "$inputs/$stock" 0e0b73a0455b3ef7116af661ce785687fbec4f2f6bb1b99f785a2182f6976931 \
    "https://github.com/ROCKNIX/distribution/releases/download/20261101/$stock"
pigz -dc "$inputs/$stock" >"$temp/stock.img"
mcopy -i "$temp/stock.img@@16777216" ::/SYSTEM "$temp/SYSTEM.sqfs"
"$dev/prepare.sh" "$wk" "$temp/stock.img" "$temp/SYSTEM.sqfs" "$bb/busybox" "$repos/internal"
"$dev/tests/handoff.sh" "$dev/files/package/rgds-boot.cpio" packages/files/base-files/inittab
rm -f "$temp/stock.img" "$temp/SYSTEM.sqfs"

if [[ $edition == gamma ]]; then
    echo 'Preparing Gamma for local use. Check redistribution rights before sharing.'
    checkout RetroAchievements/rcheevos 1376722fa59c223a7e7e79edc978e1c5fb6f74aa
    ndk=android-ndk-r27d
    download "$inputs/$ndk-linux.zip" 601246087a682d1944e1e16dd85bc6e49560fe8b6d61255be2829178c8ed15d9 \
        "https://dl.google.com/android/repository/$ndk-linux.zip"
    unzip -q "$inputs/$ndk-linux.zip" "$ndk/toolchains/llvm/prebuilt/linux-x86_64/*" -d "$temp"
    export ANDROID_NDK_HOME=$temp/$ndk
    adapter=$dev/adapters/drastic
    python3 -I -u "$adapter/fetch.py" "$inputs/gamma"
    "$adapter/prepare.sh" "$wk" "$inputs/gamma" "$repos/rcheevos"
    sha256sum "$wk/rgds/gamma.tar"
fi
