# User management and school networks

**Status:** Proposal. Nothing here is implemented.
**Date:** 2026-12-09
**Basis:** FinnOS `main` at `1ed994f`; the user-management code is unchanged on `feat/pica`.
**Scope:** local accounts, multiple users on one machine, and a small school/company network of 2–10 FinnOS machines.

## Summary

FinnOS has one interactive session user and a Settings page that can create, password-reset, and delete local accounts. It cannot promote or demote an account, disable one, create many at once, or log in as a second user. The lock screen also accepts another account's password to unlock the current session, which is a security bug rather than a feature.

The target scenario is 2–4 iMacs in a school or company: one administrator, many named accounts, students or employees signing in on any machine, and one shared folder. Apple solves this with Managed Apple Accounts, an MDM, and Platform SSO. Windows solves it with AD DS or Entra ID plus Intune. Both are larger than four machines need. This proposal delivers the outcome with a smaller, honest stack:

1. **Stage 1 (one PR):** make local accounts safe and manageable — correct account filtering, roles, enable/disable, bulk creation, last-admin protection, and a lock screen that only authenticates the current user.
2. **Stage 2 (2–3 PRs):** add real login and logout for multiple accounts on one machine.
3. **Stage 3 (4–6 PRs):** add a LAN hub that pushes managed accounts to 2–10 FinnOS machines and exports one shared folder.
4. **Stage 4 (optional):** upgrade to a real directory (Samba AD) only if the school outgrows the hub.
5. **Stage 5:** fleet/MDM features. Not now.

If the requirement is strictly "one pull request", Stage 1 is the deliverable. It already contains the bulk creation and admin controls. Stage 2 is a prerequisite for actually using those accounts, and Stage 3 is a project, not a PR.

**Honest limits:** this does not turn FinnOS into Active Directory. It does not provide roaming home directories, Kerberos SSO, policy enforcement, remote wipe, or Windows/macOS client support. It is designed for a trusted school LAN.

## Why

The current Users page is a single-machine account editor. The school scenario needs three different things that are easy to confuse:

- **Account administration:** create many people with names, roles, and passwords.
- **Session login:** let a person sign in on a machine and get their own desktop.
- **Fleet administration:** keep the account list and a shared folder in sync across machines.

The current code has a partial first item, no second item, and no third item. Building the third without the second would create accounts that cannot be used. That is why the stages are ordered this way.

## What exists today

### Working

- `apps/oobe` and `tools/finn-oobe-apply` create the primary account, set its password, put it in `wheel`, add `input`, `video`, `render`, `seat`, `finn`, `audio`, create XDG directories, write `/var/lib/finn/primary_user`, and hand the session services to it.
- `base/finn-session.service`, `base/finn-shell.service`, and `base/finn-wallpaper.service` run as `User=finn` (uid 1000). OOBE writes `10-oobe-user.conf` drop-ins to switch them to the chosen primary user and restarts them through `finn-oobe-handoff`.
- Settings → Users lists local accounts, creates a local account, changes a password, and deletes an account (`apps/settings/settings_controller.cpp`, ~1899–2159).
- The lock screen authenticates the current user with `unix_chkpwd` and locks/unlocks through `/run/finn/state/lock-request` and `/run/finn/state/unlock`.

### Broken or missing

