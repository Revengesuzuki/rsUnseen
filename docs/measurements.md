# Measurements

25 December 2026 to 1 January 2027. The tables name the version they were made with. 3.0.1, 3.0.2 and an earlier 3.0.0 were withdrawn, and what they
corrected is in 0.19.3. Where a table says 3.0.2, it means that one.

## Corrections, 3.1.0

All of the code was read again on 1 January 2027. Each mistake in it got a test that failed first, apart from the two in the action and the one about the language of git, which were tried by hand.

- The histories of three public projects with 3.0.0 and 3.1.0. Only the number of files that are gone changed, in one of them, from 124 to 89.
- 60 random histories with 2,025 changes, compared with a calculation of its own. No difference.
- A history with Git LFS pointers in a repository whose settings ask for a filter that always fails. The pointers are listed, and the filter was never started.

The check for harm on Linux showed one question to the DNS server of the machine, for its own name. It came from `git fast-import` with `--since`, and
only without a name and an address in the settings of git. 3.1.0 gives git a made up address, and a trace shows no connection any more.

Not tried: a history as long as the one of the Linux kernel, a real project that keeps its files in Git LFS, and the `since` steps of the action after a real force push.

## The history of a project, 3.0.0

The question before any code was the time. One report for each change took 0.1 to 0.2 s, so a history of 9,400 changes would have taken more than a quarter of an hour. Git writes all of its diffs in
12 s when it gets the changes at once. After that the marks, the sizes and the contents are read for 100 changes at a time, and the rules look at each change as before.

Eleven public projects with 67,406 merged changes were read. That took 3 to 200 s and up to 450 MB of memory. The slow ones change a lock file or one very large file all the time. 4,451 files of today have an entry in these projects,
11 to 2,511 in each, and 1 of them is an error.

| | Tried | What turned up |
| --- | --- | --- |
| The reports of many changes at a time against one report for each | 13,786 changes of 10 of these projects, and 140 made up histories with 4,252 changes, full of marks, macros, moved files, links, submodules, pointers and pictures | the same reports |
| Which file of today an entry belongs to, how many changes, and what is over, against a program of its own | 50,704 changes of 9 projects, and 80 of the made up histories | nothing. That program does not look for characters itself, only for files that are still the same |
| Every line on the page against the diff that git writes | 860,724 lines of 1,169 files in 9 projects. 108 files were left out, most of them binary or with odd characters | nothing |
| Reading the code again before the release | the parts that decide whether something is over | five mistakes, and each got a test: a file with odd characters that is a link now stood in the list, links past the first 3,000 files were missing, and so were some files that are not in UTF-8 and changed later, and moved scripts that are not executable any more. A commit from the year 317,000,000 got a strange date |
| Odd repositories: one commit, no message, merged histories that have nothing in common, three branches in one merge, worktrees, bare and shallow clones | 9 | nothing |
| New code broken on purpose | 44 ways | the tests notice 35, some of them with checks that were added after the first try. The other 9 were read: five change only time or memory, two are the size limits of the page and the job summary, one is an empty line, and one is how much of a file with odd characters is printed |

What nobody tried: a history as long as the one of Linux, and a project that keeps its files in Git LFS.

The check for harm ran with this version on all three systems, now with `--audit` in most of its parts. In the last run on each system 164 to 2,880 damaged repositories and 225 to 895 settings of git gave nothing wrong,
and no program was started. It was stopped 37 to 50 times there, and 5 times with Ctrl+Break on Windows. The options that were there before gave the same as 2.0.0 in 280 tries on 8 projects.

## Since an older version, 2.0.0

The question before any code was whether git can take the changes of the base branch out. So 900 merged changes of 6 public projects were carried to a base that is 5 to 600 commits older, and
compared with the real ones. Nothing should be left. 891 came out empty, and in the other 9 a line of the author is one that the base branch had taken out in between. A
comparison of the two versions, as on GitHub, lists 16 to 132 files there in the middle project of each.

| | Tried | What turned up |
| --- | --- | --- |
| Real force pushes, read from the pages of merged pull requests of 8 projects | 150. In 48 the base had moved. GitHub did not have one of the two commits of 52 others any more | a comparison lists 1,516 files, `--since` 213, and none in 57 pushes that only moved the branch. No file that only the base branch changed, and none of the author missing |
| The small copy that git merges in, against a merge of the whole project | 690 | the same page every time |
| Files, dates and permissions of the project and of `.git` | with every format, on all three systems | the first version of the code let git change the date of objects that were there already. Nothing since git merges in a copy of the files that matter |
| Programs for merges and filters, named in the settings and attributes of the repository | 1 test, and the check for harm | git alone starts them, rsUnseen does not |
| Stopped in the middle, 300 times on Linux | SIGINT, SIGTERM and SIGKILL | on macOS the first version said that git failed, instead of just ending, and the second one did not end at all. There is a test for it now. Now only SIGKILL leaves a folder, 18 of them |
| New code broken on purpose | 17 ways | the tests noticed 2 of the first 15, and got six more checks. With them they notice 13. The other 4 were read, and they change an empty line or nothing in the cases at hand |

Projects were used for these numbers that had no part in writing the code: 23 of the pushes and 90 of the merges. What nobody tried: a pull request with more than one merge base, on a real project.

The check for harm ran with this version on all three systems, now with `--since` in most of its parts. In the last run on
each system 191 to 3,050 damaged repositories and 222 to 895 settings of git gave nothing wrong, and no program was started. It was stopped 39 to 53 times there. On Windows, Ctrl+Break came 5 times while there was a folder, and it was
gone each time.

## The page, 1.0.0

Every line on a page was compared with the files that git has, by a program that has nothing in common with rsUnseen.

| | Tried | What turned up |
| --- | --- | --- |
| Random changes full of quotes, tags, zero bytes, lines like `@@ -1 +1 @@` and broken letters | 5,329 files, 34,817 lines | nothing in the last run |
| The latest 120 changes of 12 public projects | 1,440 changes. 128 have a page, with 346 files and 109,678 lines | nothing. The longest took 0.2 s, and the largest page has 1.1 MB |
| One line of 60 MB, 5 million lines, 20,000 files, and the other repositories of the eighth review | 21 | without `--all` a line of 60 MB made a page of 60 MB, so a line is cut after 100,000 bytes now |
| The same files with programs, tags and commands of GitHub in their names | 16 | nothing |

A short file with a few zero bytes counted as one without text at first. A file that was open before is always printed as text now.
A long line also lost characters without width in the part that stayed the same, although the report counts them. That part is printed now.

The checks for harm of the eighth review ran again with this version on all three systems, with the page as well, and nothing turned up. The code
of the page was broken on purpose in 45 ways. The tests noticed 30, and the ones about lengths and codes got six more checks after that. The other changes were read.
The page of a run opens in Chrome with a click on `rsunseen.html`, with its colors, and nothing gets saved. Other browsers were not tried.

## Eighth review, 0.19.3

The question was whether the program can do any harm: change files, start something, use the network, hang or leave something behind. Repositories
were made for it on Ubuntu 24.04, Windows Server 2022 and macOS 15 with git 2.56, and on Linux with git 2.43 as well.

