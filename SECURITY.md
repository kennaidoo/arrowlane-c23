# Security policy

## Supported versions

This project has no tagged releases. The `main` branch is the only supported
version. Fixes land on `main`.

## Reporting a vulnerability

Report privately through GitHub Security Advisories:

https://github.com/kennaidoo/arrowlane-c23/security/advisories/new

Do not open a public issue for a vulnerability. Do not include a working
exploit in a public place.

Include:

- The commit you tested.
- The input that triggers the fault.
- The observed result, for example a crash, a wrong value or a memory error.
- The lane and the column type involved, when you know them.

## What to expect

- Acknowledgement within 7 days.
- An assessment and a remediation plan within 30 days.
- Credit in the fix commit unless you ask to stay anonymous.

## Scope

In scope:

- Memory safety faults in the library. Any input that produces a crash,
  a heap overflow, a use after free, or an undefined behaviour report under
  AddressSanitizer or UndefinedBehaviorSanitizer.
- A frame that is accepted but decodes to a wrong value.
- An accepted frame that a conforming Arrow reader rejects, or the reverse.
- Denial of service through an unchecked length or an unbounded allocation.

Out of scope:

- A test host that lacks `libzstd`.
- A platform other than Linux. Linux is the only supported platform.
- Performance on a host other than the one in `docs/performance.md`.
