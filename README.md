# rsUnseen

A pull request page does not show everything it contains. GitHub folds generated
files, stops drawing long diffs, leaves out file modes and lists no more than
3,000 files. When a file is replaced by a symbolic link, the page never shows the
lines that went away. You can approve all of that without having seen it.

rsUnseen reads the same two commits and lists what stayed out of view:

```
$ rsunseen main feature
rsUnseen: c219a8dd53..9f94817c7e
3 of 4 changed files have something the page does not show, or may not show.

ERROR: 1 file is changed and closed by the same pull request
  web/config.js  +1 -1
      linguist-generated is set for it in .gitattributes, and that was not so before this change

Closed as generated: 1
  package-lock.json  +1 -1
      GitHub detects it as generated (lock file): package-lock.json

New executable files, mode not shown: 1
  tools/run.sh  +2 -0
      new file with mode 100755, the page does not show the mode
```

## The one thing it fails on

A pull request can fold its own files. Add `web/*.js linguist-generated` to
`.gitattributes`, change `web/config.js` in the same branch, and the page shows
"Some generated files are not rendered by default" where the change should be.
A `// Code generated` line at the top of a Go file does the same without
touching `.gitattributes`.

rsUnseen ends with exit code 1 when a file that was there before gets changed
and closed by the same pull request. Most of the time this is somebody marking
build output, and it is harmless. Put the mark in a pull request of its own and
the check passes.

Everything else is only listed. New files that arrive already marked are listed
too, without an error.

Two cases are listed without the error, because the reader could already know:

- The old version of the file says at its top that it is generated and must not
  be edited. The pull request cannot change the old version.
- The file moves into `vendor/` and `go.mod` gets the Go module it belongs to in
  the same pull request.

There is no other list of exceptions. A mark that is already in the base branch
never causes the error, so `.gitattributes` is that list, and a pull request
cannot extend it for itself.

| Exit code | Meaning |
| --- | --- |
| 0 | the pull request did not close any of its own changes |
| 1 | it did |
| 2 | something could not be checked, and the reason is on stderr |

## Rewritten files

Somebody can delete `web/config.js` and add a rewritten `web/settings.js` that is
marked as generated. Git sees no connection between the two, so this is no error.
When a new file arrives closed and the same pull request removes files that were
open, the report starts with a notice:

```
NOTICE: 1 new file arrives closed while open files are removed
  web/settings.js  +50 -0
      linguist-generated is set for it in .gitattributes, and this change removes web/config.js
```

The exit code stays 0, because a move from `yarn.lock` to `pnpm-lock.yaml` looks
the same.

## On every pull request

```yaml
name: Unseen changes
on: pull_request
permissions:
  contents: read
jobs:
  unseen:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v7
        with:
          fetch-depth: 0
          persist-credentials: false
      - uses: Revengesuzuki/rsUnseen@main
```

The list goes to the job summary, and each error becomes an annotation on the
file. A notice becomes one warning. The action compiles rsUnseen first and needs no token.

A pull request can also edit the workflow that runs this check. Look at changes
under `.github/workflows` yourself.

## On your own machine

You need git 2.41 or newer, CMake 3.20 and a C++20 compiler.

```
cmake -S . -B build
cmake --build build
build/rsunseen --repo path/to/project main feature
```

`--format json` prints everything for scripts, `--all` lifts the limit of 20
files per group in the text report, and `--direct` compares two commits without
going through their merge base.

## What it knows and what it guesses

GitHub publishes few of these rules. The rest was measured on real pages in
December 2026, and [docs/display-rules.md](docs/display-rules.md) has the tables.
Four things to keep in mind:

- The page closes a diff over 400 lines or 16,000 bytes. Pull requests with fewer
  than eight files get more room, and with one or two files nothing is closed
  below 20,000 lines.
- These are reported as "may be closed", because a file that is loaded on its own
  stays open. Which files are loaded alone changes with the window and with
  scrolling, so rsUnseen cannot tell. Only the first file on the page opened every
  time, and the report says when a long diff is that one.
- `-diff` and `binary` in `.gitattributes` hide a file from `git diff`. GitHub
  ignores them, so rsUnseen does too.
- If GitHub changes its page, this tool is wrong until it is updated.
  [docs/page-check.md](docs/page-check.md) is a short list to find that out.

Version 0.4.0 was run on 11,293 merged changes from 58 public projects that were
not used while writing its new rule. There was no error, and 8 changes got a
notice. Version 0.3.0 raised 2 errors in 15,792 changes from 63 projects. One was
a source file written by hand that a long line had closed. The other was a
generated file with a new header, and its old header is recognized since then. In
13% of the changes something other than a deleted file was listed.

To see what gets past 0.3.0, 210 real changes from seven projects were hidden in up
to 16 ways each. All 2,419 results were in the report: 1,305 as an error and 1,114
only in the list. A change that is moved to a new file which arrives marked, or
that follows a mark merged earlier, is never an error, so read the list too.
Since 0.4.0 the first of these two is a notice if the old file is removed.
[docs/measurements.md](docs/measurements.md) has the table.

## Where it runs

The tests pass on Ubuntu 24.04, macOS 15 and Windows Server 2022, and the action
has been run on all three. GitLab, Bitbucket and GitHub Enterprise Server fold
files by their own rules, and rsUnseen does not know those.

## License

GPL-3.0-or-later, with the notice in [NOTICE](NOTICE). The generated-file rules
are ported from [Linguist](https://github.com/github-linguist/linguist), MIT,
Copyright (c) 2017 GitHub, Inc., see
[third_party/linguist/LICENSE](third_party/linguist/LICENSE).
