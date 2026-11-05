#!/usr/bin/env bash
# Run the LightCams automation tests headlessly.
#
# Usage: Plugins/LightCams/Tools/lc_test.sh [--project <uproject|dir>] [--standalone] [filter]
#
#   filter         automation test path prefix, default "LightCams."
#   --standalone   run the editor directly even when the project has Tools/run_tests.sh
#
# A project with an executable Tools/run_tests.sh gets the filter handed to it, exit code unchanged.
# Otherwise this runs `Automation RunTests <filter>` in a fresh report directory and judges the structured
# report (Tools/lib/lc_test_report.py). Build the editor target first. Full output: Saved/Logs/lc_test.log.
#
# Exit codes: 0 every executed test passed; 1 a test failed or none ran; 2 usage, project or engine
# failure; 3 timeout, crash, or an incomplete run.
# LC_TEST_ARGS adds editor arguments (split on spaces), e.g. for the drop-in smoke on the host map:
#   LC_TEST_ARGS="-LightCamsHostMap=/Game/Maps/Lvl -LightCamsHostRig=/Game/LightCams/DA_Rig.DA_Rig" lc_test.sh --standalone LightCamsHost.
set -uo pipefail

case "${1:-}" in
	-h|--help) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
esac

. "$(dirname "${BASH_SOURCE[0]}")/lib/lc_env.sh"

project_arg=""
standalone=0
filter="LightCams."
while [ "$#" -gt 0 ]; do
	case "$1" in
		--project) [ "$#" -ge 2 ] || { lc_err "--project needs a value."; exit 2; }; project_arg="$2"; shift 2 ;;
		--project=*) project_arg="${1#--project=}"; shift ;;
		--standalone) standalone=1; shift ;;
		-*) lc_err "unknown argument '$1'. Try --help."; exit 2 ;;
		*) filter="$1"; shift ;;
	esac
done
case "$filter" in
	""|*,*|*$'\n'*) lc_err "filter must be non-empty, without commas or newlines."; exit 2 ;;
esac

lc_resolve_project "$project_arg" || exit $?
if [ "$standalone" -eq 0 ] && [ -x "$LC_PROJECT_ROOT/Tools/run_tests.sh" ]; then
	exec "$LC_PROJECT_ROOT/Tools/run_tests.sh" "$filter"
fi
lc_resolve_engine || exit $?
command -v python3 >/dev/null 2>&1 || { lc_err "python3 is required to read the report."; exit 2; }

report_dir="$LC_PROJECT_ROOT/Saved/LightCams/automation"
log="$LC_PROJECT_ROOT/Saved/Logs/lc_test.log"
# A stale report must never read as a pass.
[ -L "$report_dir" ] && { lc_err "$report_dir is a symlink; refusing to delete it."; exit 2; }
rm -rf -- "$report_dir" && mkdir -p "$report_dir" "$(dirname "$log")" || { lc_err "cannot prepare $report_dir."; exit 2; }

echo "Running tests [$filter]..."
timeout --signal=TERM --kill-after=30s "${LC_TEST_TIMEOUT:-900}s" \
	"$LC_EDITOR_CMD" "$LC_UPROJECT" "-ReportExportPath=$report_dir" \
	-unattended -nullrhi -nosplash -nopause ${LC_TEST_ARGS:-} \
	"-ExecCmds=Automation RunTests $filter, Automation Quit," >"$log" 2>&1
status=$?
timed_out=0
if [ "$status" -eq 124 ] || [ "$status" -eq 137 ]; then timed_out=1; fi
exec python3 -I "$LC_PLUGIN_DIR/Tools/lib/lc_test_report.py" "$report_dir/index.json" "$log" "$filter" "$status" "$timed_out"
