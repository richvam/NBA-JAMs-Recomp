#!/bin/sh
# version.sh - prints the program's version (used by the Makefile and android_build.sh).
#   on a release tag:       the tag without its v         2026.11.06
#   after a date-style tag: the date (UTC) of the commit  2026.12.29-375-ge4e3f80
#                           -<commits since that release>-g<commit>
#   after another tag:      what git describe says        1.2.0-5-gabc1234
#   no tag / no git:        dev-<commit> / dev
# "-dirty" at the end: built with changes that are not committed.
#   tools/ci/version.sh --self-test   checks these on a throwaway repository
version()
{
	d=$(git describe --tags --match 'v*' --long --dirty 2>/dev/null)
	if [ -z "$d" ]; then
		h=$(git describe --always --dirty --exclude '*' 2>/dev/null)
		if [ -n "$h" ]; then echo "dev-$h"; else echo dev; fi
		return
	fi
	dirty=; case $d in *-dirty) dirty=-dirty; d=${d%-dirty} ;; esac
	hash=${d##*-}; d=${d%-*}; n=${d##*-}; tag=${d%-*}; tag=${tag#v}
	if [ "$n" = 0 ]; then echo "$tag$dirty"; return; fi
	case $tag in
		[0-9][0-9][0-9][0-9].[0-9][0-9].[0-9][0-9]*) tag=$(TZ=UTC git log -1 --date=format-local:%Y.%m.%d --format=%cd) ;;
	esac
	echo "$tag-$n-$hash$dirty"
}

if [ "$1" = --self-test ]; then
	t=$(mktemp -d) && cd "$t" || exit 1
	GIT_CEILING_DIRECTORIES=$(dirname "$t"); export GIT_CEILING_DIRECTORIES
	bad=0
	check() { got=$(version); case $got in $1) echo "ok    $2: $got" ;; *) echo "FAIL  $2: $got, expected $1"; bad=1 ;; esac; }
	commit() { echo "$1" > f; git add f; GIT_AUTHOR_DATE=$1 GIT_COMMITTER_DATE=$1 git -c user.name=t -c user.email=t@localhost -c commit.gpgsign=false commit -q -m t; }
	x='[0-9a-f][0-9a-f][0-9a-f][0-9a-f]*'
	check dev "outside git"
	git init -q .
	commit 2026-01-02T12:00:00Z; check "dev-$x" "no tag"
	git tag v2026.11.06; check 2026.11.06 "a release"
	commit 2026-12-28T22:00:00-05:00; check "2026.12.29-1-g$x" "after a release, date in UTC"
	echo change > f; check "2026.12.29-1-g$x-dirty" "with changes"; git checkout -q f
	commit 2026-12-30T01:00:00Z; git tag v1.2.0; commit 2026-12-31T01:00:00Z; check "1.2.0-1-g$x" "after a tag that is not a date"
	cd / && rm -rf "$t"
	exit $bad
fi
version
