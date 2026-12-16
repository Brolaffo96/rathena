# GitHub Issues

All branches and worktrees share [Brolaffo96/rathena Issues](https://github.com/Brolaffo96/rathena/issues). Use the connected GitHub tools to search open and closed issues before filing a ticket. Reuse an existing issue when it covers the same work.

- Use GitHub issue numbers (`#123`) across worktrees. Include the branch or commit when behavior depends on it. Record prerequisites as `Blocked by #123` and check their status before starting.
- This repository is public. Publish only authorized, public-safe content. Keep private drafts and evidence in ignored local storage. Existing `.scratch/` notes are private.
- Use the applicable triage label (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). If it is missing, use a line such as `Status: needs-triage` in the issue body.
- Use `Refs #123` for partial work. Use `Closes #123` in a PR targeting `master` only when it completes the issue.

## Wayfinding

Keep the decision map private in `.scratch/<feature>/map.md`. Link public child questions by GitHub issue number and record their type with `Type:`. Pick the lowest numbered open, unclaimed question in the map with no unresolved prerequisites. Check the current assignees and discussion before claiming it. Record the answer and link it from `## Decisions so far` in the map.

## Existing notes

Keep local specs, reviews and evidence private. If a local ticket is approved for publication, search first, record its feature and local number alongside the GitHub issue URL in the private map, and update dependencies to use GitHub numbers.
