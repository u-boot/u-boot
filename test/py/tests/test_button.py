# SPDX-License-Identifier: GPL-2.0+

"""Tests for the button command"""

import re

import pytest

@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_button')
def test_button_list(ubman):
    """Test listing buttons"""

    response = ubman.run_command('button list; echo rc:$?')
    assert('button1' in response)
    assert('button2' in response)
    assert('rc:0' in response)

@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_button')
@pytest.mark.buildconfigspec('cmd_gpio')
def test_button_return_code(ubman):
    """Test correct reporting of the button status

    The sandbox gpio driver reports the last output value as input value.
    We can use this in our test to emulate different input statuses.
    """

    ubman.run_command('gpio set a3; gpio input a3');
    response = ubman.run_command('button button1; echo rc:$?')
    assert('on' in response)
    assert('rc:0' in response)

    ubman.run_command('gpio clear a3; gpio input a3');
    response = ubman.run_command('button button1; echo rc:$?')
    assert('off' in response)
    assert('rc:1' in response)

    response = ubman.run_command('button nonexistent-button; echo rc:$?')
    assert('not found' in response)
    assert('rc:1' in response)

@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_button')
@pytest.mark.buildconfigspec('cmd_gpio')
def test_button_monitor(ubman):
    """Test the live monitor shows each button's state and exits on timeout"""

    # Each line is the label padded to 15 characters, a space, then the state
    ubman.run_command('gpio set a3; gpio input a3')
    response = ubman.run_command('button monitor 200; echo rc:$?')
    assert('Button monitor' in response)
    assert(re.search(r'^button1 {9}on\b', response, re.M))
    assert('button2' in response)
    assert('rc:0' in response)

    ubman.run_command('gpio clear a3; gpio input a3')
    response = ubman.run_command('button monitor 200; echo rc:$?')
    assert(re.search(r'^button1 {9}off\b', response, re.M))
    assert('rc:0' in response)

@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_button')
def test_button_monitor_ctrlc(ubman):
    """Test that a timeout of 0 runs until Ctrl-C is pressed"""

    # Use a raw terminal so the character reaches the command
    # (sandbox turns Ctrl-C into SIGINT)
    ubman.restart_uboot_with_flags(['-t', 'raw'])
    try:
        ubman.run_command('button monitor 0', wait_for_prompt=False)
        ubman.wait_for('Ctrl-C to quit')
        ubman.ctrlc()
        response = ubman.run_command('echo alive')
        assert('alive' in response)
    finally:
        ubman.restart_uboot()

@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_button')
def test_button_monitor_bad_timeout(ubman):
    """Test that an invalid monitor timeout is rejected"""

    response = ubman.run_command('button monitor abc; echo rc:$?')
    assert('Button monitor' not in response)
    assert('rc:1' in response)
