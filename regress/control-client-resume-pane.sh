#!/bin/sh

. ./regress-common.inc

# A pane disabled by the only control client must resume on detach, even
# when there is no other activity to wake the pane.

PATH=/bin:/usr/bin
TERM=screen
export PATH TERM
[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
TMUX="$TEST_TMUX -LtestA$$ -f/dev/null"
dir=$(test_tmpdir) || exit 1
trap 'exec 3>&-; stop_server $TMUX; rm -rf "$dir"' 0
trap 'exit 1' 1 2 15

mkfifo "$dir/in" || exit 1
pane=$($TMUX new-session -dP -F '#{pane_id}' \
    "stty -echo; echo ready; read x; echo resumed; touch $dir/sent; exec cat") ||
	exit 1
wait_for_text ready $TMUX capture-pane -pt "$pane" || exit 1
$TMUX -C attach-session <"$dir/in" >"$dir/out" &
exec 3>"$dir/in"
wait_for_clients 1 $TMUX || exit 1
client=$($TMUX list-clients -F '#{client_name}') || exit 1
$TMUX refresh-client -t "$client" -A "$pane:off" || exit 1

$TMUX send-keys -t "$pane" Enter || exit 1
wait_until test -f "$dir/sent" || exit 1
if $TMUX capture-pane -pt "$pane" | grep -q resumed; then
	exit 1
fi

exec 3>&-
wait_for_clients 0 $TMUX || exit 1
wait_for_text resumed $TMUX capture-pane -pt "$pane" || exit 1

# A no-output observer must not hold data or receive stale output when
# switching back to normal control mode.
$TMUX -C attach-session -f no-output <"$dir/in" >"$dir/out" &
exec 3>"$dir/in"
wait_for_clients 1 $TMUX || exit 1
client=$($TMUX list-clients -F '#{client_name}') || exit 1
$TMUX send-keys -t "$pane" hidden Enter || exit 1
wait_for_text hidden $TMUX capture-pane -pt "$pane" || exit 1
$TMUX refresh-client -t "$client" -f '!no-output' || exit 1
$TMUX send-keys -t "$pane" visible Enter || exit 1
wait_until grep -q '^%output .*visible' "$dir/out" || exit 1
if grep -q '^%output .*hidden' "$dir/out"; then
	exit 1
fi
