#!/usr/bin/env bash
# Build the BG02 custom firmware on 64-bit Intel/AMD Linux. Never touches a badge.
#   ./build.sh        build the source as it is now
#   ./build.sh v26     add the games and set the version
set -euo pipefail

COMMIT=45c0e96251141b14597fbc23ebf7bab168a94ceb
KIT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$KIT/jieli-ble-badge-research"
SDK="$REPO/tools/community-re/jieli-sdks/e_badge_707_sdk_200/SDK"
LABEL="${1:-}"
OUT="$KIT/bg02-${LABEL:-custom-UNVERIFIED}.ufw"

stop() { echo "STOPPED: $*" >&2; exit 1; }

# JieLi's usual link now serves a newer compiler, which the project's setup rejects.
# Put the version that it expects where it looks for a finished download.
get_compiler() {
    local name=jieli-linux-toolchains-20250805.1.tar.xz
    local sum=f686586bcfb45e0f0bb27fd2b39c7a7f313cb4f0e88a66a14da621ffa8225958
    local tools="$REPO/tools/jieli-toolchain" link=/opt/jieli
    local file="$tools/.cache/$name"
    [[ -x "$link/pi32v2/bin/clang" ]] && return
    mkdir -p "$tools/.cache"
    # A link left over from a build folder that has been moved or deleted.
    if [[ -L "$link" && ! -e "$link" && "$(readlink "$link")" == */jieli-ble-badge-research/tools/jieli-toolchain ]]; then
        echo "Replacing the old compiler link (needs your password)."
        sudo ln -sfn "$tools" "$link"
    fi
    if [[ ! -f "$file" ]] || ! sha256sum --status -c <<<"$sum  $file"; then
        curl -fL --progress-bar -o "$file.new" "https://jl-update.oss-cn-shenzhen.aliyuncs.com/$name" \
            || stop "could not download the compiler."
        sha256sum --status -c <<<"$sum  $file.new" || stop "the downloaded compiler is not the expected version."
        mv -f "$file.new" "$file"
    fi
}

[[ "$(uname -s)/$(uname -m)" == Linux/x86_64 ]] || stop "this needs 64-bit Intel/AMD Linux."
[[ "$KIT" != *" "* ]] || stop "move this folder to a path without spaces."
[[ -z "$LABEL" || "$LABEL" =~ ^[A-Za-z0-9.]{1,8}$ ]] || stop "the version label can have up to 8 letters, digits and dots."
missing=()
for c in git curl make python3 xz sha256sum sudo; do
    command -v "$c" >/dev/null || missing+=("$c")
done
[[ ${#missing[@]} == 0 ]] || stop "missing: ${missing[*]}. Run: sudo apt install git curl make python3 xz-utils"
free_gb=$(( $(df -Pk "$KIT" | awk 'NR==2 {print $4}') / 1048576 ))
(( free_gb >= 8 )) || stop "about 8 GB of free space is needed, $free_gb GB found."

if [[ ! -d "$REPO/.git" ]]; then
    git init -q "$REPO"
    git -C "$REPO" remote add origin https://github.com/ElectronicCats/jieli-ble-badge-research
fi
if [[ "$(git -C "$REPO" rev-parse -q --verify HEAD || true)" != "$COMMIT" ]]; then
    git -C "$REPO" fetch --depth 1 origin "$COMMIT"
    git -C "$REPO" checkout -q "$COMMIT"
fi

echo "== Checking the storage table method"
python3 "$KIT/package_without_dump.py" --repo "$REPO" --selftest

echo "== Setting up the JieLi compiler and SDK (over 1 GB the first time)"
get_compiler
"$REPO/scripts/setup-badge-build.sh" --chipkey none

if [[ -n "$LABEL" ]]; then
    echo "== Customizing"
    (cd "$KIT" && python3 customize.py --repo "$REPO" --label "$LABEL")
fi

echo "== Building"
build() {
    local clean=()
    [[ -f "$SDK/.kit-clean" ]] && clean=(--clean)
    "$REPO/scripts/build-badge-fw.sh" --board bg02 "${clean[@]}" || return 1
    rm -f "$SDK/.kit-clean"
}
doom=1
if ! build; then
    [[ -n "$LABEL" ]] || stop "the build failed."
    echo "== That did not build. Trying again without Doom"
    (cd "$KIT" && python3 customize.py --repo "$REPO" --label "$LABEL" --no-doom)
    build || stop "the build failed."
    doom=0
    echo "NOTE: this one has no Doom. The errors are above."
fi
echo "Program size: $(stat -c%s "$SDK/cpu/br35/tools/app.bin") bytes"

echo "== Packaging"
rm -f "$OUT"
package() {
    python3 "$KIT/package_without_dump.py" --repo "$REPO" \
        --app "$SDK/cpu/br35/tools/app.bin" --ufw "$SDK/output/update.ufw" --out "$OUT"
}
if ! package; then
    [[ -n "$LABEL" ]] || stop "packaging failed."
    echo "== Some program sizes do not fit the update file. Trying again, a little larger"
    extra=(--filler 1024)
    (( doom )) || extra+=(--no-doom)
    (cd "$KIT" && python3 customize.py --repo "$REPO" --label "$LABEL" "${extra[@]}")
    build || stop "the build failed."
    package || stop "packaging failed twice."
fi
sha256sum "$OUT"

# Which function is where: turns the numbers of a crash into names.
names="${OUT%.ufw}-names.tar.xz"
(cd "$SDK/cpu/br35/tools" && tar -cJf "$names" sdk.map sdk.elf) || echo "NOTE: could not save $names"
ls -lh "$names" || true
echo "Done. Nothing has been sent to a badge."
