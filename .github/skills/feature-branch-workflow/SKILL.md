---
name: feature-branch-workflow
description: Use when starting an independent feature in this repository. Start from the latest origin/main, keep the work on one feature branch, validate it, and push it. Open a pull request to main only after explicit user confirmation.
---

# Independent feature branch workflow

Use this workflow for a new, independent feature. Do not use it for questions, reviews, or when the user explicitly asks to continue work on an existing branch.

## Start the feature

1. Confirm the repository and inspect `git status`. If there are uncommitted changes, do not switch branches, stash, or discard them; ask the user how to proceed.
2. Fetch `origin` and confirm `origin/main` is available.
3. Create exactly one branch directly from `origin/main`, using `feat/<kebab-case-summary>`:

   ```sh
   git switch --create feat/<kebab-case-summary> origin/main
   ```

4. Verify the new branch starts at `origin/main`. Do not create the feature branch from the current branch if it is not `main` or `origin/main`.

If the feature depends on unmerged work from another feature branch, do not stack a branch on top of it. Explain the dependency and ask whether to wait for that work to merge into `main` or use a different workflow.

## Work on the feature

- Keep all changes for this feature on its single branch. Do not create child or follow-up feature branches from it.
- Do not switch to another branch with uncommitted work. Do not rebase, merge, cherry-pick, or rewrite other branches unless the user asks.
- Make focused commits, run the smallest relevant tests and checks, and inspect the final diff.
- Preserve unrelated user changes and never include secrets, credentials, or generated local environments in commits.

## Publish when complete

After the feature is implemented and relevant checks pass:

1. Review `git status` and the complete diff; confirm only intended files are included.
2. Commit the feature changes and push the feature branch to `origin`.
3. Do not open a pull request until the user explicitly confirms they want one. Once confirmed, open it with base `main` and the feature branch as its head, and summarize the change and test results.
4. Do not merge the pull request unless the user explicitly asks.

If checks fail, the diff contains unrelated work or secrets, or publishing is unavailable, stop and report the blocker instead of presenting the branch or pull request as ready.
