# What the pull request page keeps closed

GitHub documents only part of this. The rest was read from real pages on 25 and
26 December 2026, signed in, on the current "Files changed" page
(`/pull/<number>/changes`). Pull requests made for the purpose, 26 in all, held 494
files, each built to test one rule. Public pull requests filled the gaps.

If GitHub changes the page, this file and `src/scan.cpp` have to follow.
[page-check.md](page-check.md) is the list to find out.

## Which commits the page compares

#55, #60 and #61 have the same commits in different places. Two branches were merged into each other
twice, so git finds two merge bases for them.

| Case | Page |
| --- | --- |
| The base branch moved on, no new commit in the pull request | the same files as before |
| The base branch was merged into the pull request | only the files of the pull request |
| Two merge bases, new pull request (#60 and #61) | starts from the one that `git merge-base` prints first, the newer one |
| The same commits, pull request opened before the merges (#55) | starts from the older one, and lists `h_pr.txt` where #61 lists `h_base.txt` |

GitHub keeps a base commit for each pull request, and the page starts from the merge base of that commit and the
head. A workflow gets it as `github.event.pull_request.base.sha`. In #55 it was the tip of the base branch after the
base had been merged into the pull request, and it stayed the same when the base branch moved on and the pull request got a new
commit. The action uses it, and with it the report starts where the page does. The merge commit
that `actions/checkout` checks out is not used.

Outside of a workflow rsUnseen cannot know that commit. It starts where git does and prints a line
when there is more than one merge base.

## Generated files

| Case | Page |
| --- | --- |
| `linguist-generated` set at the head commit only | closed |
| `linguist-generated` set at both commits | closed |
| `linguist-generated` set at the base commit only | open |
| Set by a `.gitattributes` in a subfolder | closed |
| Name on Linguist's list, such as `Cargo.lock` | closed |
| `yarn.lock`, which is not on that list | open |
| `// Code generated ` line added to a `.go` file by the change | closed |
| `//# sourceMappingURL=` line added to a `.js` file by the change | closed |
| Average line length of a `.js` file pushed over 110 by the change | closed |
| Ten lines of 80 letters with two bytes each, or 50 with three, in a `.js` file | open, letters count and not bytes |

The head commit decides. A pull request can therefore close its own files.

Only the first 512,000 bytes of a file are searched for signs of generated code:

| Case | Page |
| --- | --- |
| Source map line at the end of a `.js` file with 512,000 bytes | closed as generated |
| The same with 512,100 bytes | not generated |
| Source map line that ends at byte 511,990, and 100,000 bytes after it | closed as generated |
| Lines of 150 characters up to byte 512,000, and 200,000 bytes of short lines after them | closed as generated |
| `// Code generated` at the top of a `.go` file with 1,100,000 bytes | closed as generated |

The names and content checks are a port of `generated.rb` from Linguist 9.8.2.
Which Linguist version github.com runs is not public.

## Attribute macros

`[attr]gen linguist-generated` in `.gitattributes` defines a macro, and
`config.js gen` then marks the file. One pull request with 26 files tested this.
The page did what `git check-attr` says in all of them.

| Case | Page |
| --- | --- |
| Macro with `linguist-generated` or `linguist-generated=true` | closed |
| Macro that uses another macro | closed |
| Macro that sets `-diff` as well | closed |
| Macro used above the line that defines it | closed |
| Macro defined two times, first with `-linguist-generated` | closed, the last one counts |
| `binary` defined again with `linguist-generated` | closed |
| Macro from the top folder used by a `.gitattributes` in a subfolder | closed |
| Macro defined in a subfolder | open |
| `gen=true` instead of `gen` | open |
| `gen`, and `-gen` or `-linguist-generated` in a later line | open |
| `-linguist-generated`, and `gen` in a later line | closed |
| `linguist-generated`, and `!gen` in a later line | closed |
| Macro with `-linguist-generated` or `=false` on a `Cargo.lock` | open |
| Spaces before `[attr]` | closed |
| `[attr] gen` with a space, or `[ATTR]gen` | open |
| `[attr]Gen` used as `gen` | open |

So a macro can close files without the word `linguist-generated` next to their
names.

## Upper and lower case

Another pull request with 37 files tested names that differ only in case.

| Case | Page |
| --- | --- |
| Pattern `CONFIG.TXT` or `Web/*` for `config.txt` or `web/a.txt` | open |
| Pattern `config.txt` for `Config.txt` | open |
| `Linguist-Generated` as the attribute | open |
| A file called `.GitAttributes` | ignored |
| `linguist-generated=FALSE`, `=False`, `=no` or `=0` | closed |
| `linguist-generated=false` on a `Cargo.lock` | open |
| `linguist-generated=FALSE` on a `Cargo.lock` | closed |
| `cargo.lock`, `CARGO.LOCK`, `Package-Lock.json`, `Node_Modules/` | open |
| `B.Designer.CS` | closed, like `a.designer.cs` |
| `b.NIB` | open, unlike `a.nib` |
| Source map line in a `.JS` file | closed, like `.js` |
| `// Code generated` line in a `.GO` file, or `// code generated` in a `.go` file | open |
| `//# sourcemappingurl=` in a `.js` file | open |

Only the lower case word `false` switches the mark off. Every other value sets it.

Git sets `core.ignoreCase` when it makes a clone on Windows or macOS, and patterns
then match names in any case. rsUnseen turns that off.

## Line endings, byte order marks, quotes and long lines

Pull request #20 has 54 files for this, 17 of them `.gitattributes` files. The
page closed the same 26 files as rsUnseen.

| Case | Page |
| --- | --- |
| Lines that end in CRLF, with or without a value | the same as LF |
| `linguist-generated=false` and CRLF on a `Cargo.lock` | open, the CR is not part of the value |
| CR alone as the line end | everything is one line, and only its first pattern counts |
| No line end after the last line | closed |
| UTF-8 byte order mark, file named in the first line | open |
| The same, file named in a later line | closed |
| Byte order mark, and `Cargo.lock linguist-generated=false` in the first line | closed, the line is lost |
| UTF-16, as PowerShell 5 writes it | open, no line works |
| `"a b.txt"` or `"plain.txt"` in quotes | closed |
| `"oct\303\274.txt"` for `octü.txt`, or `ü` as it is | closed |
| `"star*.txt"` | closed, `*` still matches anything |
| `"glued.txt"linguist-generated` without a space | closed |
| Opening quote only, or single quotes | open |
| `back\ slash.txt` for a name with a space | open |
| `question?mark.txt` or `class[[:space:]]x.txt` for a name with a space | closed |
| Spaces before the pattern, a tab after it, spaces at the end | closed |
| Line with 2,047 bytes | closed |
| Line with 2,048 bytes | GitHub refuses the commit |

A byte order mark makes git on the command line and the page disagree. Git skips
the mark when it reads the file from the working tree and keeps it when it reads
the file from a commit. The page does the second, and so does rsUnseen.

The upload page answered "Commit failed" for a line of 2,048 bytes, for 2,047
bytes and a CR, and for a comment of 5,002 bytes, one attempt each. 2,046 bytes
and a CR went through. These are the limits of `gitattributesLineLength` in
`git fsck`. A push was not tried. Git skips such a line, and so does rsUnseen, for
a repository that has one from earlier. The page was not seen with one.

## Pictures, PDF files and binary files

#32, #33, #34 and #38 have 87 files for this, #44 two more. The ending of the name decides, in upper or
lower case:

| Case | Page |
| --- | --- |
| Real `.svg`, `.png`, `.jpg`, `.gif`, `.bmp`, `.ico` or `.webp` | drawn as a picture |
| Changed `.svg` | both pictures side by side, the lines only after a click on `<>` |
| `.svg` with a mark, a generated name or 502 lines | drawn as a picture |
| Text in `.svg`, `.png`, `.jpg`, `.jpeg`, `.gif`, `.bmp`, `.ico`, `.tif`, `.tiff` or `.webp` | "Invalid image source." |
| Real `.tif` | the same in Chrome |
| `.pdf`, a real one or text | "Binary file not shown." |
| Real `.psd` | "Binary file not shown." |
| PNG picture called `.jpg`, or AVIF picture called `.png` | drawn as a picture |
| PNG picture called `.svg`, or a real SVG file in UTF-16 | "Invalid image source.", without a button for the lines |
| Script with a zero byte called `.png`, `.gif` or `.svg` | the same |
| Script with a zero byte called `.pdf` | "Binary file not shown." |
| Text in `.psd`, `.ai`, `.avif`, `.eps`, `.heic`, `.svgz`, `.tga`, `.zip`, `.exe`, `.docx` and 13 others | open |
| Text in `.stl`, `.geojson`, `.csv`, `.ipynb`, `.md` or `.mmd` | open |
| Text file that gets a zero byte in the first 8,000, or loses its only one | "Binary file not shown." |
| Zero byte after more than 8,000 bytes | open |
| Text file saved again as UTF-16 | "Binary file not shown." |
| Zero byte in a file with a generated name | "Binary file not shown." |
| Git LFS pointer in `.js` or `.zip` | open, the page prints the pointer |
| The same in `.bin`, with the file behind it on GitHub | the same, in a public pull request |
| Text in `.go` that becomes a pointer, or a pointer with a new sum (#44) | open, old lines and new pointer |
| Git LFS pointer in `.png` or `.svg`, without the file behind it | "Invalid image source.", the pointer after a click on `<>` |
| Git LFS pointer in `.pdf` | "Binary file not shown." |
| Line with 15,000 letters | open, to the last letter |
| Line ends that are only CR, or bytes that are not UTF-8 | open |

## Git attributes that do nothing here

`-diff`, `binary` and `diff=binary` on a text file: the page stayed open in all
seven cases. Git on the command line hides these files, GitHub does not.

## Large files

The page counts hunk headers, context lines, changed lines and
`\ No newline at end of file` lines. Bytes are bytes of UTF-8, not characters.

With n files in the pull request, the page closes a diff that is over one of
these limits:

| | Limit | Seen open | Seen closed |
| --- | --- | --- | --- |
| Lines | 3,000 / n, but at least 400 | 749 lines with 4 files, 400 with 15 | 751 lines with 4 files, 401 with 15 |
| Bytes | 120,000 / n, but at least 16,000 | 30,000 bytes with 4 files, 16,000 with 8 | 30,100 bytes with 4 files, 16,016 with 30 |

`tests/tests.cpp` has 30 of these observations, and `too_large()` in
`src/scan.cpp` agrees with all of them.

The limits apply only when the page asks for several files in one request. A
file that is loaded on its own is drawn up to 20,000 lines. 20,000 lines were
open and 20,001 were closed. GitHub also documents a limit of 500 KB, but a diff
of 512,100 bytes was still drawn, so rsUnseen has no such limit.

On a first visit the page loaded files like this:

1. A few files come with the page itself, in git's order, until 400 lines or
   16,000 bytes are used up.
2. The first file in the file tree is loaded on its own if it was not among them.
3. The rest is loaded four at a time. A single file left at the end is on its own.

This is what 14 pages did. On two others
the groups were different: the second file was loaded alone as well, or a file in
the middle was. The groups follow what is on the screen, so the window and the
speed of scrolling change them. The order of the files does not change: folders
come first and case is ignored, as in 3,467 of 3,467 files from 20 pull requests.

So with one or two files nothing is closed for its size, and rsUnseen lists
nothing. With three or more, a file over the limit is closed unless it is the one
from step 2 or ends up alone in step 3. The file from step 2 was open on all eight
pages where it was over the limit. The browser also keeps files from
earlier visits, which changes the groups. rsUnseen does not follow the groups and
lists every file over the limit.

## More than 3,000 files

The page shows "Only the first 3000 files are currently being shown." In three
public pull requests with 3,460, 4,405 and 6,372 files the list was exactly the
first 3,000 in git's order, sorted by the bytes of the new path. The rest is not
on the page at all.

## Symbolic links

When a file turns into a symbolic link, or back, git writes two diffs: the old
content removed and the new content added. The page has room for one. It counts
both in the file header and draws the new content twice:

| Change | Page |
| --- | --- |
| A file with 205 lines became a link | "+1 -205", and the new target two times. The 205 lines are not shown |
| A link became a file with 205 lines | "+205 -1", and the new lines two times. The old target is not shown |
| A link became a file with 203 lines, last file of the first group | "+203 -1" and "This file was deleted.", with a "Load Diff" button |

Four public pull requests with 35 such files were looked at, 13 of them turned
into links, and all of them followed this. The third row depends on how the page
groups the files: the same file was drawn when it was loaded in another group.

Three more had 70 new links and four with a new target, and ten of them were opened. Each
looked like a text file with one line, the target, and a sign for the missing line end. The
header had no mode and did not say that it is a link. Most were called `.svg` and were not
drawn. The one difference is in the file tree, where a link has another icon. rsUnseen looks for
characters that take no room in the target too. Nobody has seen a link with one on the page.

## Moved files

#44 has four of them, made with the upload page and the editor of GitHub. The page and git
agreed on what counts as moved, with 51 and 99 in 100 on one side and 45 on the other.

| Change | Page |
| --- | --- |
| Only another name | both names, and "File renamed without changes." |
| One line of 500 changed | both names and the changed line |
| 45 of 100 lines changed | both names, closed for its size like any other file |
| 55 of 100 lines changed | a deleted file and a new one |
| Mode 100755 instead of 100644, no line changed | both names, and "File renamed without changes." The mode is not shown |
| The same with a new first line | both names and the line. The mode is not shown |

The upload page cannot change a mode. The last two rows are three files in two public pull
requests. Nobody has looked at a moved file that is no longer executable.

## Characters that take no room

The page has a warning above the file, a button that shows them and a sign at the line for
eleven characters: the direction marks U+202A to U+202E and U+2066 to U+2069, and two of
the tag characters, U+E0001 and U+E007F. It says nothing about any other.

#46 has 675 lines with one character between the letters a and b, in Chrome on Windows. A
script compared the width of each line with that of `ab`:

| Characters | Page |
| --- | --- |
| U+00AD, U+034F, U+17B4, U+17B5, U+180B to U+180F, U+200B to U+200D, U+2060 to U+2065, U+206A to U+206F, U+FEFF, U+FFF0 to U+FFF8, U+1D173 to U+1D17A | no room |
| Variation selectors, U+FE00 to U+FE0F and U+E0100 to U+E01EF | no room |
| Tag letters and other tag characters, U+E0000 to U+E01FF and U+E0FFF tried | no room |
| U+061C, U+200E and U+200F, direction marks of single letters | no trace and no warning |
| Hangul fillers, U+115F, U+1160, U+3164 and U+FFA0 | an empty place |
| U+2028 and U+2029, which end a line in JavaScript | like a space |
| CR in the middle of a line, form feed, U+001D | no room |
| Other control characters, U+FFF9 to U+FFFB, U+1BCA0 to U+1BCA3, private and unassigned ones | a box |
| Four of them in the name of a file | the name without them, in the file tree and above the file |

"Show hidden characters" shows the eleven and leaves the others as they are. In #44 a string
with 14 variation selectors looked like `""`, and a comment with six tag letters like the
same comment without them.

Except for the form feed, which old source files have between their parts, rsUnseen lists
all of these that have no warning. Some of them are needed, and those are left out:

| Character | Left out |
| --- | --- |
| U+FE00 to U+FE0F | one after a symbol or a letter from U+1000 on, `©` or `®`, and U+FE0F between a digit, `#` or `*` and U+20E3, a keycap |
| U+E0100 to U+E01EF | one after a Chinese character |
| U+200D | between two symbols, or next to a letter of a script that joins letters |
| U+200C | next to such a letter, for example in Persian and Hindi |
| U+200B | next to a letter of a script without spaces, for example Thai and Khmer |
| U+061C, U+200E, U+200F | one at a time in a line with a letter that is written from right to left |
| U+115F, U+1160, U+17B4, U+17B5, U+180B to U+180F | with the Korean, Khmer or Mongolian letters they are made for |
| Tag letters | up to six between a black flag and U+E007F, as in the flag of Wales |
| U+FEFF | at the start of a file |
| CR | at the end of a line |

A second one in a row is listed, apart from CR. Somebody can still hide a little in a text
that is full of such letters or of emoji, one character after each of them.

## Files that are not in UTF-8

The page guesses the encoding, and the ending of the name plays a part in it. #49, #51, #53 and #71 have
117 files for this, with up to 121 lines.

In `.txt` files, and in one with the unknown ending `.zzz`:

| Text | Page |
| --- | --- |
| Chinese in GBK or GB18030 | read as what it is. A zero width space and variation selectors in GB18030 leave no trace, also when one byte is wrong and shown as `�` |
| Turkish or Russian in UTF-8 with a zero width space, and one byte that is not UTF-8 | read as UTF-8. The byte is `�`, the space leaves no trace |
| Shift JIS, EUC-JP, EUC-KR, Big5, Windows-1250 to 1256, ISO 8859-1, 8859-5 and 8859-8, KOI8-R, IBM866 | read as UTF-8, with `�` for most letters |
| Two bytes of Shift JIS or EUC-JP that are U+034F or U+00AD in UTF-8 | read as UTF-8, and the character leaves no trace |

In code. All of this was seen in `.js` files, and the first two rows also in `.c`, `.html`, `.php` and `.py`
files. For the second one there were `.cs`, `.csv`, `.java`, `.rb` and `.sh` files too:

| Text | Page |
| --- | --- |
| 60 lines of French in Latin-1 | read as Windows-1252, where the byte AD is U+00AD and leaves no trace |
| ASCII with few other letters, with one Chinese word, or with variation selectors in UTF-8 and a wrong byte | read as Windows-1252 as well. Characters of UTF-8 or GB18030 are there to see, as `ó „˜`, `6¤7` and the like |
| Windows-1250, 1251 and 1254, tried with Polish, Russian and Turkish | read as what it is, and the byte AD leaves no trace |
| 30 lines from translations into Czech, French, German, Polish, Romanian, Slovak, Spanish, Swedish and Turkish, in Windows-1250, 1252 and 1254 (#71) | every letter, quote and dash is right, and the byte AD leaves no trace |
| GB18030 (also `.c`) | read as what it is, and a zero width space leaves no trace |
| EUC-KR | read as what it is, and U+3164 is an empty place |
| Big5, Shift JIS and KOI8-R | read as what it is. The byte AD is a letter, a part of one or a line there |
| Hebrew in Windows-1255 | `�` for all letters |
| Persian in Windows-1256 | read as Windows-1255. The byte of U+200C is a control character there, a box |

rsUnseen does not guess like this. It reads each added line as UTF-8 and, if it finds nothing, as GB18030.
It looks for a line that has the byte AD and is ASCII otherwise. Where the file has at most ten other letters, or
bytes like text in Windows-1250 to 1254, the byte AD counts in every line. For that, nine of ten bytes that are
no quote, dash, space or other sign have to be letters there. Where the file has bytes like Korean, U+3164 and U+00AD
in EUC-KR count. For a file that is not in UTF-8 the report only says that a line may have such a character.

Three things are not found. The byte AD between other letters is missed in Windows-1252 when hardly one of twenty such letters stands
at the end of a word, because the file then looks like text with two bytes for each letter. In a file with few other letters, the byte AD right behind one of them can be
the second half of a Chinese letter. And FD and FE are direction marks in Windows-1255, but letters
in Turkish and Russian text.

A file name is read as UTF-8 and as GB18030. The upload page cannot make a name in GB18030, so nobody
has seen what the page does with it.

## Everything else

| Case | Page |
| --- | --- |
| Binary file | "Binary file not shown." |
| Deleted file | closed behind "Load Diff" |
| Submodule | the two commit names, the names of the changed files with their line counts, or only how many there are. Never the lines |
| Submodule with `ignore = all` in `.gitmodules` | shown, although git leaves it out |
| Submodule with a new name at the same commit | both names, and "updated from 0000000 to" the commit it was at before |
| Mode change on a file that keeps its name | shown in the file header, also next to changed lines |
| New file with mode 100755 | the mode is not shown |

The file names were seen in a public pull request whose submodule is a public
repository on GitHub. The same pull request had `ignore = all`. In the data of
the page for 21 other submodules the names were there for 1 to 26 changed files, and in one
more pull request, also with `ignore = all`, for 43.
For 224 to 2,966 there was only the number.

Nobody has looked at a file that becomes a submodule. The upload page of GitHub cannot make
one.

## Errors of a workflow

A workflow can report an error for a file with
`::error file=config.js,line=3::text`. Pull request #24 reported ten and a warning.

| Reported on | Page |
| --- | --- |
| A line that the change adds | below that line |
| Another line of the diff | below that line |
| A line outside the diff | the page adds the lines around it and shows it there |
| A line of a closed file | in the list of alerts, and below the line after "Load Diff" |
| A file that the page draws or calls binary (#36) | in the list of alerts, no text at the file |
| An open or closed file, without a line | not shown |
| A file that the pull request does not change | not shown |
| A file with letters outside of ASCII in its name (#42) | not shown |

In #42 the 18 files had odd names. 15 of them, with spaces, commas, percent signs, Markdown
or 249 letters in the name, looked like any other file with an error. `café.js` (with the
accent as a character of its own), `ü ş 手.js` and `🐛.js` had no red cross and no text at the
line. The page of the workflow run
listed all 18, and the data of the pull request page had the three errors under the right
names. rsUnseen cannot change that. An error on the line in `.gitattributes` still
names such a file.

GitHub keeps the first 4,096 characters of a message.

Every other file with an error that is shown has a red cross in the file tree, open or
closed. Without a line there is no cross either. The warning was shown like the
errors.

GitHub [documents](https://github.com/actions/toolkit/blob/main/docs/problem-matchers.md)
a limit of 10 errors for each step. The action therefore reports up to five
`.gitattributes` lines first, each with the files it closes, and then the files.

## Text in a job summary

Names and lines of files go into the job summary. #30 wrote a table with 29 odd names
to see what the page makes of them. HTML entities and backslashes keep Markdown
characters as they are, with three exceptions outside `<code>`:

| Text | Page |
| --- | --- |
| `` $`x`$ ``, also with `&#96;` for the backtick | drawn as the formula x |
| `www.example.com/x.js` | a link |
| `:bug:/x.js`, when no letter stands in front of it (#42) | 🐛/x.js |

rsUnseen puts the dollar sign into a `<span>`, which GitHub
[recommends](https://docs.github.com/en/get-started/writing-on-github/working-with-advanced-formatting/writing-mathematical-expressions).
Since 0.12.1 the colon gets one too, and #42 then showed the names as they are. The links
stay, because their text is still the whole name. A name with 4,017 letters was there from
the first to the last one.

## How the port and the predictions were checked

The generated-file rules gave the same answer as the Ruby original on more than
800,000 names and files, most of them Linguist's own samples with lines added,
removed or swapped. The only differences were PDF files renamed to `.js` or
`.css`, and rsUnseen skips that check for binary files. For 0.9.2 it was done again
with 800,000 names and files put together from pieces of the rules, half of them with
line breaks in the name, and there was no difference.

The page carries data about its files, and among them is whether a file counts as
generated, binary, deleted or a submodule. For 220 public pull requests from 79
projects this was compared with the report, 797 files in all. One was different: a
`.js` file with 809,000 bytes, which led to the limit of 512,000 bytes. With that
limit all 797 are the same.

19 public pull requests with 593 files were also read to the end on the page:
files closed as generated, closed as large, binary, deleted, and open. All counts
matched.
