#!/bin/sh

. ./regress-common.inc

PATH=/bin:/usr/bin
TERM=screen
export PATH TERM

[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
TMUX="$TEST_TMUX -LtestA$$ -f/dev/null"
out=$(mktemp) || exit 1
trap 'stop_server $TMUX; rm -f "$out"' EXIT

$TMUX new -d 'stty -echo; echo ready; exec cat' || exit 1
wait_for_text ready $TMUX capture-pane -p || exit 1

# Even an empty hook records its count and last firing time.
$TMUX show-hooks -gwF '#{hook_fire_count}:#{hook_fire_time}' pane-activity |
    grep -Eq '^[1-9][0-9]*:[1-9][0-9]*$' || exit 1

# An event waiter still needs the payload when the hook is empty.
$TMUX wait-for -E -o '#{event}:#{event_pane}' pane-activity >"$out" &
pid=$!
wait_for_output "client-$pid" $TMUX wait-for -E -l pane-activity || exit 1
$TMUX send-keys hello Enter || exit 1
wait_for_exit "$pid" || exit 1
wait "$pid" || exit 1
[ "$(cat "$out")" = "pane-activity:%0" ] || exit 1

# A pane-local command must take effect immediately.
$TMUX set-hook -p pane-activity 'set -gF @seen "#{hook}:#{hook_pane}"' ||
    exit 1
$TMUX send-keys again Enter || exit 1
wait_for_output 'pane-activity:%0' $TMUX show -gqv @seen || exit 1
