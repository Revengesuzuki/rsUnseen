<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/banner-light.webp"><img width="100%" src="docs/images/art/banner-dark.webp" alt="rsUnseen. A closed curtain with two shoes showing under the hem."></picture>

rsUnseen finds the changes that a pull request page on GitHub does not show you, and shows them. It is
for people who review pull requests, and most useful when you do not know who sent them. It runs as a check in
GitHub Actions or on your own machine. It can also go through everything that a project has merged so far.

To try it on Linux or macOS, paste this command. It needs git, CMake and a C++20 compiler, and reads
the pull request that turned version 2.0.0 of rsUnseen into 3.0.0:

```
git clone https://github.com/Revengesuzuki/rsUnseen &&
cmake -S rsUnseen -B rsUnseen/build && cmake --build rsUnseen/build --target rsunseen &&
rsUnseen/build/rsunseen --repo rsUnseen v2.0.0 v3.0.0
```

After the lines of the build it prints this:

```
rsUnseen: 22a072ff25..e7046a7ed3
2 of 20 changed files have something the page does not show, or may not show.
"Closed" means that the page shows a button or a short message, and not the change.

Closed as large, unless the page loads the file on its own: 2
  src/git.cpp  +237 -109
      430 diff lines, 22367 bytes
  tests/tests.cpp  +171 -2
      201 diff lines, 17772 bytes

To see one of these changes: git diff 22a072ff25 e7046a7ed3 -- <file>
```

## What the page leaves out

A pull request page does not show everything that changes. For some
files it prints a "Load Diff" button instead of the change, for example when it
takes them for generated code or when the diff is long. It draws an SVG file as a
picture and keeps the changed lines behind a button. It does not tell you that a
new file is executable. For a file that moved and became executable it says "File
renamed without changes." Some characters leave no trace on it, and a string that looks
empty can hold a program. And it stops after 3,000 files. You can approve all of that
without having seen it.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/how-light.webp"><img width="100%" src="docs/images/art/how-dark.webp" alt="Three steps. A pull request page does not show everything. rsUnseen compares the same commits with git. It lists what the page left out."></picture>

rsUnseen compares the same two commits with git and lists what the page left out:

```
$ rsunseen main feature
rsUnseen: 0941b56445..2a8a89c968
3 of 4 changed files have something the page does not show, or may not show.
"Closed" means that the page shows a button or a short message, and not the change.

ERROR: 1 file is changed and closed by the same pull request
  web/config.js  +1 -1
      linguist-generated is set for it in .gitattributes, line 1, and that was not so before this change

Closed as generated: 1
  package-lock.json  +1 -1
      GitHub detects it as generated (lock file): package-lock.json

File modes not shown: 1
  tools/run.sh  +2 -0
      new file that is executable (mode 100755), the page does not say so

To see one of these changes: git diff 0941b56445 2a8a89c968 -- <file>
```

## Read what it left out

`--format html` writes these changes into one page, so that you can read them without typing a command for each file:

```
rsunseen --format html main feature > page.html
```

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/page-light.webp"><img width="100%" src="docs/images/page-dark.webp" alt="The page. A file with a zero byte, a file that a mark closes, and a minified file where only the changed part of a long line is printed."></picture>

In a minified line of 100,000 letters it prints the part that changed and a little around it, and says how much it left out. Characters
that leave no trace on the pull request page stand there as codes such as `\u200b`. A file that is "binary" because of a zero byte is printed as text. The page is one file without scripts, and it loads
nothing from anywhere. It stops after 3,000 lines of one file and says so, and `--all` prints every line.

## See what changed since you looked last

You read a pull request, the author rebases it and pushes again. "Compare" on GitHub then mixes the changes of the author with everything that the
base branch got in between. `--since` takes the version that you have read, and shows only what the author changed after it:

```
$ rsunseen --since c2e7bbd746 main feature
rsUnseen: since c2e7bbd746, now 4aa6e2e015
The author changed 3 files since then.
1 of them has something that the page of the pull request does not show.
The two versions differ in 58 files. What came from the base branch is left out here.

  web/config.js  +1 -1
      ERROR, closed by the same pull request: linguist-generated is set for it in .gitattributes, line 1, and that was not so before this change
  .gitattributes  +1 -0
  src/login.js  +1 -1

To read these changes: add --format html > page.html and open that file
```

