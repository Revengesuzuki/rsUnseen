# Measurements

25 December 2026. The tables name the version they were made with.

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

The notice does not change the exit code. Honest changes do the same thing now and
then, for example when a project moves from `yarn.lock` to `pnpm-lock.yaml`:

| Set | Changes | Notices | Errors |
| --- | --- | --- | --- |
| 70 projects, used to choose the rule | 15,450 | 9 | 1 |
| 58 other projects, looked at once afterwards | 11,293 | 8 | 0 |

As an error it would have turned 1 false alarm into 18. Asking for the same file
ending would have cut the 9 notices of the first set to 3, but then a new ending
is enough to avoid the notice.

The first row was counted with a trial version of the rule. Projects may also be
in the sets below.

## False alarms

| Set | Changes | Errors |
| --- | --- | --- |
| 57 projects, 0.2.0, up to 251 changes from each | 14,254 | 3 |
| 63 other projects, 0.3.0, up to 251 changes from each | 15,792 | 2 |

Two of the first three no longer cause the error: a generated file that was
renamed to a marked name, and a Go file that moved into `vendor/` together with
its module. The third is a test baseline that grew from 43 KB to 423 KB in the
same number of lines. A change hidden with a long line looks the same, so it stays
an error. Test folders get no exception either.
