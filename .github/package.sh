#!/bin/bash
# package.sh <output directory>: the package, built with the SDK
set -euo pipefail
cd "$(dirname "$0")/.."
# shellcheck source=/dev/null
. "$ASTEROID_SDK_ENV"

# From the environment above.
: "${sdk_work:?}"
version=$(sdk_version layer/recipes-files/asteroid-files/asteroid-files_git.bb)
root=$sdk_work/root
sdk_cmake app "$sdk_work/app" "$root" -DCMAKE_INSTALL_LIBEXECDIR=libexec
sdk_text "$root" asteroid-files COPYING
sdk_ipk .github/packages/asteroid-files "$root" "$version" "$1"
