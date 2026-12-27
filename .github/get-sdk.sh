#!/bin/sh
# Fetches Pico SDK 2.2.0 by commit hash, with only the submodules we use.
# Usage: get-sdk.sh DIRECTORY SUBMODULE...
set -eu
dir=$1; shift
git init -q "$dir"
git -C "$dir" fetch -q --depth 1 https://github.com/raspberrypi/pico-sdk a1438dff1d38bd9c65dbd693f0e5db4b9ae91779
git -C "$dir" checkout -q FETCH_HEAD
git -C "$dir" submodule --quiet update --init --depth 1 "$@"
echo "PICO_SDK_PATH=$dir" >> "$GITHUB_ENV"