- **Cross-account unlock.** `ShellCorona::attemptUnlock()` authenticates the selected other user (`su <user> -c true` or `passwd -S <user>` for passwordless accounts) and then calls `finishUnlockSuccess()`, which only unlocks the current session. Any other user's password, or a passwordless account's empty password, unlocks the current desktop. There is no `loginctl activate` in the current code, despite the claim in `docs/audit/code-audit.md`. The lock screen must not offer other users until a real session switch exists.
- **System accounts appear as people.** `SettingsController::probeSystemUsers()` and `ShellCorona::loadUsers()` both accept UID 500–65533 and reject only shells ending in `/nologin`, `/false`, or `/sync`. `git daemon user` (uid 965, `/usr/bin/git-shell`, home `/`) is listed as a Standard account and can be removed from Settings.
- **Only one user can have a session.** The session, shell, and wallpaper services run as one user. There is no greeter, logout, or switch. An account created in Settings cannot start a desktop.
- **No account lifecycle.** Role is fixed at creation. There is no promote/demote, enable/disable, expiry, forced password change, password policy, last-admin guard, primary-user guard, groups/classes UI, bulk creation, or audit log.
- **Weak operation boundaries.** Standard accounts may have a blank password. Passwords are not checked for newlines. The secret temp file name is PID-predictable. `sudoPasswordRequired` is sampled once and declared `CONSTANT`. `userdel -r` always deletes the home. An existing divergent `/etc/sudoers.d/10-wheel` is not corrected.
- **Four account-handling paths.** Settings, the OOBE helper, base setup, and the lock screen each assume something slightly different about what a "user" is. They drift.

### Evidence from the live VM

FinnOS x86_64, 8 GB RAM, primary user `finn` (uid 1000, display name "Oskar Häßler"). The Users page shows "Oskar Häßler (@finn · /home/finn) Admin" and "git daemon user (@git · /) Standard" with a Remove button. The Add user form has avatar color, full name, username, optional password, Administrator toggle, admin password, and Cancel/Create. Captures: `/tmp/opencode/users1`, `/tmp/opencode/adduser` (1920×1080).

## What other systems do

| Capability | Apple (ASM + MDM + Platform SSO) | Windows (AD DS / Entra + Intune) | Linux standard | FinnOS today |
|---|---|---|---|---|
| Local account + admin/standard | Local accounts; Managed Apple Accounts for managed identities | Local accounts and UAC; AD/Entra for central | `useradd`, groups, sudo | Yes, with filtering bugs |
| Role change | ASM roles (Administrator, Site Manager, Staff, Instructor, Student) | AD groups/GPO, Entra roles | Groups, sudoers | No |
| Disable/expiry | MDM account and device actions | AD account disabled/expiry | `usermod -L`, `chage -E` | No |
| Password reset / force change | IdP/MDM | AD/Entra | `passwd`, `chage -d 0` | Reset only |
| Bulk create | CSV, SFTP, SCIM, SIS | PowerShell/CSV, provisioning packages, Autopilot | Scripts, Ansible | No |
| Groups/classes | ASM classes and groups | AD OUs/groups | LDAP/SSSD | No |
| Login on any machine | Platform SSO + MDM (creates the local account on demand) | AD domain join or Entra join | SSSD/Kerberos | No |
| Shared storage | iCloud/SharePoint; network homes are legacy | SMB home folders, folder redirection (legacy) | NFS/SMB | No |
| Device enrollment | ADE zero-touch + MDM | Autopilot/Intune | Ansible/Puppet | No |
| Remote commands / wipe | MDM | Intune | SSH/Ansible | No |
| Audit log | ASM/MDM logs | AD/Intune logs | journald/auditd | No |
| SSO/Kerberos | Platform SSO | AD Kerberos, Entra | Kerberos | No |

### What is worth copying

- **Apple's outcome, not its stack.** Apple's central login is Managed Apple Accounts + MDM + Platform SSO. ASM alone manages accounts but provisions nothing on the Mac; the MDM does enrollment and the IdP does login. Open Directory is discontinued, and network home directories are legacy. For four iMacs, Apple's real minimum is ASM + an MDM + an IdP. The lesson is central identity, roles, bulk import, groups, and enrollment — not a local Open Directory clone.
- **Windows' lifecycle model.** Roles, disabled accounts, password expiry, groups, and audit logs are the useful parts. AD DS with OUs, GPO, Kerberos, roaming profiles, and CALs is overkill for four workgroup machines. Entra + Intune is the cloud path; it is not a small LAN server either.
- **Linux's building blocks.** Samba AD DC (`samba` 4.25 in Arch `extra`) plus SSSD or winbind is the standard full directory and SMB stack. FreeIPA's server is unpackaged on Arch. Kanidm is modern, has native PAM/NSS and an offline credential cache, but is AUR-only. OpenLDAP + SSSD is lightweight but DIY. systemd-homed is local-only. A standard directory is the right upgrade path, not the starting point.

