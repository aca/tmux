#!/bin/sh

. ./regress-common.inc

# Idle PTYs must resume after each burst and after descriptor replacement.
PATH=/bin:/usr/bin
TERM=screen
export PATH TERM
[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
TMUX="$TEST_TMUX -LtestA$$ -f/dev/null"
trap 'stop_server $TMUX || exit 1' 0
trap 'exit 1' 1 2 15

$TMUX new-session -d -x 80 -y 24 'exec cat' || exit 1
reader='stty -echo; echo ready; while read line; do
	awk "BEGIN { for (i = 0; i < 1024; i++) print i }"
	echo "done-$line"
done'
pane=$($TMUX new-window -dP -F '#{pane_id}' /bin/sh -c "$reader") || exit 1

burst()
{
	$TMUX send-keys -t "$pane" "$1" Enter || exit 1
	wait_for_text "done-$1" $TMUX capture-pane -pt "$pane" || exit 1
}

wait_for_text ready $TMUX capture-pane -pt "$pane" || exit 1
burst first
burst second
$TMUX respawn-pane -kt "$pane" /bin/sh -c "$reader" || exit 1
wait_for_text ready $TMUX capture-pane -pt "$pane" || exit 1
burst third
