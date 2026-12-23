#!/bin/bash
# usage: mister_hi_update.sh <checkout of "frontend", whole history> <checkout of "db">
# Merges the last official release into "frontend", builds it and publishes both branches in one push.
# What is in "frontend" goes to everybody: work that is not ready belongs in another branch.
set -euo pipefail
src=$(cd "$1" && pwd); db=$(cd "$2" && pwd)
official=${OFFICIAL:-https://github.com/MiSTer-devel/Main_MiSTer.git}
tmp=$(mktemp -d)
fail() { echo "::error::$1. Nothing was published."; exit 1; }

cd "$src"
git fetch -q --no-tags "$official" master:refs/remotes/official/master
release=$(git log -1 --format=%H official/master -- releases)
[ -n "$release" ] || fail "No release found in the official repository"
name=$(git log -1 --format=%s "$release")
if git merge-base --is-ancestor "$release" HEAD; then echo "Up to date: $name is already in."; exit 0; fi
echo "New: $name"

git config user.name "github-actions[bot]"
git config user.email "41898282+github-actions[bot]@users.noreply.github.com"
if ! git merge --no-edit -m "Merge MiSTer-devel/Main_MiSTer: $name" "$release"; then
	files=$(git diff --name-only --diff-filter=U | tr '\n' ' ')
	git merge --abort || true
	fail "$name changes the same lines as MiSTer Hi in: $files"
fi

if ! command -v arm-none-linux-gnueabihf-gcc > /dev/null; then # the compiler of the official program
	gcc=gcc-arm-10.2-2020.11-x86_64-arm-none-linux-gnueabihf
	curl -fsSL --retry 3 -o "$tmp/gcc.tar.xz" "https://developer.arm.com/-/media/Files/downloads/gnu-a/10.2-2020.11/binrel/$gcc.tar.xz"
	echo "14f706db78cfb43aafed9056174572b0  $tmp/gcc.tar.xz" | md5sum -c -
	tar xf "$tmp/gcc.tar.xz" -C "$tmp"
	PATH="$tmp/$gcc/bin:$PATH"
fi
make > "$tmp/make.log" 2>&1 || { grep -E 'error|undefined' "$tmp/make.log" | head -20 || true; fail "$name does not build with MiSTer Hi"; }

new=bin/MiSTer
arm-none-linux-gnueabihf-readelf -h "$new" | grep -q 'Machine: *ARM' || fail "The program is not for the MiSTer"
grep -aq 'MiSTer Hi' "$new" || fail "The program came out without the menu of MiSTer Hi"
glibc=$(arm-none-linux-gnueabihf-objdump -T "$new" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1)
[ "$(printf '%s\n' "$glibc" GLIBC_2.31 | sort -V | tail -1)" = GLIBC_2.31 ] || fail "The program needs $glibc, the MiSTer has 2.31"

# the information and the pictures of the consoles are not in "frontend": they stay as they were published
mkdir "$tmp/assets"
cp -r "$db/files/frontend/info" "$db/files/frontend/systems" "$tmp/assets/"
count=$(find "$db/files" -type f | wc -l)
node frontend/tools/make_release.js "$new" "$tmp/assets" "$db"
[ "$(find "$db/files" -type f | wc -l)" -ge "$count" ] || fail "Files are missing in the package"
[ "$(git -C "$db" status --porcelain -- files/frontend/info files/frontend/systems)" = "" ] || fail "The information of the games changed"

git -C "$db" config user.name "$(git config user.name)"
git -C "$db" config user.email "$(git config user.email)"
git -C "$db" add -A
git -C "$db" commit -qm "MiSTer Hi with the official $name"
git fetch -q "$db" HEAD:refs/heads/db-new
# both or none; refused if somebody pushed in the meantime, and then the next run does it
git push --atomic origin HEAD:refs/heads/frontend db-new:refs/heads/db
echo "Published: MiSTer Hi with $name"
