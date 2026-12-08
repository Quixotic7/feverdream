#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# Which beta this tree is (the Makefile's FD_BETA): the newest beta-N tag at or before HEAD. Prints "N" when HEAD is
# that tag and nothing is changed, "N+" when there are commits or changes after it, and nothing before any beta.
tag=$(git describe --tags --match 'beta-*' --abbrev=0 2>/dev/null) || exit 0
n=$(echo "$tag" | sed -n 's/^beta-\([0-9][0-9]*\)$/\1/p')
[ -n "$n" ] || exit 0
if git tag --points-at HEAD | grep -qx "$tag" && git diff --quiet HEAD -- 2>/dev/null; then
    echo "$n"
else
    echo "$n+"
fi
