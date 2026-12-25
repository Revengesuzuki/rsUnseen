# rsUnseen

A pull request page does not show everything it contains. GitHub folds generated
files, stops drawing long diffs and leaves out file modes. You can approve all of
that without having seen it.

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

| Exit code | Meaning |
| --- | --- |
| 0 | the pull request did not close any of its own changes |
| 1 | it did |
| 2 | something could not be checked, and the reason is on stderr |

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
file. The action compiles rsUnseen first and needs no token.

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
Three things to keep in mind:

- Long diffs are reported as "may be closed". The page draws a diff of up to
  400 lines and 15,000 bytes. Above that it depends on the rest of the pull
  request, and the exact rule is not known.
- `-diff` and `binary` in `.gitattributes` hide a file from `git diff`. GitHub
  ignores them, so rsUnseen does too.
- If GitHub changes its page, this tool is wrong until it is updated.

It was run on 7,833 merged changes from 32 public projects. In 24% of the most
recent 7,699, something other than a deleted file was folded, partly shown or
long enough to be folded. The error came up 13 times. One of those 13 closed a
file written by hand, the others closed files that look generated or copied.

## Where it runs

The tests pass on Ubuntu 24.04, macOS 15 and Windows Server 2022. The action has
only been run on Ubuntu 24.04. GitLab, Bitbucket and GitHub Enterprise Server fold files by
their own rules, and rsUnseen does not know those.

## License

GPL-3.0-or-later, with the notice in [NOTICE](NOTICE). The generated-file rules
are ported from [Linguist](https://github.com/github-linguist/linguist), MIT,
Copyright (c) 2017 GitHub, Inc., see
[third_party/linguist/LICENSE](third_party/linguist/LICENSE).
