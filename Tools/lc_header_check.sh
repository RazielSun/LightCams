#!/usr/bin/env bash
# The public surface stays public: no header under Source/LightCams/Public includes one from Source/LightCams/Internal.
# Internal headers are visible only to modules of this plugin, so such an include breaks every host build.
#
# Usage: Plugins/LightCams/Tools/lc_header_check.sh
#
# Exit codes: 0 clean; 1 a public header includes an internal one; 2 setup failure.
set -uo pipefail

module="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/Source/LightCams"
[ -d "$module/Public" ] && [ -d "$module/Internal" ] || { echo "lc_header_check: no Public/Internal under $module" >&2; exit 2; }

internal="$(cd "$module/Internal" && find . -name '*.h' | sed 's#^\./##')"
status=0
while IFS= read -r header; do
	[ -n "$header" ] || continue
	while IFS= read -r hit; do
		echo "public includes internal: $hit"
		status=1
	done < <(grep -rn --include='*.h' -F "#include \"$header\"" "$module/Public" | sed "s#^$module/##")
done <<< "$internal"

[ "$status" -eq 0 ] && echo "headers: $(find "$module/Public" -name '*.h' | wc -l) public, $(printf '%s\n' "$internal" | wc -l) internal, no public header includes an internal one"
exit "$status"
