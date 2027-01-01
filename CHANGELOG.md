# Changes

**Do you use 0.19.1 or an older version in a workflow? Change the tag to `v3.1.0`.** In these versions a pull request could make its own
code run in the step of the action, and change what the check says. On Linux this was fixed in 0.19.2, and on Windows in 0.19.1. With `@main` you
have the fix already.

**Do you use `v3.0.1` or `v3.0.2`? Change the tag to `v3.1.0`.** These two and an earlier `v3.0.0` came out on 31 December 2026 and were withdrawn on the same day,
because they had corrections and nothing new. All of it is in 0.19.3 and later. The `v3.0.0` that is there now is the version below.

## 3.1.0

Corrections after a review of all of the code. There is nothing new in it.

- `--audit` counted a file that is gone once for each name that it had. Now it is one file. In one project that made 89 of 124.
- `--audit` named the day of the oldest and the newest commit, and these could stand the wrong way round when somebody made a commit with a wrong clock. It names the first and the last day now.
- `--audit` wrote "Nothing of that is in the project today. 1 more is gone" when nothing was left, and now it says how many files are gone. And it called a file the same when only its mode was
  another one.
- A file that moved into `vendor/` together with its new Go module could be an error, when a package with a longer name stood before it in `vendor/modules.txt`.
- In a clone made with `--filter` the program says how to get the missing files, also when git speaks another language than English.
- With `--since`, git could ask the DNS server of your machine for the name of the machine itself, when no name and address are set in the settings of git. Nothing of the project was in it. It does not ask any more.
- The action left an empty page behind when the check could not be done. There is none now.
- Two versions of the action in the same job work. The second one could not be compiled.

## 3.0.0

- New: `--audit <branch>` goes through all merged changes of a project and lists what their pull request pages left out. There is one entry for each file that is in the
  project today, also when it had another name at the time. Files that are gone, and things that are over, are only counted. `--audit <from> <branch>` looks only at the changes after
  a commit or a tag.
- It works with every format. `--format html` has the lines of the changes, and the JSON report of a history has fields of its own, see [json-report.md](docs/json-report.md).
- Git gets the questions about many changes at a time. One report for each change took more than 0.1 s, and now it is 1 to 15 thousandths of a second in the projects that were tried.

Without `--audit` the reports, the errors, the notices and the exit codes are the same as with 2.0.0.

## 2.0.0

- New: `--since <commit>` shows what the author changed since an older version of the pull request, and leaves out what came from the base branch. It is made for
  the time after a force push, when "Compare" on GitHub mixes the two. It works with every format, and `--format html` has the lines of all these files, not
  only of the ones that the page closes.
- The action has an input `since`. With the commit before the push it adds a second part to the job summary and writes
  `${{ runner.temp }}/rsunseen-since.html`. The README has the steps.
- The JSON report gets the fields `since` and `since_files` with this option.
- The program removes what it has among the temporary files also after Ctrl+C and when a job is cancelled. Only you can read that folder on Linux and macOS.

Without `--since` the reports, the errors, the notices and the exit codes are the same as with 1.0.0.

## 1.0.0

- New: `--format html` writes one page with the changes themselves that the pull request page leaves out. Until now the report had only the names of the files. The page
  prints the changed part of a very long line, codes in place of characters that nobody can see, and the text of a file that only a zero byte makes binary.
- The job summary of the action has the lines behind each error and each notice, up to 20 files with 20,000 bytes each.
- The action writes the page to `${{ runner.temp }}/rsunseen.html`. The README has the step that keeps it.

The list of files, the errors, the notices, the exit codes and the JSON report are the same as with 0.19.3.

## 0.19.3

Programs and downloads:

- No program of the repository is started any more. With git 2.56, settings in the file `.git/config` of the repository could name one, and it ran while
  rsUnseen read the repository. That needs a `.git` folder that somebody else prepared, for example in an archive. A pull request cannot change these
  settings.
- Nothing is downloaded. In a clone made with `--filter`, git got the missing files from the server while rsUnseen asked for them, wrote them into
  the clone and could start a program from its settings for that. The check ends with exit code 2 now and says how to get the files. **If your
  workflow has `filter:` in the checkout step, take that line out.**

The report:

- It lists lines with the byte AD in more files in Windows-1250 to 1254. The page shows nothing for that byte. It was missed in lines with other letters, when the text had
  Polish, Czech or Slovak letters, or quotes and spaces as in printed French, German or Spanish. Pull request #71 shows how the page reads such files.
- Exit code 2 when a long report cannot be written, for example because the disk is full. The program wrote a part of it or nothing, and
  ended as if all was well. Short reports were right. The same goes for a Windows console that takes no text.
- On a Windows console, names with letters outside of ASCII came out as other letters. In files, pipes and GitHub Actions they were right.
- Exit code 2 on Windows when a changed file has a backslash in its name and there is a `.gitattributes` for it. Git for Windows takes the
  backslash for a folder, so a mark could count for the wrong file.

The texts:

- The README starts with what the program is for and one command to try it. It says which version its older numbers come from, what the program
  starts, and what it leaves in the folder for temporary files.
