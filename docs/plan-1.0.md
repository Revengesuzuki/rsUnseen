# What is left before 1.0.0

Written on 31 December 2026 for 0.19.0. New features end on 20 January 2027. After
that only mistakes get fixed, and 1.0.0 comes out on 23 January.

## To do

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
- [ ] Run the tests and the action of 0.19.0 on all three systems, look at the new time of the action, and merge it. GitHub did not start any workflow on 31 December 2026.
- [ ] Go through [page-check.md](page-check.md) one last time, with part 2.
- [ ] Set the version to 1.0.0.

## Not possible so far

- What the page shows for a file that becomes a submodule, a moved file that is no longer
  executable, a `.gitattributes` that is a link, a link whose target has a character that
  takes no room, and a file name in GB18030. A push can make these, the upload page cannot.
- git 2.41 and 2.42. The program accepts them, but 2.43 is the oldest one at hand.

## Decided

- An encoded change in a lock file is only listed. [measurements.md](measurements.md)
  says why there is no check for it.
- GitLab, Bitbucket and GitHub Enterprise Server stay out. Each has rules of its own.
