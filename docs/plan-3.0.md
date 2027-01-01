# Plan

A new main version comes out only with something new and large that people who use the program notice. Corrections, reviews and texts
get a small number. The list below was done by 31 December 2026 and is in 0.19.3.

## Next

Nothing. The program is complete with 3.1.0, and no new features are planned. If GitHub changes the page, the rules can follow with a small number.
What the program does not do is in the README and under "Not possible so far" and "Decided" below.

## Done

- 3.1.0: a review of all of the code, and corrections only, see the [list of changes](../CHANGELOG.md).
- 3.0.0: `--audit`, what the pages of all merged changes of a project left out. It says "the page does not show this", and never that something is harmful. The largest risk
  was the time, so that came first: git reads 9,400 changes in 12 s when it gets them all at once, and one report for each would have taken more than a quarter of an hour. The first trial listed
  changes, and most of what it found was gone from the projects since then. So the list goes by the files of today.
- 2.0.0: `--since`, what the author changed since the version that you have read. The first plan was to read lock files, and that is dropped: there are maintained
  open source tools that read more than 20 formats of them and say which packages changed. For this one, people have asked GitHub for years
  ([discussion 3478](https://github.com/orgs/community/discussions/3478)).
- 1.0.0: show the changes, not only their names. The report says that `web/config.js` is closed, and then a reviewer has to clone the project and
  type a git command for each file. Most people will not do that, and the change stays unread. `--format html` writes one page with all changes that the
  pull request page leaves out, and the job summary has the ones behind an error or a notice.

## Done, up to 0.19.3

- [x] No warnings from g++ 13 and clang++ 18, and the tests pass with the address and
      undefined behavior sanitizers.
- [x] Describe the JSON report and test its names, see [json-report.md](json-report.md).
- [x] See on the page what an error looks like on a file that the page draws or calls
      binary, see #36.
- [x] Run the workflow of the README with 0.10.0, and with its tag instead of `main`.
- [x] Look for false alarms and gaps in the rules for pictures and binary files that are
      new in 0.10.0, see #38 and [measurements.md](measurements.md).
- [x] Break the rules of 0.11.0 one by one and add a test for what nobody noticed, and
      try the notices on files that had no part in making them.
- [x] Measure time and memory with large changes and damaged repositories.
- [x] Follow the README on an empty folder, and run its workflow with 0.12.0.
- [x] Break the older rules the same way, and try long and odd names in errors and in the job
      summary, see #42.
- [x] Look for changes that the page shows, but not as what they are: modes, links, submodules,
      Git LFS pointers and moved files, see #44 and [display-rules.md](display-rules.md).
- [x] Break the files that were left, `src/scan.cpp`, `src/main.cpp`, `src/command.cpp` and the
      rest of `src/git.cpp`, the same way.
- [x] List added lines with characters that take no room and that the page does not warn
      about, see #46. Emoji and the letters of some languages need some of them, so try the
      rule on files that had no part in making it.
- [x] Name no character in a file that is not in UTF-8, see #49.
- [x] Find such characters in GB18030, see #51.
- [x] See how the page guesses the encoding of longer text, see #53.
- [x] Break the answers of git and the content of files at random, with the sanitizers.
- [x] Follow the README on an empty folder with 0.17.0, and try its claims and the two steps of the action.
- [x] Try the settings of git, `info/attributes`, replaced objects and environment variables again, on a
      repository with a checked out commit, see [measurements.md](measurements.md).
- [x] See which commit the page starts from when branches were merged into each other, see #55.
- [x] Partial clones, SHA-256, worktrees, bare repositories and submodules.
- [x] Name the line in `.gitattributes` when `TMPDIR` does not exist.
- [x] Break the code of 0.18.0 and the lines around it. The tests notice 451 of 535 changes, 21 of them
      with new checks, and the other 84 were read, see [measurements.md](measurements.md).
- [x] Follow the README with 0.18.0 again, on repositories made for most of its sentences.
- [x] Try the present rules on merged changes of projects that were not used before, see
      [measurements.md](measurements.md).
- [x] Read the 16 long changes of that set to the end, break the code of 0.18.2, and follow the README with it.
- [x] Fewer notices about files that have nothing to do with each other, see [measurements.md](measurements.md).
- [x] Read the report like somebody who sees it for the first time.
- [x] Hide 120 source files as in 0.11.0 with the new rule. It missed one, so the rule was narrowed and tried on another 120 files and 61 new projects.
- [x] Break the new rule and the new texts on purpose, see [measurements.md](measurements.md).
- [x] The action compiles the program in every run. That took 8 to 14 s on Linux, 17 to 27 s on Windows and 3 to 5 s on macOS in the last eight runs of each. A cache is not safe: a pull request could store
      a changed program, and later runs of the same pull request would use it. `-O1` is used on Linux and macOS now, see [measurements.md](measurements.md).
- [x] Run the tests and the action of 0.19.0 on Windows and macOS. Linux runs with every pull request.
- [x] Go through [page-check.md](page-check.md) one last time, with part 2.
- [x] Follow the README without an account, now that the repository is public.
- [x] First review: all of the code with damaged, empty, very large and hostile input. It found four mistakes, see 0.19.1
      in the [list of changes](../CHANGELOG.md), so it does not count as one of the two.
- [x] Try the released action in another public repository, on all three systems, see
      [rsUnseen-example](https://github.com/Revengesuzuki/rsUnseen-example).
- [x] Second review. The report was compared with a calculation of its own on 1,260 random repositories, and the rules for
      generated files with Linguist 9.8.2 on 500,000 random files. The tests notice 6 of 11
      changes to the new lines of 0.19.1. The other 5 are about too little memory or too few threads, and were read.
      No mistake was found.
- [x] Third review: notices, pictures, PDF files, binary files and Git LFS on random repositories, characters, odd names in the JSON report
      and the job summary, and the action in hostile folders. It found five mistakes, see 0.19.2 in the
      [list of changes](../CHANGELOG.md) and [measurements.md](measurements.md), so the count starts again.
- [x] Fourth review: marks and macros with their line numbers, sizes, the first file on the page, merge bases and shallow clones. No mistake.
- [x] Fifth review: what is an error and what is not, once with the sanitizers, the example of the README, and the new lines of 0.19.2
      broken on purpose. No mistake, so this is the second one in a row, see [measurements.md](measurements.md).
- [x] Sixth review, of parts that the others had left out: consoles and names on Windows, lock files of the newest package managers, and
      text in the encodings of Windows. It found three mistakes, see 0.19.3 in the [list of changes](../CHANGELOG.md) and [measurements.md](measurements.md).
- [x] Seventh review: the new lines of the sixth one, the commands of the README on clean machines, settings and variables of git, links, too little memory, very large
      changes and damaged repositories. It found three mistakes, two of them in those new lines.
- [x] Eighth review: whether the program changes, starts, downloads or leaves anything, on all three systems. It found two mistakes, see
      [measurements.md](measurements.md).

## Not possible so far

- What the page shows for a file that becomes a submodule, a moved file that is no longer
  executable, a `.gitattributes` that is a link, a link whose target has a character that
  takes no room, and a file name in GB18030. A push can make these, the upload page cannot.
- git 2.41 and 2.42. The program accepts them, but 2.43 is the oldest one at hand.

## Decided

- An encoded change in a lock file is only listed. [measurements.md](measurements.md)
  says why there is no check for it.
- GitLab, Bitbucket and GitHub Enterprise Server stay out. Each has rules of its own.
