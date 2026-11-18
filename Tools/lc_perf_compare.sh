#!/usr/bin/env bash
# Compare LightCams bench JSON (Saved/LightCams/perf in the project) against this host's committed baseline
# and the plugin's ceilings.
#
# Usage: Plugins/LightCams/Tools/lc_perf_compare.sh [--project <uproject|dir>] [--baseline FILE] [--update] [--strict]
#
# Exit codes: 0 clean; 1 strict regression or ceiling violation; 2 usage or setup failure.
set -uo pipefail

. "$(dirname "${BASH_SOURCE[0]}")/lib/lc_env.sh"

project_arg=""
extra=()
while [ "$#" -gt 0 ]; do
	case "$1" in
		--project) [ "$#" -ge 2 ] || { lc_err "--project needs a value."; exit 2; }; project_arg="$2"; shift 2 ;;
		--project=*) project_arg="${1#--project=}"; shift ;;
		--baseline) [ "$#" -ge 2 ] || { lc_err "--baseline needs a value."; exit 2; }; extra+=(--baseline "$2"); shift 2 ;;
		--update|--strict) extra+=("$1"); shift ;;
		-h|--help) sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
		*) lc_err "unknown argument '$1'."; exit 2 ;;
	esac
done
lc_resolve_project "$project_arg" || exit $?
command -v python3 >/dev/null 2>&1 || { lc_err "python3 is required."; exit 2; }
exec python3 -I "$LC_PLUGIN_DIR/Tools/lib/lc_perf_compare.py" "$LC_PROJECT_ROOT" "$LC_PLUGIN_DIR" "${extra[@]}"
