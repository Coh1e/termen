if (!$env:TERMOLE_CHECK_RUNNER -or !$env:TERMOLE_CHECK_LEASE) {
    throw 'Use termole_check.exe -- pwsh -NoProfile -File ...'
}
& $env:TERMOLE_CHECK_RUNNER --verify
if ($LASTEXITCODE) { throw 'No active isolated test lease' }
