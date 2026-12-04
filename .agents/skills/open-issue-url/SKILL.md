---
name: open-issue-url
description: Build and open a prefilled GitHub issue URL for any problem worth reporting - a bug, build or documentation issue, a missing feature or a refactor. Use whenever you find something to report, or when asked to open an issue using a URL. Never submit the issue with gh or the API.
---

# Open a prefilled issue URL

A URL only fills the GitHub form. It cannot submit the issue: the person
reviewing it clicks Submit in the browser. Never call `gh issue create` or
the API, and never say an issue was filed when only the URL was opened.

## 1. Find the repository

Use the repository that has to change. The `report-issue` skill has the
table and the evidence to use; the owner is `etib-corp` in every case.

## 2. Encode the values

Encode every value with `quote_plus`: spaces become `+`, newlines `%0A`, and
`&`, `#`, `%`, `+` and `=` are escaped. Keep the title, label and body
conventions of `report-issue`.

```sh
encode() { python3 -c 'import sys, urllib.parse; print(urllib.parse.quote_plus(sys.argv[1]))' "$1"; }

repo=evan
title=$(encode 'bug: the window does not close on Wayland')
body=$(encode "$(cat /path/to/body.md)")
label=$(encode 'bug')
url="https://github.com/etib-corp/${repo}/issues/new?title=${title}&body=${body}&labels=${label}"
```

The query parameters are:

| Parameter | Value |
| --- | --- |
| `title` | The title, with its `bug:`/`build:`/`docs:`/`feat:`/`refactor:` prefix. |
| `body` | The body, with the sections of the `report-issue` skill. |
| `labels` | One label: `bug`, `build`, `documentation` or `enhancement`. |
| `assignee` | A GitHub user name. Omit it unless the person asked for one. |
| `template` | `bug_report.md`, `build.md`, `docs.md`, `feature-request.md` or `refactor.md`, in evan and guillaume. |
| `projects` | `<owner>/<project>`, when the issue belongs to a project board. |

## 3. Open it

```sh
open "$url"                                    # macOS
xdg-open "$url"                                # Linux
cmd.exe /c start "" "$url"                     # Windows, Git Bash
```

Open one tab, and give the same URL in your final answer so it can be
reopened. Do not open the form again once the person has it.

## 4. When the URL fails

- Invalid parameters, a repository you cannot write to, or a label or
  assignee you cannot apply can return 404. Drop the optional parameters and
  retry.
- An overly long body can return 414. Open
  `https://github.com/etib-corp/<repo>/issues/new` and paste the title and
  body by hand.
- A missing issue template in `getting-started` is normal: only evan and
  guillaume have `.github/ISSUE_TEMPLATE/`.