With `--format html` you get the lines themselves on one page, also of files that GitHub shows:

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/since-light.webp"><img width="100%" src="docs/images/since-dark.webp" alt="The page. The closed file stands first with its changed line, and below it the other two files that the author changed."></picture>

It works the same when the author merged the base branch
or only added commits. When both changed the same lines, the page prints both sides and what the author made of them.

The pull request page names the older version where it says "force-pushed the branch from `c2e7bbd` to `4aa6e2e`". The link there has the whole
name. After a force push your clone does not have that commit, and `git fetch origin <whole name>` gets it, as long as GitHub still has it. Some old ones are gone.

## Look through what was merged before

Nobody checked the pull requests of the last years like this. `--audit` goes through all merged changes of a branch and lists what their
pages left out. It has one entry for each file that is in the project today, also when the file had another name at the time:

```
$ rsunseen --audit main
rsUnseen: history of 57f51e54ad
6 changes from 2025-02-20 to 2026-09-14. 4 of them had something that a pull request page does not show, or may not show.
3 files with something like that are in the project today.
This says what the page left out, and not that anything is wrong with it.

Changed and closed by the same change: 1
  web/settings.js
      linguist-generated is set for it in .gitattributes, line 1, and that was not so before this change
      in 3acacbbfef, 2025-04-11, +1 -1: Mark the build output (#9)
      the file was called web/config.js then
      2 changes of this file had something like that, the first in 3acacbbfef, 2025-04-11

Characters that the page does not show: 1
  src/login.js
      line 4 has U+200B, the page does not show it
      in 3df1a63b0e, 2025-07-02, +1 -1: Check for empty names (#17)

File modes not shown: 1
  tools/release.sh
      new file that is executable (mode 100755), the page does not say so
      in 5675045cd4, 2025-10-28, +4 -0, and the file is still the same: Add a release script (#26)

To read these changes: add --format html > page.html and open that file, or git diff <commit>^ <commit> -- <file>
```

`--format html` has the lines of these changes:

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/audit-light.webp"><img width="100%" src="docs/images/audit-dark.webp" alt="The page. A renamed file with the line that changed when a mark closed it, a line with a space without width, and a new executable script."></picture>

A thing that is over is only counted: a file that was deleted, a script that is not executable any more, or a character that somebody took out again.
Most entries are honest, such as a lock file or a long diff, and the ones that matter most stand first. `rsunseen --audit v1.0 main` looks only at the changes after
`v1.0`. A history of 9,400 changes took 35 seconds, and one of 13,400 changes with a large lock file more than three minutes.

It reads the main line of the branch, and takes every step there for one pull request. A commit that was pushed without one looks the same in git.
When a project merges with "Rebase and merge", each commit counts on its own, so a file that one commit changes and the next one closes is no error here. The very first commit is left out.
The exit code is 0, whatever it finds. In a workflow, `--format github` writes the list to the job summary.

## Check every pull request

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/action-light.webp"><img align="right" width="110" src="docs/images/art/action-dark.webp" alt=""></picture>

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
      - uses: actions/upload-artifact@v7
        if: always()
        with:
          path: ${{ runner.temp }}/rsunseen.html
          archive: false
```

The list goes to the job summary, with the lines behind each error and notice. The last step keeps the page with all changes, and a click on `rsunseen.html` below the summary opens it in
the browser. When the check could not be done there is no page. Leave the step out if you do not need that. Whoever can see the run can also open the page.
An error makes the check fail. On the pull
request page the closed file gets a red cross in the file tree, and the error
stands below the line in `.gitattributes` that closed it. The page leaves out the red cross
when the name of the file has letters like `ü`. GitHub keeps ten errors, the job summary
shows up to 100 and the job log all of them. The action needs no token. It
compiles rsUnseen first, and takes 3 to 14 seconds on Linux and macOS and 17 to 27 on Windows
for a small change, measured with 0.19.0 to 0.19.2.

To see with every push what changed since the one before, replace the line `- uses: Revengesuzuki/rsUnseen@main` with these:

```yaml
      - if: github.event.action == 'synchronize'
        continue-on-error: true
        run: git fetch origin ${{ github.event.before }}
      - uses: Revengesuzuki/rsUnseen@main
        with:
          since: ${{ github.event.before }}