### What not to copy

- Roaming home directories: server-down means no login, NFS `sec=sys` trusts client UIDs, and it complicates encryption. Use local homes plus one shared folder.
- Full MDM, kiosk mode, guest accounts, and per-app policy: not the current goal, and they would dominate the PR.
- A cloud dependency: a school LAN should keep working when the internet is down.

## Design principles

- **One copy of a fact.** Account policy lives in `src/system/accounts`; Settings, the shell, and the helper use it.
- **Never fake a capability.** If there is no session switch, the lock screen shows one user. If the hub has not synced, the client says so.
- **Settings is for this machine.** Network administration is a separate app, so Settings does not grow a second product.
- **Standard tools.** `useradd`, `usermod`, `userdel`, `chpasswd`, PAM, SSH, NFS, systemd timers. No new always-on daemon on clients.
- **Offline-first.** A client can log in from the last synced account bundle when the hub is unreachable.
- **One PR at a time.** Each stage ships value and can stop without leaving a half-built product.

## Stage 1 — Safe local accounts (one PR)

**Goal:** Make the existing local-account feature correct, safe, and useful for a first school pilot. No network, no session switching.

### Scope

1. **Shared account policy** — `src/system/accounts.{hpp,cpp}`:
   - Parse `passwd`, `group`, `shadow` (when readable), `login.defs`, and `/var/lib/finn/primary_user`. Paths are injectable for tests.
   - Human-account filter: `UID_MIN..UID_MAX` from `login.defs`, shell allowlist (`/bin/bash`, `/bin/zsh`, `/bin/sh`), home exists and is not `/`, exclude known system/bootstrap accounts, hide `finn` when a different primary user exists.
   - Fields: username, full name, uid, gid, home, shell, admin (member of `wheel` or `sudo`), customSudo (a direct `/etc/sudoers.d` rule), enabled (not locked/expired), primary, current, avatar color.
   - Helpers: `isValidUsername`, `sanitizeFullName` (strip `:`, control characters, tabs, newlines), `canonicalSudoers`, `generatePassword`.
2. **Privileged helper** — `tools/finn-accounts`, installed to `/usr/local/libexec/finn-accounts` like `finn-oobe-apply`:
   - Verbs: `list`, `create`, `import`, `set-role`, `set-enabled`, `passwd`, `delete`.
   - C++/Qt, `QProcess` with argv only. No shell interpolation. Password on stdin, never argv, environment, or a temp file.
   - TSV output for `list`; `import` reads TSV rows, validates all rows before creating, and rolls back created users if a later row fails.
   - Guards: refuse `root`, the invoking admin (`SUDO_USER`), the primary user, and the last enabled admin for delete/demote/disable. Refuse non-human accounts for every mutating verb.
   - Authorization: only a session user in `wheel` may administer accounts. The helper checks `SUDO_UID`/`SUDO_USER` and refuses otherwise; the Settings page hides the Users controls for non-admins. Escalation uses the existing `%wheel` sudo rule with the current admin's password; no new polkit rule.
   - Every created human account gets `input`, `video`, `render`, `seat`, `finn`, `audio`; admins also get `wheel`. `finn` is the desktop access group (the compositor socket is `root:finn 0660`).
   - UID policy: local accounts use 1000–1999. `create` and `import` pass `-u <first free UID>` and refuse when the range is exhausted, so a later managed range (2000–2999) cannot collide with a local account.
   - `delete` keeps the home by default; `--remove-home` is explicit. `set-enabled` uses `usermod -L` plus `chage -E 0` and reverses both.
   - Disable blocks new authentication but does not kill a running session in Stage 1. The row says "Disabled (active session)" when `/run/user/<uid>` exists; Stage 2 adds explicit session termination.
   - The helper only changes group membership; it does not edit `/etc/sudoers.d` beyond checking the canonical `10-wheel` file. A direct per-user sudo rule is reported as `customSudo`; demotion is refused while one exists, and the UI labels the account "Admin (custom rule)" instead of lying.
