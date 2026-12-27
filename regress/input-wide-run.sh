#!/bin/sh

. ./regress-common.inc

# Runs of CJK and Hangul are written to the grid together. A codepoint-widths
# entry for any of these characters turns that off, so use one for a character
# which does not appear to check that both ways give the same cells.

PATH=/bin:/usr/bin
TERM=screen
LC_ALL=C.UTF-8
export PATH TERM LC_ALL

[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)

DIR=$(test_tmpdir) || exit 1
TMUX="$TEST_TMUX -S$DIR/sock -f/dev/null"

cleanup()
{
	stop_server $TMUX || exit 1
	rm -rf "$DIR"
}
trap cleanup 0 1 15

$TMUX new-session -d -x 40 -y 8 'sleep 1000' \; \
    set -g remain-on-exit on \; set -g remain-on-exit-format '' || exit 1

# Write the input to a new window and capture the cells and cursor.
capture()
{
	id=$($TMUX new-window -dPF '#{pane_id}' "stty raw; cat $DIR/in") || exit 1
	wait_for_output 1 $TMUX display -pt "$id" '#{pane_dead}' || exit 1
	$TMUX capture-pane -peNt "$id" -S - >"$1" || exit 1
	$TMUX display -pt "$id" '#{cursor_x},#{cursor_y}' >>"$1" || exit 1
	$TMUX kill-window -t "$id" || exit 1
}

check()
{
	printf "$2" >"$DIR/in"
	$TMUX set -s codepoint-widths 'U+D7A3=1' || exit 1
	capture "$DIR/single"
	$TMUX set -su codepoint-widths || exit 1
	capture "$DIR/run"
	cmp "$DIR/single" "$DIR/run" || {
		echo "$1: cells differ" >&2
		exit 1
	}
	[ -z "$3" ] || [ "$(sed -n 1p "$DIR/run" | sed 's/ *$//')" = "$3" ] || {
		echo "$1: unexpected first line" >&2
		exit 1
	}
}

T='한글과 漢字 섞인 문장'
check plain "$T" "$T"
check mixed "a$T, b $T: 0123456789 끝"
check wrap "$T $T $T $T"
check odd-wrap "x$T$T$T$T$T"
check attributes "\033[1;31;44m$T\033[0m\033[38;2;1;2;3;48;2;4;5;6m$T"
check link "\033]8;;http://example.com\033\\\\$T\033]8;;\033\\\\$T"
check overwrite "$T$T\r\033[1C가나\033[3C다\033[1Cabc\033[2C라"
check overwrite-ascii "0123456789abcdef\r\033[3C가 나"
check overwrite-tab "\t\tx\r\033[4C가나다라\033[1C마"
check joiner "가\342\200\215나다\r\n\360\237\221\250\342\200\215가나"
check combining "가\314\201나다\314\201"
check jamo "\341\204\222\341\205\241\341\206\253가나"
check insert "abcdef\r\033[4h가 나\033[4l다"
check no-wrap "\033[?7l$T$T$T"
check invalid "가나\355\240\200다\352\260라\355"
check charset "\033(0가 qqq 나\033(B"
check repeat "가나\033[3b"
check scroll "$T\r\n$T\r\n$T\r\n$T\r\n$T\r\n$T\r\n$T\r\n$T\r\n$T"

# An entry for one of the characters must be used.
printf '가나다' >"$DIR/in"
$TMUX set -s codepoint-widths 'U+B098=1' || exit 1
capture "$DIR/narrow"
[ "$(tail -1 "$DIR/narrow")" = "5,0" ] || {
	echo "codepoint-widths ignored" >&2
	exit 1
}

exit 0
