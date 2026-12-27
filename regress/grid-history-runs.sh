#!/bin/sh

. ./regress-common.inc

# Read, copy, reflow and edit a packed line with two different styles.
PATH=/bin:/usr/bin
TERM=screen
export PATH TERM
[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
TMUX="$TEST_TMUX -LtestA$$ -f/dev/null"
trap 'stop_server $TMUX || exit 1' 0
trap 'exit 1' 1 2 15
set -e

$TMUX new -d -x 80 -y 3 'exec sleep 60' \; set -g window-size manual
$TMUX new-window ''
a=abcdefghijklmnopqrstuvwxyz0123456789
b=ABCDEFGHIJKLMNOPQRSTUVWXYZ9876543210
printf '\033[31m%s\033[1;38;5;45m%s\033[0m\r\nx\r\ny\r\nz' "$a" "$b" |
    $TMUX display -I
wait_for_output 1 $TMUX display -p '#{history_size}'

# Cell counts are logical. The 72 cells in history should take less than
# half their original storage. The three visible rows stay uncompressed.
packed()
{
	$TMUX display -p '#{history_all_bytes}' |
	    awk -F, '{ exit !($3 >= 75 && $4 < 5 * ($3 - 36)) }'
}
wait_until packed
[ "$($TMUX capture -p -S - -E -1)" = "$a$b" ]
styled=$($TMUX capture -pe -S - -E -1)
$TMUX capture -pR | grep -q 'C 0,35 .*fg=red'
$TMUX capture -pR | grep -q 'C 0,36 .*attr=.*BRIGHT.*fg=colour45'
$TMUX copy-mode \; send -X history-top
[ "$($TMUX capture -pMe -S - -E -1)" = "$styled" ]
$TMUX send -X search-forward '89ABCDE'
[ "$($TMUX display -p '#{copy_cursor_x}')" = 41 ]
$TMUX send -X cancel
packed

$TMUX resize-window -x 40
[ "$($TMUX capture -peJ -S - -E -1)" = "$styled" ]
$TMUX resize-window -x 80
wait_until packed
$TMUX resize-window -y 4
printf '\033[H\033[32mNEW' | $TMUX display -I
[ "$($TMUX capture -p -S 0 -E 0)" = "NEW$(printf '%s' "$a$b" | cut -c4-)" ]
