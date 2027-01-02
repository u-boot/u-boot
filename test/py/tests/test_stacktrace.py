# SPDX-License-Identifier: GPL-2.0+

"""Test AArch64 stack traces from the shell and exception handler."""

import re

import pytest


@pytest.mark.buildconfigspec('arm64')
@pytest.mark.buildconfigspec('framepointer')
def test_stacktrace(ubman):
    """Check that the diagnostic command traces callers and returns."""
    output = ubman.run_command('stacktrace').replace('\r', '')
    assert re.search(r'Call trace:\n(?:  [0-9a-f]{16}(?:\n|$)){3,}', output)
    assert ubman.run_command('echo stacktrace-ok') == 'stacktrace-ok'


@pytest.mark.buildconfigspec('arm64')
@pytest.mark.buildconfigspec('framepointer')
@pytest.mark.buildconfigspec('cmd_exception')
def test_stacktrace_exception(ubman):
    """Check that an exception trace starts at the linked fault address."""
    ubman.run_command('exception undefined', wait_for_prompt=False)
    try:
        ubman.wait_for('"Synchronous Abort" handler')
        ubman.wait_for(re.compile(
            r'elr: ([0-9a-f]{16}) lr : [0-9a-f]{16} \(reloc\)'
            r'[\s\S]*?Call trace:\r*\n  \1\r*\n'
            r'(?:  [0-9a-f]{16}\r*\n){2,}Code:'))
        ubman.wait_for('Resetting CPU ...')
    finally:
        ubman.restart_uboot()