- The names and meanings of the fields in the JSON report stay until 4.0.0, except for the words of `proof`, see [json-report.md](docs/json-report.md).

## 0.19.2

- On Linux the action started its build in the folder of the pull request. With a file called `cmake` there the action
  failed, and a pull request could make its own code run in that step and change the result. The build starts in a temporary folder of the runner now.
- No error for a picture or PDF file that becomes binary, when another file with the same content was open and becomes
  binary too.
- A notice also when the open file that moved is binary now.
- Git LFS pointers with Windows line ends, without the last line end, or with one of the two addresses from before Git LFS 1.0
  count as pointers. When such a pointer became the real file, that was an error.
- Exit code 2 also when `info/attributes` has a pattern in quotes with no space behind it, or a byte order mark before a macro.

## 0.19.1

- On Windows, a file called `git.exe` in the folder that rsUnseen was started from ran instead of git. In the action
  that is the folder of the pull request. Now only the folders in `PATH` count.
- An HTML file with many `<meta` before the first `>` took minutes, two of them for 480,000 bytes. It takes less than a second now.
- With too little memory the program was aborted. It says so now and ends with exit code 2.
- Started with a closed input or output, it said that git is too old or gives no attributes.

## 0.19.0

- A new file that is closed as generated gets a notice only when it has enough words of a removed file that was open. A new minified library, screen dump or manual page
  got one whenever some open file went away in the same change. The report still lists it.
- The notice names the most similar removed file among those with the same words.
- The report says what "closed" means and how to see a change that the page does not show. The texts about notices and executable files are clearer. The names in the JSON report are the same.
- The action compiles with `-O1` on Linux and macOS. On one Linux machine that takes 5.3 seconds and not 7.8.

## 0.18.2

- When two commits have no common history, the message says so. It asked for more history as in a shallow clone, also when
  the clone had all of it.

## 0.18.1

- An error names the line in `.gitattributes` also when `TMPDIR` is a folder that does not exist or takes
  no files, or a relative path.
- Notice for a new file that starts like a picture and goes on with the words of a removed file. With a zero
  byte in it the file was not in the report at all.

## 0.18.0

- When one of the two commits was checked out, git could read a file from the working folder and not
  from the commit. With `eol=crlf`, `working-tree-encoding` or Git LFS in `.gitattributes` the report then
  called an open file binary or large, and could give an error for it.
- No more "the diff does not match the list of changes" for a moved file with other line ends and `-diff`
  or `binary` in `.gitattributes`.
- `diff.indentHeuristic` and `diff.default.binary` of the machine no longer change the report, and neither do
  replaced objects (`git replace`) and grafts, which exist on one machine only.
- Exit code 2 when `.git/info/attributes` has `diff` or `binary` in it, or a macro with the name of one in the
  repository, and when `diff.default.xfuncname` is set. Git has no option to turn these off. A comment in that file no
  longer counts.
- A line on stderr when two branches were merged into each other. The page can then start from another
  commit than git does.

## 0.17.0

- The byte AD is also found in a line with other letters, when the file looks like text in
  Windows-1250 to 1254 or has few letters outside of ASCII.
- In a file that looks like Korean in EUC-KR the report lists lines with U+3164 or U+00AD.
- It lists file names in GB18030 with a character that takes no room.
- Exit code 2 when git answers with an empty path, a size that is too large, or the marks of
  another file. Before, the program could crash or go on with a wrong answer.

## 0.16.0

- The report lists added lines with a zero width space, a variation selector or another such
  character in GB18030. The page reads that encoding and does not show them.
- It lists added lines that are ASCII apart from the byte AD. The page can take that byte for
  U+00AD, which leaves no trace.
- It looks for these characters in the target of a new or changed symbolic link too.

## 0.15.0

- In a file that is not in UTF-8 the report no longer names characters that the page does not
  show. Two bytes of Shift JIS can look like one of them. The report says that the line may have
  some. A name that is not in UTF-8 is treated the same way, and its bytes are printed.
- U+FE0F in front of U+20E3 is only left out after a digit, `#` or `*`, where it makes a keycap.
- The README has pictures.

## 0.14.0

- The report lists added lines, and the names of new and moved files, with characters that
  leave no trace on the page: variation selectors, tag letters, zero width spaces, Hangul
  fillers and others. A program can be hidden in them. It does not list the ones that an
  emoji or a script such as Persian or Thai needs, nor those that the page warns about.
- These characters are printed as codes in file names and reasons too, for example
  `a\u{e0118}.js`. 0.13.0 did that for some of them.
- The JSON report has a new kind, `characters`.

## 0.13.0

- The report lists a moved file that became executable, or no longer is. The page shows
  no mode for it and can say "File renamed without changes."
- It lists new symbolic links and those with a new target. The page prints the target like
  the line of a text file, and only an icon in the file tree tells the difference.
- It lists Git LFS pointers. The page prints the pointer and not the content of the file.
- A submodule that only got a new name was "moved from" a commit to the same commit. The
  report now says that it is still there.