```

The job summary then has a second part with these changes, and the page with all of their lines is `${{ runner.temp }}/rsunseen-since.html`. In a private
repository the fetch needs the login of the checkout step, so leave `persist-credentials: false` out there.

`@main` is the newest state. To stay on one version, write its tag, for example
`Revengesuzuki/rsUnseen@v3.1.0`.

A pull request can edit the workflow that runs this check. Look at changes under
`.github/workflows` yourself.

## Run it yourself

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/use-light.webp"><img align="right" width="110" src="docs/images/art/use-dark.webp" alt=""></picture>

You need git 2.41, CMake 3.20 and a C++20 compiler, or newer ones. The oldest git it
was tested with is 2.43.

```
git clone https://github.com/Revengesuzuki/rsUnseen
cd rsUnseen
cmake -S . -B build
cmake --build build --config Release
build/rsunseen --repo path/to/project main feature
```

With Visual Studio the program is `build\Release\rsunseen.exe`. `main` and
`feature` are any two commits or branches of the project. A branch that you have not
checked out is called `origin/feature`. For pull request 13 it is:

```
cd path/to/project
git fetch origin refs/pull/13/head
path/to/rsUnseen/build/rsunseen origin/main FETCH_HEAD
```

When `main` and the branch were merged into each other, there can be two commits to compare with,
and the page does not always take the one that git finds first. rsUnseen prints a line about it.
The action does not have this problem, GitHub gives it the commit.

`--help` lists the options. `--format json` is for scripts, see
[docs/json-report.md](docs/json-report.md), and `--all` prints every file where the
report stops after 20, and every line on the page.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## What is an error

A pull request can close its own files. Somebody adds this line to
`.gitattributes` and changes `web/config.js` in the same branch:

```
web/*.js linguist-generated
```

The page then shows no change in `web/config.js`. A `// Code generated` line at
the top of a Go file does the same without `.gitattributes`.

A zero byte in the text of `web/config.js` is an error too. The page then says "Binary
file not shown", and Node.js still runs the file. So is a change to a file that
moves to a name like `config.pdf` or `config.svg`, unless it was a PDF or an SVG file before.

These are the only errors, and the exit code is 1. Most of the time somebody is
marking build output and means no harm. Put the mark in a pull request of its own,
merge it first, and the check passes.

A few things are in the list and never an error: a Git LFS pointer, because the page
prints the pointer and not the file, a symbolic link, because it looks like a text file
with one line, the mode of a new or moved file, and characters that the page does not show.

These are characters such as U+200B, a space without width, or U+E0118, which only changes
the look of the letter before it. rsUnseen looks for them in added lines and in the names
of new and moved files. It leaves out the ones that belong to an emoji or to a script like
Persian or Thai, and the direction marks that the page warns about.

There is no error when the old version of the file already said at its top that
it is generated, or when the file moves into `vendor/` and the same pull request
adds its Go module to the `go.mod` and `vendor/modules.txt` that the project had before.
A Git LFS pointer that becomes the real file is no error either.

## What is a notice

Deleting `web/config.js` and adding a rewritten `web/settings.js` that is closed
hides a change too, but git sees two unrelated files. The report then starts with a
notice that names the old file. The exit code stays 0, because replacing one package
manager's lock file with another's looks the same.

When a pull request removes or moves a file that was open, these new files get a notice:

- A file that is closed as generated and has a quarter of the words of the old one. Words
  such as `return` do not count. When one of the two has fewer than ten words left, the same
  ending is enough, or else half of the words and at least two. A file that is mostly base64 or hex, or not in UTF-8, always gets one.
- A file that the page draws or calls binary, such as a script named `settings.png`, unless
  it starts like a real picture or PDF file.
- Any other new binary file with the ending of an old one.
- A picture, PDF or binary file that would get none by these two rules, but is text, apart from a
  few zero bytes, and has half of the words of an old file with ten words or more. For a PDF file
  three words are enough, and for an SVG file as well, if they stand outside of its tags.
- Every file after the first 3,000.

A new file does not count if the project already had a closed file with the same name and
the same content.

A new lock file such as `package-lock.json` does not count either, if it reads like
one and no removed file was a lock file or has half of its words in it. Somebody can
still encode a change and put it into a real lock file. The report lists the file,
but without a notice.

Exit code 2 means that something could not be checked, for example because a shallow
clone has too little history, because the commit for `--since` is not in it, or because `.git/info/attributes` of your clone has `diff`, `binary` or
`linguist-generated` in it. On Windows it also means that a changed file has a backslash in its name and a
`.gitattributes` for it, because git for Windows takes the backslash for a folder. The reason is on stderr.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## How far to trust it

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/measured-light.webp"><img align="right" width="110" src="docs/images/art/measured-dark.webp" alt=""></picture>

GitHub publishes few of these rules, so most were measured on real pages in
December 2026. [docs/display-rules.md](docs/display-rules.md) has the results. If
GitHub changes the page, rsUnseen is wrong until it is updated, and
[docs/page-check.md](docs/page-check.md) is the list to find that out.

A long diff is listed as closed "unless the page loads the file on its own". That
depends on the size of the window and on scrolling.

How often an honest change gets an error or a notice:

- The latest 200 merged changes of 30 well known projects, 6,000 in all, were read shortly before 0.19.3 came out. None got an error, 7 got a
  notice and 779 had something else in the list. 0.19.2 says the same about each of them. These projects had been used before.
- Merged changes of 130 public projects, 25,542 in all, were read with 0.8.0. Four got
  an error. One marks test output, and three are JavaScript files written by hand that
  the page closes because their lines are long. 28 got a notice, and in 24 of them the
  closed file had nothing to do with the removed ones.
- 6,600 merged changes of 33 other projects were read with 0.18.1. None got an error. 8 got a notice, and
  in 6 of them the closed file had nothing to do with the removed ones. 846 more had something else in
  the list.
- 11,541 merged changes of 61 more projects were read with 0.19.0. 13 got a notice, and 22 with the version before. None of the
  9 that are gone was about a file that came from a removed one.
- 0.15.0 listed 125 of 76,206 text files that were installed on a Linux machine and had no part
  in making the rule, because of characters that the page does not show. 86 really have them, most
  often in tables of characters and in translations. The other 39 are not in UTF-8. The page
  guesses the encoding of such a file, and the report only says that a line may have some.
  0.19.2 lists one more file of that machine, and it is not in UTF-8 either.
- For the notices about pictures, PDF files and binary files there are 23,409 files that
  were installed on a Linux machine and had no part in making the rule, read with 0.11.0 and 0.12.0. 11 of them got
  a notice without a reason, all of them translated texts of a browser.

How often it finds what somebody hides: 210 real changes, hidden in up to 16 ways, were
all in the report of 0.19.0, and so were 240 source files in twelve disguises each.
[docs/measurements.md](docs/measurements.md) has the tables.

rsUnseen reads the repository through git and changes nothing in it. git is the only program that it starts, and it does not use the
network. In a clone made with `--filter` some files can be missing. The check then ends with exit code 2 and says how to get them.
While it works there can be a folder called `rsunseen-` and some numbers among the temporary files. With `--since` it holds a copy of the files that the pull request
changes, and only you can read it. The program removes it at the end, and also after Ctrl+C or when a job is cancelled. It stays only when the system kills the program.

It keeps the whole diff in memory. When there is too little of it, the check ends with exit code 2.

With 0.5.0, the report was compared with what the page itself says about 797 files.
One was different, and that is fixed.

A change that uses a mark merged earlier is never an error, so read the list too.

The tests and the action have been run on Ubuntu 24.04, macOS 15 and Windows
Server 2022. GitLab, Bitbucket and GitHub Enterprise Server have rules of their
own, and rsUnseen does not know them.

## License

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/license-light.webp"><img align="right" width="110" src="docs/images/art/license-dark.webp" alt=""></picture>

GPL-3.0-or-later, with the notice in [NOTICE](NOTICE). The generated-file rules
are ported from [Linguist](https://github.com/github-linguist/linguist), MIT,
Copyright (c) 2017 GitHub, Inc., see
[third_party/linguist/LICENSE](third_party/linguist/LICENSE).
