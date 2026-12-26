"""Takes the fixed places of the Harvest over from the team of the defences and checks them: Saved/Warsaw/defences/posts.json is copied
next to this script when it is right. build.sh then writes it into DA_Warschau_Forces.

    python take_posts.py
"""
import os
import shutil
import subprocess
import sys

import plan

OWN = plan.HERE + "/posts.json"
KEEP = OWN + ".before"

if not os.path.exists(plan.POSTS_SOURCE):
    sys.exit("there is no " + plan.POSTS_SOURCE)
if os.path.exists(OWN):
    shutil.copyfile(OWN, KEEP)
shutil.copyfile(plan.POSTS_SOURCE, OWN)
code = subprocess.run([sys.executable, plan.HERE + "/check_content.py"]).returncode
if code:
    # The last good file stays.
    shutil.move(KEEP, OWN) if os.path.exists(KEEP) else os.remove(OWN)
    sys.exit("not taken over")
if os.path.exists(KEEP):
    os.remove(KEEP)
print("taken over: %d lists, %d posts" % (len(plan.posts()), sum(len(rows) for rows in plan.posts().values())))
