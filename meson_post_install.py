#!/usr/bin/env python3

import os
import subprocess

if not os.environ.get('DESTDIR'):
    print ('Update icon chache ...')
    subprocess.call ('gtk-update-icon-cache')

