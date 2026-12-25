# What the pull request page keeps closed

GitHub documents only part of this. The rest was read from real pages on
25 December 2026, signed in, on the current "Files changed" page
(`/pull/<number>/changes`). Three pull requests made for the purpose held 86
files, each built to test one rule. Public pull requests filled the gaps.

If GitHub changes the page, this file and `src/scan.cpp` have to follow.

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

The head commit decides. A pull request can therefore close its own files.

The names and content checks are a port of `generated.rb` from Linguist 9.8.2.
Which Linguist version github.com runs is not public.

## Git attributes that do nothing here

`-diff`, `binary` and `diff=binary` on a text file: the page stayed open in all
seven cases. Git on the command line hides these files, GitHub does not.

## Large files

The page counts hunk headers, context lines, changed lines and
`\ No newline at end of file` lines.

| Diff of one file | Page |
| --- | --- |
| up to 400 lines and 15,000 bytes | open in every case seen |
| 401 lines and more, or 16,000 bytes and more | mostly closed in pull requests with many files, open in some with few files |

The page loads files in batches, and a batch seems to have a budget. A 424-line
file and a 23,100-byte diff were open in pull requests with five files or fewer.
The exact formula is unknown, so rsUnseen says "may be closed".

GitHub documents that a diff over 20,000 lines or 500 KB is never rendered.
That limit was not measured.

## Everything else

| Case | Page |
| --- | --- |
| Binary file | "Binary file not shown." |
| PNG image | shown as a picture |
| Deleted file | closed behind "Load Diff" |
| Submodule | the two commit names, not the changes between them |
| Mode change on an existing file | shown in the file header |
| New file with mode 100755 | the mode is not shown |
| File turned into a symbolic link, or back | not measured |

JPEG, GIF and PSD are treated as pictures because GitHub's documentation lists
them. Only PNG was looked at.

## How the port and the predictions were checked

The generated-file rules gave the same answer as the Ruby original on more than
800,000 names and files, most of them Linguist's own samples with lines added,
removed or swapped. The only differences were PDF files renamed to `.js` or
`.css`, and rsUnseen skips that check for binary files.

Eight public pull requests, 161 files in all, were then read to the end on the
page and compared with the report: files closed as generated, closed as large,
deleted, and open. All counts matched. Three more were compared by their
generated files and one by its binary files, and those matched too.
