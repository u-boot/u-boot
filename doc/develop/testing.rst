.. SPDX-License-Identifier: GPL-2.0+

Introduction to testing
=======================

U-Boot has a large amount of code. This file describes how this code is
tested and what tests you should write when adding a new feature.


Test dependencies
-----------------

Some of the tests below use external utilities to prepare files that are
needed by the tests. In most cases these need to be installed to be able to
run the tests successfully. These dependencies are in addition to those needed
to build U-Boot.

On Debian or Ubuntu::

   apt install yamllint cgpt xilinx-bootgen u-boot-tools softhsm2 \
     vboot-kernel-utils opensc coreboot-utils libengine-pkcs11-openssl

You also need the utility fiptool which is built from the Trusted FIrmware-A
source code::

   cd ~/src
   git clone --recurse-submodules \
     "https://review.trustedfirmware.org/TF-A/trusted-firmware-a"
   cd trusted-firmware-a
   make fiptool
   mkdir ~/bin
   cp ~/src/trusted-firmware-a/build/fvp/release/tools/fiptool/fiptool ~/bin

If ~/bin did not exist previously you may need to logout/login so that it is
included in PATH.


Running tests
-------------

To run most tests on sandbox, type this::

    make check

in the U-Boot directory. This runs the pytest suite on various configs of
sandbox. It also runs self tests on binman, u_boot_pylib, buildman, fdt and
dtoc. Code coverage tests are also run on binman, fdt and dtoc.

Some tests take longer to run and are marked with @pytest.mark.slow. To run
the tests but excluding these marked slow ones, type this::

    make qcheck

It is also possible to run the tests for tools (binman, buildman, etc.). This
does exclude the main pytest suite run on sandbox but does run the quicker
ones. Type this::

    make tcheck

You can also run a selection of tests in parallel, but not including the code
coverage tests, with::

    make pcheck

All of the above use the test/run script with a parameter to select which tests
are run. See :doc:`pytest/usage` for more information.

As the tests are run on various configs of sandbox the unit tests will be
testing mostly core U-Boot code and the few drivers used by sandbox. These
tests will not be testing your platform code and probably none of the drivers.

For testing your platform code and drivers please see the section on "Testing
real hardware" in :doc:`pytest/usage`


Sandbox
-------
U-Boot can be built as a user-space application (e.g. for Linux). This
allows tests to be executed without needing target hardware. The 'sandbox'
target provides this feature and it is widely used in tests.

See :doc:`tests_sandbox` for more information.

Pytest Suite
------------

Many tests are available using the pytest suite, in test/py. This can run
either on sandbox or on real hardware. It relies on the U-Boot console to
inject test commands and check the result. It is slower to run than C code,
but provides the ability to unify lots of tests and summarise their results.

You can run the tests on sandbox with::

   ./test/py/test.py --bd sandbox --build

This will produce HTML output in build-sandbox/test-log.html

Some tests run with other versions of sandbox. For example sandbox_flattree
runs the tests with livetree (the hierachical devicetree) disabled. You can
also select particular tests with -k::

   ./test/py/test.py --bd sandbox_flattree --build -k hello

There are some special tests that run in SPL. For this you need the sandbox_spl
build::

   ./test/py/test.py --bd sandbox_spl --build -k test_spl

See :doc:`pytest/usage` for more information about the pytest suite.

See :doc:`tests_sandbox` for how to run tests directly (not through pytest).


tbot
----

Tbot provides a way to execute tests on target hardware. It is intended for
trying out both U-Boot and Linux (and potentially other software) on a
number of boards automatically. It can be used to create a continuous test
environment. See http://www.tbot.tools for more information.


Ad-hoc tests
------------

There are several ad-hoc tests which run outside the pytest environment:

test/fs
   File system test (shell script)
test/image
   FIT and legacy image tests (shell script and Python)
test/stdint
   A test that stdint.h can be used in U-Boot (shell script)
trace
   Test for the tracing feature (shell script)

TODO: Move these into pytest.


When to write tests
-------------------

If you add code to U-Boot without a test you are taking a risk. Even if you
perform thorough manual testing at the time of submission, it may break when
future changes are made to U-Boot. It may even break when applied to mainline,
if other changes interact with it. A good mindset is that untested code
probably doesn't work and should be deleted.

You can assume that the Pytest suite will be run before patches are accepted
to mainline, so this provides protection against future breakage.

On the other hand there is quite a bit of code that is not covered with tests,
or is covered sparingly. So here are some suggestions:

- If you are adding a new uclass, add a sandbox driver and a test that uses it
- If you are modifying code covered by an existing test, add a new test case
  to cover your changes
- If the code you are modifying has not tests, consider writing one. Even a
  very basic test is useful, and may be picked up and enhanced by others. It
  is much easier to add onto a test - writing a new large test can seem
  daunting to most contributors.

See :doc:`tests_writing` for how to write tests.


Future work
-----------

Converting existing shell scripts into pytest tests.
