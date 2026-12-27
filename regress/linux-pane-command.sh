#!/bin/sh

. ./regress-common.inc

# /proc/PID/cmdline separates arguments with NUL and argv[0] can be long.
PATH=/bin:/usr/bin
TERM=screen
export PATH TERM
[ "$(uname -s)" = Linux ] || exit 101
command -v perl >/dev/null || exit 101
[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
TMUX="$TEST_TMUX -LtestA$$ -f/dev/null"
trap 'stop_server $TMUX || exit 1' 0
trap 'exit 1' 1 2 15

$TMUX new-session -d perl -e '
	my $name = "/" . ("long/" x 2048) . "worker";
	exec { $^X } $name, "-e", "sleep 60";
' || exit 1
wait_for_output worker $TMUX display-message -p '#{pane_current_command}' ||
	exit 1
