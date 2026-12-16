## Agent skills

### Issue tracker
Use [GitHub Issues](https://github.com/Brolaffo96/rathena/issues) across all worktrees.
See `docs/agents/issue-tracker.md`.

Create or reuse a GitHub issue for each substantive feature, bug or outstanding task. Backfill ongoing work, skip trivial chores and avoid duplicates. Respect task-specific publication restrictions. Defer new issues for the shared tooling initiative until the user confirms branch approval. Keep machine-specific details, private evidence and credentials out of GitHub. Keep triage labels and dependencies current, reference the issue in related commits and PRs, and report the issue link or any filing blocker to the user.

For Brolaffo96/rathena only, use one bilingual GitHub issue per task. Write a concise `Italiano / English` title. Include complete `## 🇮🇹 Italiano` and `## 🇬🇧 English` sections, in that order, then `## Verifiche / Acceptance criteria` with one shared checkbox per check. Use `- [ ] **IT** Testo italiano<br>**EN** English text` so the bold language labels start on separate lines. Keep both translations synchronized on edits, preserving checkbox states, identifiers, links and technical details. Keep labels in English. Respect publication holds and leave paused issues untouched.

### Triage labels
Five standard triage labels.
See `docs/agents/triage-labels.md`.

### Domain docs
Single shared glossary and architecture decision records.
See `docs/agents/domain.md`.

### Client performance
See `tools/projectnt/client/test_prestazioni.md` for the isolated SPECTRE and MWCH checks.
For client DLL changes see `tools/projectnt/client/note_dll.md`.
