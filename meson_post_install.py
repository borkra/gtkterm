#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later

import os
import subprocess

if not os.environ.get('DESTDIR'):
    print ('Update icon chache ...')
    subprocess.call ('gtk-update-icon-cache')