3. **Settings controller** — replace Settings' ad-hoc account scripts with helper calls:
   - Properties: `accounts`, `accountsBusy`, `accountsError`, `sudoPasswordRequired` (probed, not `CONSTANT`).
   - Invokables: `refreshAccounts`, `createAccounts(rows, adminPassword)`, `setAccountRole`, `setAccountEnabled`, `changeAccountPassword`, `deleteAccount`.
   - Keep the current user's profile hero and avatar color behavior.
4. **Settings UI** — extract the Users section into `apps/settings/ui/AccountsPage.qml` as a pure move first, then add:
   - Admin/Standard control per account, with a confirmation for demotion and a last-admin guard.
   - Enable/disable switch, "Disabled" badge; current, primary, and last-admin accounts cannot be disabled.
   - "Add accounts" with **Single** and **Many** tabs. Many accepts pasted `Full Name, username, role` lines or CSV, previews the rows, generates passwords by default, and shows a result table with **Copy all** and **Save CSV**. One admin password covers the batch.
   - Password reset with "require change at next login" (`chage -d 0`).
   - Delete confirmation with an explicit "also delete home folder" checkbox, default off.
   - Errors keep the form open and name the offending row.
5. **Lock screen** — authenticate only the current user. Remove `startSuAuth` and `startPasswordlessCheck`; the other-user selection is hidden until Stage 2 provides a real switch. Update `docs/architecture.md` and `CHANGELOG.md` so they no longer claim a multi-user lock screen.
6. **Tests and docs**:
   - `tests/unit/test_accounts.cpp`: filter, role detection, last-admin/primary guards, username validation, full-name sanitization, password generation.
   - `tests/test_accounts.py`: helper `--dry-run` and fixture-based policy; VM smoke test for create/role/disable/delete.
   - QML load test for `AccountsPage`; real captures of the new page and the bulk dialog.
   - `docs/apps.md` or a new `docs/apps/settings.md` section, `docs/architecture.md`, `CHANGELOG.md`.

OOBE and `base/setup.sh` remain provisioning paths. OOBE keeps its root helper because it also writes systemd drop-ins and performs the Homebrew handoff, but it calls the shared validation and policy where practical. The bootstrap `finn` account is not a human account and stays excluded. Fully merging OOBE into `finn-accounts` is a follow-up, not part of this PR.

### Non-goals

No session switching, no groups UI, no network, no directory, no password policy engine, no account expiry UI. Those belong to later stages.

### Estimate

| | |
|---|---|
| PRs | 1 |
| Commits | ~6 |
| Changed lines | ~700–1,200 including tests |
| Agent wall-clock | 6–9 hours |
| Tokens | ~0.7–1.1M |
| Subagent runs | 2–3 (implementation, UI, independent review) |
| Calendar with review | 1–3 days |

This is the only stage that is genuinely one PR. It fixes the security bypass, removes the `git daemon` entry, and adds the bulk creation the user asked for. It also creates the policy and helper that Stages 2 and 3 reuse.

## Stage 2 — Real login on one machine (2–3 PRs)

**Goal:** Multiple accounts can log in and out on one machine. No network yet.

### Design

Do **not** move the compositor to per-user logind seats in v1. `finn-comp` runs as root and owns DRM/KMS and input; moving it is a larger architecture change. Keep the single root compositor and switch the existing systemd session services with the same drop-in mechanism OOBE already uses.

A small locked-down greeter runs as a dedicated `greeter` user on the existing compositor. It lists human accounts from `src/system/accounts`, collects a password, and sends it over a `root:greeter 0660` Unix socket to `finn-login-auth`, a small root service. That service authenticates through PAM, refuses unknown, disabled, or passwordless users, rate-limits failures, and on success writes the `10-login-user.conf` drop-ins, restarts `finn-session`, `finn-shell`, and `finn-wallpaper` as the selected user, and exits the greeter. Logout reverses it: stop the user session, restart the greeter. One user at a time; no concurrent fast user switching.