- The JSON report has two new kinds, `symlink` and `lfs`.
- 432 more checks in the tests, for the words of every reason, the options and the calls of
  git.

## 0.12.1

- A name such as `:bug:/x.js` is no longer drawn as an emoji in the job summary.
- The job summary stays below 1 MiB with very long file names. A name of 300,000
  bytes made it larger, and GitHub drops such a summary.
- Three times as many checks in the tests, most of them for the rules of generated files and
  for the readers of lock files.

## 0.12.0

- Notice for a new SVG or PDF file that has half of the words of a removed file with
  three to nine words. In an SVG file only comments, text and instructions count.
- Large changes take seconds. With 2,900 removed files and as many new SVG files it was
  two and a half minutes, and with 2,900 text files that get a zero byte almost one.
- An SVG file with a million `<!DOCTYPE>` tags no longer keeps the program busy for
  minutes.
- Exit code 2 when a `.gitattributes` file is missing in a damaged repository. Git says
  nothing about it, and the marks in that file were lost without a word.
- No error when a file with the name of a picture or a PDF file moves to a name that the
  page closes. It was not open before.

## 0.11.0

- A binary file with the name of a picture is in the report when the page cannot draw
  it, for example a script with a zero byte called `config.png`. The same goes for any
  binary file called `.svg`. 0.10.0 said nothing about them.
- Notice for a new file with the name of a picture or a PDF file, and for a new binary
  file, when the same pull request removes open files. There is none when the file
  starts like its name says and does not have half of the words of a removed file.
- No error for an SVG or PDF file that had another name before, such as `logo.svg.in`.

## 0.10.0

- An SVG file is in the report, because the page draws it as a picture and shows no
  lines. The same goes for text with the name of another picture or of a PDF file.
- New errors: a zero byte that turns a text file into a binary one, and a move to the
  name of a picture or a PDF file.
- A mark on an SVG file is no error, because the page draws the file with and without
  it.
- Photoshop files are in the report, the page does not show them. BMP, ICO and WebP
  pictures are not, the page does.
- An empty file that is deleted is not in the report.
- [docs/json-report.md](docs/json-report.md) describes the JSON report.
- The tests need less than half as many calls of git and run in three parts side by
  side.

## 0.9.2

- In a shallow clone git can find a merge base that is too old, and the report could
  miss an error. rsUnseen now stops with exit code 2 when the clone ends between the
  two commits.
- Windows: a junction to a subfolder of the project works, and so does a path with
  letters that the code page of the machine does not have.
- More invisible characters in file names are printed as codes, and so are bytes that
  are not UTF-8.
- The job summary no longer draws a formula when a line of a file has `` $`x`$ ``
  in it, and stays below the 1 MiB where GitHub drops it.
- The rules for names treat a line break in a name as Linguist does.

## 0.9.1

- In a subfolder of the project, or with `--repo` on one, the report looked up
  the marks under wrong names and could miss an error. It is now the same from
  every folder.
- `core.bigFileThreshold`, `diff.renameLimit` and `GIT_DIFF_OPTS` of the machine
  no longer change the report.

## 0.9.0

- More real lock files are known, and a new one gives no notice under the same
  conditions as in 0.8.0: `pnpm-lock.yaml` from pnpm 7 and 8, with messages of
  several lines or with very long keys, `poetry.lock`, `pdm.lock` and `uv.lock`
  without packages, and `pdm.lock` from the first versions of PDM.
- A `pnpm-lock.yaml` with an empty list entry does not count as a real one. When such
  an entry was the end of the file, 0.8.0 read one byte too far.

## 0.8.0

- No notice for a new lock file or Xcode workspace that holds what its name says,
  unless a removed file was a lock file too, has half of its words in the new one, or
  is not UTF-8. The file stays in the list. This is for `package-lock.json`,
  `pnpm-lock.yaml`, `bun.lock`, `Package.resolved`, `Cargo.lock`, `poetry.lock`,
  `pdm.lock`, `uv.lock` and `contents.xcworkspacedata`.

## 0.7.0

- Errors have a line number, and GitHub shows them on the pull request page.
- The line in `.gitattributes` that closed a file gets an error as well, and the
  report names that line.
- A bundle that only became smaller than 512,000 bytes is no error when its source
  map line was there before.

## 0.6.1

- No notice for a new lock file that is an exact copy of one in the project.

## 0.6.0

- A moved file counts like a deleted one for the notice.
- No error when "generated" and "do not edit" stand below a license comment without
  stars.

## 0.5.0

- A new file after the first 3,000 can cause a notice.
- Only the first 512,000 bytes of a file are searched for signs of generated code, as
  on GitHub.
- "In this autogenerated file" no longer counts as a header.

## 0.4.0

- Notice for a new closed file when the same pull request removes open files.
- A submodule with `ignore = all` is in the report.
- `core.ignoreCase` no longer changes which names a mark matches.

## 0.3.0

- No error when the old version already said that it is generated, or when a file
  moves into `vendor/` together with its Go module.
- The report says when a long diff is the first file on the page.

## 0.2.0

- Rules for long diffs, more than 3,000 files and symbolic links, measured on real
  pages.
