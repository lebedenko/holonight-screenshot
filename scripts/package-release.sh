#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
if [[ $# != 2 ]]; then
  echo "Usage: $0 <revision> <output-directory>" >&2
  exit 2
fi
revision=$1
mkdir -p -- "$2"
output=$(realpath -- "$2")
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
commit=$(git rev-parse --verify "$revision^{commit}")
version=$(git show "$commit:CMakeLists.txt" | sed -nE 's/^project\(holonight-screenshot VERSION ([0-9]+\.[0-9]+\.[0-9]+) LANGUAGES CXX\)$/\1/p')
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
if [[ ${GITHUB_REF_TYPE:-} == tag && ${GITHUB_REF_NAME:-} != "v$version" ]]; then
  echo "Release tag must match v$version" >&2
  exit 1
fi
name=holonight-screenshot-$version
git archive --format=tar.gz --prefix="$name/" -o "$output/$name.tar.gz" "$commit"
checksum=$(sha256sum "$output/$name.tar.gz")
git show "$commit:packaging/arch/PKGBUILD.in" |
  sed -e "s/@VERSION@/$version/g" -e "s/@SHA256@/${checksum%% *}/g" > "$output/PKGBUILD"
