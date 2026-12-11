#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the GitHub Pages site for release VERSION (tools/make_pages.py) and push it to the gh-pages
# branch of origin, replacing what was there (the branch holds only the generated site).
#   tools/publish_pages.sh 0.4.2             (the release's package in build/niagara-drift-0.4.2.fwsc)
set -e
cd "$(dirname "$0")/.."
V="${1:?usage: tools/publish_pages.sh VERSION}"
PKG="build/niagara-drift-$V.fwsc"
[ -f "$PKG" ] || { echo "no $PKG: run ./build.sh --release $V first"; exit 1; }
# only the released version's files (a site built from a later main would show its unreleased features): the checkout
# must match the tag vVERSION
git fetch -q origin "refs/tags/v$V:refs/tags/v$V" 2>/dev/null || true
git rev-parse -q --verify "v$V^{commit}" >/dev/null || { echo "no tag v$V on origin: tag the release first (BUILDING.md, Publishing a release)"; exit 1; }
git diff --quiet "v$V" -- || { echo "the checkout differs from v$V: check out the release's files (git checkout v$V) and run again"; exit 1; }
OM_VERSION="$V" sh web/emu/build.sh
python3 tools/make_pages.py "$PKG" "$V" build/pages
REMOTE="$(git remote get-url origin)"
cd build/pages
rm -rf .git
git init -q -b gh-pages
git add -A
git commit -q -m "Site for Niagara Drift $V (v$V)"
git push -q -f "$REMOTE" gh-pages
rm -rf .git
# ask GitHub Pages to build it now: a push alone has left the first deploy stuck on "building"
REPO="$(printf %s "$REMOTE" | sed -E 's#(git@github.com:|https://github.com/)##; s#\.git$##')"
gh api -X POST "repos/$REPO/pages/builds" >/dev/null 2>&1 || echo "(could not ask GitHub Pages to build: check the repository's Pages settings)"
echo "pushed the site for $V to gh-pages"