Concretely, `finn-comp` stays root and owns the compositor socket (`root:finn 0660`). `finn-greeter.service` runs as `greeter` (member of `finn`) and is the only client before login. `finn-session` runs per logged-in user; `finn-shell` checks `SO_PEERCRED` against that user. On logout or switch, `finn-login-auth` stops the user units, calls `loginctl terminate-user <user>` to end remaining apps, and restarts the greeter. systemd removes `/run/user/<uid>` when the last session ends. Apps are terminated on logout; there is no concurrent session. Interactive accounts do not get linger; the primary may keep it only if an existing service needs it.

`chage -d 0` makes PAM return `PAM_NEW_AUTHTOK_REQD`. The greeter therefore needs a "set a new password" step that calls `pam_chauthtok` through `finn-login-auth` before the session starts. Managed accounts cannot be marked "must change" in v1, because the new hash would be overwritten at the next hub sync; local accounts can.

Why not greetd as the whole answer: greetd (0.10.3, Arch `extra`) is a good PAM/session broker, but it expects to hand a VT/seat to a session. With a root compositor that stays alive, that handoff is the wrong shape. greetd becomes relevant only if Stage 2b moves the compositor to a per-user seat. The proposal keeps that as a future option, not a dependency.

### PRs

1. `finn-login-auth` root service + PAM config + session drop-in switch + VM test (login, wrong password, disabled account, logout).
2. FinnUI greeter (`apps/greeter`): account list, avatar, password, error, forced-password-change screen, power actions; `Settings → Log out`; lock screen stays current-user-only; docs and captures.
3. Optional: "Switch user" from the lock screen ends the session and returns to the greeter; per-user avatar/display name; no concurrent sessions.

### Non-goals

Fast user switching, remote login, network accounts, per-user compositor seats.

### Estimate

| | |
|---|---|
| PRs | 2–3 |
| Agent wall-clock | 14–20 hours |
| Tokens | ~1.4–2.2M |
| Subagent runs | 3–4 |
| Calendar | 1–2 weeks |

The main risk is PAM/session handoff and the greeter's privilege boundary. Prototype the socket and the drop-in switch in the VM before building the UI.

## Stage 3 — Finn School network (4–6 PRs)

**Goal:** 2–10 FinnOS machines, one hub, managed accounts that work on every machine, one shared folder, and a central admin app.

### Architecture

Hub-push local accounts over SSH. No LDAP, AD, or Kerberos in v1.

