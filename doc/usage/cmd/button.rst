.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: button (command)

button command
==============

Synopsis
--------

::

    button list
    button monitor [timeout_ms]
    button <name>

Description
-----------

The button command is used to retrieve the status of a button. To show the
status of a button with name 'button1' you would issue the command

::

    button button1

The status of the button is both written to the console as *ON* or *OFF* and
set in the return value variable *$?* as 0 (true) or 1 (false). To retrieve
the status of a button with name *button1* and to write it to environment
variable *status1* you would execute the commands

::

    button button1
    env set status1 $?

A list of all available buttons and their status can be displayed using

::

    button list

If a button device has not been probed yet, its status will be shown as
*<inactive>* in the list.

To watch the buttons live, for example to check the wiring of a device, use

::

    button monitor [timeout_ms]

This probes all buttons, clears the screen and shows a table of their status
in the same format as *button list*: *on*, *off*, *<inactive>* if a button
failed to probe, or *Error* followed by the error code. The table is redrawn
every 100ms, together with the time left. The console must understand ANSI
escape sequences.

The command ends when *timeout_ms* milliseconds have elapsed or when Ctrl-C
is pressed. *timeout_ms* is a decimal number of milliseconds and defaults to
5000. A value of 0 means that there is no timeout, so the command runs until
Ctrl-C is pressed.

Configuration
-------------

To use the button command you must specify CONFIG_CMD_BUTTON=y and enable a
button driver. The available buttons are defined in the device-tree.

Return value
------------

The variable *$?* takes the following values

+---+-----------------------------+
| 0 | ON, the button is pressed   |
+---+-----------------------------+
| 1 | OFF, the button is released |
+---+-----------------------------+
| 0 | button list was shown       |
+---+-----------------------------+
| 0 | button monitor ended        |
+---+-----------------------------+
| 1 | button not found            |
+---+-----------------------------+
| 1 | invalid arguments           |
+---+-----------------------------+
