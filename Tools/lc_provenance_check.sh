#!/usr/bin/env bash
# Check docs/provenance.md against the files Git tracks in the plugin: every source, tool, fixture and config
# file has exactly one row, and no row names a file Git does not track. Documentation (*.md), LICENSE and the
# .git* files need no row.
#
# Usage: Plugins/LightCams/Tools/lc_provenance_check.sh
#
# Exit codes: 0 clean; 1 a missing, duplicate or stale row; 2 setup failure (not in a Git checkout).
set -uo pipefail

plugin="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
table="$plugin/docs/provenance.md"
cd "$plugin" || exit 2
files="$(git ls-files . 2>/dev/null)" || { echo "lc_provenance_check: not a Git checkout: $plugin" >&2; exit 2; }
[ -f "$table" ] || { echo "lc_provenance_check: no $table" >&2; exit 2; }

needed="$(printf '%s\n' "$files" | grep -Ev '(^|/)[^/]*\.md$|^LICENSE$|(^|/)\.git[^/]*$' | sort)"
rows="$(sed -n 's/^| \([^|]*[^ |]\) | [^|]* | .*$/\1/p' "$table" | grep -v '^File$' | sort)"

status=0
while IFS= read -r path; do
	[ -n "$path" ] && { echo "missing row: $path"; status=1; }
done < <(comm -23 <(printf '%s\n' "$needed") <(printf '%s\n' "$rows" | uniq))
while IFS= read -r path; do
	[ -n "$path" ] && { echo "duplicate row: $path"; status=1; }
done < <(printf '%s\n' "$rows" | uniq -d)
while IFS= read -r path; do
	[ -n "$path" ] && { echo "stale row: $path"; status=1; }
done < <(comm -13 <(printf '%s\n' "$files" | sort) <(printf '%s\n' "$rows" | uniq))

[ "$status" -eq 0 ] && echo "provenance: $(printf '%s\n' "$needed" | wc -l) files, every one has a row"
exit "$status"
