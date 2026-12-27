#!/bin/sh

. ./regress-common.inc

# Two sessions with the same refresh period. Moving one client off the
# shared timer and detaching it must leave the other client's clock running.
PATH=/bin:/usr/bin
TERM=screen
LC_ALL=C.UTF-8
export PATH TERM LC_ALL
[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
TMUX="$TEST_TMUX -LtestA$$ -f/dev/null"
TMUX2="$TEST_TMUX -LtestB$$ -f/dev/null"
trap 'stop_servers' 0
trap 'exit 1' 1 2 15

$TMUX new -ds first 'exec sleep 60' || exit 1
$TMUX new -ds second 'exec sleep 60' || exit 1
$TMUX set -g status-interval 1 || exit 1
$TMUX set -g 'status-format[0]' '#{session_name}-%S' || exit 1
for name in first second; do
	$TMUX2 new -ds "$name" -x 60 -y 8 \
	    "unset TMUX; exec $TMUX attach -t $name" || exit 1
	wait_for_text "$name-" $TMUX2 capture-pane -pt "$name" || exit 1
done

clock()
{
	$TMUX2 capture-pane -pt "$1" | grep "^$1-[0-9][0-9]"
}
advanced()
{
	now=$(clock "$1") && [ "$now" != "$2" ]
}

for name in first second; do
	before=$(clock "$name") || exit 1
	wait_until advanced "$name" "$before" || exit 1
done
$TMUX set -t first status-interval 0 || exit 1
before=$(clock second) || exit 1
wait_until advanced second "$before" || exit 1
$TMUX set -t first status-interval 1 || exit 1
$TMUX detach -s first || exit 1
wait_for_clients 1 $TMUX || exit 1
before=$(clock second) || exit 1
wait_until advanced second "$before" || exit 1
