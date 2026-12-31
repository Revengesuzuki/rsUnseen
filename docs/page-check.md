# Checking that the page still works this way

GitHub does not announce changes to its pull request page. Go through this list
before a release, or when somebody reports a wrong result.

Last run: 31 December 2026, for 3.0.0, both parts. Part 1 gave the numbers in the table, with 28 files for #1 and 4 for #18. The
crosses in #24 and #42 and the warnings in #46 were as described. The signs at the lines of `w_ignorable1.txt` were not looked at. For part 2 each
of the six was found in a public pull request from a search, and looked as described.
The names from the console were not compared with rsUnseen one by one, only their numbers and reasons with this table.

The run before: 26 December 2026, for 0.9.1. Everything was as described. #1 had 24
closed files. A submodule with `ignore = all` was not looked at again, the last
time was earlier on that day. For 0.10.0, on the same day, the console gave the numbers
in the table below for every pull request, with 24 for #1. Part 2 was not repeated.
0.11.0, 0.12.0 and 0.12.1 came out on that day too, and only #38, #40 and #42 were new. So did 0.13.0, with #44, and
0.14.0, with #46. For 0.15.0, on 27 December, only #49 was new,
for 0.16.0, on the same day, only #51, for 0.17.0 only #53, and for 0.18.0 only #55, #60 and #61. 0.18.1 to 3.0.0 have none, and for
3.0.1, on 31 December, only #71 was new. 3.0.2 has none.

## 1. Files that should be closed

These pull requests of this repository were made for measuring. Sign in, because
the page can look different without an account.

| Pull request | It holds | Closed on the page |
| --- | --- | --- |
| #1 | marks, generated names and headers, long diffs, a binary file | 25 of 41 |
| #10 | very long diffs | 6 of 7, the first one is open |
| #13 | attribute macros | 14 of 26 |
| #14 | upper and lower case | 16 of 37 |
| #18 | files around 512,000 bytes | 3 of 4, as generated. The fourth may be open |
| #20 | line endings, byte order marks, quotes and long lines in `.gitattributes` | 27 of 54, one of them as binary |
| #24 | errors of a workflow, on files and lines | 3 of 8 |
| #30 | long lines with letters of one, two and three bytes | 1 of 8 |
| #32 | text in files that the page may draw, zero bytes, Git LFS | 6 of 21 |
| #33 | text in files with 35 endings | 19 of 40 |
| #34 | real pictures, and marks on pictures | 12 of 13 |
| #36 | errors on a drawn and on a binary file, red crosses at both | 2 of 4 |
| #38 | files with the name of a picture or a PDF file that hold something else | 13 of 13, two of them as real pictures |
| #40 | the workflow of the README, one error and two notices | 4 of 5 |
| #42 | errors on 18 files with odd names, a job summary with odd names | 0 of 24 |
| #44 | moved files, Git LFS pointers, characters that take no room | 4 of 12, one of them only moved |
| #46 | characters that take no room, one in each line or name | 0 of 18 |
| #49 | text in eleven encodings, some of it with characters that take no room | 0 of 20 |
| #51 | text in Latin-1, Windows code pages and GB18030, with characters that take no room | 0 of 16 |
| #53 | longer text in 18 encodings, and the same text with 12 endings | 0 of 72 |
| #55 | two merge bases, opened before the merges. `h_later.txt` and `h_pr.txt` | 0 of 2 |
| #60 | the other way around. `h_base.txt` | 0 of 1 |
| #61 | the commits of #55, opened after the merges. `h_base.txt` and `h_later.txt` | 0 of 2 |

#32 to #40 count a file as closed when the page draws it or says "Binary file not
shown."

They were made against the branch `lab-base`, which stays for the next ones. #33 was
made against the branch of #32, #34 against that of #33, #38 and #44 against that of #32, so
these branches stay as well. #55, #60 and #61 need `lab-history-base`, `lab-history` and
`lab-history-copy`. Those of #36, #38, #40, #42, #44, #46, #49, #51 and #53 are still there too, the others are
deleted. GitHub keeps the commits under `refs/pull/<number>/head`.

Print what rsUnseen expects:

