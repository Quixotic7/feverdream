#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# `make check` in parts, for as many machines (docs/M0-AUDIT.md 800). The list is the Makefile's own, so a check added
# there is in one of the parts from then on.
#   scripts/checks.sh N          says what each of N parts has, and runs nothing
#   scripts/checks.sh N K        runs part K of N, 1 to N, one check after another. All are run, whatever fails
# Some checks time things, and a busy machine may fail one. One that fails must then pass twice running: a fault that
# comes and goes is not let by on one good run (599).
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
N="${1:-}" K="${2:-}"
case "$N$K" in ''|*[!0-9]*) echo "scripts/checks.sh PARTS [PART]" >&2; exit 2;; esac
if [ "$N" -lt 1 ] || { [ -n "$K" ] && { [ "$K" -lt 1 ] || [ "$K" -gt "$N" ]; }; }; then
    echo "scripts/checks.sh: there is no part $K of $N" >&2
    exit 2
fi

# Seconds on GitHub's machine, for sharing them out evenly; one that is not here counts as 30. A wrong number only makes
# one part longer than another
SECS="test 80 seq-test 90 fm1-link-test 80 clip-test 70 host-test 60 app-test 60 fm1-test 50 check-test 50 held-test 46 lib-test 43 main-check 2 part-check 2 sel-test 2"
LIST="$(sed -n 's/^check: //p' Makefile)"
[ -n "$LIST" ] || { echo "scripts/checks.sh: the Makefile has no list of checks" >&2; exit 1; }
# the longest first, each to the part that has the least so far: "PART CHECK SECONDS" a line
PARTS="$(echo "$LIST" | tr -s ' ' '\n' | awk -v secs="$SECS" 'BEGIN { n = split(secs, q, " "); for (i = 1; i < n; i += 2) S[q[i]] = q[i + 1] } NF { print ($1 in S ? S[$1] : 30), NR, $1 }' \
    | sort -k1,1nr -k2,2n | awk -v n="$N" '{ at = 1; for (i = 2; i <= n; i++) if (T[i] + 0 < T[at] + 0) at = i; T[at] += $1; print at, $3, $1 }')"
[ "$(echo "$PARTS" | wc -l)" -eq "$(echo "$LIST" | wc -w)" ] || { echo "scripts/checks.sh: the parts do not add up to the list" >&2; exit 1; }

if [ -z "$K" ]; then
    echo "$PARTS" | awk -v n="$N" '{ T[$1] += $3; L[$1] = L[$1] " " $2 } END { for (i = 1; i <= n; i++) printf "%d (about %d s):%s\n", i, T[i], L[i] }'
    exit 0
fi
bad=""
for t in $(echo "$PARTS" | awk -v k="$K" '$1 == k { print $2 }'); do
    [ -n "${GITHUB_ACTIONS:-}" ] && echo "::group::$t"
    s=$SECONDS
    said="passed"
    if ! make "$t"; then
        echo "$t failed; it must now pass twice running"
        if make "$t" && make "$t"; then said="passed twice, after failing once"; else said="FAILED"; bad="$bad $t"; fi
    fi
    [ -n "${GITHUB_ACTIONS:-}" ] && echo "::endgroup::"
    echo "$t: $said, $((SECONDS - s)) s"
    [ -n "${GITHUB_ACTIONS:-}" ] && [ "$said" != passed ] && echo "::warning::$t $said"
done
[ -z "$bad" ] || { echo "part $K of $N failed:$bad"; exit 1; }
echo "part $K of $N: all passed"
