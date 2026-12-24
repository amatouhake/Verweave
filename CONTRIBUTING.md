# Contributing to Verweave

Verweave is a hobby project, developed at the maintainer's pace. Reports and
pull requests are welcome, but there is no promise of a reply, a fix or a
merge.

Please write in English, and keep it short. If English is hard for you, a
machine translation is fine; put your original text below it.

Be polite. The maintainer may close or lock issues and pull requests.

## Issues

Check the known limits in the [README](README.md#status) first, then pick the
form that fits. One topic per issue helps.

Look through `mods/Verweave/logs/verweave.log` before pasting it. It contains
the addresses of servers you joined, and an error line may contain a file path
with your Windows user name.

Verweave does not bypass authentication, bans, allow lists or anti-cheat, and
requests for that will be closed. See
[Scope and security boundary](README.md#scope-and-security-boundary).

A block, item or packet that is translated wrongly often comes from
[Endweave](https://github.com/EndstoneMC/endweave), the translation engine.
Report it here if you are not sure; please do not report Verweave's own
problems to EndstoneMC.

## Security

Report a security problem privately through GitHub's "Report a vulnerability"
button on the Security tab, not in a public issue.

## Pull requests

| Change | How |
| --- | --- |
| Documentation and small bug fixes | Welcome, no need to ask first |
| Larger features | Open an issue first; it saves wasted work |
| Dependencies, submodules or build settings | Not accepted unless discussed first |
| Translation rules and mappings | Propose them to Endweave; `third_party/` holds pinned references |

Keep one change per pull request. CI builds the client and server mods and
runs `VerweaveTests`. Run the tests locally if you can; the steps are in the
[README](README.md#build). Code follows the rules in [AGENTS.md](AGENTS.md#rules).

Say what you checked in game and what you did not. In-game results are
recorded in [VALIDATION.md](VALIDATION.md), without naming other people's
servers, worlds or accounts.

AI-assisted code is fine and does not need to be disclosed. Whoever submits a
change is responsible for it.

### Where the code comes from

Verweave is licensed under `LGPL-3.0-only`, and contributions are accepted
under the same license. There is no CLA or DCO. Instead, the pull request asks
you to state that you wrote the change or name its source, and that you can
offer it under `LGPL-3.0-only`.