- **Hub:** `finn-school-hub` service with SQLite (`people`, `groups`, `devices`, `shared`, `audit`). It allocates canonical UIDs and GIDs: local-only accounts use 1000–1999, managed accounts use 2000–2999. It stores password hashes only (SHA-512 crypt), never plaintext. The hub is a FinnOS machine; `openssh` is already in `base/packages.x86_64` and `base/packages.aarch64`.
- **Client:** `finn-school-client` timer (boot + every 5 minutes) pulls a signed, versioned bundle over SSH, applies it idempotently (`useradd -u`, `chpasswd -e`, group membership), and records the result. Managed accounts are marked; local-only accounts remain allowed. A username or UID collision with an unmanaged local account is a conflict: the client reports it and leaves the local account untouched. The hub is authoritative. Offline login works from the last bundle.
- **Enrollment:** the hub shows a one-time code. The client Admin app enters host and code, generates an Ed25519 key, registers its public key, and pins the hub host key. Codes are single-use, expire after 15 minutes, and are bound to the device name and key fingerprint. The hub's `authorized_keys` entry uses a forced command that only serves that device's bundle. The hub stores device name, last sync, and version, and can revoke a device. Bundles are signed with the hub's Ed25519 key and checked against the pinned key; a monotonic version rejects replays.
- **Removal:** deleting a person on the hub disables the account on clients and keeps the home. A separate explicit "purge" action deletes the account and optionally the home.
- **Shared folder:** the hub exports `/srv/finn-school/shared` over NFSv4 `sec=sys` on the trusted LAN. Clients mount it through a systemd automount at `/mnt/finn-school/shared`. Group folders use hub-allocated GIDs; stable UIDs/GIDs are what make permissions work. Only managed accounts (2000–2999) and the dedicated `finn-school-shared` group can access it; local and primary accounts (1000–1999) are not members, so two machines' UID-1000 primaries never share an identity on the export. The export root is `root:finn-school-shared 2770`. NFSv4 uses numeric IDs, not name-based idmapping. No roaming homes in v1: homes stay local, so a hub outage does not block login.
- **Admin app:** a separate `apps/admin`, not Settings. On the hub: People (list, add, bulk, password, disable), Groups/Classes, Devices, Shared, Activity. On a client: join, status, and "sync now". Bulk creation reuses the Stage 1 patterns; generated passwords are shown once and can be exported as CSV. Administration is hub-local in v1: the app runs in the hub's own session and requires a hub `wheel` user. A client cannot administer the hub remotely.
- **Security:** SSH host-key pinning plus one-time code, signed bundles, monotonic version/replay check, bundle file `0600`, hashes only, audit log, LAN-only (no port forwarding), and a documented hub backup. `sshd` allows only the `finn-school` sync user and hub admins (`AllowUsers`); managed student accounts cannot use interactive SSH. NFS `sec=sys` trusts client UIDs; a compromised client can impersonate other UIDs on the shared folder. That is acceptable only on a trusted school LAN and must be written down.

### PRs

1. `finn-school` core library + hub SQLite + bundle format + UID/GID allocation + unit tests.
2. Client agent + systemd timer + enrollment + apply/rollback + tests.
3. Admin app shell + People/Groups + bulk/password UI.
4. Devices/Shared/Activity + join wizard + sync status.
5. NFS shared folder setup + automount + hub-plus-two-clients VM integration test.
6. Hardening, docs, `CHANGELOG`, real captures.

### Limits

No SSO, no Kerberos, no Windows/macOS clients, no policy/GPO, no remote wipe, no roaming profiles. Managed account passwords are set centrally; client-side changes are disabled or overwritten in v1. Changes reach clients on the next sync, not instantly.

### Estimate

| | |
|---|---|
| PRs | 4–6 |
| Agent wall-clock | 24–36 hours |
| Tokens | ~2.5–4.0M |
| Subagent runs | 4–6 |
| Calendar | 2–3 weeks |

## Stage 4 — Directory upgrade (optional, 5–8 PRs)

Only if the school outgrows the hub: more than ~10 machines, Windows/macOS clients, real Kerberos, central policy, or an existing AD. Samba AD DC (`samba` 4.25 in Arch `extra`) plus SSSD/winbind and SMB homes is the viable path. Kanidm is lighter but AUR-only. FreeIPA's server is unpackaged on Arch. This is a separate product decision, not an automatic continuation.

| | |
|---|---|
| PRs | 5–8 |
| Agent wall-clock | 30–50 hours |
| Tokens | ~3–5M |
| Subagent runs | 5–8 |
| Calendar | 3–4 weeks |

## Stage 5 — Fleet management (not now)

Device inventory, profiles, remote commands, app deployment, compliance, self-service. 60–100 agent-hours, 6–10M tokens, 8–12 PRs. Out of scope until Stages 1–3 are in use.

## Total estimate for Stages 1–3

| Stage | PRs | Agent hours | Tokens | Subagent runs |
|---|---:|---:|---:|---:|
| 1 — safe local accounts | 1 | 6–9 | 0.7–1.1M | 2–3 |
| 2 — real login | 2–3 | 14–20 | 1.4–2.2M | 3–4 |
| 3 — school network | 4–6 | 24–36 | 2.5–4.0M | 4–6 |
| **Total** | **7–10** | **44–65** | **4.6–7.3M** | **9–13** |