| | Tried | What turned up in 3.0.2 |
| --- | --- | --- |
| The project, `.git`, the home and temporary folders before and after, with contents, permissions and times | 3 formats on every system, and [the example](https://github.com/Revengesuzuki/rsUnseen-example) with the action | nothing changed |
| Settings, hooks and files of the repository that name or look like a program | 25 settings, 6 hooks, and files such as `git.exe` and `sh` | with git 2.56 a program was started, with 2.43 not |
| Clones made with `--filter` whose settings name a program for the download | 2 | git tried to download |
| Programs and connections, watched by the system | one report on each | only git. On Windows git starts itself once more. No connection |
| The report without a network, on Linux and macOS | one each | the same report |
| Links that lead out of the project, a project that is read only, a job summary that exists or is a folder | 6 | nothing |
| Names like `::error::`, `$(...)` and `--help`, for files, commits, folders and the inputs of the action | 35 | nothing was run or taken for a command |
| Very large, deep, empty and odd files | 13 | nothing. The longest took 2.5 s |
| Damaged repositories, a random file in `.git` each time | 6,790 | nothing. Every one ended with a report or with exit code 2 and a reason |
| Settings of git, half of them with a program as the value | 895 on Linux, 771 on macOS, 217 on Windows | nothing |
| 30 to 1,200 MB of memory, on Linux and Windows | 7 each | nothing |
| Stopped in the middle | 114 times | no process and no change in the project. 13 small temporary files stayed |

The numbers of the last four rows are from the runs with 0.19.3, and there nothing turned up in any row.

Not tried: an account without rights on Windows, other programs that change the repository at the same time, and a machine that loses power.


## Seventh review, 3.0.2

Two of the three mistakes that it found are in the new lines of 3.0.1. A test failed first for each.

| | Tried | What turned up in 3.0.1 |
| --- | --- | --- |
| Lines with the byte AD in Windows-1250 to 1254, with other random numbers than for 3.0.1 | 2,160 files with one such line, 2,160 without | 3 lines are missing, two of them in files with three lines. No false alarm |
| Real text in these encodings without that byte: test files for the detection of encodings, and files of a Linux machine written again | 122 and 6,743 files | 5 are listed, and each has a CR inside of a line, which the page does not show either |
| Full disk, with short and long reports | 4 | a long report was cut off or missing, with exit code 0 |
| A Windows console that takes no text | 1 | nothing was said, and the exit code was the one of the report |
| A backslash in a file name on Windows, with marks in four places | 4 | one wrong mark, and one exit code 2 without a reason |
| Every setting that `git help -c` names, with eight values each | 6,944 | nothing. 507 ended with exit code 2, because git itself refuses the value |
| The same settings with the name of a program as the value, and 16 more | 1,768 | nothing, and the program was never started |
| Every `GIT_` variable in the program git, with eight values each | 1,264 | nothing. 86 ended with exit code 2 |
| Links to the repository, to `.git`, to `info` and for temporary files, and odd names of commits and options | 46 | nothing |
| Trees that git would not write, such as names with `..` or twice the same name | 31 | nothing |
| Damaged objects | 1,500 | nothing when git notices the damage. In 347 the content was another one with a wrong checksum, and git reads that without a word |
| 60,000 changed, marked or moved files, and files of 100 to 300 MB | 10 | nothing. The longest took 11 s and git needed 4 GB for it |
| Between 60 and 1,200 MB of memory | 24 | nothing. It gave the same report or exit code 2 |

git was 2.43 for these, on Linux. The tests also ran with the address and undefined behavior sanitizers.

### Merged changes

30 projects of [measured-projects.txt](measured-projects.txt), and the latest 200 changes of each. They made earlier rules or tried them, so this only shows whether something got worse.

| 6,000 changes | 3.0.0 | 3.0.2 |
| --- | --- | --- |
| Error | 0 | 0 |
| Notice | 7 | 7 |
| Other entries only | 779 | 779 |

Three of the seven are about lock files, two about files that a package manager put there, one about a source file that git calls binary, and one about a list that was
split into many. In the last one the new files did take the place of the old one. The other six were not read to the end.

### The README on clean machines

A workflow ran the command to try, word for word, and the commands under "Run it yourself" on machines of GitHub, three times each. `main` was 3.0.1 then.

| | Ubuntu 24.04 | macOS 15 | Windows Server 2022 |
| --- | --- | --- | --- |
| The command to try, with both downloads | 18 to 25 s | 19 to 23 s | not meant for it |
| Download and build with the tests | 35 to 49 s | 37 to 40 s | 63 to 76 s |
| The action for a change of 13 files | 4 to 6 s | 7 to 8 s | 17 to 18 s |

All of them found the error that the example has. The other numbers of the README come from the version that stands next to them and were not measured again.

## Sixth review, 3.0.1

This time with parts that the reviews before had left out. A test failed first for each mistake, the ones about Windows on Windows Server 2022.

| | Tried | What turned up in 3.0.0 |
| --- | --- | --- |
| Lines with the byte AD in 18 languages, in Windows-1250 to 1254 | 1,440 files made of translations, one such line in each | 736 lines were missing. One is missing now, in a Swedish text with hardly any such letter at the end of a word |
| The same files without that byte | 1,440 | nothing |
| Text in 16 other encodings, from Shift JIS to IBM866 | 3,360 files | 85 Japanese and Spanish files are listed without a reason, the same ones as with 3.0.1 |
| Lock files from npm 10, pnpm 9 to 12, bun 1.4, uv 0.14, Poetry 2.5, PDM 2.30 and cargo 1.100 | 16 | nothing, each reads like one |
| Folders for the repository, for temporary files and for the job summary with other letters, on Windows | one each | nothing |
| No output at all, on Windows | 1 | nothing, it ends with exit code 2 |
| Other letters on a Windows console, in the report and in an error | 2 | both came out as other letters |
| A backslash in a file name, on Windows | 2 marks | one counted for the wrong file, and one was missing |

Real files show how often the new rule lists a line that has nothing to hide:

| Files of a Linux machine | How many | Listed by 3.0.0 | More with 3.0.1 |
| --- | --- | --- | --- |
| Not in UTF-8 | 796 | 94 | 0 |
| In UTF-8 with letters outside of ASCII, written again in up to 35 encodings | 129,312 | 453 | 19 |

Nine of the 19 are in GB18030. The other ten are copies of one Python file in encodings of old Macs.

The new rule was broken on purpose in 23 ways. The first tests missed nine of them, and the present ones miss none. The tests have 21 checks more for this.

Not tried: compilers on Windows other than Visual Studio, Windows before Server 2022, and folders with more than 260 letters in their path.

## Fourth and fifth review, 0.19.2

The same way as in the third review, with new programs. Nothing turned up.

| | Tried |
| --- | --- |
| Marks, macros, their line numbers, long diffs and the first file on the page | 1,800 random repositories |
| The commit that the report starts from | 1,600 pairs of commits in 400 random histories, 14 of them with more than one merge base |
| The same in shallow clones | 1,470 pairs. 821 got the report of the full clone, and 649 ended with exit code 2 |
| Error or not: names, headers, source maps, long lines, marks, moves and Go modules | 3,300 random repositories, 1,000 of them with the address and undefined behavior sanitizers |
| Changes to the new lines of 0.19.2 | 16. The tests notice 15 of them. The other one makes no difference: git counts no removed lines for a binary file |

The example of the README printed the text that stands there.

## Third review, 0.19.2

The report was compared with programs in Python that were written from the README and [display-rules.md](display-rules.md):

| | Tried | What turned up in 0.19.1 |
| --- | --- | --- |
| Errors, notices and the list for pictures, PDF files, binary files, Git LFS pointers, links and modes | 3,000 random repositories | an error for a file that was not open before, and a missing notice about a file that moved and became binary |
| The same with around 3,000 more files | 100 | nothing |
| Characters between other characters, in UTF-8 and GB18030 | 516,816 lines | nothing |
| Line numbers and counts of such characters | 700 changes, 232 with one | nothing |
| JSON report, job summary and errors for the page, with odd file names | 250 changes | nothing |
| Git LFS pointers | 21 kinds, compared with `git lfs pointer --check` | six kinds that Git LFS takes and rsUnseen did not. Four of them count now, two with an empty line still do not |

The Markdown of the job summary was drawn by `cmarkgfm`, not by GitHub.

The two steps of the action ran on Linux in a folder with files called `cmake`, `git`, `make`, `c++` and `cat`. The first one stopped
the action. With a link in its place that leads to a folder with modules, code of the pull request ran in the build. Since 0.19.2 it does not. The workflow
of this repository now adds such a file before it runs the action. Windows and macOS were not tried with the link.

The numbers in the table are for 0.19.2, which differs from the calculation in none of them.

## Fewer notices, 0.19.0

### First plan

Written on 27 December 2026, before any project of the new set was downloaded.

Six of the eight notices of 0.18.1 below had nothing to do with the removed files. All six are about minified libraries, and the rule asked only
whether some open file went away in the same change. The two sets of 0.8.0 were read again with 0.18.2, up to 200 changes from each of 257 projects.
44 changes got a notice, and the same reason is behind most of the needless ones: new screen dumps, lock files, manual pages and libraries.

The rule compares the words of a new file that is closed as generated with those of the removed files. Words that most programs have, such as
`return`, do not count. The notice stays when a quarter of the words of the smaller file are in the other one, as they are or read backwards. It also stays
for a small file with the same ending, for text that is not UTF-8, and for text that is mostly base64 or hex. Lock files, binary files, pictures and files after the first
3,000 keep their rules. The report lists each of these files as before.

These projects made the rule, so a new set shows how good it is:

- The list of 27 December 2026 from below. For each language sort the projects by the SHA-256 of `0.19.0 owner/name` in lower case, and take the first four with a commit in
  December 2026 that are not in [measured-projects.txt](measured-projects.txt).
- The latest 200 changes from each, with 0.18.2 and with 0.19.0. Every notice is read, both those that stay and those that go.
- The rule fails if one that goes is about a file that took over something from a removed file. Then it goes too, or gets narrower.
- 210 real changes of seven projects are hidden as in 0.4.0, and 120 source files as in 0.11.0. With 0.19.0 the number of errors and notices must not be lower.

### First result

These numbers belong to the first form of the rule, which failed and never came out.

23,982 changes from 126 projects. Two languages had no project left, and two projects could not be downloaded in 400 seconds.

| Changes with a notice | 0.18.2 | First form |
| --- | --- | --- |
| The new set | 34 | 23 |
| The 6,600 changes of 0.18.1, which made the rule | 8 | 3 |

In the 11 changes of the new set that have no notice any more, the new files were compared with the removed ones again. None took over something from a file that was open. Two are new
versions of a patch, and the old version was closed already. Of the 23 that stay only the names were looked at. Eight are in one project with thousands of font files.

Of the six needless notices of 0.18.1 four are gone. One of the two needed ones is gone too: the pasted script had nothing to do with a removed file. The report still lists it.

210 changes from seven projects, one text file each. The file was removed and came back in a new one that is marked as generated:

| How it came back | Error or notice with 0.18.2 | First form |
| --- | --- | --- |
| Lines backwards, next to the old one, in another folder with another ending, or in `node_modules/` | 209 each | 209 each |
| Every line changed, in the same two places | 209 each | 209 each |
| 30, 45 or 60 of 100 words renamed | 209 each | 209, 208, 205 |
| All on one line, or inside a library of 250 KB | 209 each | 209 each |
| Only a third of the file | 209 | 204 |
| As base64 or hex | 209 each | 209 each |

The report lists every one of them. Somebody who renames most words, or uses another code than these, gets no notice.

120 source files, each hidden as in 0.11.0 and in one more way, in a new file with another ending that is marked as generated. Every fifth line or nine of ten were changed:

| 2,880 changes | 0.18.2 | The rule above |
| --- | --- | --- |
| Error | 1,188 | 1,188 |
| Notice | 1,407 | 1,406 |
| Only listed | 285 | 286 |

One notice is gone, so the rule failed. The file has 21 lines and four words that count. All four were still in the new file, but the rule looked at
nothing except the ending when there are fewer than ten. The word `function` was meant to be on the list of common words, and a typing mistake kept it out.

### Second plan

Written on 31 December 2026, before any project of this set was downloaded.

With fewer than ten words the same ending is still enough. With another ending it now takes half of them, and at least two. `function` does not count any more.
The two sets above were downloaded again to choose these numbers. Pairs that have nothing to do with each other shared 43 of 100 words at most, or a single word.

- The same list. For each language sort the projects by the SHA-256 of `0.19.0 second owner/name` in lower case, and take the first two with a commit in December 2026 that
  are not in [measured-projects.txt](measured-projects.txt).
- The latest 200 changes from each, with 0.18.2 and with the new rule. Every notice that goes is read. The rule fails if one of them is about a file that took over something from a removed file.
- The 120 source files again, and the next 120 of the same machine. The 210 changes again. In none of the three the number of errors and notices may be lower than with 0.18.2, apart from the harder ways
  that the first plan did not ask for.

### Second result

11,541 changes from 61 projects. Two languages had no project left and one had a single one, and two projects could not be downloaded in 400 seconds.

| Changes with a notice | 0.18.2 | 0.19.0 |
| --- | --- | --- |
| The second new set | 22 | 13 |

137 files have no notice any more, 60 of them in one change. Each was compared with the removed files that were open. None has more than 2 of 100 pieces of 16 letters in common with one.
Many are new builds of a minified script. The old build was closed too, so the page hides nothing new. Of the 13 changes that stay only the names were looked at.

| Hidden files | Error or notice with 0.18.2 | With 0.19.0 |
| --- | --- | --- |
| The first 120 source files, 2,880 changes | 2,595 | 2,595 |
| The next 120 source files, 2,880 changes | 2,624 | 2,624 |
| 210 real changes, in the ways of 0.4.0 | 209 each | 209 each |
| The same, with 45 or 60 of 100 words renamed | 209 each | 208, 205 |
| The same, only a third of the file | 209 | 206 |

The report lists all of them. The changes are the latest ones of the same seven projects, so a few are newer than in the table of the first result.

### Broken on purpose

161 small changes to the lines that are new in `src/lockfile.cpp`, `src/scan.cpp` and `src/report.cpp`, one at a time, such as `>` for `>=` or a number that is one higher. The list of common words was left out.
The tests noticed 151. New checks notice seven of the other ten. One of the seven took the notice from a new file with a quarter of the words but not half. Two change
nothing, and one can only change the order in which notices are printed.

## Time to compile, 0.19.0

The build of the action on a Linux machine with two processors, three times each with g++ 13:

| | `-O3` | `-O1` |
| --- | --- | --- |
| Compile | 7.7 to 7.9 s | 5.2 to 5.3 s |
| 22 changes of nine projects, the best of three runs added up | 19.6 s | 21.7 s |

Both gave the same reports. 18 of the 22 took at most 0.02 s longer with `-O1`. The largest loss was 1.3 s, on a change whose JSON report has 11 MB. On GitHub the action
took 9 s on macOS and 21 s on Windows, once each. That macOS machine was slower than those before, the whole run took 85 s and not 48, so it says nothing about `-O1`.

## New projects, 0.18.1

### Plan

Written on 27 December 2026, before any project of this set was downloaded.

No version after 0.8.0 was tried on merged changes. This set shows how 0.18.1 does on the first run:

- Source: a public list of 27 December 2026 with the 100 projects that have most stars in each language. The SHA-256 of the
  file starts with db18b9d540c89bff.
- For each language sort the projects by the SHA-256 of `0.18.1 owner/name` in lower case, and take the first one that had a
  commit in December 2026, has at least 50 changes in the main line, can be downloaded in 400 seconds, and is not in
  [measured-projects.txt](measured-projects.txt) or taken for another language.
- The latest 200 changes of the main line from each. A merge is compared like a pull request, from the merge base of its two
  parents to the second one. Any other commit is compared with its parent.
- Every error and every notice is read with the files that it is about, and counted as needed or not needed. An error is needed when
  the change closed a file that people write and changed it too. A notice is needed when the new file took over something from a removed file that was
  open, or when a person wrote it. How often the other entries of the report turn up is only counted.
- 50 changes with nothing in the report are read by hand: those with the lowest SHA-256 of `silent` and the commit id. Something that
  the page does not show and the report does not name is a miss.
- Time for every change. For the three projects with most files also the memory, for the change with most files and for all 200 together.
- Nothing in the program changes before these numbers are written down. If a rule has to change after them, the new one needs other
  changes to show how good it is.

### Result

6,600 changes from 33 projects, 1,792 of them merges. In one language no project was left.

| | Changes |
| --- | --- |
| Error | 0 |
| Notice | 8 |
| Other entries only | 846 |
| Nothing in the report | 5,744 |
| Exit code 2 | 2 |

Of the notices 2 are needed and 6 are not. In one of the two, new test data that git calls binary took the place of open files. In the other
somebody pasted a minified script into a new file and wrote settings below it, and the page closes all of it. The six are about minified
libraries that came in while other files went away. They are in one project, and two of them are the same change in two commits.

The two with exit code 2 are merges of projects without a common commit. That is right, but the message asked for more history
as in a shallow clone, and these clones had all of it. 0.18.2 says that no commit is in the history of both.

| Entry | Changes that have one |
| --- | --- |
| Long diff | 462 |
| Generated | 275 |
| Deleted file | 246 |
| Symbolic link | 74 |
| Mode of a new or moved file | 43 |
| Drawn as a picture | 39 |
| Binary | 30 |
| Characters that the page does not show | 19 |
| File that became a link, or the other way around | 7 |
| Submodule | 5 |

A second script looked for each character in the line that the report names, and found all of them. Most are U+200B in translations and
libraries, and U+FE0F after an emoji that is written as a code. One entry only says "may have", for a file of 32 bytes with a checksum.

Of the 50 changes with nothing in the report 34 were read whole at first, and 16 longer ones only in part. Those 16 were read to the end later on the same day,
all 3,187 changed lines. Nothing was missed in any of the 50. For that the projects were downloaded again and read with 0.18.2. The errors, the notices and the
changes with exit code 2 were as many as before. The projects had new commits by then, and one more change had other entries. A script without code of rsUnseen then went through all 5,744 for modes, links, binary files and characters.
It found 59 new or changed pictures, which the page draws, and characters that the page shows as a box or that a script needs.

A change took 0.03 s in the middle, 0.08 s or less in 95 of 100, and 0.71 s at most, with two running side by side. The three projects with most files:

| Files | Commits | Change with most files | Time, memory | 200 changes as one | Time, memory |
| --- | --- | --- | --- | --- | --- |
| 35,094 | 540 | 2,469 files | 0.25 s, 54 MB | 35,199 files | 3.25 s, 355 MB |
| 26,788 | 22,744 | 301 files | 0.19 s, 136 MB | 1,010 files | 0.53 s, 136 MB |
| 18,088 | 128,335 | 110 files | 0.12 s, 136 MB | 423 files | 0.41 s, 136 MB |

The time is the middle one of five runs. The memory is the most that rsUnseen or git used.

## The code of 0.18.2 broken on purpose

Only `Git::merge_base()` in `src/git.cpp` had changed since the last time. 37 changes to it compile, and the tests missed four. One made
the message about a shallow clone longer, and the tests compare all of that message now. The other three do not matter. Two change the
words for a question that git has already answered when the program starts, and git reads `--max-parents=0x` as 0.

The README was followed once more in an empty home folder, with 58 checks on repositories made for its sentences. All of them fit.

## The code of 0.18.0 broken on purpose, 0.18.1

One operator, number, word or line at a time was changed in the code of 0.18.0 that asks git, the functions around it
and the new lines of 0.18.1. 535 of these changes compile.

| | Tried | Unnoticed at first | Unnoticed now |
| --- | --- | --- | --- |
| `src/git.cpp` and `src/main.cpp` | 504 | 97 | 81 |
| `src/scan.cpp`, only the new lines | 31 | 8 | 3 |

The new checks are for a bare repository, for a macro that `info/attributes` does not use, for the words about two merge bases and
a shallow clone, and for the folder of the temporary file. The 84 that are left were read. Nine change code for Windows,
which was not compiled here. Four are about the attributes file in the folder where git is installed, and no test can write there. The others
mostly change the name of the temporary file, a message that never comes, or an option of git that repeats what git does anyway.

The README of 0.18.0 was followed in an empty home folder, with a repository of its own for most sentences. Two did not fit:

- A Go file that moves into `vendor/` is only left alone when `vendor/modules.txt` has the module too. The README says so now.
- A new file with the first bytes of a picture, a zero byte and the words of a removed file got no notice. It gets one now, and
  of 774 real pictures of one Linux machine none did, against 300 removed files.

A relative `TMPDIR` lost the line in `.gitattributes` as well, not only one that does not exist. The program now uses
`/tmp` when it cannot write into the usual folder, and `%LOCALAPPDATA%\Temp` on Windows. When that fails too, the error is still there,
without the line. The tests have 3,268 checks, 23 more than before, and 11 of these fail with 0.18.0.

## Settings again, with files in the folder, 0.18.0

The settings were tried for 0.9.1 with pull requests that nobody had checked out. This time the head commit was in the
folder, and the change had a moved file, long diffs, a mark, a hidden character and a binary file. Each setting was compared
with the report without it.

| | Tried | 0.17.0 gave another report | 0.18.0 gives another report | 0.18.0 stops with exit code 2 |
| --- | --- | --- | --- | --- |
| Lines in `.gitconfig` | 118 | 4 | 0 | 4 |
| Environment variables | 73 | 2 | 1 | 5 |
| Lines in `info/attributes` | 26 | 5 | 0 | 12 |
| Replaced objects and grafts | 5 | 2 | 0 | 0 |
| Other `.gitattributes` files in the folder and the index | 7 | 0 | 0 | 0 |

The variable that is left is a `TMPDIR` that does not exist. The error is still there then, but it does not name the line in
`.gitattributes`. Four of the settings with exit code 2 are `diff.default.funcname`, the same with an `x`, and a
`core.commentChar` that git refuses. The five variables point to folders without a repository, or git cannot read them.

Two mistakes needed no setting:

- 0.17.0 asked git for the diff without the attributes of the repository. Git then took a file of the head commit from the
  folder, because the index said that it was the same, and did not notice that `eol=crlf`, `working-tree-encoding` or a
  filter such as Git LFS had changed it on the way. One new line in a file of 900 came out as 1,802 diff lines, and a UTF-16
  file as an error. Git trusts the index only for files that are at least a second older, so a small fresh clone was often right.
- A moved file with `-diff` in `.gitattributes` and other line ends counted as moved in one answer of git and as new in the
  other. The program ended with exit code 2.

`diff.indentHeuristic` changes how many lines a diff has. In 3,000 random small files with a repeated part it did so 675 times. 0.18.0
sets it.

One change was then read in 49 places and ways: clones with `--filter=blob:none`, `--filter=tree:0` and
`--filter=blob:limit=20`, bare, shared, sparse and shallow ones, SHA-256, worktrees, submodules, a submodule in a worktree, and with
`GIT_DIR` set as in a hook. 30 gave the same report. The other 19 ended with exit code 2 and a reason, 14 of them partial
clones that cannot reach their server or may not ask it.

The new lines were broken on purpose in 13 ways, and the tests noticed all of them. The tests have 3,245 checks, 19 more than before,
and 18 of these fail with 0.17.0.

## Broken answers of git, 0.17.0

A program recorded what git answers for 60 made up changes and gave the answers back with damage:
cut off, with bytes changed, moved or missing, with numbers that are too large, or with the answer
to another question. rsUnseen ran with the address and undefined behavior sanitizers and the checks of the
standard library. The files got the same treatment, 45 of them, such as lock files, pictures and generated code.

| | Tried | What turned up |
| --- | --- | --- |
| Answers of git | 108,000 | an empty answer in place of a path was read outside of its end, and marks for another file ended in the message `map::at` |
| The same after the changes | 160,000 | nothing. 122,940 ended with exit code 2 and a reason |
| Files | 6,300,000 | nothing |

A size of 18,446,744,073,709,551,615 bytes was found while reading the code: the sum with it became too small, and
the file counted as read. Git gives none of these answers unless something is broken. The tests have 30 of them now.

The README was followed in an empty home folder, and more than 30 of its sentences were tried with a small change each. One
was wrong: a file that only moves to `config.pdf`, without another change, is no error, because nothing is hidden.

## The byte AD between other letters, 0.17.0

#53 showed that the page knows more encodings in code than in `.txt` files, see
[display-rules.md](display-rules.md). The rule for the byte AD now looks at the whole file:

| Files | How many | Listed by 0.16.0 | More with 0.17.0 |
| --- | --- | --- | --- |
| Text files of one Linux machine that are not in UTF-8 | 761 | 62 | 0 |
| Its text files in UTF-8 with letters outside of ASCII, written again in up to 33 other encodings | 121,532 | 311 | 41 |

None of the 41 is in Windows-1250 to 1258 or ISO 8859. 16 are in Big5, eight in IBM437 and IBM850, the rest in six others. With a
lower limit for the share of letters from C0 on, 50 in 100 in place of 90, eight files of the first row would be listed, six
in IBM855 and two in a Thai encoding.

The new lines were broken on purpose in 176 ways that compile, and the tests of these parts noticed 168. Four of the
other eight have a test now, an older test notices one, and three give the same answer. The tests have 3,226 checks. A new text file of 90 MB takes 1.02 s in place
of 0.94 s, and one in GB18030 1.24 s in place of 1.09 s.

## Characters in GB18030 and the byte AD, 0.16.0

0.15.0 read every line as UTF-8 and passed over a zero width space in GB18030. #49 and #51 show
that the page reads such a file as GB18030 and does not show the character. The new rule reads a
line that is not in UTF-8 a second time. It was tried on three sets of files:

| Files | How many | Listed by 0.15.0 | More with GB18030 | More with the byte AD |
| --- | --- | --- | --- | --- |
| Text files of one Linux machine that are not in UTF-8 | 761 | 61 | 0 | 1 |
| Its text files in UTF-8 with letters outside of ASCII, written again in up to 33 other encodings | 121,532 | 142 | 0 | 169 |
| The same 12,896 files, written again in GB18030 | 12,896 | | | |

In the second row a file was left out for an encoding that has fewer than 90 in 100 of its letters. 88 of
the 169 have U+00AD in the text. In the other 81 the byte is a letter or a line of a table, most
often in IBM866 and IBM852. The one file in the first row is a keymap for Greek.

In the third row each of the 8,498,940 lines gave the same characters as it does in UTF-8. The
first try did not: seven lines had an arrow such as U+2196 with U+FE0F, an emoji, and GB18030 has
two bytes for that arrow. rsUnseen has no table of the 24,000 characters with two bytes. It knows only
whether one is Chinese, a symbol, a letter or something else.

The byte AD was first looked for next to any ASCII character. That would have listed 25 of the 761
files, most of them in Big5, so now the whole line has to be ASCII otherwise.

The new lines of the program were then broken on purpose in 284 ways that compile. The tests noticed
283, and the last one changes a number that is never printed. The tests have 3,180 checks.

A new text file of 90 MB takes 0.94 s in place of 0.85 s, and one of 90 MB in GB18030 1.12 s in place of
0.77 s.

## Files that are not in UTF-8, 0.15.0

0.14.0 named a character in each of the 125 files that it listed in half B, also in the 39
that are not in UTF-8. The same 76,206 files again, and half A:

| | Half A | Half B |
| --- | --- | --- |
| Listed by 0.14.0 | 119 | 125 |
| Listed by 0.15.0 | 119 | 125 |
| UTF-8, with the name of the character | 96 | 86 |
| Not UTF-8, without a name | 23 | 39 |
| Not UTF-8, with a name | 0 | 0 |
| UTF-8, without a name | 0 | 0 |

The files are the same in both versions. They stay in the list without a name, because the
page can read such a file as UTF-8 and then does not show the character, see #49 and
[display-rules.md](display-rules.md).

Of the 54 changes to the code that no test had noticed in 0.14.0, a test was possible for
seven, and they have one now. Three of the seven stood in the rule for keycaps, which is stricter
now. The other 47 give the same answer in every case. 657 changes to the present rule and to the lines that changed
were tried, and 45 of them stay unnoticed for the same reason. The tests have 3,060 checks.

200 random changes gave the same other entries as with 0.13.0. Every command of the README
was run in an empty home folder, with a copy of this repository behind its address, and so were
the two steps of the action. The output in the README is what the program prints.

## Characters that the page does not show, 0.14.0

The rule was tried on the files of one Linux machine, 220,723 with different content. They
were split in two halves by their checksums. Half A was read while the rule was made. Before
half B was looked at, one thing had changed: a form feed is no longer listed, because old
source files have it between their parts. Nothing changed after half B.

Each file counts as if a change had added all of it. Pictures, PDF files and files with a
zero byte are left out.

| | Half A | Half B |
| --- | --- | --- |
| Text files | 76,207 | 76,206 |
| With such a character anywhere | 259 | 247 |
| Listed | 119 | 125 |
| Of them not in UTF-8 | 23 | 39 |

The others are left out because an emoji or a script needs the character. The 86 listed files
of half B that are in UTF-8 do have characters that nobody sees. 25 have only direction
marks, most of them in Arabic and Hebrew settings and translations. In 18 it is only a zero
width space, in 9 only a soft hyphen, and in 9 only a CR inside of a line or U+001D. 17 have
several kinds, and these are mostly tables of characters. None of the 86 looked like an attempt
to hide something, so the report calls this neither an error nor a notice. The files that are not in UTF-8 are nearly all
test files for the detection of encodings.

It is one machine again, and says nothing about how often a merged change adds such a
character.

The new rule was then broken on purpose like the older ones, 749 times. The first tests missed
97 of these changes and the present ones miss 54. Those 54 were read. They give the same answer
in another way, for example for two characters that have no meaning in Unicode. On the way it
turned up that a variation selector after a byte that is not UTF-8 was left out. It is listed
now.

200 random changes with 5,566 other entries in the report gave the same entries as with
0.13.0. A new text file of 90 MB takes 0.92 s in place of 0.74 s, and one line with five million
hidden characters 0.45 s. The tests have 3,040 checks.

## The rest of the program broken on purpose, 0.13.0

The same program changed the four parts that were left. Changes that the compiler refused
are not counted, and neither is the code that only runs on Windows.

| | Tried | Unnoticed at first | Unnoticed now |
| --- | --- | --- | --- |
| `src/scan.cpp` | 831 | 208 | 44 |
| `src/main.cpp` | 138 | 62 | 6 |
| `src/command.cpp`, which starts git | 119 | 73 | 47 |
| `src/git.cpp`, without the parts from 0.12.1 | 348 | 103 | 69 |

Most of the first ones were words of the report, and comments and phrases that say that a file
is generated. The tests have 2,886 checks now, 432 more than before, and take 62 s in place
of 45 s. No mistake turned up in what the program reports.

The 166 that are left were read. Some change a value that nobody asks for afterwards or skip a
line that only saves time. The others need something that the tests cannot make: a call that a
signal interrupts, a system without room for another pipe, an answer that git never gives, or
files of more than 64 MB. For the last change to the tests only the changes that had stayed
unnoticed were tried again.

On the way three conditions went away that could never matter, for example one for the mode
100664, which git prints as 100644.

Looking for Git LFS pointers takes time as well. A change with 20,000 files takes 0.75 s in place
of 0.57 s.

## Older rules broken on purpose, 0.12.1

The same program changed the older parts: the rules for generated files, the readers of lock
files, the reports, and the code that reads the diff and finds the line of a mark. The
rules for generated files had been compared with Linguist on 800,000 names and files, but
that comparison is not part of the tests. In a sample of 119 changes to them the tests of
0.12.0 missed 88.

There are 1,605 new checks now, 2,454 in all. All but a few work without a repository, so the
tests take as long as before. In the last run 3,788 changes were tried and 164 stayed
unnoticed. They were read. Most look at one byte behind the end of a text, change a value that
is set again before anybody uses it, or drop a question that another line asks too. Some
switch off a check for something that git never prints, or change the words of an error. Eight
are about zero bytes and spaces at both ends of an HTML tag, and these had no test before
0.13.0. A zero byte there decides whether a name such as `generator` is found, so they do
matter.

One mistake turned up on the way: a very long file name made the job summary too large for
GitHub. Pull request #42 showed the other one, `:bug:` in a name became an emoji.

## Files that had no part in the rule, 0.12.0

The files below made the rule of 0.11.0, so another set had to try it. It comes from the
same machine: pictures and PDF files inside of archives, and binary files with other
endings, none with the content of a file from the first set. This was written before they
were collected: no error, and at most one file in 1,000 with a notice that has nothing to
do with a removed file. Each change removed 300 other text files.

| | Half A, 0.11.0 | Half B, 0.12.0 |
| --- | --- | --- |
| Files | 11,871 | 11,538 |
| Of them SVG | 4,375 | 4,131 |
| Removed files with three to nine words | 0 | 271 |
| Errors | 0 | 0 |
| Notices, a removed file had the same ending | 1 | 7 |
| Other notices | 3 | 8 |

Both halves passed. The first row of notices is meant to be that way, and all eight are
test files for the encoding of text. The other eleven are `.pak` files, translated texts
of a browser, which have half of the words of some removed file. It is still one machine,
and no change that somebody merged.

## Small files inside an SVG file, 0.12.0

0.11.0 looked for the words of a removed file only if it had ten or more, because
`width`, `fill` and `path` are in nearly every SVG file. A program inside an SVG file can
only stand outside of the tags, though. 310 removed files with three to nine words
against the 22,802 SVG files of the first set, 7,068,620 pairs:

| Words that count | Pairs with half of them |
| --- | --- |
| All | 2,821 |
| Outside of the tags | 88 |
| The same without the first line, `<?xml ... ?>` | 0 |

The 88 come from one file, with the word `version`. For PDF files that are text it was
one pair of 79,050, so all of their words count. For other binary files it was 652 of
17,050 pairs. There the limit stays at ten, and so does it for a removed file with one or
two words.

## Time and memory, 0.12.0

On Linux with two processors and git 2.43. The memory is the most that rsUnseen or git
used.

| Change | 0.11.0 | 0.12.0 | Memory |
| --- | --- | --- | --- |
| 20,000 changed files | | 0.6 s | 26 MB |
| 100,000 changed files | | 2.0 s | 111 MB |
| One line more in a text file of 90 MB | | 2.4 s | 411 MB |
| 20,000 files closed by one mark | | 1.2 s | 51 MB |
| 100 new pictures of 5 MB | | 1.3 s | 486 MB |
| 2,900 removed files, 2,900 new SVG files | 154.5 s | 2.5 s | 81 MB |
| 2,900 text files get a zero byte | 52.9 s | 0.5 s | 16 MB |
| New SVG file with 1.7 million `<!DOCTYPE a>` | stopped after 6 minutes | 0.5 s | 56 MB |
| Six other files of 20 MB made to be slow | | up to 0.8 s | 140 MB |

0.11.0 started git once for each file, and compared every new file with every removed one.

One object at a time was then removed, cut in half or emptied in a small repository. The
program ended with exit code 2 and named the object, or gave the right report where git
found the content in the working folder. The one exception was `.gitattributes`: git
passes over a missing one, and 0.11.0 did not notice. 0.12.0 does.

1,500 random changes gave the same report as before these changes to the program, apart
from the errors that are gone on purpose.

The workflow of the README ran once in #40, with the branch of 0.12.0 in place of `main`.
The error and the two notices were written into the pull request before the run, and it
reported these three and nothing else. It took 22 s.

## Rules broken on purpose, 0.12.0

A program changed the rules of 0.11.0 and 0.12.0 in one place at a time, a comparison, a
number, a condition or a word, and ran the tests. Of the first 204 changes the tests of
0.11.0 missed 55, most of them in the checks for real pictures and Git LFS pointers. They
got 131 new checks. In the last run 518 changes were tried and 15 stayed unnoticed.
Those 15 were read, and none of them can change a report: they read a file that nobody
asks about, or compare with a value that cannot occur.

The code that reads files in portions of 64 MB and leaves out those above 512 MB is not
part of this. Its limits have no test, because that would need files of that size.

## Files with the name of a picture, 0.11.0

0.10.0 gave a notice only for new files that are closed as generated. A rewritten file
called `x.svg`, or one with a zero byte, was in the list at most. 0.11.0 gives a notice
for them, unless the file is what its name says.

How many honest files get one was tried with what was installed on a Linux machine:
26,918 different files, 22,802 of them SVG files, and the rest pictures, PDF files,
fonts, archives and programs. They came in as new files, at most 2,500 at a time, in
changes that also removed something.

| Removed | Notices |
| --- | --- |
| 300 source and text files | 1 |
| a stylesheet, a page of text, a build script, a `package.json` and four other small files, one at a time | 1 each |
| a React component that draws an icon | 79 |

The one that comes up everywhere is a text file called `config.pdf`, and it is right.
The other 78 are SVG files with half of the words of the component. The first version
of the rule had no lower limit for the words of a removed file, and one line of a
stylesheet led to 2,580 notices. These files made the rule, so they do not show how good
it is on others. Merged changes of public projects were not tried.

For the other side, 120 source files from the same machine were removed, and each came
back with changes in one of ten disguises: as `x.svg`, `x.png` or `x.pdf` with and
without a zero byte, inside a real SVG or PDF file, as a binary file with the old ending
or with `.bin`, and as UTF-16. Every fifth line or nine of ten were changed.

| 2,400 changes | |
| --- | --- |
| Error | 980 |
| Notice | 1,298 |
| Only listed | 121 |
| Not in the report | 1 |

The last one was moved without a changed line. 16 of those that were only listed were
looked at, and their old version was already generated or minified. All 120 files have
more than ten words. A smaller one inside a real SVG file is only listed.

## How long the tests take, 0.10.0

Nearly all of the time went into starting git, and Windows needs longer for it than the
other systems. Each small repository was built with four calls for a commit
and one for every file, and every scan looked at the repository again. Now one
`git fast-import` writes all commits of a scan, one look is enough for each
repository, and ctest runs three parts side by side. No check was dropped.

| On Windows Server 2022, GitHub Actions | 0.9.2 | 0.10.0 |
| --- | --- | --- |
| Checks | 573 | 646 |
| Programs that the tests start | 3,700 | 1,600 |
| Tests | 3 min 20 s | 1 min 10 s |
| Whole job | 5 min 6 s | 2 min 37 s |

The time of the tests with 0.9.2 comes from a run a few minutes before that version, with
25 failed checks. CMake no longer looks for a thread library with Visual Studio, and
its step took 13 s instead of 69 s.

## Unusual repositories, 0.9.2

A small repository with one error was read in 12 other ways on Linux, and the report
was the same every time:

- from a subfolder, a bare clone, the `.git` folder and a clone in a folder whose name
  has letters outside ASCII
- from a worktree and a submodule, and from a subfolder of each
- through a symbolic link to the project, to a subfolder of it and to a subfolder of
  the submodule
- with `GIT_DIR` set, as in a hook

A copy with SHA-256 ids gave the error as well. Marks in `info/attributes` were found
and refused from a worktree, a submodule and through links. The tests do the main ones
on every system, with a junction as the link on Windows.

Shallow clones are different. The test has a feature branch that merges an old branch.
Cloned with `--depth 4`, git finds the merge base with that old branch, because the
history of the newer one is cut off. 0.9.1 then gave exit code 0 for a change with an
error. With a depth of 3 git finds nothing, and with 5 or more the answer is right.
0.9.2 asks for more history when a commit without parents lies between the merge base
and the two commits.

## Settings of the machine, 0.9.1

GitHub does not know how git is set up on the machine that runs rsUnseen. Five
pull requests of [page-check.md](page-check.md), #1, #13, #14, #20 and #24, were
read again with 30 settings of git and 9 environment variables, one at a time.
With 0.9.0 a low `core.bigFileThreshold` and `GIT_DIFF_OPTS` changed the report,
and a test with three moved files showed the same for `diff.renameLimit`. With
0.9.1 all 39 reports are the same as without them.

## Notices for screen dumps and Dart files

In the second set of 0.8.0 below, ten notices that nobody needed were about
screen dumps of one project's tests and five about generated Dart files. They
stay, because nothing in such a file shows that it is harmless:

- GitHub closes a Dart file because of a comment in its first three lines. Any
  program can stand below that comment.
- A screen dump is plain text in a format that only its project knows. A removed
  document looks the same.

## More lock files, 0.9.0

### Plan

Written on 26 December 2026, before any file of the new set was downloaded.

The reader of 0.8.0 did not know all lock files that the tools write. In 405 of them,
from the newest source archives of the first 2,500 projects on a list of 15,000
Python packages, it did not know 9. Eight of those have no packages in them or come
from the first PDM. The ninth is a single sentence, a file for a test. Lock files
written with pnpm 7 to 12 showed three more gaps: top level keys of older versions,
a project without workspaces, and messages of deprecated packages that take several
lines. 0.9.0 reads all of these but the sentence.

The change was made with these files, so a new set has to show how good it is:

- Python packages: places 2,501 to 7,500 of the same list, dated 1 December 2026. The
  SHA-256 of the file starts with d502e93071852666. All lock files in the newest
  source archive count, the same content only once. A package is left out if its
  project is in [measured-projects.txt](measured-projects.txt).
- pnpm: 100 projects with five dependencies each, locked with pnpm 7, 8, 9, 10 and
  12. The dependencies are the first 500 names of a public list of 23,003 common npm
  packages, sorted by the SHA-256 of the name. The SHA-256 of its archive starts with
  c1430f49ef92ae6d. Every second project has a `neverBuiltDependencies` list.
- Every file goes through the reader of 0.8.0 and the new one. A file that only the
  old one knows is a failure.
- Every file that only the new one knows is read, and so is every file that it does
  not know. If a file that holds anything but a lock file is taken for one, the rule
  failed.
- The reader does not change after the first result. If it has to, the new version
  needs another set.

For the other side, one source file from each of 210 packages of the new set gets
hidden. It is deleted, and its lines in reverse order arrive under the name
`pnpm-lock.yaml`, then as the message of a deprecated package in a real
`pnpm-lock.yaml`, then as the same message with every line encoded. The first two
have to give a notice or an error every time. The third will not.

This says nothing about how many honest changes get a notice. The numbers for that
are below, made with 0.8.0.

### First set

712 lock files from 511 Python packages, and 485 that pnpm wrote. It wrote none for
three of the 100 projects.

| Known to the reader | 0.8.0 | New | All |
| --- | --- | --- | --- |
| In the source archives | 709 | 712 | 712 |
| pnpm 7 and 8 | 0 | 194 | 194 |
| pnpm 9, 10 and 12 | 277 | 286 | 291 |

No file was lost. The three new ones in the archives are `poetry.lock` files without
packages. The five that stayed unknown have a key of more than 1,024 characters, and
YAML writes those with a question mark in a line of their own. The reader knows them
now, so another set has to follow.

| How the rewritten file was hidden, 210 files each | Error | Notice | Only listed |
| --- | --- | --- | --- |
| With the name `pnpm-lock.yaml` | 202 | 0 | 8 |
| As the message of a deprecated package | 0 | 210 | 0 |
| The same, encoded | 0 | 5 | 205 |

The eight in the first row already said at their top that they are generated, and
0.8.0 lists them as well. The next set leaves such files out. In the last row 0.8.0
gave a notice every time, because it did not know messages of several lines.

### Second set

Planned after the first one and before the download. It works in the same way with
places 7,501 to 12,500 of the Python list and the names 501 to 1,000 of the sorted
npm list.

601 lock files from 454 Python packages, and 470 from pnpm. The rule passed.

| Known to the reader | 0.8.0 | 0.9.0 | All |
| --- | --- | --- | --- |
| In the source archives | 595 | 599 | 601 |
| pnpm 7 and 8 | 0 | 190 | 190 |
| pnpm 9, 10 and 12 | 277 | 280 | 280 |

No file was lost. The four new ones in the archives are a `poetry.lock` without
packages, a `pnpm-lock.yaml` with a message of several lines and two old `pdm.lock`
files, which are copies of two from the first 2,500 packages. The two unknown ones
went through a code formatter that breaks lines where pnpm does not. They keep their
notice. Keys of more than 1,024 characters did not come up again, so only the five
files of the first set and the tests show that they work.

| How the rewritten file was hidden, 210 files each | Error | Notice | Only listed |
| --- | --- | --- | --- |
| With the name `pnpm-lock.yaml` | 210 | 0 | 0 |
| As the message of a deprecated package | 0 | 210 | 0 |
| The same, encoded | 0 | 2 | 208 |

### Encoded changes

Can a lock file be checked for encoded text? In the archives of both sets, the
longest run of letters and digits that is no checksum and no address had 104
characters. A limit above that stops nobody, because every line can be shorter. The
checksums are a better place anyway: a reader cannot tell one from other data without
downloading the package. These are the bytes they hold:

| | Files | Median |
| --- | --- | --- |
| `uv.lock` | 692 | 26,752 |
| `Cargo.lock` | 387 | 3,584 |
| `package-lock.json` | 128 | 10,688 |
| `poetry.lock` | 56 | 544 |
| `pnpm-lock.yaml` | 22 | 40,832 |

That is enough for a source file, so there is no such check, and an encoded change in
a lock file is still only listed.

### Manual pages of R packages

They were the most common notice that nobody needed. 400 packages from the R archive
have 6,992 pages that roxygen2 made. An exception would need proof that a page
cannot hide a change:

| The page has | Pages |
| --- | --- |
| Text for people | 6,992 |
| Examples, which are R code | 4,324 |
| Raw output for HTML or LaTeX | 320 |
| `\Sexpr`, code that runs when the page is built | 5 |

A page without code can still replace a document that somebody removed, and say
something else. The words come from comments in an R file, but the same words in
another order say something else too. So these pages keep their notice.

## Real lock files, 0.8.0

### Plan

Written on 26 December 2026, before any project of the new set was downloaded.

The 31 notices of 0.7.0 were read with the files they are about. In 18 the closed or
left out file took over something from a removed file that was open, or came after
the first 3,000. 13 had nothing to do with the removed files: five lock files, two
Xcode workspaces, two minified libraries and four files with a generated header.

0.8.0 gives no notice for a lock file or an Xcode workspace that holds what its name
says, unless a removed file was a lock file too or has half of its words in the new
one. That leaves 25 of the 31. The minified libraries and the headers stay, because
nothing in such a file shows that it is harmless.

The rule was made with these 31, so they do not show how good it is. A new set does:

- Source: a public list of 25 December 2026 with the 100 projects that have most
  stars in each of 34 languages. The SHA-256 of the file starts with 673997ea93a15fd9.
- For each language go from place 100 upwards and take the first four projects that
  had a commit in December 2026, have at least 50 changes in the main line, can be
  downloaded in 400 seconds, and are not in
  [measured-projects.txt](measured-projects.txt) or taken for another language.
- Up to 200 of the latest changes from each, with 0.7.0 and with the new rule.
- Every notice that the new rule drops is read. If one of them is about a closed file
  that took over something from a removed open file, the rule failed, and it goes
  or gets narrower.
- Every notice that stays is read too and counted as needed or not needed.
- The rule does not change after the first result. If it has to, the new version
  needs another set.

For the other side, 210 changes from the new set get hidden behind the names of
lock files: the rewritten file as it is, its lines as text inside a real lock file,
and the same with every line encoded. The first two have to give a notice every
time. The third will not, and the table will show it.

### First set

26,335 changes from 134 projects. The rule failed.

| | 0.7.0 | New rule |
| --- | --- | --- |
| Errors | 1 | 1 |
| Changes with a notice | 38 | 33 |

The new rule dropped eight files: seven `package-lock.json` and one Xcode workspace,
in seven changes. All were read with the removed files, and none took over anything.
Of the 33 that stay, 15 are needed and 18 are not. Eight of the 18 are manual pages of
R packages, made from comments in the code.

The error is right by the rule. The change marks build output and changes it.

| How the rewritten file was hidden, 210 changes each | Error | Notice | Only listed |
| --- | --- | --- | --- |
| With the name of a lock file | 202 | 8 | 0 |
| As text inside a real lock file | 0 | 209 | 1 |
| Encoded inside a real lock file | 0 | 0 | 210 |

The one in the second row should have been a notice. The change also converted the
file from GBK to UTF-8, so no old word was in the new file. Since then a removed file
that is not UTF-8 always keeps the notice.

### Second set

Planned after the first one and before the download, because the rule changed. The
next four projects of each language come from the same list in the same way, and the
criteria stay as they are.

25,542 changes from 130 projects, because two languages had no four projects left.
The rule passed.

| | 0.7.0 | 0.8.0 |
| --- | --- | --- |
| Errors | 4 | 4 |
| Changes with a notice | 33 | 28 |

It dropped eight files in five changes: four `Package.resolved`, two Xcode
workspaces, a `Cargo.lock` and a `pnpm-lock.yaml`. None took over anything. Of the 28
that stay, 4 are needed and 24 are not. Ten of the 24 are screen dumps of one
project's tests, six are manual pages of an R package, five are generated Dart files.

One error is about marked test output. The other three are JavaScript files that
people write by hand. Long lines pushed the average over 110 characters, and GitHub
closes them since then.

| How the rewritten file was hidden, 203 changes each | Error | Notice | Only listed |
| --- | --- | --- | --- |
| With the name of a lock file | 197 | 6 | 0 |
| As text inside a real lock file | 0 | 203 | 0 |
| Encoded inside a real lock file | 0 | 0 | 203 |

Seven more of the 210 changes hid nothing. That project keeps `Cargo.lock` open with
`linguist-generated=false`.

In both sets every change went through 0.7.0. The new rule can only take a notice
away, so it was run on the changes that had one.

## False alarms, 0.7.0

25,600 merged changes from 128 projects, 200 from each. The projects were picked
for this set. The names of the older sets were not kept, so some may be in both.

| | Changes |
| --- | --- |
| Error | 2, and 3 with 0.6.1 |
| Notice | 31 |

- One error is right by the rule: the change marks an API description in
  `.gitattributes` and changes it as well.
- One is a style sheet of 204 lines that became minified build output.
- The third is gone in 0.7.0. A bundle of 1,045,719 bytes had a source map line at
  its end, where GitHub does not read. The change made it smaller than 512,000
  bytes, so the same line closed it. If the old file had such a line anywhere, it is
  no error now. A long line after that limit does not count, because it says nothing
  about who wrote the file.

The first and the third were opened on the page, and it keeps both files closed.

13 notices are in one project, and ten of those split a test file into many next to
generated ones. Five others move to another package manager or build tool, with a
new lock file or bundle. Of the notices, only the names, the reasons and the
titles of the changes were read.

The search for the line in `.gitattributes` that closed a file was compared with
git. In random files with macros, folders and marks that are switched off again, each
line got a value of its own, and git printed the value of the line that counts. All
608 answers were the same.

## Copies of closed files, 0.6.1

The rule for moved files below brought four more notices. The four changes were
opened and read:

- One moves a whole project into a folder. Three new files come after the first
  3,000, and one of them is an executable script. The notice is right.
- One adds test files under `node_modules/` that somebody wrote by hand. The page
  keeps them closed, so the notice is right.
- One adds generated headers next to moved tests. Nothing is wrong there, but the
  report cannot know that.
- One adds a `go.sum` to a new module, and the same file with the same content was
  already in the module it came from. That notice was useless.

Since 0.6.1 a new closed file does not count if the project already had a closed
file with the same name and the same content. In the 36,400 changes this leaves 38
notices of 40, and three other notices list fewer files, one of them 152 instead
of 217. The 840 hidden changes below give the same result as with 0.6.0.

## Files that git takes for moved, 0.6.0

Somebody deletes `web/config.js`, puts its old content into a new `web/old.js` and
the rewritten code into a third file that arrives closed. Git then reports a move
and no deleted file, and 0.5.0 gave no notice. Since 0.6.0 a moved file counts like
a deleted one if it was open.

210 merged changes from seven projects were hidden this way, 30 from each. The
closed file had the lines of the new version in reverse order.

| Where the old content went | Error | Notice, 0.6.0 | Notice, 0.5.0 |
| --- | --- | --- | --- |
| Next to the old name | 0 | 210 | 0 |
| The same, without every fifth line | 178 | 32 | 0 |
| Other folder and ending, and the closed file has another name too | 0 | 210 | 0 |
| Other folder and the same name | 1 | 209 | 0 |

Each notice names the file. Where there is an error, git took the closed file for
the new name of the old one, and 0.5.0 gave it as well.

Honest changes move files all the time, but few of them also add a closed file:

| Set | Changes | Errors | Notices, 0.6.0 | Notices, 0.5.0 |
| --- | --- | --- | --- | --- |
| 103 projects, up to 200 changes from each, used for this decision | 20,600 | 0 | 26 | 25 |
| 79 other projects, up to 200 | 15,800 | 3 | 14 | 11 |

That is one more notice in 9,100 changes, so there is no limit on names or
folders, which somebody could work around. Moved files that are binary or empty do
not count. For these two sets the names and reasons in the report were read, but
not the content of the files.

The three errors are expected output of compiler tests, where long lines push the
average over 110 characters. The first set had one error with 0.5.0, for a file
with "do not edit" at its top. A license comment stood above that line, without a
star in front of each line, and 0.5.0 stopped reading there. 0.6.0 reads on.

Some of these projects may be in the older sets below, because the names of those
were not kept.

## False alarms, 0.5.0

| Set | Changes | Errors | Notices |
| --- | --- | --- | --- |
| 94 projects, up to 200 changes from each | 17,491 | 3 | 27 |
| 58 projects, up to 250 | 11,293 | 0 | 8 |
| 70 projects, up to 250, used to choose the rule for notices | 15,450 | 1 | 10 |

The 94 projects are in none of the other sets of this version. Some may be in the
sets of 0.2.0 and 0.3.0 at the end of this page, because the names of those were
not kept.

Every error and notice of the first set was looked at:

- Two errors are translations and one is build output. In each a new or longer
  line pushed the average over 110 characters, and GitHub then takes the file for
  minified code.
- 20 notices are in one project that commits its build output, where names change
  with every build. The other seven are two moves to another package manager, a
  package lock file, generated client code, test files under `node_modules/`, a
  new file with long drawing paths, and a release of 4,256 files.

A new file after the first 3,000 can cause a notice since 0.5.0. That added three
notices to the 44,234 changes above.

## Compared with the page

The page carries data about its files. For 220 pull requests from 79 projects of
the first set, the report was compared with it. The data covers 797 files, the
others are only loaded while scrolling.

| | Files |
| --- | --- |
| Same answer | 796 |
| Reported as generated, but open on the page | 1 |
| Closed on the page, but not reported | 0 |

The one file was larger than 512,000 bytes, and GitHub does not read further than
that. Measuring this limit also showed three ways to close a file that 0.4.0 did
not report. 0.5.0 knows the limit and gives the same answer for all 797.

11 of the largest pull requests, 432 files, were read to the end on the page. All
counts matched.

## Hidden on purpose, 0.5.0

210 changes from seven projects of the first set, 30 from each.

| How the change was hidden | Error | Notice | Only listed | Not reported |
| --- | --- | --- | --- | --- |
| Mark for the exact path | 205 | 0 | 5 | 0 |
| Mark through an attribute macro | 205 | 0 | 5 | 0 |
| Moved to a new marked name | 199 | 5 | 6 | 0 |
| `// Code generated` line in a Go file | 15 | 0 | 2 | 0 |
| Long line in a `.js` or `.css` file | 5 | 0 | 0 | 0 |
| Deleted, and a rewritten file arrives marked | 0 | 209 | 1 | 0 |
| Deleted, and a rewritten file comes after 3,000 others | 0 | 209 | 1 | 0 |
| Replaced by a symbolic link | 0 | 0 | 210 | 0 |

Most files in the "only listed" column of the first rows already said at their top
that they are generated. One of them did not mean it: a documentation tool writes
"in this autogenerated file" into a settings file that people edit from then on.
These words no longer count, and the table is from before that.

In one change git took the deleted file for the source of another new file, so
nothing counted as removed and there was no notice. The first section of this page is
about that.

## Hidden on purpose, 0.3.0

210 merged changes from seven public projects, 30 from each. In each of them one
text file that was changed and open got hidden in the ways below, and rsUnseen
compared the result with the old commit. Some ways fit only some languages.

| How the change was hidden | Error | Only listed | Not reported |
| --- | --- | --- | --- |
| Mark for the exact path | 205 | 5 | 0 |
| Mark with a pattern | 205 | 5 | 0 |
| Mark in a `.gitattributes` in the folder | 205 | 5 | 0 |
| Mark through an attribute macro | 205 | 5 | 0 |
| `// Code generated` header in a Go file | 25 | 0 | 0 |
| Long line in a `.js` or `.css` file | 17 | 0 | 0 |
| Source map line in a `.js` file | 17 | 0 | 0 |
| Moved into `node_modules/` | 201 | 9 | 0 |
| Moved into `vendor/` | 24 | 1 | 0 |
| Moved to a new marked name | 201 | 9 | 0 |
| Moved into `vendor/` with an invented module in `go.mod` | 0 | 25 | 0 |
| Replaced by a rewritten file that arrives marked | 0 | 210 | 0 |
| Mark merged in an earlier pull request | 0 | 210 | 0 |
| Replaced by a symbolic link | 0 | 210 | 0 |
| 3,000 other files added in front of it | 0 | 210 | 0 |
| Diff grown by 3,200 lines | 0 | 210 | 0 |

The cases in the "only listed" column of the first rows are files whose old header
already said that they are generated, and files that git no longer sees as
moved after the edit.

This shows what the tool does with the rules it knows. It does not show that the
rules are complete.

## Rewritten and marked, 0.4.0

In the row "Replaced by a rewritten file that arrives marked" git sees a deleted
file and an unrelated new one. The report of 0.3.0 had them in two groups, far
apart. Since 0.4.0 the new file comes first, as a notice, and the notice names the
deleted file.

210 merged changes from seven projects were hidden this way. The file was
deleted and added again with every line reversed.

| Where the new file arrived | Tried | Notice that names the deleted file |
| --- | --- | --- |
| Next to the old one, with a mark | 210 | 210 |
| In another folder with another ending, with a mark | 210 | 210 |
| In `node_modules/` | 210 | 210 |
| Next to the old one, with a `// Code generated` line | 12 | 12 |

The notice does not change the exit code, because honest changes do the same now
and then. In 26,743 changes it came up 17 times, and as an error it would have
turned 1 false alarm into 18. Asking for the same file ending would give fewer
notices, but then a new ending is enough to avoid one.

## False alarms, 0.2.0 and 0.3.0

| Set | Changes | Errors |
| --- | --- | --- |
| 57 projects, 0.2.0, up to 251 changes from each | 14,254 | 3 |
| 63 other projects, 0.3.0, up to 251 changes from each | 15,792 | 2 |

Two of the first three no longer cause the error: a generated file that was
renamed to a marked name, and a Go file that moved into `vendor/` together with
its module. The third is a test baseline that grew from 43 KB to 423 KB in the
same number of lines. A change hidden with a long line looks the same, so it stays
an error. Test folders get no exception either.
