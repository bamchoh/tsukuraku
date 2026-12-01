# changelog.d

Every pull request that changes something a user notices adds **one file here** instead of editing CHANGELOG.md.
Pull requests then do not conflict in CHANGELOG.md, and each can be merged as soon as its own CI passes.

Name it after the branch or the topic (`alarm-nan.md`). Write it as a section of CHANGELOG.md: one or more of the headings
`**Changed**`, `**Added**`, `**Security**`, `**Fixed**`, each followed by entries that start with `- ` (a longer entry goes on,
on lines that start with two spaces):

```markdown
**Fixed**

- Alarms: a value that is not a number from a PLC (NaN) cleared an active "high" alarm. The alarm keeps its state now until
  a number comes.
```

`**Changed**` is for what behaves differently and may need a look at projects or devices: say what to do.

- `node tools/changelog.js --check` - are the pieces well formed (CI runs it)
- `node tools/changelog.js --show` - the section the next release would get
- `node tools/changelog.js 0.7.0` - at a release: the pieces become the section of 0.7.0 in CHANGELOG.md (dated today)
  and are removed. A summary line written under "## Unreleased" by hand goes on top of it.