Calendar: about 4–6 weeks with human review between PRs, assuming no major VM or PAM surprises. Agent hours are wall-clock with parallel subagents, not human effort. Token counts are rough implementation-plus-review budgets, not a billing guarantee. Every PR includes tests, docs, `CHANGELOG`, and real captures where the UI changes.

## Recommendation

Ship Stage 1 first. It is the only part that genuinely fits one PR, it fixes a security bug, and it delivers bulk creation, roles, and disable/enable. Then decide on Stage 2 before Stage 3: without real login, network-managed accounts cannot be used on a machine. If the goal is "many accounts on this machine, one central list", Stage 1 + Stage 2 is enough. Stage 3 is the multi-machine school.

## Calls made in this proposal

These are decisions, not questions. They can be changed, but the estimates assume them.

- 2–10 FinnOS machines, one trusted LAN, one administrator, no internet exposure.
- Only a session user in `wheel` may administer accounts; the helper checks `SUDO_UID`/`SUDO_USER`, and Settings hides the controls for non-admins. No new polkit rule.
- Every human account gets `input`, `video`, `render`, `seat`, `finn`, `audio`; `finn` is the desktop access group. Admins also get `wheel`.
- The primary account stays local and serves as break-glass; the hub does not manage it.
- Local homes plus one shared folder; no roaming profiles.
- Local accounts use UID 1000–1999, managed accounts 2000–2999; collisions are conflicts, not takeovers. Only managed accounts can access the shared export.
- Managed passwords are set centrally; client-side changes are not synced in v1.
- No AD/Kerberos in v1; Samba AD is the upgrade path.
- The lock screen becomes current-user-only in Stage 1; multi-user login returns with Stage 2.
- Disable blocks new authentication but does not end a running session in Stage 1; Stage 2 adds explicit session termination. A direct per-user sudo rule blocks demotion and is labeled "Admin (custom rule)".
- A passwordless account is local-only and cannot use the Stage 2 greeter. Bulk creation always generates passwords. The greeter's PAM stack refuses null passwords.
- Forced password change is local-only in v1. Managed accounts cannot be marked "must change" until the hub can receive the new hash.
- OOBE remains a provisioning path with its own helper; it reuses the shared validation where practical, and the bootstrap `finn` account is excluded from human accounts.
- Deleting an account keeps the home unless "also delete home folder" is checked. A hub removal disables first; purging is explicit.
- The network console is called **Admin**, is a separate app from Settings, and is hub-local in v1. Client SSH is restricted to the sync user and hub admins.

## Stage 1 files likely touched

- `src/system/accounts.hpp`, `src/system/accounts.cpp` (new)
- `tools/finn-accounts.cpp`, `tools/CMakeLists.txt`, `Makefile` (new helper and install)
- `apps/settings/settings_controller.hpp`, `apps/settings/settings_controller.cpp`
- `apps/settings/ui/AccountsPage.qml` (new, extracted), `apps/settings/ui/SettingsApp.qml`
- `src/shell/core/shell_corona.cpp`, `src/shell/ui/common/LockScreenOverlay.qml`
- `tests/unit/test_accounts.cpp`, `tests/unit/Makefile`, `tests/test_accounts.py`
- `docs/architecture.md`, `docs/apps.md` or `docs/apps/settings.md`, `CHANGELOG.md`

## Review checklist for Stage 1

- No other user's password can unlock the current session.
- `git daemon user` and similar system accounts never appear in Settings or the lock screen.
- The last enabled admin and the primary user cannot be deleted, demoted, or disabled.
- A bulk import either creates every valid row or reports exactly which row failed and rolls back the created ones.
- Passwords never appear in argv, process listings, logs, or world-readable files.
- The Users page still works for the current user's profile, avatar color, and password change.
- `make test`, `make test-unit`, and `make lint` pass; screenshots match the actual VM.
