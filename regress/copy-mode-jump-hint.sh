#!/bin/sh

. ./regress-common.inc

# Use an outer client to check the overlay separately from the backing grid.
PATH=/bin:/usr/bin
TERM=screen
LC_ALL=C.UTF-8
export PATH TERM LC_ALL

[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
DIR=$(test_tmpdir) || exit 1
TMUX_TMPDIR=$DIR
export TMUX_TMPDIR
TMUX="$TEST_TMUX -Linner -f/dev/null"
TMUX2="$TEST_TMUX -Louter -f/dev/null"

cleanup()
{
	stop_servers
	rm -rf "$DIR"
}
trap cleanup 0
trap 'exit 1' 1 2 15

row()
{
	wait_for_output "$2" $TMUX2 capture-pane -p -S "$1" -E "$1" || exit 1
}

cursor()
{
	wait_for_output "$1" $TMUX display -p \
	    '#{copy_cursor_x},#{copy_cursor_y},#{selection_active}' || exit 1
}

$TMUX new -d -x40 -y8 'printf "one two three\n한글 hello world\n"; exec sleep 60' ||
	exit 1
$TMUX set -g status off || exit 1
$TMUX set -s set-clipboard off || exit 1
$TMUX set -w mode-keys vi || exit 1
$TMUX set -w jump-hint-keys as || exit 1
$TMUX2 new -d -x40 -y8 "exec $TMUX attach" || exit 1
row 1 '한글 hello world'

# Six targets need three keys. Each prefix narrows the displayed set.
$TMUX set -w jump-hint-regex '[^[:space:]]+' || exit 1
$TMUX2 send C-b J || exit 1
row 0 'aaa aas asaee'
output_is 'one two three' $TMUX capture-pane -pM -S 0 -E 0 || exit 1
$TMUX2 send s || exit 1
row 0 'one two three'
row 1 '한글 aallo asrld'
$TMUX2 send aa || exit 1
cursor 5,1,0
row 1 '한글 hello world'

# Escape after a partial hint leaves the cursor and selection unchanged.
$TMUX send -X begin-selection || exit 1
$TMUX send M-j || exit 1
row 0 'aaa aas asaee'
$TMUX send a Escape || exit 1
row 1 '한글 hello world'
cursor 5,1,1

# A binding without a pattern uses the window option. An explicit pattern
# overrides it for one invocation.
$TMUX set -w jump-hint-regex 'two|hello' || exit 1
$TMUX send M-j || exit 1
row 0 'one awo three'
row 1 '한글 sello world'
$TMUX send Escape || exit 1
$TMUX send -X jump-hint 'one|world' || exit 1
row 1 '한글 hello sorld'
$TMUX send s || exit 1
cursor 11,1,1
$TMUX send -X copy-selection-no-clear || exit 1
output_is 'hello w' $TMUX show-buffer || exit 1
$TMUX send -X clear-selection || exit 1
$TMUX set -wu jump-hint-regex || exit 1

# An empty match must make progress. A failed search must not swallow keys.
$TMUX send -X jump-hint '^' || exit 1
$TMUX send h || exit 1
cursor 10,1,0
$TMUX set -w mode-keys emacs || exit 1
# The default excludes short words, including two wide characters.
$TMUX send M-j || exit 1
row 0 'one two aaree'
row 1 '한글 asllo sarld'
$TMUX send aa || exit 1
cursor 8,0,0

# Adjacent matches can only display one key at a time. The line number
# gutter must not affect either the match positions or the copy cursor.
$TMUX set -w copy-mode-line-numbers absolute || exit 1
$TMUX send -X line-numbers-on || exit 1
$TMUX send -X jump-hint '[tw]' || exit 1
row 0 '  1 one aas saree'
$TMUX send s || exit 1
row 0 '  1 one two ahree'
$TMUX send a || exit 1
cursor 8,0,0
exit 0
