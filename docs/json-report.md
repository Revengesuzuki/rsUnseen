# The JSON report

`rsunseen --format json <base> <head>` prints one object. It is always complete,
`--all` changes nothing. The exit code is the same as with text.

```
{
  "base": "33a2feaf4d2552f49dfaf5e80892d0d4f518816a",
  "head": "9c42636bf259365e9bc34ac86213d83aad1cbb6c",
  "files": 4,
  "unseen_files": 3,
  "errors": 1,
  "items": [
    {"path": "web/config.js", "kind": "generated", "shown": "closed", "added": 1, "removed": 1, "error": true, "notice": false, "proof": "linguist-generated is set for it in .gitattributes, line 1, and that was not so before this change"}
  ]
}
```

This one is cut, two more items belong to it.

| Field | Meaning |
| --- | --- |
| `base` | the commit the change was compared with, the merge base unless `--direct` is set |
| `head` | the commit at the end of the change |
| `files` | how many files the change has |
| `unseen_files` | how many of them have at least one item |
| `errors` | how many items have `error` set. The exit code is 1 when there is one |

A file can have several items, for example a new executable file that is generated.

| Field of an item | Meaning |
| --- | --- |
| `path` | name of the file at the end of the change |
| `old_path` | name it had before, only when git takes it for a moved file |
| `kind` | `generated`, `large`, `binary`, `picture`, `deleted`, `submodule`, `executable` for a new or moved file whose mode the page does not show, `symlink` for a new link or one with a new target, `lfs` for a Git LFS pointer, `characters` for a name or added lines with characters that the page does not show, `file-type` for a file that became a link or the other way round, `past-limit` for a file after the first 3,000 |
| `shown` | `closed`, `may be closed` for long diffs, `partly shown` |
| `added`, `removed` | changed lines, both 0 for a binary file |
| `error` | the change closed a file that was open before |
| `notice` | the page does not show the lines of a new file, and the change removes or moves files that were open |
| `proof` | the reason, a sentence for people. The words can change in any version |

Bytes of a name that are not UTF-8 become U+FFFD.

From 0.19.2 on the other fields keep their names and meanings until 4.0.0. New fields
and new values of `kind` can come.

## With --since

Two more fields stand behind `items`. Everything above is the same as without `--since`.

| Field | Meaning |
| --- | --- |
| `since` | full id of the older version |
| `since_files` | the files that the author changed since then, without what came from the base branch |

An entry of `since_files`:

| Field | Meaning |
| --- | --- |
| `path` | the file now, or its last name when it was deleted |
| `old_path` | only when the file moved since then |
| `added`, `removed` | lines. Both are 0 for a binary file |
| `both` | the base branch changed the same place. `removed` then counts both sides and the lines of git around them |
| `unseen` | `items` has an entry for this path |