```
git fetch origin refs/pull/13/head
rsunseen --direct --all 37d59fb FETCH_HEAD
```

Then open `/pull/13/changes`, paste this into the browser console and wait. It
scrolls through the page and prints every file that has no diff, with the reason.

```js
(async () => {
  const ids = new Set([...document.querySelectorAll('div[id]')].map(d => d.id).filter(id => /^diff-[0-9a-f]{64}$/.test(id)));
  const closed = [];
  for (const id of ids) {
    const file = () => document.getElementById(id);
    file().scrollIntoView();
    for (let i = 0; i < 25 && !file().querySelector('table') && !file().innerText.includes('Load Diff'); i++)
      await new Promise(done => setTimeout(done, 200));
    const why = file().innerText.match(/generated files|Large diffs|deleted|Binary/)?.[0];
    if (!file().querySelector('table')) closed.push(`${file().querySelector('h3').innerText}  ${why}`);
  }
  console.log(`${ids.size} files, ${closed.length} closed\n${closed.join('\n')}`);
})();
```

- [ ] The number of files is right. If it is 0, the page is built differently now
      and the script needs new selectors. Compare by eye.
- [ ] Every file the console prints is in the list from rsUnseen.
- [ ] The console says "generated files" for the same files as "Closed as
      generated".

In #24 every changed file but `lab.yml` and `e_plain.go` has a red cross in the file
tree, and the list of alerts has eight entries. [display-rules.md](display-rules.md)
says where they are.

In #42 every `.js` file but `café.js`, `ü ş 手.js` and `🐛.js` has a red cross. When these three
have one as well, a sentence in the README is out of date.

Files under "Closed as large" may be open. Which ones depends on the window, so
the counts for #1 can move by a few.

In #46 seven of the ten `r_` files have a warning above their lines, all but `r_061c.txt`,
`r_200e.txt` and `r_200f.txt`. So has `w_ignorable1.txt`, with a sign at line 73 and one at
line 199. When other files or lines get one, `kWarned` in `src/characters.cpp` is out of date.

## 2. Things to look at

The files above cannot show these six. Take any public repository that merges
through pull requests and look for examples in its history:

```
git log --first-parent --no-renames --raw --shortstat --format='%h %s' -n 2000
```

The pull request search of GitHub finds most of them without a clone, for
example with `is:pr is:merged symlink in:title`.

- [ ] `:100644 120000`, a file became a symbolic link. The header counts the
      removed lines, the new target is there two times, and no removed line is
      shown.
- [ ] `:160000 160000`, a submodule moved. The page names the commits, or the
      changed files with their line counts, or only says how many files changed.
      It shows none of the lines. The same is true
      with `ignore = all` in `.gitmodules`. The code search of GitHub finds
      projects with `path:.gitmodules "ignore = all"`.
- [ ] `:000000 100755`, a new executable file. The page does not say so.
- [ ] `:100644 100755` and `R`, a moved file that became executable. The page shows both names
      and no mode.
- [ ] `:000000 120000` or `:120000 120000`, a link. The page prints the target like a line of
      text, and only the icon in the file tree is another one.
- [ ] More than 3,000 files changed. The tab says "3000+" and the counter
      "0 / 3000 viewed".

## 3. Linguist

- [ ] The newest release is the one in `kLinguistVersion` in `src/generated.h`.
      If not, compare `lib/linguist/generated.rb` between the two.

```
git ls-remote --tags --sort=-v:refname https://github.com/github-linguist/linguist | head -n 1
```

## When something is different

| What changed | Where it is |
| --- | --- |
| Marks, macros, case | `Git::marks()` in `src/git.cpp` |
| Generated names and content | `src/generated.cpp` |
| Long diffs | `too_large()` in `src/scan.cpp`, `kMaxLines` in `src/scan.h` |
| Number of files | `kMaxFiles` in `src/scan.h` |
| Pictures, PDF files | `src/drawn.cpp` |
| Links, submodules, modes | `scan()` in `src/scan.cpp` |
| Characters | `src/characters.cpp` |
| Errors on the page | `annotations()` in `src/report.cpp` |

Write the new observation into [display-rules.md](display-rules.md) with its date,
and add it to `tests/tests.cpp` before changing the code.
