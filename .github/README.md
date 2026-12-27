# Welcome to tmux!

tmux is a terminal multiplexer: it enables a number of terminals to be created,
accessed, and controlled from a single screen. tmux may be detached from a
screen and continue running in the background, then later reattached.

This release runs on OpenBSD, FreeBSD, NetBSD, Linux, macOS and Solaris.

## Dependencies

tmux depends on [libevent](https://libevent.org) 2.x, available from [this
page](https://github.com/libevent/libevent/releases/latest).

It also depends on [ncurses](https://www.gnu.org/software/ncurses/), available
from [this page](https://invisible-mirror.net/archives/ncurses/).

To build tmux, a C compiler (for example gcc or clang), make, pkg-config and a
suitable yacc (yacc or bison) are needed.

## Installation

### Binary packages

Some platforms provide binary packages for tmux, although these are sometimes
out of date. Examples are listed on
[this page](https://github.com/tmux/tmux/wiki/Installing).

### From release tarball

To build and install tmux from a release tarball, use:

~~~bash
./configure && make
sudo make install
~~~

tmux can use the utempter library to update utmp(5), if it is installed - run
configure with `--enable-utempter` to enable this.

For more detailed instructions on building and installing tmux, see
[this page](https://github.com/tmux/tmux/wiki/Installing).

### From version control

To get and build the latest from version control - note that this requires
`autoconf`, `automake` and `pkg-config`:

~~~bash
git clone https://github.com/tmux/tmux.git
cd tmux
sh autogen.sh
./configure && make
~~~

### Zig SIMD acceleration

Native builds use Zig SIMD to scan printable ASCII and terminal control
strings and to write compact grid cells when `zig` is available.
Set `ZIG` to the compiler path if it is
outside `PATH`. Pass `--enable-zig` to require Zig or `--disable-zig` to use
C only. Run `make check` for the Zig tests and `make -C regress` for the
tmux regression suite.

### jemalloc

jemalloc is used when it is installed: it is faster than glibc malloc with a
large history and returns memory after windows are closed. Pass
`--enable-jemalloc` to require it or `--disable-jemalloc` to use the system
malloc.

### Nix

On Linux (x86_64 or aarch64) and Apple silicon, the flake builds this
checkout with Zig SIMD enabled. Run these commands from the repository.

~~~bash
nix build              # Build ./result/bin/tmux
nix run . -- -V        # Print the version
nix flake check        # Build and run the Zig tests
nix develop            # Enter the development shell
~~~

Without flakes, use the existing Nix shell.

~~~bash
nix-shell --run 'sh autogen.sh && ./configure && make && make check'
~~~

### Idle pane polling

On Linux and macOS, the server groups idle background PTYs behind one
descriptor by default. To turn this off at build time, pass
`--disable-linux-epoll` on Linux or `--disable-darwin-kqueue` on macOS
to `./configure`. Both work with or without Zig. Active panes on
screen and panes producing continuous output stay on the direct libevent
path. File and control client input keep their usual handling.

To compare both paths, start separate servers with the same binary and
several windows. On Linux, run the following commands.

~~~bash
./tmux -L grouped -f /dev/null new-session
EVENT_NOEPOLL=1 ./tmux -L direct -f /dev/null new-session
~~~

On macOS, use `EVENT_NOKQUEUE=1` for the second server.

## Contributing

Bug reports, feature suggestions and especially code contributions are most
welcome. Please send by email to:

tmux-users@googlegroups.com

Or open a GitHub issue or pull request. **Please read [this
document](CONTRIBUTING.md) before opening an issue.**

There is [a list of suggestions for contributions](https://github.com/tmux/tmux/wiki/Contributing).
Please feel free to ask on the mailing list if you're thinking of working on something or need
further information.

## Documentation

For documentation on using tmux, see the tmux.1 manpage. View it from the
source tree with:

~~~bash
nroff -mdoc tmux.1|less
~~~

A small example configuration is in `example_tmux.conf`.

And a bash(1) completion file at:

https://github.com/scop/bash-completion/blob/main/completions-core/tmux.bash

For debugging, run tmux with `-v` or `-vv` to generate server and client log
files in the current directory.

## Support

The tmux mailing list for general discussion and bug reports is:

https://groups.google.com/forum/#!forum/tmux-users

Subscribe by sending an email to:

tmux-users+subscribe@googlegroups.com

## Merchandise

tmux merchandise is available from
[Commit Goods](https://commitgoods.com/collections/tmux?utm_source=github&utm_medium=referral) -
purchases help support the tmux project.
