# Termen

## Engineering

Use CMake, native windows, and the shared software renderer.
Use existing C code when possible. Use modern C++ where applicable.
Keep license notices and dependency sources.
Get approval before you change an interface.
See [engineering](docs/agents/engineering.md) and [issues](docs/agents/issues.md).

## Documentation

Give the purpose and setup procedure in README.md.
Use command help for short answers, manual pages for command details,
and Info for guides.
Give the reasons for technical decisions in the applicable code comments.
Put all plans and open tasks in [the backlog](docs/backlog.md).
Do not use proposals as requirements. Keep unique test results.
Give each concurrent task one owner.
One coordinator checks shared records for changes before each update.

## Tests

Use [termen_check](docs/agents/testing.md).
Plan builds and tests together.
Do performance tests without other heavy tasks.
Keep automated tests and WSLg windows off the user desktop.
Use an isolated Xvfb display on Linux and a private desktop on Windows.
For Windows clipboard or system tests, use an isolated window station
or a hidden sandbox with clipboard redirection off.
Prevent changes to user focus, input, clipboard data, and settings.
Make sure that child processes stay isolated. Stop if this check fails.
Get explicit approval for the scope and time of each foreground check.
Check the acceptance criteria after each task. Keep all test requirements.
Record failures and checks that did not complete.
