#!/bin/sh
# Prints the path of the NAM model the tests and the guide's pictures save into slots: open-stomp-lib's test model
# (A2, a SlimmableContainer) at a pinned commit, downloaded once into the cache and checked. OS_TEST_NAM (a path)
# overrides it. Messages go to stderr.
set -eu
if [ -n "${OS_TEST_NAM:-}" ]; then echo "$OS_TEST_NAM"; exit 0; fi
NAM_REV=03e0775cc8381eba45eb4eed9c76dbeb69455b46
NAM_SHA=2d2d744516dc0197737a2c5001010429692d4cb20d72b08264781de626fcf4ca
NAM=${XDG_CACHE_HOME:-$HOME/.cache}/open-stomp/A2-$NAM_REV.nam
if ! echo "$NAM_SHA  $NAM" | sha256sum -c --status 2>/dev/null; then
    echo "downloading the test NAM model (open-stomp-lib $NAM_REV)..." >&2
    mkdir -p "$(dirname "$NAM")"
    curl -fsSL --retry 5 --retry-all-errors -o "$NAM.part" \
            "https://raw.githubusercontent.com/JackMechem/open-stomp-lib/$NAM_REV/tests/data/nam/A2.nam" &&
        echo "$NAM_SHA  $NAM.part" | sha256sum -c --status && mv "$NAM.part" "$NAM" ||
        { echo "could not download the test NAM model: set OS_TEST_NAM to an A2 .nam file" >&2; exit 2; }
fi
echo "$NAM"
